#include "scheduler/simulator.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

SchedulerMetrics run_scheduler_simulation(IScheduler& scheduler,
                                          const std::vector<Process>& workload, SimulationMode mode,
                                          int rr_quantum) {
    SchedulerMetrics metrics;
    if (workload.empty()) {
        return metrics;
    }

    std::vector<Process> procs = workload;
    size_t n = procs.size();
    size_t completed = 0;

    int clock = 0;
    Process* running = nullptr;
    Pid last_running_pid = -1;
    size_t context_switches = 0;
    int current_slice_used = 0;

    std::vector<bool> admitted(n, false);

    while (completed < n) {
        // 1. Admit arriving processes deterministically ordered by (arrival, pid)
        std::vector<Process*> arriving;
        for (size_t i = 0; i < n; ++i) {
            if (!admitted[i] && procs[i].arrival <= clock) {
                arriving.push_back(&procs[i]);
                admitted[i] = true;
            }
        }
        std::sort(arriving.begin(), arriving.end(), [](const Process* a, const Process* b) {
            if (a->arrival != b->arrival) return a->arrival < b->arrival;
            return a->pid < b->pid;
        });
        for (auto* p : arriving) {
            p->state = ProcState::Ready;
            scheduler.add(p);
        }

        // 2. Scheduler decision based on mode
        if (mode == SimulationMode::PreemptiveSRTF) {
            if (running != nullptr) {
                // Return currently running process to scheduler so it can compete
                scheduler.add(running);
                running = nullptr;
            }
            running = scheduler.pick_next();
            if (running != nullptr) {
                if (last_running_pid != -1 && last_running_pid != running->pid) {
                    context_switches++;
                }
                last_running_pid = running->pid;
            }
        } else if (mode == SimulationMode::RoundRobin) {
            if (running != nullptr && current_slice_used >= rr_quantum) {
                scheduler.add(running);
                running = nullptr;
                current_slice_used = 0;
            }
            if (running == nullptr) {
                running = scheduler.pick_next();
                current_slice_used = 0;
                if (running != nullptr) {
                    if (last_running_pid != -1 && last_running_pid != running->pid) {
                        context_switches++;
                    }
                    last_running_pid = running->pid;
                }
            }
        } else {  // NonPreemptive
            if (running == nullptr) {
                running = scheduler.pick_next();
                if (running != nullptr) {
                    if (last_running_pid != -1 && last_running_pid != running->pid) {
                        context_switches++;
                    }
                    last_running_pid = running->pid;
                }
            }
        }

        // 3. Execute 1 clock tick if CPU is active
        if (running != nullptr) {
            running->state = ProcState::Running;
            if (running->start_time == -1) {
                running->start_time = clock;
            }
            running->remaining--;
            current_slice_used++;

            if (running->remaining == 0) {
                running->finish_time = clock + 1;
                running->state = ProcState::Terminated;
                completed++;
                running = nullptr;
                current_slice_used = 0;
            }
        }

        clock++;
    }

    metrics.total_simulated_time = clock;
    metrics.context_switches = context_switches;
    metrics.completed_processes = procs;

    double total_waiting = 0.0;
    double total_turnaround = 0.0;
    double total_response = 0.0;

    for (const auto& p : procs) {
        int turnaround = p.finish_time - p.arrival;
        int waiting = turnaround - p.burst;
        int response = p.start_time - p.arrival;

        total_turnaround += turnaround;
        total_waiting += waiting;
        total_response += response;
    }

    metrics.avg_waiting_time = total_waiting / static_cast<double>(n);
    metrics.avg_turnaround_time = total_turnaround / static_cast<double>(n);
    metrics.avg_response_time = total_response / static_cast<double>(n);

    return metrics;
}
