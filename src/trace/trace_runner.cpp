#include "trace/trace_runner.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "common/rng.hpp"
#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/optimal_replacer.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "workloads/alloc_workloads.hpp"
#include "workloads/deadlock_workloads.hpp"
#include "workloads/paging_workloads.hpp"
#include "workloads/process_workloads.hpp"

namespace trace {

using os_json::JsonValue;

static JsonValue generate_paging_trace(const TraceConfig& config) {
    std::vector<int> ref_string;
    size_t capacity = 16;

    if (config.workload == "demo_13" || config.workload == "demo") {
        ref_string = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2};
        capacity = 3;
    } else if (config.workload == "locality_heavy") {
        ref_string = workloads::generate_locality_heavy(config.max_steps, 50, config.seed);
    } else if (config.workload == "uniform_random") {
        ref_string = workloads::generate_uniform_random(config.max_steps, 50, config.seed);
    } else if (config.workload == "working_set_shift") {
        ref_string =
            workloads::generate_working_set_shift(config.max_steps, 100, 20, 50, config.seed);
    } else if (config.workload == "sequential_loops") {
        ref_string = workloads::generate_sequential_loops(config.max_steps, 20, config.seed);
    } else {
        ref_string = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2};
        capacity = 3;
    }

    std::unique_ptr<IPageReplacer> replacer;
    if (config.implementation == "fifo") {
        replacer = std::make_unique<FifoReplacer>(capacity);
    } else if (config.implementation == "clock") {
        replacer = std::make_unique<ClockReplacer>(capacity);
    } else if (config.implementation == "optimal") {
        replacer = std::make_unique<OptimalReplacer>(capacity, ref_string);
    } else {
        replacer = std::make_unique<LruReplacer>(capacity);
    }

    size_t total_accesses = std::min(ref_string.size(), config.max_steps);
    size_t hits = 0;
    size_t faults = 0;

    JsonValue steps = JsonValue::array();
    std::unordered_map<int, size_t> last_access_step;

    for (size_t i = 0; i < total_accesses; ++i) {
        int page = ref_string[i];
        bool hit = replacer->access(page);
        if (hit)
            hits++;
        else
            faults++;

        int evicted = replacer->last_evicted();
        auto frames = replacer->get_frames();

        JsonValue step_obj = JsonValue::object();
        step_obj.set("step", static_cast<long long>(i));
        step_obj.set("page", page);
        step_obj.set("hit", hit);

        JsonValue frames_arr = JsonValue::array();
        for (int f : frames) {
            frames_arr.push_back(f);
        }
        step_obj.set("frames", frames_arr);

        if (evicted >= 0) {
            step_obj.set("evicted", evicted);
            if (last_access_step.count(evicted)) {
                size_t prev_step = last_access_step[evicted];
                step_obj.set("last_used_step", static_cast<long long>(prev_step + 1));
                size_t ago = i - prev_step;
                if (config.implementation == "fifo" || config.implementation == "FIFO") {
                    step_obj.set("reason", "FIFO evicts oldest resident page " +
                                               std::to_string(evicted) + ".");
                } else if (config.implementation == "lru" || config.implementation == "LRU") {
                    step_obj.set("reason", "LRU evicts least recently used page " +
                                               std::to_string(evicted) + " (last accessed " +
                                               std::to_string(ago) + " access" +
                                               (ago == 1 ? "" : "es") + " ago).");
                } else if (config.implementation == "clock" || config.implementation == "Clock") {
                    step_obj.set("reason", "Clock swept reference bits and evicted page " +
                                               std::to_string(evicted) + ".");
                } else {
                    step_obj.set("reason", "Optimal evicts page " + std::to_string(evicted) +
                                               " (longest future reference distance).");
                }
            } else {
                step_obj.set("reason", "Evicted page " + std::to_string(evicted) + ".");
            }
        } else {
            step_obj.set("evicted", nullptr);
            if (hit) {
                step_obj.set("reason", "Page " + std::to_string(page) +
                                           " is resident in frame buffer (hit).");
            } else {
                step_obj.set("reason",
                             "Page " + std::to_string(page) + " loaded into unoccupied frame.");
            }
        }

        last_access_step[page] = i;
        steps.push_back(step_obj);
    }

    double hit_ratio = (total_accesses > 0) ? (static_cast<double>(hits) / total_accesses) : 0.0;

    JsonValue summary = JsonValue::object();
    summary.set("total_accesses", static_cast<long long>(total_accesses));
    summary.set("hits", static_cast<long long>(hits));
    summary.set("faults", static_cast<long long>(faults));
    summary.set("hit_ratio", hit_ratio);
    summary.set("capacity", static_cast<long long>(capacity));

    JsonValue root = JsonValue::object();
    root.set("component", "paging");
    root.set("implementation", replacer->name());
    root.set("workload", config.workload);
    root.set("seed", static_cast<long long>(config.seed));
    root.set("max_steps", static_cast<long long>(config.max_steps));
    root.set("summary", summary);
    root.set("steps", steps);

    return root;
}

