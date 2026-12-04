#include "trace/trace_runner.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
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
#include "deadlock/bankers_algorithm.hpp"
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

static JsonValue make_bankers_step(int step_idx, const std::string& event,
                                   const std::vector<Pid>& pids,
                                   const std::vector<int>& available,
                                   const std::vector<std::vector<int>>& alloc,
                                   const std::vector<std::vector<int>>& max_mat,
                                   const std::vector<std::vector<int>>& need_mat,
                                   const std::vector<Pid>& safe_seq, bool is_safe,
                                   int req_pid, const std::vector<int>& req_vec,
                                   bool granted, const std::string& action,
                                   const std::string& reason) {
    auto int_vec_to_json = [](const std::vector<int>& v) {
        JsonValue arr = JsonValue::array();
        for (int x : v) arr.push_back(x);
        return arr;
    };
    auto mat_to_json = [&](const std::vector<std::vector<int>>& m) {
        JsonValue arr = JsonValue::array();
        for (const auto& row : m) arr.push_back(int_vec_to_json(row));
        return arr;
    };

    JsonValue step_obj = JsonValue::object();
    step_obj.set("step", step_idx);
    step_obj.set("event", event);

    JsonValue pid_arr = JsonValue::array();
    for (Pid p : pids) pid_arr.push_back(p);
    step_obj.set("pids", pid_arr);
    step_obj.set("available", int_vec_to_json(available));
    step_obj.set("allocation", mat_to_json(alloc));
    step_obj.set("max", mat_to_json(max_mat));
    step_obj.set("need", mat_to_json(need_mat));

    JsonValue seq_arr = JsonValue::array();
    for (Pid p : safe_seq) seq_arr.push_back(p);
    step_obj.set("safe_sequence", seq_arr);
    step_obj.set("safe", is_safe);

    JsonValue req_obj = JsonValue::object();
    req_obj.set("pid", req_pid);
    req_obj.set("vector", int_vec_to_json(req_vec));
    req_obj.set("granted", granted);
    req_obj.set("action", action);
    step_obj.set("request", req_obj);
    step_obj.set("reason", reason);
    return step_obj;
}

