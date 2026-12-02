#include "integration/integrated_simulation.hpp"

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "common/rng.hpp"

IntegratedMetrics run_integrated_simulation(IScheduler& scheduler, IAllocator& allocator,
                                            IPageReplacer& replacer, IDeadlockDetector& detector,
                                            const IntegratedConfig& config) {
    IntegratedMetrics metrics;
    RNG rng(config.seed);

    size_t n = config.num_processes;
    size_t num_res = config.num_resources;
    metrics.processes_admitted = n;

    // Register all resources in deadlock detector
    for (size_t r = 0; r < num_res; ++r) {
        detector.add_resource(static_cast<int>(r));
    }

    // Resource holders: -1 = free, otherwise PID of owner
    std::vector<int> res_holder(num_res, -1);

    // Generate processes with deterministic attributes
    std::vector<Process> processes;
    processes.reserve(n);
    for (size_t i = 1; i <= n; ++i) {
        Process p;
        p.pid = static_cast<Pid>(i);
        p.arrival = rng.uniform_int<int>(0, 10);
        p.burst = rng.uniform_int<int>(4, 12);
        p.remaining = p.burst;
        // Priority: 1 = High priority, 5 = Low priority
        p.priority = rng.uniform_int<int>(1, 5);
        p.start_time = -1;
        p.finish_time = -1;
        p.state = ProcState::New;
        processes.push_back(p);
    }

    // Sort by arrival time for orderly admission
    std::sort(processes.begin(), processes.end(), [](const Process& a, const Process& b) {
        if (a.arrival != b.arrival) return a.arrival < b.arrival;
        return a.pid < b.pid;
    });

    // Per-process runtime tracking
    std::unordered_map<Pid, std::vector<long>> proc_allocations;
    std::unordered_map<Pid, std::vector<int>> proc_held_resources;
    std::unordered_map<Pid, int> proc_waiting_for_res;  // -1 if not waiting
    for (const auto& p : processes) {
        proc_waiting_for_res[p.pid] = -1;
    }

    std::vector<bool> admitted(n, false);
    std::vector<bool> killed(n, false);
    size_t finished_or_killed = 0;

    int clock = 0;
    Pid last_running_pid = -1;
    size_t context_switches = 0;

    auto kill_process = [&](Pid victim_pid, const std::string& reason) {
        // Find index of process
        for (size_t idx = 0; idx < n; ++idx) {
            if (processes[idx].pid == victim_pid && !killed[idx] &&
                processes[idx].state != ProcState::Terminated) {
                killed[idx] = true;
                processes[idx].state = ProcState::Terminated;
                processes[idx].finish_time = clock;
                finished_or_killed++;
                metrics.processes_deadlock_killed++;

                // 1. Release all held resources
                for (int r : proc_held_resources[victim_pid]) {
                    detector.remove_edge_assignment(r, victim_pid);
                    res_holder[r] = -1;
                }
                proc_held_resources[victim_pid].clear();

                // 2. Remove any pending request edge
                int waiting_r = proc_waiting_for_res[victim_pid];
                if (waiting_r != -1) {
                    detector.remove_edge_request(victim_pid, waiting_r);
                    proc_waiting_for_res[victim_pid] = -1;
                }

                // 3. Free all memory allocated by victim
                for (long off : proc_allocations[victim_pid]) {
                    allocator.free(off);
                }
                proc_allocations[victim_pid].clear();

                // 4. Remove from scheduler ready queue
                scheduler.remove(victim_pid);

                std::ostringstream oss;
                oss << "[Tick " << clock << "] Process P" << victim_pid << " TERMINATED (" << reason
                    << ")";
                metrics.timeline.push_back(oss.str());
                break;
            }
        }
    };

    while (finished_or_killed < n && clock < config.max_ticks) {
        // 1. Admit arriving processes
        for (size_t i = 0; i < n; ++i) {
            if (!admitted[i] && processes[i].arrival <= clock) {
                admitted[i] = true;
                processes[i].state = ProcState::Ready;
                detector.add_process(processes[i].pid);
                scheduler.add(&processes[i]);

                std::ostringstream oss;
                oss << "[Tick " << clock << "] Process P" << processes[i].pid
                    << " arrived (burst=" << processes[i].burst
                    << ", prio=" << processes[i].priority << ")";
                metrics.timeline.push_back(oss.str());
            }
        }

        // 2. Schedule next process
        Process* running = nullptr;
        std::vector<Process*> re_queue;

        while (!scheduler.empty()) {
            Process* candidate = scheduler.pick_next();
            if (!candidate) break;

            // Check if candidate was waiting on a resource
            int w_res = proc_waiting_for_res[candidate->pid];
            if (w_res != -1) {
                if (res_holder[w_res] == -1) {
                    // Resource is now free! Grant it
                    res_holder[w_res] = candidate->pid;
                    proc_held_resources[candidate->pid].push_back(w_res);
                    proc_waiting_for_res[candidate->pid] = -1;
                    detector.remove_edge_request(candidate->pid, w_res);
                    detector.add_assignment_edge(w_res, candidate->pid);

                    running = candidate;
                    break;
                } else {
                    // Still blocked, cannot run
                    re_queue.push_back(candidate);
                }
            } else {
                running = candidate;
                break;
            }
        }

        // Re-queue any processes that couldn't run because they were blocked
        for (auto* p : re_queue) {
            scheduler.add(p);
        }

        if (running != nullptr) {
            if (last_running_pid != -1 && last_running_pid != running->pid) {
                context_switches++;
            }
            last_running_pid = running->pid;

            running->state = ProcState::Running;
            if (running->start_time == -1) {
                running->start_time = clock;
            }

            int step = running->burst - running->remaining;

            // Activity A: Virtual Page Access
            int page_id = (running->pid * 10) + (step % 8);
            bool hit = replacer.access(page_id);
            if (hit) {
                metrics.paging_metrics.hits++;
            } else {
                metrics.paging_metrics.faults++;
            }

            // Activity B: Dynamic Memory Allocation & Free
            if (step == 0) {
                size_t alloc_sz = 128 * static_cast<size_t>(running->pid);
                long off = allocator.allocate(alloc_sz);
                if (off >= 0) {
                    proc_allocations[running->pid].push_back(off);
                }
            } else if (step == running->burst / 2 && !proc_allocations[running->pid].empty()) {
                long off = proc_allocations[running->pid].back();
                proc_allocations[running->pid].pop_back();
                allocator.free(off);
            }

            // Activity C: Shared Resource Competition
            bool blocked = false;
            if (num_res > 0) {
                int req_res = -1;
                if (step == 1) {
                    req_res = running->pid % static_cast<int>(num_res);
                } else if (step == 3) {
                    req_res = (running->pid + 1) % static_cast<int>(num_res);
                }

                if (req_res != -1) {
                    const auto& held = proc_held_resources[running->pid];
                    if (std::find(held.begin(), held.end(), req_res) == held.end()) {
                        if (res_holder[req_res] == -1) {
                            // Immediately granted
                            res_holder[req_res] = running->pid;
                            proc_held_resources[running->pid].push_back(req_res);
                            detector.add_assignment_edge(req_res, running->pid);
                        } else {
                            // Contended: must block and wait
                            detector.add_request_edge(running->pid, req_res);
                            proc_waiting_for_res[running->pid] = req_res;
                            blocked = true;

                            std::ostringstream oss;
                            oss << "[Tick " << clock << "] P" << running->pid
                                << " blocked requesting Resource R" << req_res << " (held by P"
                                << res_holder[req_res] << ")";
                            metrics.timeline.push_back(oss.str());

                            // Check for deadlock cycle
                            auto cycle = detector.detect();
                            if (!cycle.empty()) {
                                metrics.deadlocks_detected++;

                                // Select victim with lowest priority (highest priority number)
                                Pid victim = cycle[0];
                                int worst_prio = -1;
                                for (Pid p_cand : cycle) {
                                    for (const auto& proc : processes) {
                                        if (proc.pid == p_cand) {
                                            if (proc.priority > worst_prio) {
                                                worst_prio = proc.priority;
                                                victim = p_cand;
                                            }
                                            break;
                                        }
                                    }
                                }

                                metrics.deadlock_events.push_back({clock, cycle, victim});
                                kill_process(victim, "Deadlock Resolution Victim");

                                // If the running process was the killed victim, don't execute or
                                // re-queue it
                                if (victim == running->pid) {
                                    running = nullptr;
                                }
                            }
                        }
                    }
                }
            }

            // Execute 1 tick if running process survived and wasn't immediately blocked
            if (running != nullptr) {
                if (!blocked) {
                    running->remaining--;
                }

                if (running->remaining == 0) {
                    running->finish_time = clock + 1;
                    running->state = ProcState::Terminated;
                    finished_or_killed++;
                    metrics.processes_completed++;

                    // Release all resources
                    for (int r : proc_held_resources[running->pid]) {
                        detector.remove_edge_assignment(r, running->pid);
                        res_holder[r] = -1;
                    }
                    proc_held_resources[running->pid].clear();

                    // Free all allocated memory
                    for (long off : proc_allocations[running->pid]) {
                        allocator.free(off);
                    }
                    proc_allocations[running->pid].clear();

                    std::ostringstream oss;
                    oss << "[Tick " << clock << "] Process P" << running->pid
                        << " COMPLETED successfully";
                    metrics.timeline.push_back(oss.str());
                } else {
                    scheduler.add(running);
                }
            }
        }

        clock++;
    }

    metrics.total_ticks = clock;
    metrics.sched_metrics.context_switches = context_switches;
    metrics.sched_metrics.total_simulated_time = clock;
    metrics.sched_metrics.completed_processes = processes;

    double total_waiting = 0.0;
    double total_turnaround = 0.0;
    double total_response = 0.0;
    size_t count_eval = 0;

    for (const auto& p : processes) {
        if (p.finish_time != -1) {
            int turnaround = p.finish_time - p.arrival;
            int waiting = turnaround - p.burst;
            int response = (p.start_time != -1) ? (p.start_time - p.arrival) : 0;

            total_turnaround += turnaround;
            total_waiting += (waiting > 0 ? waiting : 0);
            total_response += (response > 0 ? response : 0);
            count_eval++;
        }
    }

    if (count_eval > 0) {
        metrics.sched_metrics.avg_waiting_time = total_waiting / static_cast<double>(count_eval);
        metrics.sched_metrics.avg_turnaround_time =
            total_turnaround / static_cast<double>(count_eval);
        metrics.sched_metrics.avg_response_time = total_response / static_cast<double>(count_eval);
    }

    metrics.final_alloc_stats = allocator.stats();
    size_t total_page_accesses = metrics.paging_metrics.hits + metrics.paging_metrics.faults;
    if (total_page_accesses > 0) {
        metrics.paging_metrics.hit_ratio = static_cast<double>(metrics.paging_metrics.hits) /
                                           static_cast<double>(total_page_accesses);
    }

    return metrics;
}