static Process make_proc(Pid pid, int arrival, int burst, int priority = 1) {
    Process p;
    p.pid = pid;
    p.arrival = arrival;
    p.burst = burst;
    p.remaining = burst;
    p.priority = priority;
    return p;
}

static JsonValue generate_scheduler_trace(const TraceConfig& config) {
    std::vector<Process> procs;

    if (config.workload == "demo_small" || config.workload == "demo") {
        procs = {make_proc(1, 0, 6, 1), make_proc(2, 1, 4, 1), make_proc(3, 2, 8, 1),
                 make_proc(4, 3, 3, 1)};
    } else if (config.workload == "many_short") {
        procs = workloads::generate_many_short_jobs(std::min<size_t>(config.max_steps / 2, 25),
                                                    config.seed);
    } else if (config.workload == "few_long") {
        procs = workloads::generate_few_long_jobs(std::min<size_t>(config.max_steps / 4, 10),
                                                  config.seed);
    } else if (config.workload == "mixed") {
        procs =
            workloads::generate_mixed_jobs(std::min<size_t>(config.max_steps / 3, 15), config.seed);
    } else if (config.workload == "burst") {
        procs = workloads::generate_burst_arrivals(std::min<size_t>(config.max_steps / 3, 15),
                                                   config.seed);
    } else {
        procs = {make_proc(1, 0, 6, 1), make_proc(2, 1, 4, 1), make_proc(3, 2, 8, 1),
                 make_proc(4, 3, 3, 1)};
    }

    std::unique_ptr<IScheduler> scheduler;
    if (config.implementation == "sorted_list") {
        scheduler = std::make_unique<SortedListScheduler>(SchedKeyType::BurstTime);
    } else if (config.implementation == "avl") {
        scheduler = std::make_unique<AvlScheduler>(SchedKeyType::BurstTime);
    } else if (config.implementation == "round_robin") {
        scheduler = std::make_unique<RoundRobinScheduler>(2);
    } else {
        scheduler = std::make_unique<HeapScheduler>(SchedKeyType::BurstTime);
    }

    size_t n = procs.size();
    size_t completed = 0;
    int clock = 0;
    Process* running = nullptr;
    Pid last_running_pid = -1;
    size_t context_switches = 0;
    std::vector<bool> admitted(n, false);
    std::vector<Pid> finished_pids;

    JsonValue ticks = JsonValue::array();

    while (completed < n && static_cast<size_t>(clock) < config.max_steps) {
        std::string event = "";

        // 1. Admit arriving processes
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
            scheduler->add(p);
            if (!event.empty()) event += "; ";
            event += "Admit P" + std::to_string(p->pid);
        }

        // 2. Pick next process if none running
        if (running == nullptr) {
            running = scheduler->pick_next();
            if (running != nullptr) {
                if (last_running_pid != -1 && last_running_pid != running->pid) {
                    context_switches++;
                    if (!event.empty()) event += "; ";
                    event += "Context switch P" + std::to_string(last_running_pid) + " -> P" +
                             std::to_string(running->pid);
                } else {
                    if (!event.empty()) event += "; ";
                    event += "Dispatch P" + std::to_string(running->pid);
                }
                last_running_pid = running->pid;
            } else {
                if (event.empty()) event = "Idle";
            }
        } else {
            if (event.empty()) event = "Execute P" + std::to_string(running->pid);
        }

        // Record tick state BEFORE execution
        JsonValue tick_obj = JsonValue::object();
        tick_obj.set("tick", clock);
        if (running != nullptr) {
            tick_obj.set("running_pid", running->pid);
        } else {
            tick_obj.set("running_pid", nullptr);
        }

        auto ready_pids = scheduler->get_ready_pids();
        JsonValue rq_arr = JsonValue::array();
        for (Pid rpid : ready_pids) {
            rq_arr.push_back(rpid);
        }
        tick_obj.set("ready_queue", rq_arr);
        tick_obj.set("event", event);

        std::string sched_reason;
        if (running != nullptr) {
            sched_reason = "Process P" + std::to_string(running->pid) + " executing (" +
                           std::to_string(running->remaining) + " ticks remaining).";
        } else {
            sched_reason = "CPU idle (ready queue empty).";
        }
        tick_obj.set("reason", sched_reason);

        JsonValue fin_arr = JsonValue::array();
        for (Pid fpid : finished_pids) {
            fin_arr.push_back(fpid);
        }
        tick_obj.set("finished", fin_arr);

        ticks.push_back(tick_obj);

        // 3. Execute 1 clock tick
        if (running != nullptr) {
            running->state = ProcState::Running;
            if (running->start_time == -1) {
                running->start_time = clock;
            }
            running->remaining--;
            if (running->remaining == 0) {
                running->finish_time = clock + 1;
                running->state = ProcState::Terminated;
                finished_pids.push_back(running->pid);
                completed++;
                running = nullptr;
            }
        }

        clock++;
    }

    // Process summary table
    double total_waiting = 0.0;
    double total_turnaround = 0.0;
    double total_response = 0.0;
    size_t evaluated_count = 0;

    JsonValue proc_table = JsonValue::array();
    for (const auto& p : procs) {
        if (p.finish_time > 0) {
            int turnaround = p.finish_time - p.arrival;
            int waiting = turnaround - p.burst;
            int response = (p.start_time >= 0) ? (p.start_time - p.arrival) : 0;

            total_waiting += waiting;
            total_turnaround += turnaround;
            total_response += response;
            evaluated_count++;

            JsonValue p_obj = JsonValue::object();
            p_obj.set("pid", p.pid);
            p_obj.set("arrival", p.arrival);
            p_obj.set("burst", p.burst);
            p_obj.set("start", p.start_time);
            p_obj.set("finish", p.finish_time);
            p_obj.set("waiting", waiting);
            p_obj.set("turnaround", turnaround);
            proc_table.push_back(p_obj);
        }
    }

    JsonValue summary = JsonValue::object();
    summary.set("avg_waiting_time", evaluated_count > 0 ? (total_waiting / evaluated_count) : 0.0);
    summary.set("avg_turnaround_time",
                evaluated_count > 0 ? (total_turnaround / evaluated_count) : 0.0);
    summary.set("avg_response_time",
                evaluated_count > 0 ? (total_response / evaluated_count) : 0.0);
    summary.set("context_switches", static_cast<long long>(context_switches));
    summary.set("total_simulated_time", clock);

    JsonValue root = JsonValue::object();
    root.set("component", "scheduler");
    root.set("implementation", scheduler->name());
    root.set("workload", config.workload);
    root.set("seed", static_cast<long long>(config.seed));
    root.set("max_steps", static_cast<long long>(config.max_steps));
    root.set("summary", summary);
    root.set("ticks", ticks);
    root.set("processes", proc_table);

    return root;
}