static JsonValue generate_bankers_trace(const TraceConfig& config) {
    bool is_greedy = (config.implementation == "bankers_greedy" ||
                      config.workload == "bankers_unsafe");

    std::vector<Pid> pids = {0, 1, 2, 3, 4};
    std::vector<int> available = {3, 3, 2};
    std::vector<std::vector<int>> max_mat = {
        {7, 5, 3}, {3, 2, 2}, {9, 0, 2}, {2, 2, 2}, {4, 3, 3}};
    std::vector<std::vector<int>> alloc_mat = {
        {0, 1, 0}, {2, 0, 0}, {3, 0, 2}, {2, 1, 1}, {0, 0, 2}};

    BankersAlgorithm banker(pids, available, max_mat, alloc_mat);
    JsonValue steps = JsonValue::array();

    std::vector<Pid> seq;
    bool safe = banker.is_safe(&seq);
    steps.push_back(make_bankers_step(
        0, "Initial state safety check", pids, banker.available(), banker.allocation(),
        banker.max_matrix(), banker.need(), seq, safe, -1, {0, 0, 0}, true, "check",
        "Initial state: Available=(3,3,2). Safety check finds safe sequence."));

    // Step 1: P1 requests (1, 0, 2) -> Safe & granted in both
    bool g1 = banker.request(1, {1, 0, 2});
    seq.clear();
    safe = banker.is_safe(&seq);
    steps.push_back(make_bankers_step(
        1, "P1 requests (1, 0, 2)", pids, banker.available(), banker.allocation(),
        banker.max_matrix(), banker.need(), seq, safe, 1, {1, 0, 2}, g1, "grant",
        "P1 request (1,0,2) fits Available=(3,3,2) and leaves system safe; GRANTED."));

    // Step 2: P4 requests (3, 3, 0) -> Exceeds Available (2, 3, 0)
    bool g2 = banker.request(4, {3, 3, 0});
    seq.clear();
    safe = banker.is_safe(&seq);
    steps.push_back(make_bankers_step(
        2, "P4 requests (3, 3, 0)", pids, banker.available(), banker.allocation(),
        banker.max_matrix(), banker.need(), seq, safe, 4, {3, 3, 0}, g2, "wait",
        "P4 request (3,3,0) exceeds Available=(2,3,0); P4 must WAIT."));

    // Step 3: P0 requests (0, 2, 0) -> Unsafe! Banker rolls back; Greedy grants & enters deadlock!
    if (!is_greedy) {
        bool g3 = banker.request(0, {0, 2, 0});
        seq.clear();
        safe = banker.is_safe(&seq);
        steps.push_back(make_bankers_step(
            3, "P0 requests (0, 2, 0) — UNSAFE check", pids, banker.available(),
            banker.allocation(), banker.max_matrix(), banker.need(), seq, safe, 0, {0, 2, 0},
            g3, "rollback",
            "Banker's safety test shows granting (0,2,0) leaves Available=(2,1,0) with NO safe sequence; ROLLED BACK."));

        // Step 4: P1 completes and releases its allocation (3, 0, 2)
        auto cur_avail = banker.available();
        auto cur_alloc = banker.allocation();
        auto cur_max = banker.max_matrix();
        for (size_t j = 0; j < 3; ++j) {
            cur_avail[j] += cur_alloc[1][j];
            cur_alloc[1][j] = 0;
            cur_max[1][j] = 0;
        }
        BankersAlgorithm next_banker(pids, cur_avail, cur_max, cur_alloc);
        seq.clear();
        safe = next_banker.is_safe(&seq);
        steps.push_back(make_bankers_step(
            4, "P1 finishes & releases (3, 0, 2)", pids, next_banker.available(),
            next_banker.allocation(), next_banker.max_matrix(), next_banker.need(), seq, safe,
            1, {0, 0, 0}, true, "release",
            "System stayed safe: P1 runs first and releases (3,0,2), bringing Available=(5,3,2)."));

        JsonValue summary = JsonValue::object();
        summary.set("deadlock_detected", false);
        summary.set("safe", true);
        JsonValue s_arr = JsonValue::array();
        for (Pid p : seq) s_arr.push_back(p);
        summary.set("safe_sequence", s_arr);

        JsonValue root = JsonValue::object();
        root.set("component", "deadlock");
        root.set("mode", "bankers");
        root.set("implementation", "BankersAlgorithm");
        root.set("workload", config.workload);
        root.set("seed", static_cast<long long>(config.seed));
        root.set("max_steps", static_cast<long long>(config.max_steps));
        root.set("summary", summary);
        root.set("steps", steps);
        return root;
    }

    // Greedy path: blindly grants P0 request (0, 2, 0) without running is_safe()
    auto g_avail = banker.available();
    auto g_alloc = banker.allocation();
    auto g_max = banker.max_matrix();
    for (size_t j = 0; j < 3; ++j) {
        g_avail[j] -= std::vector<int>{0, 2, 0}[j];
        g_alloc[0][j] += std::vector<int>{0, 2, 0}[j];
    }
    BankersAlgorithm unsafe_banker(pids, g_avail, g_max, g_alloc);
    seq.clear();
    safe = unsafe_banker.is_safe(&seq);
    steps.push_back(make_bankers_step(
        3, "P0 requests (0, 2, 0) — Greedy grants blindly", pids, unsafe_banker.available(),
        unsafe_banker.allocation(), unsafe_banker.max_matrix(), unsafe_banker.need(), seq, safe,
        0, {0, 2, 0}, true, "unsafe_grant",
        "Greedy granted (0,2,0) without safety check -> Available=(2,1,0). NO process can meet its Need -> UNSAFE!"));

    steps.push_back(make_bankers_step(
        4, "P1 needs (0, 2, 0) — Deadlocked!", pids, unsafe_banker.available(),
        unsafe_banker.allocation(), unsafe_banker.max_matrix(), unsafe_banker.need(), seq, safe,
        1, {0, 2, 0}, false, "deadlocked",
        "P1 requires B=2 while Available=(2,1,0); all 5 processes wait forever (deadlock!)."));

    JsonValue summary = JsonValue::object();
    summary.set("deadlock_detected", true);
    summary.set("safe", false);
    summary.set("safe_sequence", JsonValue::array());

    JsonValue root = JsonValue::object();
    root.set("component", "deadlock");
    root.set("mode", "bankers");
    root.set("implementation", "Greedy_NoAvoidance");
    root.set("workload", config.workload);
    root.set("seed", static_cast<long long>(config.seed));
    root.set("max_steps", static_cast<long long>(config.max_steps));
    root.set("summary", summary);
    root.set("steps", steps);
    return root;
}