static JsonValue generate_allocator_trace(const TraceConfig& config) {
    size_t total_size = 1024;
    std::vector<workloads::AllocStep> workload_steps;

    if (config.workload == "demo_frag" || config.workload == "demo") {
        total_size = 1024;
        workload_steps = {{workloads::AllocAction::Allocate, 100, 0},
                          {workloads::AllocAction::Allocate, 200, 0},
                          {workloads::AllocAction::Allocate, 60, 0},
                          {workloads::AllocAction::Free, 0, 1},  // Free second block (200 B)
                          {workloads::AllocAction::Allocate, 150, 0}};
    } else if (config.workload == "many_small_then_large") {
        total_size = 65536;
        workload_steps =
            workloads::generate_many_small_then_large(config.max_steps / 2, 64, 512, config.seed);
    } else if (config.workload == "random_alloc_free") {
        total_size = 65536;
        workload_steps =
            workloads::generate_random_alloc_free(config.max_steps, 32, 512, config.seed);
    } else if (config.workload == "steady_state_churn") {
        total_size = 65536;
        workload_steps =
            workloads::generate_steady_state_churn(config.max_steps, 15, 32, 256, config.seed);
    } else if (config.workload == "worst_case_alternating") {
        total_size = 65536;
        workload_steps =
            workloads::generate_worst_case_alternating(config.max_steps / 2, 64, 128, config.seed);
    } else {
        total_size = 1024;
        workload_steps = {{workloads::AllocAction::Allocate, 100, 0},
                          {workloads::AllocAction::Allocate, 200, 0},
                          {workloads::AllocAction::Allocate, 60, 0},
                          {workloads::AllocAction::Free, 0, 1},
                          {workloads::AllocAction::Allocate, 150, 0}};
    }

    std::unique_ptr<IAllocator> allocator;
    if (config.implementation == "freelist_bestfit") {
        allocator = std::make_unique<FreeListAllocator>(total_size, FreeListStrategy::BestFit);
    } else if (config.implementation == "freelist_worstfit") {
        allocator = std::make_unique<FreeListAllocator>(total_size, FreeListStrategy::WorstFit);
    } else if (config.implementation == "buddy") {
        allocator = std::make_unique<BuddyAllocator>(total_size, 16);
    } else if (config.implementation == "bitmap") {
        allocator = std::make_unique<BitmapAllocator>(total_size, 64);
    } else {
        allocator = std::make_unique<FreeListAllocator>(total_size, FreeListStrategy::FirstFit);
    }

    std::vector<long> active_offsets;
    JsonValue steps = JsonValue::array();

    size_t limit = std::min(workload_steps.size(), config.max_steps);
    for (size_t i = 0; i < limit; ++i) {
        const auto& ws = workload_steps[i];
        std::string op = (ws.action == workloads::AllocAction::Allocate) ? "alloc" : "free";
        long offset = -1;
        bool success = false;
        size_t requested_size = ws.size;

        if (ws.action == workloads::AllocAction::Allocate) {
            offset = allocator->allocate(ws.size);
            if (offset >= 0) {
                success = true;
                active_offsets.push_back(offset);
            }
        } else {
            if (!active_offsets.empty()) {
                size_t idx = ws.target_handle_index % active_offsets.size();
                offset = active_offsets[idx];
                active_offsets.erase(active_offsets.begin() + idx);
                success = allocator->free(offset);
            }
        }

        JsonValue step_obj = JsonValue::object();
        step_obj.set("step", static_cast<long long>(i));
        step_obj.set("op", op);
        step_obj.set("requested_size", static_cast<long long>(requested_size));
        step_obj.set("offset", static_cast<long long>(offset));
        step_obj.set("success", success);

        std::string alloc_reason;
        if (op == "alloc") {
            if (success) {
                alloc_reason = "Allocated " + std::to_string(requested_size) + " bytes at offset " +
                               std::to_string(offset) + ".";
            } else {
                alloc_reason = "Failed to allocate " + std::to_string(requested_size) +
                               " bytes (insufficient contiguous memory).";
            }
        } else {
            if (success) {
                alloc_reason = "Freed block at offset " + std::to_string(offset) +
                               " (coalesced with adjacent free memory).";
            } else {
                alloc_reason = "Failed to free block at offset " + std::to_string(offset) + ".";
            }
        }
        step_obj.set("reason", alloc_reason);

        auto blocks = allocator->get_blocks();
        JsonValue blk_arr = JsonValue::array();
        for (const auto& blk : blocks) {
            JsonValue b_obj = JsonValue::object();
            b_obj.set("offset", static_cast<long long>(blk.offset));
            b_obj.set("size", static_cast<long long>(blk.size));
            b_obj.set("used", blk.used);
            blk_arr.push_back(b_obj);
        }
        step_obj.set("blocks", blk_arr);

        steps.push_back(step_obj);
    }

    AllocStats st = allocator->stats();
    JsonValue summary = JsonValue::object();
    summary.set("total", static_cast<long long>(st.total));
    summary.set("used", static_cast<long long>(st.used));
    summary.set("free_total", static_cast<long long>(st.free_total));
    summary.set("largest_free_block", static_cast<long long>(st.largest_free_block));
    summary.set("free_block_count", static_cast<long long>(st.free_block_count));
    summary.set("internal_waste", static_cast<long long>(st.internal_waste));
    summary.set("external_fragmentation", st.external_fragmentation);
    summary.set("failed_allocs", static_cast<long long>(st.failed_allocs));

    JsonValue root = JsonValue::object();
    root.set("component", "allocator");
    root.set("implementation", allocator->name());
    root.set("workload", config.workload);
    root.set("seed", static_cast<long long>(config.seed));
    root.set("max_steps", static_cast<long long>(config.max_steps));
    root.set("summary", summary);
    root.set("steps", steps);

    return root;
}

static JsonValue generate_deadlock_trace(const TraceConfig& config) {
    std::unique_ptr<IDeadlockDetector> detector;
    if (config.implementation == "adj_matrix") {
        detector = std::make_unique<AdjMatrixDetector>();
    } else {
        detector = std::make_unique<AdjListDetector>();
    }

    JsonValue steps = JsonValue::array();
    bool is_safe_variant = (config.workload == "dining_philosophers_safe" ||
                            config.workload == "dining_safe" || config.workload == "demo_safe");

    if (config.workload == "random_graph" || config.workload == "random") {
        // Random graph stepped trace
        int num_nodes = 8;
        RNG rng(config.seed);
        for (int p = 1; p <= num_nodes; ++p) detector->add_process(p);
        for (int r = 1; r <= num_nodes; ++r) detector->add_resource(r);

        size_t count = std::min<size_t>(config.max_steps, 24);
        for (size_t step = 0; step < count; ++step) {
            int p = rng.uniform_int<int>(1, num_nodes);
            int r = rng.uniform_int<int>(1, num_nodes);
            bool is_request = rng.bernoulli(0.5);
            std::string event;

            if (is_request) {
                detector->add_request_edge(p, r);
                event =
                    "Process P" + std::to_string(p) + " requests Resource R" + std::to_string(r);
            } else {
                detector->add_assignment_edge(r, p);
                event =
                    "Resource R" + std::to_string(r) + " assigned to Process P" + std::to_string(p);
            }

            auto cycle = detector->detect();
            JsonValue step_obj = JsonValue::object();
            step_obj.set("step", static_cast<long long>(step));
            step_obj.set("event", event);

            JsonValue nodes_arr = JsonValue::array();
            for (const auto& n : detector->get_nodes()) {
                JsonValue nobj = JsonValue::object();
                nobj.set("id", n.id);
                nobj.set("type", n.type);
                nodes_arr.push_back(nobj);
            }
            step_obj.set("nodes", nodes_arr);

            JsonValue edges_arr = JsonValue::array();
            for (const auto& e : detector->get_edges()) {
                JsonValue eobj = JsonValue::object();
                eobj.set("from", e.from);
                eobj.set("to", e.to);
                eobj.set("kind", e.kind);
                edges_arr.push_back(eobj);
            }
            step_obj.set("edges", edges_arr);

            JsonValue cycle_arr = JsonValue::array();
            for (Pid cpid : cycle) {
                cycle_arr.push_back(cpid);
            }
            step_obj.set("cycle", cycle_arr);
            step_obj.set("reason", cycle.empty() ? (event + "; acyclic graph.")
                                                 : (event + "; deadlock cycle formed!"));

            steps.push_back(step_obj);
            if (!cycle.empty()) break;  // Cycle encountered!
        }
    } else {
        // Dining philosophers stepped trace
        int n = 5;
        for (int i = 1; i <= n; ++i) {
            detector->add_process(i);
            detector->add_resource(i);
        }

        struct ActionStep {
            std::string event;
            bool is_request;
            int p;
            int r;
        };
        std::vector<ActionStep> action_steps;

        // Phase 1: Philosophers pick up left forks
        for (int i = 1; i <= n; ++i) {
            action_steps.push_back(
                {"Philosopher P" + std::to_string(i) + " acquires left fork R" + std::to_string(i),
                 false, i, i});
        }

        // Phase 2: Philosophers request right forks
        for (int i = 1; i <= n; ++i) {
            int right_fork = (i % n) + 1;
            if (is_safe_variant && i == n) {
                // In safe variant, P5 requests R1 before holding R5 or does not request R1
                action_steps.push_back({"Philosopher P" + std::to_string(i) +
                                            " skips right fork R" + std::to_string(right_fork) +
                                            " (breaks circular wait)",
                                        true, 0, 0});
            } else {
                action_steps.push_back({"Philosopher P" + std::to_string(i) +
                                            " requests right fork R" + std::to_string(right_fork),
                                        true, i, right_fork});
            }
        }

        size_t step_idx = 0;
        for (const auto& as : action_steps) {
            if (step_idx >= config.max_steps) break;

            if (as.p > 0 && as.r > 0) {
                if (as.is_request) {
                    detector->add_request_edge(as.p, as.r);
                } else {
                    detector->add_assignment_edge(as.r, as.p);
                }
            }

            auto cycle = detector->detect();
            JsonValue step_obj = JsonValue::object();
            step_obj.set("step", static_cast<long long>(step_idx++));
            step_obj.set("event", as.event);

            JsonValue nodes_arr = JsonValue::array();
            for (const auto& nd : detector->get_nodes()) {
                JsonValue nobj = JsonValue::object();
                nobj.set("id", nd.id);
                nobj.set("type", nd.type);
                nodes_arr.push_back(nobj);
            }
            step_obj.set("nodes", nodes_arr);

            JsonValue edges_arr = JsonValue::array();
            for (const auto& ed : detector->get_edges()) {
                JsonValue eobj = JsonValue::object();
                eobj.set("from", ed.from);
                eobj.set("to", ed.to);
                eobj.set("kind", ed.kind);
                edges_arr.push_back(eobj);
            }
            step_obj.set("edges", edges_arr);

            JsonValue cycle_arr = JsonValue::array();
            for (Pid cpid : cycle) {
                cycle_arr.push_back(cpid);
            }
            step_obj.set("cycle", cycle_arr);
            step_obj.set("reason", cycle.empty() ? (as.event + "; no deadlock cycle.")
                                                 : (as.event + "; circular wait cycle formed!"));

            steps.push_back(step_obj);
        }
    }

    auto final_cycle = detector->detect();
    JsonValue summary = JsonValue::object();
    summary.set("deadlock_detected", !final_cycle.empty());
    summary.set("cycle_length", static_cast<long long>(final_cycle.size()));
    JsonValue c_arr = JsonValue::array();
    for (Pid cpid : final_cycle) {
        c_arr.push_back(cpid);
    }
    summary.set("cycle_pids", c_arr);

    JsonValue root = JsonValue::object();
    root.set("component", "deadlock");
    root.set("implementation", detector->name());
    root.set("workload", config.workload);
    root.set("seed", static_cast<long long>(config.seed));
    root.set("max_steps", static_cast<long long>(config.max_steps));
    root.set("summary", summary);
    root.set("steps", steps);

    return root;
}