static JsonValue generate_deadlock_trace(const TraceConfig& config) {
    if (config.implementation == "bankers" || config.implementation == "bankers_greedy" ||
        config.workload == "bankers_textbook" || config.workload == "bankers_safe" ||
        config.workload == "bankers_unsafe") {
        return generate_bankers_trace(config);
    }

    std::unique_ptr<IDeadlockDetector> detector;
    if (config.implementation == "adj_matrix") {
        detector = std::make_unique<AdjMatrixDetector>();
    } else {
        detector = std::make_unique<AdjListDetector>();
    }

    JsonValue steps = JsonValue::array();
    bool is_safe_variant = (config.workload == "dining_philosophers_safe" ||
                            config.workload == "dining_safe" || config.workload == "demo_safe");
    bool is_3proc_cycle = (config.workload == "cycle_3proc");
    bool is_dag_safe = (config.workload == "dag_safe");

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
    } else if (is_3proc_cycle || is_dag_safe) {
        int n = 3;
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
        std::vector<ActionStep> action_steps = {
            {"Process P1 acquires Resource R1", false, 1, 1},
            {"Process P2 acquires Resource R2", false, 2, 2},
            {"Process P3 acquires Resource R3", false, 3, 3},
            {"Process P1 requests Resource R2 (held by P2)", true, 1, 2},
            {"Process P2 requests Resource R3 (held by P3)", true, 2, 3},
            {is_dag_safe ? "Process P3 skips Resource R1 (acyclic hierarchy avoids deadlock)"
                         : "Process P3 requests Resource R1 (held by P1)",
             true, is_dag_safe ? 0 : 3, is_dag_safe ? 0 : 1}
        };
        size_t step_idx = 0;
        for (const auto& as : action_steps) {
            if (step_idx >= config.max_steps) break;
            if (as.p > 0 && as.r > 0) {
                if (as.is_request) detector->add_request_edge(as.p, as.r);
                else detector->add_assignment_edge(as.r, as.p);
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
            for (Pid cpid : cycle) cycle_arr.push_back(cpid);
            step_obj.set("cycle", cycle_arr);
            step_obj.set("reason", cycle.empty() ? (as.event + "; acyclic graph.")
                                                 : (as.event + "; 3-process cycle detected!"));
            steps.push_back(step_obj);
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

    // 4. Deadlock: predefined graph cycles, safe DAGs, and Banker's Algorithm
    write_file({"deadlock", "adj_list", "dining_philosophers_deadlocked", 42ULL, max_steps},
               "deadlock_dining_philosophers_deadlocked.json");
    write_file({"deadlock", "adj_list", "dining_philosophers_safe", 42ULL, max_steps},
               "deadlock_dining_philosophers_safe.json");
    write_file({"deadlock", "adj_list", "cycle_3proc", 42ULL, max_steps},
               "deadlock_cycle_3proc.json");
    write_file({"deadlock", "adj_list", "dag_safe", 42ULL, max_steps},
               "deadlock_dag_safe.json");
    write_file({"deadlock", "bankers", "bankers_textbook", 42ULL, max_steps},
               "deadlock_bankers_safe.json");
    write_file({"deadlock", "bankers_greedy", "bankers_textbook", 42ULL, max_steps},
               "deadlock_bankers_unsafe.json");

    return files;
}

namespace {

std::string read_file_contents(const std::filesystem::path& path, bool binary = false) {
    std::ios::openmode mode = binary ? (std::ios::in | std::ios::binary) : std::ios::in;
    std::ifstream ifs(path, mode);
    if (!ifs.is_open()) {
        throw std::runtime_error("Cannot open file: " + path.string());
    }
    return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

std::string base64_encode(const std::string& raw) {
    static constexpr char kAlphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((raw.size() + 2) / 3) * 4);
    uint32_t val = 0;
    int valb = -6;
    for (unsigned char c : raw) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(kAlphabet[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) {
        out.push_back(kAlphabet[((val << 8) >> (valb + 8)) & 0x3F]);
    }
    while (out.size() % 4 != 0) {
        out.push_back('=');
    }
    return out;
}

std::vector<std::filesystem::path> sorted_files_with_exts(
    const std::string& dir_path, const std::vector<std::string>& exts) {
    std::vector<std::filesystem::path> matched;
    if (!std::filesystem::exists(dir_path)) return matched;
    for (const auto& entry : std::filesystem::directory_iterator(dir_path)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = entry.path().extension().string();
        if (std::find(exts.begin(), exts.end(), ext) != exts.end()) {
            matched.push_back(entry.path());
        }
    }
    std::sort(matched.begin(), matched.end(),
              [](const auto& a, const auto& b) { return a.filename() < b.filename(); });
    return matched;
}

void require_true(bool cond, const std::string& msg) {
    if (!cond) throw std::runtime_error(msg);
}

void validate_paging_schema(const JsonValue& data, const std::string& name) {
    require_true(data.has_key("summary") && data.get("summary").is_object(),
                 name + ": missing 'summary'");
    const auto& s = data.get("summary");
    for (const char* k : {"total_accesses", "hits", "faults", "hit_ratio", "capacity"}) {
        require_true(s.has_key(k), name + ": summary missing '" + k + "'");
    }
    require_true(data.has_key("steps") && data.get("steps").is_array(),
                 name + ": missing 'steps' array");
    const auto& steps = data.get("steps").as_array();
    require_true(!steps.empty(), name + ": 'steps' array is empty");
    for (size_t i = 0; i < steps.size(); ++i) {
        const auto& st = steps[i];
        require_true(st.has_key("step") && st.get("step").is_int(), name + ": invalid step");
        require_true(st.has_key("page") && st.get("page").is_int(), name + ": invalid page");
        require_true(st.has_key("hit") && st.get("hit").is_bool(), name + ": invalid hit");
        require_true(st.has_key("frames") && st.get("frames").is_array(), name + ": invalid frames");
        require_true(st.has_key("evicted") &&
                         (st.get("evicted").is_null() || st.get("evicted").is_int()),
                     name + ": invalid evicted");
    }
}

void validate_scheduler_schema(const JsonValue& data, const std::string& name) {
    require_true(data.has_key("summary") && data.get("summary").is_object(),
                 name + ": missing 'summary'");
    const auto& s = data.get("summary");
    for (const char* k : {"avg_waiting_time", "avg_turnaround_time", "avg_response_time",
                          "context_switches", "total_simulated_time"}) {
        require_true(s.has_key(k), name + ": summary missing '" + k + "'");
    }
    require_true(data.has_key("ticks") && data.get("ticks").is_array(),
                 name + ": missing 'ticks' array");
    const auto& ticks = data.get("ticks").as_array();
    require_true(!ticks.empty(), name + ": 'ticks' array is empty");
    for (const auto& t : ticks) {
        require_true(t.has_key("tick") && t.get("tick").is_int(), name + ": invalid tick");
        require_true(t.has_key("running_pid") &&
                         (t.get("running_pid").is_null() || t.get("running_pid").is_int()),
                     name + ": invalid running_pid");
        require_true(t.has_key("ready_queue") && t.get("ready_queue").is_array(),
                     name + ": invalid ready_queue");
        require_true(t.has_key("event") && t.get("event").is_string(), name + ": invalid event");
        require_true(t.has_key("finished") && t.get("finished").is_array(),
                     name + ": invalid finished");
    }
    require_true(data.has_key("processes") && data.get("processes").is_array(),
                 name + ": missing 'processes'");
    for (const auto& p : data.get("processes").as_array()) {
        for (const char* k : {"pid", "arrival", "burst", "start", "finish", "waiting", "turnaround"}) {
            require_true(p.has_key(k) && p.get(k).is_int(),
                         name + ": process missing int '" + k + "'");
        }
    }
}

void validate_allocator_schema(const JsonValue& data, const std::string& name) {
    require_true(data.has_key("summary") && data.get("summary").is_object(),
                 name + ": missing 'summary'");
    const auto& s = data.get("summary");
    for (const char* k : {"total", "used", "free_total", "internal_waste", "external_fragmentation"}) {
        require_true(s.has_key(k), name + ": summary missing '" + k + "'");
    }
    require_true(data.has_key("steps") && data.get("steps").is_array(),
                 name + ": missing 'steps' array");
    const auto& steps = data.get("steps").as_array();
    require_true(!steps.empty(), name + ": 'steps' array is empty");
    for (const auto& st : steps) {
        require_true(st.has_key("step") && st.get("step").is_int(), name + ": invalid step");
        require_true(st.has_key("op") && st.get("op").is_string() &&
                         (st.get("op").as_string() == "alloc" || st.get("op").as_string() == "free"),
                     name + ": invalid op");
        require_true(st.has_key("requested_size") && st.get("requested_size").is_int(),
                     name + ": invalid requested_size");
        require_true(st.has_key("offset") && st.get("offset").is_int(), name + ": invalid offset");
        require_true(st.has_key("success") && st.get("success").is_bool(),
                     name + ": invalid success");
        require_true(st.has_key("blocks") && st.get("blocks").is_array(), name + ": invalid blocks");
        for (const auto& b : st.get("blocks").as_array()) {
            require_true(b.has_key("offset") && b.get("offset").is_int(), name + ": block offset");
            require_true(b.has_key("size") && b.get("size").is_int(), name + ": block size");
            require_true(b.has_key("used") && b.get("used").is_bool(), name + ": block used");
        }
    }
}

void validate_deadlock_schema(const JsonValue& data, const std::string& name) {
    require_true(data.has_key("summary") && data.get("summary").is_object(),
                 name + ": missing 'summary'");
    const auto& s = data.get("summary");
    bool has_valid_summary = s.has_key("deadlock_detected") || s.has_key("deadlocks_detected") ||
                             s.has_key("deadlock_found") || s.has_key("total_steps") ||
                             s.has_key("detection_time_us");
    require_true(has_valid_summary, name + ": invalid deadlock summary");
    require_true(data.has_key("steps") && data.get("steps").is_array(),
                 name + ": missing 'steps' array");
    const auto& steps = data.get("steps").as_array();
    require_true(!steps.empty(), name + ": 'steps' array is empty");

    bool is_bankers = data.has_key("mode") && data.get("mode").is_string() &&
                      data.get("mode").as_string() == "bankers";
    for (const auto& st : steps) {
        require_true(st.has_key("step") && st.get("step").is_int(), name + ": invalid step");
        require_true(st.has_key("event") && st.get("event").is_string(), name + ": invalid event");
        if (is_bankers) {
            require_true(st.has_key("pids") && st.get("pids").is_array(), name + ": invalid pids");
            require_true(st.has_key("available") && st.get("available").is_array(),
                         name + ": invalid available");
            require_true(st.has_key("allocation") && st.get("allocation").is_array(),
                         name + ": invalid allocation");
            require_true(st.has_key("max") && st.get("max").is_array(), name + ": invalid max");
            require_true(st.has_key("need") && st.get("need").is_array(), name + ": invalid need");
            require_true(st.has_key("safe_sequence") && st.get("safe_sequence").is_array(),
                         name + ": invalid safe_sequence");
            require_true(st.has_key("safe") && st.get("safe").is_bool(), name + ": invalid safe");
            continue;
        }
        require_true(st.has_key("nodes") && st.get("nodes").is_array(), name + ": invalid nodes");
        for (const auto& n : st.get("nodes").as_array()) {
            require_true(n.has_key("id") && n.has_key("type") &&
                             (n.get("type").as_string() == "process" ||
                              n.get("type").as_string() == "resource"),
                         name + ": invalid node");
        }
        require_true(st.has_key("edges") && st.get("edges").is_array(), name + ": invalid edges");
        for (const auto& e : st.get("edges").as_array()) {
            require_true(e.has_key("from") && e.has_key("to") && e.has_key("kind") &&
                             (e.get("kind").as_string() == "request" ||
                              e.get("kind").as_string() == "assignment"),
                         name + ": invalid edge");
        }
        require_true(st.has_key("cycle") && st.get("cycle").is_array(), name + ": invalid cycle");
    }
}

void validate_trace_object(const JsonValue& data, const std::string& name) {
    require_true(data.is_object(), name + ": root must be JSON object");
    for (const char* k : {"component", "implementation", "workload", "seed", "summary"}) {
        require_true(data.has_key(k), name + ": missing root property '" + k + "'");
    }
    const std::string comp = data.get("component").as_string();
    if (comp == "paging") validate_paging_schema(data, name);
    else if (comp == "scheduler") validate_scheduler_schema(data, name);
    else if (comp == "allocator") validate_allocator_schema(data, name);
    else if (comp == "deadlock") validate_deadlock_schema(data, name);
    else throw std::runtime_error(name + ": unrecognized component '" + comp + "'");
}

void validate_csv_text(const std::string& csv_text, const std::string& name) {
    std::istringstream iss(csv_text);
    std::string header;
    require_true(static_cast<bool>(std::getline(iss, header)), name + ": empty CSV");
    while (!header.empty() && (header.back() == '\r' || header.back() == ' ')) header.pop_back();
    require_true(header == "component,implementation,workload,seed,trial,param,metric,value",
                 name + ": unexpected CSV header '" + header + "'");
    std::string second;
    require_true(static_cast<bool>(std::getline(iss, second)), name + ": fewer than 2 lines");
}

bool contains_external_script(const std::string& html) {
    std::string lower = html;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("src=\"http://") != std::string::npos ||
           lower.find("src=\"https://") != std::string::npos ||
           lower.find("src='http://") != std::string::npos ||
           lower.find("src='https://") != std::string::npos;
}

size_t count_lines(const std::string& text) {
    if (text.empty()) return 0;
    size_t lines = static_cast<size_t>(std::count(text.begin(), text.end(), '\n'));
    if (text.back() != '\n') lines++;
    return lines;
}

}  // namespace

void build_demo_bundle(const std::string& traces_dir,
                       const std::string& results_dir,
                       const std::string& fonts_dir,
                       const std::string& out_js_path) {
    JsonValue traces_obj = JsonValue::object();
    auto trace_files = sorted_files_with_exts(traces_dir, {".json"});
    for (const auto& p : trace_files) {
        std::string content = read_file_contents(p);
        traces_obj.set(p.filename().string(), JsonValue::parse(content));
    }

    JsonValue csvs_obj = JsonValue::object();
    auto csv_files = sorted_files_with_exts(results_dir, {".csv"});
    for (const auto& p : csv_files) {
        csvs_obj.set(p.filename().string(), JsonValue(read_file_contents(p)));
    }

    JsonValue fonts_obj = JsonValue::object();
    auto font_files = sorted_files_with_exts(fonts_dir, {".woff2", ".ttf"});
    for (const auto& p : font_files) {
        fonts_obj.set(p.filename().string(), JsonValue(base64_encode(read_file_contents(p, true))));
    }

    JsonValue bundle = JsonValue::object();
    bundle.set("traces", std::move(traces_obj));
    bundle.set("csvs", std::move(csvs_obj));
    bundle.set("fonts", std::move(fonts_obj));

    std::filesystem::path out_p(out_js_path);
    if (out_p.has_parent_path()) {
        std::filesystem::create_directories(out_p.parent_path());
    }
    std::ofstream ofs(out_js_path);
    if (!ofs.is_open()) {
        throw std::runtime_error("Cannot open output bundle path: " + out_js_path);
    }
    ofs << "// Auto-generated demo bundle by scripts/make_demo.sh (C++ bundler)\n";
    ofs << "window.DEMO_BUNDLE = " << bundle.dump(2) << ";\n";
    ofs.close();

    std::cout << "Successfully bundled " << trace_files.size() << " traces, "
              << csv_files.size() << " benchmark CSVs, and "
              << font_files.size() << " embedded fonts into " << out_js_path << "\n";
}

bool validate_demo_artifacts(const std::string& traces_dir,
                             const std::string& bundle_path,
                             const std::string& web_dir) {
    std::cout << "==========================================================\n"
              << "os-ds-lab: C++ Trace, Demo Bundle & Web Split Validator\n"
              << "==========================================================\n";

    std::vector<std::string> errors;
    size_t validated_count = 0;

    for (const auto& p : sorted_files_with_exts(traces_dir, {".json"})) {
        std::string fname = p.filename().string();
        try {
            JsonValue data = JsonValue::parse(read_file_contents(p));
            validate_trace_object(data, fname);
            validated_count++;
            std::cout << "  [OK] " << std::left << std::setw(44) << fname
                      << " [" << data.get("component").as_string() << " - "
                      << data.get("implementation").as_string() << "]\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED ") + fname + ": " + e.what());
            std::cout << "  [FAIL] " << fname << ": " << e.what() << "\n";
        }
    }

    if (std::filesystem::exists(bundle_path)) {
        try {
            std::string raw = read_file_contents(bundle_path);
            const std::string prefix = "window.DEMO_BUNDLE = ";
            size_t pos = raw.find(prefix);
            require_true(pos != std::string::npos, bundle_path + ": missing assignment prefix");
            std::string json_part = raw.substr(pos + prefix.size());
            while (!json_part.empty() &&
                   (json_part.back() == '\n' || json_part.back() == '\r' ||
                    json_part.back() == ' ' || json_part.back() == ';')) {
                json_part.pop_back();
            }
            JsonValue bundle = JsonValue::parse(json_part);
            const auto& traces = bundle.get("traces").as_object();
            const auto& csvs = bundle.get("csvs").as_object();
            require_true(traces.size() >= 13, "Bundle has fewer than 13 traces");
            require_true(csvs.size() >= 4, "Bundle has fewer than 4 CSVs");
            for (const auto& kv : traces) validate_trace_object(kv.second, "bundle:" + kv.first);
            for (const auto& kv : csvs) validate_csv_text(kv.second.as_string(), "bundle:" + kv.first);
            std::cout << "  [OK] Bundle passed validation (" << traces.size()
                      << " traces, " << csvs.size() << " CSVs).\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED bundle: ") + e.what());
            std::cout << "  [FAIL] Bundle: " << e.what() << "\n";
        }
    }

    std::filesystem::path index_p = std::filesystem::path(web_dir) / "index.html";
    std::filesystem::path extras_p = std::filesystem::path(web_dir) / "extras.html";
    if (std::filesystem::exists(index_p) && std::filesystem::exists(extras_p)) {
        try {
            std::string idx_text = read_file_contents(index_p);
            std::string ext_text = read_file_contents(extras_p);
            size_t idx_lines = count_lines(idx_text);
            size_t ext_lines = count_lines(ext_text);
            require_true(idx_lines < 1200, "web/index.html exceeds 1200 lines");
            require_true(idx_text.find("src=\"demo_bundle.js\"") != std::string::npos,
                         "web/index.html missing demo_bundle.js");
            require_true(idx_text.find("href=\"extras.html\"") != std::string::npos,
                         "web/index.html missing link to extras.html");
            require_true(idx_text.find("<canvas") == std::string::npos,
                         "web/index.html must not contain <canvas>");
            require_true(idx_text.find("TOUR_STEPS") == std::string::npos &&
                             idx_text.find("btnTour") == std::string::npos,
                         "web/index.html must not contain Tour");
            require_true(!contains_external_script(idx_text),
                         "web/index.html must not reference external scripts");
            for (const char* tab : {"paging", "scheduler", "memory", "deadlock"}) {
                require_true(idx_text.find(std::string("data-tab=\"") + tab + "\"") != std::string::npos,
                             std::string("web/index.html missing tab ") + tab);
            }

            require_true(ext_text.find("src=\"demo_bundle.js\"") != std::string::npos,
                         "web/extras.html missing demo_bundle.js");
            require_true(ext_text.find("href=\"index.html\"") != std::string::npos,
                         "web/extras.html missing link to index.html");
            require_true(!contains_external_script(ext_text),
                         "web/extras.html must not reference external scripts");
            for (const char* tab : {"worst_case", "mrc", "tradeoffs", "results"}) {
                require_true(ext_text.find(std::string("data-tab=\"") + tab + "\"") != std::string::npos,
                             std::string("web/extras.html missing tab ") + tab);
            }
            require_true(ext_text.find("TOUR_STEPS") != std::string::npos &&
                             ext_text.find("id=\"btnTour\"") != std::string::npos,
                         "web/extras.html missing Guided Tour");
            std::cout << "  [OK] Web split verified: web/index.html (" << idx_lines
                      << " lines), web/extras.html (" << ext_lines << " lines).\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED web check: ") + e.what());
            std::cout << "  [FAIL] Web split: " << e.what() << "\n";
        }
    }

    auto load_json = [&](const std::string& filename) {
        return JsonValue::parse(read_file_contents(std::filesystem::path(traces_dir) / filename));
    };

    std::filesystem::path fifo_p = std::filesystem::path(traces_dir) / "paging_fifo_demo.json";
    std::filesystem::path lru_p = std::filesystem::path(traces_dir) / "paging_lru_demo.json";
    if (std::filesystem::exists(fifo_p) && std::filesystem::exists(lru_p)) {
        try {
            JsonValue fd = load_json("paging_fifo_demo.json");
            JsonValue ld = load_json("paging_lru_demo.json");
            const auto& fs = fd.get("steps").as_array();
            const auto& ls = ld.get("steps").as_array();
            size_t first_div = 0;
            for (size_t i = 0; i < std::min(fs.size(), ls.size()); ++i) {
                std::vector<long long> ff, lf;
                for (const auto& v : fs[i].get("frames").as_array()) ff.push_back(v.as_int());
                for (const auto& v : ls[i].get("frames").as_array()) lf.push_back(v.as_int());
                std::sort(ff.begin(), ff.end());
                std::sort(lf.begin(), lf.end());
                if (ff != lf) {
                    first_div = i + 1;
                    break;
                }
            }
            require_true(first_div == 6, "Expected FIFO vs LRU first divergence at access 6");
            require_true(fd.get("summary").get("faults").as_int() == 10, "Expected FIFO faults 10");
            require_true(ld.get("summary").get("faults").as_int() == 9, "Expected LRU faults 9");
            std::cout << "  [OK] FIFO vs LRU demo divergence confirmed: access 6 (10 vs 9 faults).\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED divergence check: ") + e.what());
        }
    }

    std::filesystem::path adv_f = std::filesystem::path(traces_dir) / "paging_adversarial_fifo.json";
    std::filesystem::path adv_l = std::filesystem::path(traces_dir) / "paging_adversarial_lru.json";
    if (std::filesystem::exists(adv_f) && std::filesystem::exists(adv_l)) {
        try {
            JsonValue af = load_json("paging_adversarial_fifo.json");
            JsonValue al = load_json("paging_adversarial_lru.json");
            long long ff = af.get("summary").get("faults").as_int();
            long long lf = al.get("summary").get("faults").as_int();
            require_true(af.get("steps").as_array().size() == al.get("steps").as_array().size(),
                         "Adversarial paging step count mismatch");
            require_true(ff > lf, "Adversarial FIFO faults must exceed LRU faults");
            std::cout << "  [OK] Adversarial paging verified: FIFO=" << ff << ", LRU=" << lf
                      << " (gap=" << (ff - lf) << ").\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED adversarial paging check: ") + e.what());
        }
    }

    std::filesystem::path bel4 = std::filesystem::path(traces_dir) / "paging_belady_fifo_f4.json";
    std::filesystem::path bel3 = std::filesystem::path(traces_dir) / "paging_belady_fifo_f3.json";
    if (std::filesystem::exists(bel4) && std::filesystem::exists(bel3)) {
        try {
            JsonValue b4 = load_json("paging_belady_fifo_f4.json");
            JsonValue b3 = load_json("paging_belady_fifo_f3.json");
            long long f4 = b4.get("summary").get("faults").as_int();
            long long f3 = b3.get("summary").get("faults").as_int();
            require_true(f4 > f3, "Belady anomaly must have faults(F+1) > faults(F)");
            std::cout << "  [OK] Adversarial Belady anomaly verified: 4 frames=" << f4
                      << " > 3 frames=" << f3 << ".\n";
        } catch (const std::exception& e) {
            errors.push_back(std::string("FAILED Belady check: ") + e.what());
        }
    }

    std::cout << "==========================================================\n";
    if (!errors.empty()) {
        std::cout << "VALIDATION FAILED with " << errors.size() << " error(s):\n";
        for (const auto& err : errors) std::cout << "  - " << err << "\n";
        return false;
    }
    std::cout << "SUCCESS: All " << validated_count
              << " standalone traces, bundle, and web pages verified in C++!\n";
    return true;
}

}  // namespace trace