JsonValue generate_trace(const TraceConfig& config) {
    if (config.component == "paging") {
        return generate_paging_trace(config);
    } else if (config.component == "scheduler") {
        return generate_scheduler_trace(config);
    } else if (config.component == "allocator") {
        return generate_allocator_trace(config);
    } else if (config.component == "deadlock") {
        return generate_deadlock_trace(config);
    } else {
        throw std::invalid_argument("Unknown component for trace: " + config.component);
    }
}

void export_trace_to_file(const TraceConfig& config, const std::string& out_path) {
    auto json = generate_trace(config);
    std::filesystem::path p(out_path);
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }
    std::ofstream ofs(out_path);
    if (!ofs.is_open()) {
        throw std::runtime_error("Could not open output file for trace: " + out_path);
    }
    ofs << json.dump(2) << "\n";
}

std::vector<std::string> generate_all_demo_traces(const std::string& out_dir, size_t max_steps) {
    std::filesystem::create_directories(out_dir);
    std::vector<std::string> files;

    auto write_file = [&](const TraceConfig& cfg, const std::string& filename) {
        std::string full_path = (std::filesystem::path(out_dir) / filename).string();
        export_trace_to_file(cfg, full_path);
        files.push_back(full_path);
    };

    // 1. Paging: demo 13-access reference string with FIFO, LRU, Clock, Optimal
    write_file({"paging", "fifo", "demo_13", 42ULL, max_steps}, "paging_fifo_demo.json");
    write_file({"paging", "lru", "demo_13", 42ULL, max_steps}, "paging_lru_demo.json");
    write_file({"paging", "clock", "demo_13", 42ULL, max_steps}, "paging_clock_demo.json");
    write_file({"paging", "optimal", "demo_13", 42ULL, max_steps}, "paging_optimal_demo.json");

    // 2. Scheduler: small workload with Heap, SortedList, AVL
    write_file({"scheduler", "heap", "demo_small", 42ULL, max_steps}, "scheduler_heap_demo.json");
    write_file({"scheduler", "sorted_list", "demo_small", 42ULL, max_steps},
               "scheduler_sorted_list_demo.json");
    write_file({"scheduler", "avl", "demo_small", 42ULL, max_steps}, "scheduler_avl_demo.json");

    // 3. Allocator: fragmentation workload with FirstFit, BestFit, Buddy, Bitmap
    write_file({"allocator", "freelist_firstfit", "demo_frag", 42ULL, max_steps},
               "allocator_firstfit_demo.json");
    write_file({"allocator", "freelist_bestfit", "demo_frag", 42ULL, max_steps},
               "allocator_bestfit_demo.json");
    write_file({"allocator", "buddy", "demo_frag", 42ULL, max_steps}, "allocator_buddy_demo.json");
    write_file({"allocator", "bitmap", "demo_frag", 42ULL, max_steps},
               "allocator_bitmap_demo.json");

    // 4. Deadlock: Dining Philosophers deadlocked and safe
    write_file({"deadlock", "adj_list", "dining_philosophers_deadlocked", 42ULL, max_steps},
               "deadlock_dining_philosophers_deadlocked.json");
    write_file({"deadlock", "adj_list", "dining_philosophers_safe", 42ULL, max_steps},
               "deadlock_dining_philosophers_safe.json");

    return files;
}

}  // namespace trace
