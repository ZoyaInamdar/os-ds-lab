#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "analysis/mattson.hpp"
#include "common/csv_logger.hpp"
#include "common/opcount.hpp"
#include "common/rng.hpp"
#include "common/timer.hpp"
#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/mru_replacer.hpp"
#include "paging/optimal_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/simulator.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "workloads/alloc_workloads.hpp"
#include "workloads/deadlock_workloads.hpp"
#include "workloads/paging_workloads.hpp"
#include "workloads/process_workloads.hpp"

struct BenchConfig {
    std::string component = "all";
    int trials = 3;
    uint64_t base_seed = 1337ULL;
    std::string out_dir = "results/";
    bool count_ops = false;
};

BenchConfig parse_args(int argc, char* argv[]) {
    BenchConfig cfg;
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "--component" || arg == "-c") && i + 1 < argc) {
            cfg.component = argv[++i];
        } else if ((arg == "--trials" || arg == "-t") && i + 1 < argc) {
            cfg.trials = std::atoi(argv[++i]);
        } else if ((arg == "--seed" || arg == "-s") && i + 1 < argc) {
            cfg.base_seed = std::strtoull(argv[++i], nullptr, 10);
        } else if ((arg == "--out" || arg == "-o") && i + 1 < argc) {
            cfg.out_dir = argv[++i];
            if (!cfg.out_dir.empty() && cfg.out_dir.back() != '/') {
                cfg.out_dir += '/';
            }
        } else if (arg == "--opcounts" || arg == "--opcount") {
            cfg.count_ops = true;
        }
    }
    return cfg;
}

// ============================================================================
// PAGING BENCHMARK
// ============================================================================
void run_paging_benchmark(const BenchConfig& cfg) {
    std::string out_path = cfg.out_dir + "paging.csv";
    std::string mrc_path = cfg.out_dir + "mrc.csv";
    CSVLogger logger(out_path);
    CSVLogger mrc_logger(mrc_path);
    std::cout << "[BENCHMARK] Running Paging Suite -> " << out_path << " and " << mrc_path
              << " ...\n";

    const std::vector<size_t> frame_capacities = {3, 4, 8, 16, 32, 64};
    const size_t ref_len = 100000;
    const int num_pages = 100;

    const std::vector<std::string> workload_names = {"uniform_random", "locality_heavy",
                                                     "sequential_loops", "working_set_shift"};

    for (int trial = 1; trial <= cfg.trials; ++trial) {
        uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);

        for (const auto& w_name : workload_names) {
            std::vector<int> ref_string;
            if (w_name == "uniform_random") {
                ref_string = workloads::generate_uniform_random(ref_len, num_pages, seed);
            } else if (w_name == "locality_heavy") {
                ref_string = workloads::generate_locality_heavy(ref_len, num_pages, seed, 0.8, 0.2);
            } else if (w_name == "sequential_loops") {
                ref_string = workloads::generate_sequential_loops(ref_len, 50, seed);
            } else {
                ref_string =
                    workloads::generate_working_set_shift(ref_len, num_pages, 20, 10000, seed);
            }

            // Compute Mattson LRU Miss-Ratio Curve in a single pass (frames 1..64)
            auto mrc = analysis::compute_mattson_mrc(ref_string, 64);
            for (size_t f = 1; f <= 64; ++f) {
                std::string param = "frames=" + std::to_string(f);
                mrc_logger.log("paging", "MattsonLRU", w_name, seed, trial, param, "miss_ratio",
                               mrc.miss_ratio(f));
                mrc_logger.log("paging", "MattsonLRU", w_name, seed, trial, param, "hit_ratio",
                               mrc.hit_ratio(f));
            }

            for (size_t frames : frame_capacities) {
                std::string param = "frames=" + std::to_string(frames);

                // Run each policy
                auto run_policy = [&](IPageReplacer& replacer) {
                    auto m = run_paging_simulation(replacer, ref_string);
                    logger.log("paging", replacer.name(), w_name, seed, trial, param, "page_faults",
                               static_cast<double>(m.faults));
                    logger.log("paging", replacer.name(), w_name, seed, trial, param, "hit_ratio",
                               m.hit_ratio);
                    logger.log("paging", replacer.name(), w_name, seed, trial, param,
                               "ns_per_access", m.ns_per_access);
                };

                FifoReplacer fifo(frames);
                run_policy(fifo);

                LruReplacer lru(frames);
                run_policy(lru);

                ClockReplacer clock(frames);
                run_policy(clock);

                OptimalReplacer opt(frames, ref_string);
                run_policy(opt);

                MruReplacer mru(frames);
                run_policy(mru);

                // Also log Mattson theoretical LRU points in paging.csv
                logger.log("paging", "MattsonLRU", w_name, seed, trial, param, "page_faults",
                           static_cast<double>(ref_len) * mrc.miss_ratio(frames));
                logger.log("paging", "MattsonLRU", w_name, seed, trial, param, "hit_ratio",
                           mrc.hit_ratio(frames));
                logger.log("paging", "MattsonLRU", w_name, seed, trial, param, "ns_per_access",
                           0.0);
            }
        }
    }
}

// ============================================================================
// SCHEDULER BENCHMARK
// ============================================================================
void run_scheduler_benchmark(const BenchConfig& cfg) {
    std::string out_path = cfg.out_dir + "scheduler.csv";
    CSVLogger logger(out_path);
    std::cout << "[BENCHMARK] Running Scheduler Suite -> " << out_path << " ...\n";

    const std::vector<size_t> proc_counts = {100, 1000, 10000};
    const std::vector<std::string> workload_names = {"many_short", "few_long", "mixed",
                                                     "burst_arrivals"};

    for (int trial = 1; trial <= cfg.trials; ++trial) {
        uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);

        for (const auto& w_name : workload_names) {
            for (size_t n : proc_counts) {
                std::string param = "processes=" + std::to_string(n);

                std::vector<Process> procs;
                if (w_name == "many_short") {
                    procs = workloads::generate_many_short_jobs(n, seed);
                } else if (w_name == "few_long") {
                    procs = workloads::generate_few_long_jobs(n, seed);
                } else if (w_name == "mixed") {
                    procs = workloads::generate_mixed_jobs(n, seed);
                } else {
                    procs = workloads::generate_burst_arrivals(n, seed);
                }

                auto bench_scheduler = [&](IScheduler& sched) {
                    // 1. Simulation metrics
                    auto m = run_scheduler_simulation(sched, procs, SimulationMode::PreemptiveSRTF);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param, "avg_waiting",
                               m.avg_waiting_time);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param,
                               "avg_turnaround", m.avg_turnaround_time);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param,
                               "avg_response", m.avg_response_time);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param,
                               "context_switches", static_cast<double>(m.context_switches));

                    // 2. Microbenchmarks: ns_per_add, ns_per_pick, ns_per_remove
                    std::vector<Process> micro_procs = procs;
                    Timer timer_add;
                    for (auto& p : micro_procs) {
                        sched.add(&p);
                    }
                    double ns_add =
                        static_cast<double>(timer_add.elapsed_ns()) / static_cast<double>(n);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param, "ns_per_add",
                               ns_add);

                    // Remove N/4 processes
                    size_t remove_count = n / 4;
                    Timer timer_remove;
                    for (size_t i = 0; i < remove_count; ++i) {
                        sched.remove(micro_procs[i].pid);
                    }
                    double ns_remove = static_cast<double>(timer_remove.elapsed_ns()) /
                                       static_cast<double>(remove_count);
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param,
                               "ns_per_remove", ns_remove);

                    // Pick next remaining
                    size_t rem = sched.size();
                    Timer timer_pick;
                    while (!sched.empty()) {
                        sched.pick_next();
                    }
                    double ns_pick = (rem > 0) ? (static_cast<double>(timer_pick.elapsed_ns()) /
                                                  static_cast<double>(rem))
                                               : 0.0;
                    logger.log("scheduler", sched.name(), w_name, seed, trial, param, "ns_per_pick",
                               ns_pick);
                };

                HeapScheduler heap(SchedKeyType::RemainingTime);
                bench_scheduler(heap);

                SortedListScheduler list(SchedKeyType::RemainingTime);
                bench_scheduler(list);

                AvlScheduler avl(SchedKeyType::RemainingTime);
                bench_scheduler(avl);
            }
        }
    }
}

// ============================================================================
// ALLOCATOR BENCHMARK
// ============================================================================
void run_allocator_benchmark(const BenchConfig& cfg) {
    std::string out_path = cfg.out_dir + "allocator.csv";
    CSVLogger logger(out_path);
    std::cout << "[BENCHMARK] Running Allocator Suite -> " << out_path << " ...\n";

    const std::vector<size_t> req_counts = {1000, 10000, 100000};
    const size_t total_ram = 16 * 1024 * 1024;  // 16 MiB

    const std::vector<std::string> workload_names = {"random_alloc_free", "many_small_then_large",
                                                     "steady_state_churn",
                                                     "worst_case_alternating"};

    for (int trial = 1; trial <= cfg.trials; ++trial) {
        uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);

        for (const auto& w_name : workload_names) {
            for (size_t req_count : req_counts) {
                std::string param = "requests=" + std::to_string(req_count);

                std::vector<workloads::AllocStep> steps;
                if (w_name == "random_alloc_free") {
                    steps = workloads::generate_random_alloc_free(req_count, 16, 512, seed);
                } else if (w_name == "many_small_then_large") {
                    steps = workloads::generate_many_small_then_large(req_count, 32, 2048, seed);
                } else if (w_name == "steady_state_churn") {
                    steps = workloads::generate_steady_state_churn(req_count, 100, 32, 512, seed);
                } else {
                    steps =
                        workloads::generate_worst_case_alternating(req_count / 2, 64, 128, seed);
                }

                auto bench_alloc = [&](IAllocator& alloc) {
                    std::vector<long> active_handles;
                    active_handles.reserve(steps.size());

                    uint64_t total_alloc_ns = 0;
                    uint64_t total_free_ns = 0;
                    size_t alloc_ops = 0;
                    size_t free_ops = 0;

                    for (const auto& step : steps) {
                        if (step.action == workloads::AllocAction::Allocate) {
                            Timer t;
                            long off = alloc.allocate(step.size);
                            total_alloc_ns += t.elapsed_ns();
                            alloc_ops++;
                            if (off != -1) {
                                active_handles.push_back(off);
                            }
                        } else {
                            if (!active_handles.empty()) {
                                size_t idx = step.target_handle_index % active_handles.size();
                                long target_off = active_handles[idx];
                                active_handles[idx] = active_handles.back();
                                active_handles.pop_back();

                                Timer t;
                                alloc.free(target_off);
                                total_free_ns += t.elapsed_ns();
                                free_ops++;
                            }
                        }
                    }

                    AllocStats st = alloc.stats();
                    double ns_per_alloc =
                        (alloc_ops > 0)
                            ? (static_cast<double>(total_alloc_ns) / static_cast<double>(alloc_ops))
                            : 0.0;
                    double ns_per_free =
                        (free_ops > 0)
                            ? (static_cast<double>(total_free_ns) / static_cast<double>(free_ops))
                            : 0.0;

                    logger.log("allocator", alloc.name(), w_name, seed, trial, param,
                               "external_fragmentation", st.external_fragmentation);
                    logger.log("allocator", alloc.name(), w_name, seed, trial, param,
                               "internal_waste", static_cast<double>(st.internal_waste));
                    logger.log("allocator", alloc.name(), w_name, seed, trial, param,
                               "failed_allocs", static_cast<double>(st.failed_allocs));
                    logger.log("allocator", alloc.name(), w_name, seed, trial, param,
                               "ns_per_alloc", ns_per_alloc);
                    logger.log("allocator", alloc.name(), w_name, seed, trial, param, "ns_per_free",
                               ns_per_free);
                };

                FreeListAllocator ff(total_ram, FreeListStrategy::FirstFit);
                bench_alloc(ff);

                FreeListAllocator bf(total_ram, FreeListStrategy::BestFit);
                bench_alloc(bf);

                FreeListAllocator wf(total_ram, FreeListStrategy::WorstFit);
                bench_alloc(wf);

                BuddyAllocator ba(total_ram, 16);
                bench_alloc(ba);

                BitmapAllocator bm(total_ram, 64);
                bench_alloc(bm);
            }
        }
    }
}

// ============================================================================
// DEADLOCK BENCHMARK
// ============================================================================
void run_deadlock_benchmark(const BenchConfig& cfg) {
    std::string out_path = cfg.out_dir + "deadlock.csv";
    CSVLogger logger(out_path);
    std::cout << "[BENCHMARK] Running Deadlock Suite -> " << out_path << " ...\n";

    const std::vector<int> node_sizes = {50, 200, 1000};
    const std::vector<double> densities = {0.01, 0.1, 0.5};

    for (int trial = 1; trial <= cfg.trials; ++trial) {
        uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);

        // 1. Random graph workload across nodes and densities
        for (int nodes : node_sizes) {
            for (double d : densities) {
                std::string param =
                    "nodes=" + std::to_string(nodes) + "_density=" + std::to_string(d);

                // Benchmark AdjListDetector
                {
                    AdjListDetector list_det;
                    workloads::build_random_graph(list_det, nodes / 2, nodes / 2, d, seed);
                    size_t mem = list_det.memory_bytes();

                    Timer t;
                    list_det.detect();
                    uint64_t elapsed = t.elapsed_ns();

                    logger.log("deadlock", list_det.name(), "random_graph", seed, trial, param,
                               "detect_ns", static_cast<double>(elapsed));
                    logger.log("deadlock", list_det.name(), "random_graph", seed, trial, param,
                               "memory_bytes", static_cast<double>(mem));
                }

                // Benchmark AdjMatrixDetector
                {
                    AdjMatrixDetector mat_det;
                    workloads::build_random_graph(mat_det, nodes / 2, nodes / 2, d, seed);
                    size_t mem = mat_det.memory_bytes();

                    Timer t;
                    mat_det.detect();
                    uint64_t elapsed = t.elapsed_ns();

                    logger.log("deadlock", mat_det.name(), "random_graph", seed, trial, param,
                               "detect_ns", static_cast<double>(elapsed));
                    logger.log("deadlock", mat_det.name(), "random_graph", seed, trial, param,
                               "memory_bytes", static_cast<double>(mem));
                }
            }
        }

        // 2. Dining Philosophers and Chain Graph workloads
        for (int nodes : node_sizes) {
            std::string param = "nodes=" + std::to_string(nodes);

            // Dining philosophers
            {
                AdjListDetector list_dp;
                workloads::build_dining_philosophers(list_dp, nodes, true);
                Timer t_l;
                list_dp.detect();
                logger.log("deadlock", list_dp.name(), "dining_philosophers", seed, trial, param,
                           "detect_ns", static_cast<double>(t_l.elapsed_ns()));
                logger.log("deadlock", list_dp.name(), "dining_philosophers", seed, trial, param,
                           "memory_bytes", static_cast<double>(list_dp.memory_bytes()));

                AdjMatrixDetector mat_dp;
                workloads::build_dining_philosophers(mat_dp, nodes, true);
                Timer t_m;
                mat_dp.detect();
                logger.log("deadlock", mat_dp.name(), "dining_philosophers", seed, trial, param,
                           "detect_ns", static_cast<double>(t_m.elapsed_ns()));
                logger.log("deadlock", mat_dp.name(), "dining_philosophers", seed, trial, param,
                           "memory_bytes", static_cast<double>(mat_dp.memory_bytes()));
            }

            // Chain graph
            {
                AdjListDetector list_chain;
                workloads::build_chain_graph(list_chain, nodes);
                Timer t_l;
                list_chain.detect();
                logger.log("deadlock", list_chain.name(), "chain_graph", seed, trial, param,
                           "detect_ns", static_cast<double>(t_l.elapsed_ns()));
                logger.log("deadlock", list_chain.name(), "chain_graph", seed, trial, param,
                           "memory_bytes", static_cast<double>(list_chain.memory_bytes()));

                AdjMatrixDetector mat_chain;
                workloads::build_chain_graph(mat_chain, nodes);
                Timer t_m;
                mat_chain.detect();
                logger.log("deadlock", mat_chain.name(), "chain_graph", seed, trial, param,
                           "detect_ns", static_cast<double>(t_m.elapsed_ns()));
                logger.log("deadlock", mat_chain.name(), "chain_graph", seed, trial, param,
                           "memory_bytes", static_cast<double>(mat_chain.memory_bytes()));
            }
        }
    }
}

// ============================================================================
// HARDWARE-INDEPENDENT COST COUNTERS BENCHMARK
// ============================================================================
void run_opcounts_benchmark(const BenchConfig& cfg) {
    std::string out_path = cfg.out_dir + "opcounts.csv";
    CSVLogger logger(out_path);
    std::cout << "[BENCHMARK] Running Hardware-Independent OpCounts Suite -> " << out_path
              << " ...\n";

    // 1. Paging
    {
        const std::vector<size_t> frames_list = {4, 16, 64};
        const size_t ref_len = 10000;
        const int num_pages = 50;
        const std::vector<std::string> workloads = {"uniform_random", "locality_heavy",
                                                    "sequential_loops", "working_set_shift"};

        for (int trial = 1; trial <= std::min(cfg.trials, 2); ++trial) {
            uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);
            for (const auto& w_name : workloads) {
                std::vector<int> ref_string;
                if (w_name == "uniform_random")
                    ref_string = workloads::generate_uniform_random(ref_len, num_pages, seed);
                else if (w_name == "locality_heavy")
                    ref_string = workloads::generate_locality_heavy(ref_len, num_pages, seed);
                else if (w_name == "sequential_loops")
                    ref_string = workloads::generate_sequential_loops(ref_len, 20, seed);
                else
                    ref_string =
                        workloads::generate_working_set_shift(ref_len, num_pages, 20, 2000, seed);

                for (size_t frames : frames_list) {
                    std::string param = "frames=" + std::to_string(frames);

                    auto run_paging_op = [&](IPageReplacer& replacer) {
                        OS_OPCOUNTS_RESET();
                        auto m = run_paging_simulation(replacer, ref_string);
                        auto snap_all = OS_OPCOUNTS_SNAPSHOT();

                        double ops = static_cast<double>(ref_string.size());
                        auto log_counts = [&](const std::string& p,
                                              const opcount::OpCountSnapshot& snap, double op_denom,
                                              double quality_val) {
                            if (op_denom <= 0.0) op_denom = 1.0;
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "cmp_per_op",
                                       static_cast<double>(snap.comparisons) / op_denom);
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "ptr_visits_per_op",
                                       static_cast<double>(snap.pointer_visits) / op_denom);
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "rotations_per_op",
                                       static_cast<double>(snap.rotations_swaps) / op_denom);
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "hash_lookups_per_op",
                                       static_cast<double>(snap.hash_lookups) / op_denom);
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "bookkeeping_bytes",
                                       static_cast<double>(snap.bookkeeping_bytes));
                            logger.log("paging", replacer.name(), w_name, seed, trial, p,
                                       "page_faults", quality_val);
                        };

                        log_counts(param, snap_all, ops, static_cast<double>(m.faults));
                        log_counts(param + ",op=all", snap_all, ops, static_cast<double>(m.faults));

                        opcount::OpCountSnapshot snap_hit{}, snap_fault{};
                        size_t hit_cnt = 0, fault_cnt = 0;
                        for (int page : ref_string) {
                            OS_OPCOUNTS_RESET();
                            bool hit = replacer.access(page);
                            auto step_snap = OS_OPCOUNTS_SNAPSHOT();
                            if (hit) {
                                snap_hit.comparisons += step_snap.comparisons;
                                snap_hit.pointer_visits += step_snap.pointer_visits;
                                snap_hit.rotations_swaps += step_snap.rotations_swaps;
                                snap_hit.hash_lookups += step_snap.hash_lookups;
                                hit_cnt++;
                            } else {
                                snap_fault.comparisons += step_snap.comparisons;
                                snap_fault.pointer_visits += step_snap.pointer_visits;
                                snap_fault.rotations_swaps += step_snap.rotations_swaps;
                                snap_fault.hash_lookups += step_snap.hash_lookups;
                                fault_cnt++;
                            }
                            if (hit_cnt >= 500 && fault_cnt >= 500) break;
                        }
                        snap_hit.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        snap_fault.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        log_counts(param + ",op=hit", snap_hit, static_cast<double>(hit_cnt),
                                   static_cast<double>(m.faults));
                        log_counts(param + ",op=fault", snap_fault, static_cast<double>(fault_cnt),
                                   static_cast<double>(m.faults));
                    };

                    FifoReplacer fifo(frames);
                    run_paging_op(fifo);

                    LruReplacer lru(frames);
                    run_paging_op(lru);

                    ClockReplacer clock(frames);
                    run_paging_op(clock);

                    OptimalReplacer opt(frames, ref_string);
                    run_paging_op(opt);

                    MruReplacer mru(frames);
                    run_paging_op(mru);
                }
            }
        }
    }

    // 2. Scheduler
    {
        const std::vector<size_t> proc_counts = {100, 1000, 10000};
        const std::vector<std::string> workloads = {"many_short", "few_long", "mixed",
                                                    "burst_arrivals"};

        for (int trial = 1; trial <= std::min(cfg.trials, 2); ++trial) {
            uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);
            for (const auto& w_name : workloads) {
                for (size_t n : proc_counts) {
                    std::string param = "processes=" + std::to_string(n);

                    std::vector<Process> procs;
                    if (w_name == "many_short")
                        procs = workloads::generate_many_short_jobs(n, seed);
                    else if (w_name == "few_long")
                        procs = workloads::generate_few_long_jobs(n, seed);
                    else if (w_name == "mixed")
                        procs = workloads::generate_mixed_jobs(n, seed);
                    else
                        procs = workloads::generate_burst_arrivals(n, seed);

                    auto run_sched_op = [&](IScheduler& sched) {
                        OS_OPCOUNTS_RESET();
                        auto m =
                            run_scheduler_simulation(sched, procs, SimulationMode::PreemptiveSRTF);
                        auto snap_all = OS_OPCOUNTS_SNAPSHOT();

                        double ops = static_cast<double>(n);
                        auto log_counts = [&](const std::string& p,
                                              const opcount::OpCountSnapshot& snap,
                                              double op_denom) {
                            if (op_denom <= 0.0) op_denom = 1.0;
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "cmp_per_op",
                                       static_cast<double>(snap.comparisons) / op_denom);
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "ptr_visits_per_op",
                                       static_cast<double>(snap.pointer_visits) / op_denom);
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "rotations_per_op",
                                       static_cast<double>(snap.rotations_swaps) / op_denom);
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "hash_lookups_per_op",
                                       static_cast<double>(snap.hash_lookups) / op_denom);
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "bookkeeping_bytes",
                                       static_cast<double>(snap.bookkeeping_bytes));
                            logger.log("scheduler", sched.name(), w_name, seed, trial, p,
                                       "avg_waiting", m.avg_waiting_time);
                        };

                        log_counts(param, snap_all, ops);
                        log_counts(param + ",op=all", snap_all, ops);

                        // Measure individual operations: add, pick_next, remove
                        std::vector<Process> p_copies = procs;
                        OS_OPCOUNTS_RESET();
                        for (auto& proc : p_copies) {
                            sched.add(&proc);
                        }
                        auto snap_add = OS_OPCOUNTS_SNAPSHOT();
                        snap_add.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        log_counts(param + ",op=add", snap_add, ops);

                        size_t pick_count = n / 2;
                        OS_OPCOUNTS_RESET();
                        for (size_t i = 0; i < pick_count; ++i) {
                            sched.pick_next();
                        }
                        auto snap_pick = OS_OPCOUNTS_SNAPSHOT();
                        snap_pick.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        log_counts(param + ",op=pick_next", snap_pick,
                                   static_cast<double>(pick_count));

                        size_t rem_count = 0;
                        OS_OPCOUNTS_RESET();
                        for (size_t i = pick_count; i < n; ++i) {
                            if (sched.remove(p_copies[i].pid)) {
                                rem_count++;
                            }
                        }
                        auto snap_rem = OS_OPCOUNTS_SNAPSHOT();
                        snap_rem.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        log_counts(param + ",op=remove", snap_rem,
                                   static_cast<double>(rem_count > 0 ? rem_count : 1));
                    };

                    HeapScheduler heap(SchedKeyType::RemainingTime);
                    run_sched_op(heap);

                    SortedListScheduler list(SchedKeyType::RemainingTime);
                    run_sched_op(list);

                    AvlScheduler avl(SchedKeyType::RemainingTime);
                    run_sched_op(avl);
                }
            }
        }
    }

    // 3. Allocator
    {
        const std::vector<size_t> req_counts = {1000, 5000};
        const size_t total_ram = 16 * 1024 * 1024;
        const std::vector<std::string> workloads = {"random_alloc_free", "many_small_then_large",
                                                    "steady_state_churn", "worst_case_alternating"};

        for (int trial = 1; trial <= std::min(cfg.trials, 2); ++trial) {
            uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);
            for (const auto& w_name : workloads) {
                for (size_t req_count : req_counts) {
                    std::string param = "requests=" + std::to_string(req_count);

                    std::vector<workloads::AllocStep> steps;
                    if (w_name == "random_alloc_free")
                        steps = workloads::generate_random_alloc_free(req_count, 16, 512, seed);
                    else if (w_name == "many_small_then_large")
                        steps =
                            workloads::generate_many_small_then_large(req_count, 32, 2048, seed);
                    else if (w_name == "steady_state_churn")
                        steps =
                            workloads::generate_steady_state_churn(req_count, 100, 32, 512, seed);
                    else
                        steps = workloads::generate_worst_case_alternating(req_count / 2, 64, 128,
                                                                           seed);

                    auto run_alloc_op = [&](IAllocator& alloc) {
                        std::vector<long> active_handles;
                        active_handles.reserve(steps.size());

                        OS_OPCOUNTS_RESET();
                        opcount::OpCountSnapshot snap_alloc{}, snap_free{};
                        size_t alloc_cnt = 0, free_cnt = 0;

                        for (const auto& step : steps) {
                            if (step.action == workloads::AllocAction::Allocate) {
                                auto before = OS_OPCOUNTS_SNAPSHOT();
                                long off = alloc.allocate(step.size);
                                auto after = OS_OPCOUNTS_SNAPSHOT();
                                snap_alloc.comparisons += (after.comparisons - before.comparisons);
                                snap_alloc.pointer_visits +=
                                    (after.pointer_visits - before.pointer_visits);
                                snap_alloc.rotations_swaps +=
                                    (after.rotations_swaps - before.rotations_swaps);
                                snap_alloc.hash_lookups +=
                                    (after.hash_lookups - before.hash_lookups);
                                alloc_cnt++;
                                if (off != -1) active_handles.push_back(off);
                            } else {
                                if (!active_handles.empty()) {
                                    size_t idx = step.target_handle_index % active_handles.size();
                                    long target_off = active_handles[idx];
                                    active_handles[idx] = active_handles.back();
                                    active_handles.pop_back();

                                    auto before = OS_OPCOUNTS_SNAPSHOT();
                                    alloc.free(target_off);
                                    auto after = OS_OPCOUNTS_SNAPSHOT();
                                    snap_free.comparisons +=
                                        (after.comparisons - before.comparisons);
                                    snap_free.pointer_visits +=
                                        (after.pointer_visits - before.pointer_visits);
                                    snap_free.rotations_swaps +=
                                        (after.rotations_swaps - before.rotations_swaps);
                                    snap_free.hash_lookups +=
                                        (after.hash_lookups - before.hash_lookups);
                                    free_cnt++;
                                }
                            }
                        }
                        auto snap_all = OS_OPCOUNTS_SNAPSHOT();
                        AllocStats st = alloc.stats();

                        double ops = static_cast<double>(steps.size());
                        auto log_counts = [&](const std::string& p,
                                              const opcount::OpCountSnapshot& snap,
                                              double op_denom) {
                            if (op_denom <= 0.0) op_denom = 1.0;
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "cmp_per_op",
                                       static_cast<double>(snap.comparisons) / op_denom);
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "ptr_visits_per_op",
                                       static_cast<double>(snap.pointer_visits) / op_denom);
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "rotations_per_op",
                                       static_cast<double>(snap.rotations_swaps) / op_denom);
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "hash_lookups_per_op",
                                       static_cast<double>(snap.hash_lookups) / op_denom);
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "bookkeeping_bytes",
                                       static_cast<double>(snap.bookkeeping_bytes));
                            logger.log("allocator", alloc.name(), w_name, seed, trial, p,
                                       "external_fragmentation", st.external_fragmentation);
                        };

                        log_counts(param, snap_all, ops);
                        log_counts(param + ",op=all", snap_all, ops);

                        snap_alloc.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        snap_free.bookkeeping_bytes = snap_all.bookkeeping_bytes;
                        log_counts(param + ",op=allocate", snap_alloc,
                                   static_cast<double>(alloc_cnt));
                        log_counts(param + ",op=free", snap_free, static_cast<double>(free_cnt));
                    };

                    FreeListAllocator ff(total_ram, FreeListStrategy::FirstFit);
                    run_alloc_op(ff);

                    FreeListAllocator bf(total_ram, FreeListStrategy::BestFit);
                    run_alloc_op(bf);

                    BuddyAllocator ba(total_ram, 16);
                    run_alloc_op(ba);

                    BitmapAllocator bm(total_ram, 64);
                    run_alloc_op(bm);
                }
            }
        }
    }

    // 4. Deadlock
    {
        const std::vector<int> node_sizes = {50, 200};
        for (int trial = 1; trial <= std::min(cfg.trials, 2); ++trial) {
            uint64_t seed = cfg.base_seed + static_cast<uint64_t>(trial);
            for (int nodes : node_sizes) {
                std::string param = "nodes=" + std::to_string(nodes);

                auto run_deadlock_op = [&](IDeadlockDetector& det, const std::string& w_name,
                                           auto builder) {
                    OS_OPCOUNTS_RESET();
                    builder();
                    auto snap_add = OS_OPCOUNTS_SNAPSHOT();

                    OS_OPCOUNTS_RESET();
                    det.detect();
                    auto snap_det = OS_OPCOUNTS_SNAPSHOT();

                    opcount::OpCountSnapshot snap_all;
                    snap_all.comparisons = snap_add.comparisons + snap_det.comparisons;
                    snap_all.pointer_visits = snap_add.pointer_visits + snap_det.pointer_visits;
                    snap_all.rotations_swaps = snap_add.rotations_swaps + snap_det.rotations_swaps;
                    snap_all.hash_lookups = snap_add.hash_lookups + snap_det.hash_lookups;
                    snap_all.bookkeeping_bytes = snap_det.bookkeeping_bytes;

                    double ops = static_cast<double>(nodes);
                    auto log_counts = [&](const std::string& p,
                                          const opcount::OpCountSnapshot& snap, double op_denom) {
                        if (op_denom <= 0.0) op_denom = 1.0;
                        logger.log("deadlock", det.name(), w_name, seed, trial, p, "cmp_per_op",
                                   static_cast<double>(snap.comparisons) / op_denom);
                        logger.log("deadlock", det.name(), w_name, seed, trial, p,
                                   "ptr_visits_per_op",
                                   static_cast<double>(snap.pointer_visits) / op_denom);
                        logger.log("deadlock", det.name(), w_name, seed, trial, p,
                                   "rotations_per_op",
                                   static_cast<double>(snap.rotations_swaps) / op_denom);
                        logger.log("deadlock", det.name(), w_name, seed, trial, p,
                                   "hash_lookups_per_op",
                                   static_cast<double>(snap.hash_lookups) / op_denom);
                        logger.log("deadlock", det.name(), w_name, seed, trial, p,
                                   "bookkeeping_bytes",
                                   static_cast<double>(snap.bookkeeping_bytes));
                    };

                    log_counts(param, snap_all, ops);
                    log_counts(param + ",op=all", snap_all, ops);
                    log_counts(param + ",op=add_edge", snap_add, ops);
                    log_counts(param + ",op=detect", snap_det, ops);
                };

                AdjListDetector list_det;
                run_deadlock_op(list_det, "random_graph", [&]() {
                    workloads::build_random_graph(list_det, nodes / 2, nodes / 2, 0.1, seed);
                });

                AdjMatrixDetector mat_det;
                run_deadlock_op(mat_det, "random_graph", [&]() {
                    workloads::build_random_graph(mat_det, nodes / 2, nodes / 2, 0.1, seed);
                });
            }
        }
    }
}

int main(int argc, char* argv[]) {
    BenchConfig cfg = parse_args(argc, argv);

    std::cout << "========================================================\n";
    std::cout << "os-ds-lab Benchmark Harness\n";
    std::cout << "Component: " << cfg.component << " | Trials: " << cfg.trials
              << " | Base Seed: " << cfg.base_seed << " | Out Dir: " << cfg.out_dir << "\n";
    std::cout << "========================================================\n";

    if (cfg.count_ops) {
        run_opcounts_benchmark(cfg);
        std::cout << "========================================================\n";
        std::cout << "OpCounts Benchmark run completed successfully.\n";
        std::cout << "========================================================\n";
        return 0;
    }

    if (cfg.component == "all" || cfg.component == "paging") {
        run_paging_benchmark(cfg);
    }
    if (cfg.component == "all" || cfg.component == "scheduler") {
        run_scheduler_benchmark(cfg);
    }
    if (cfg.component == "all" || cfg.component == "allocator") {
        run_allocator_benchmark(cfg);
    }
    if (cfg.component == "all" || cfg.component == "deadlock") {
        run_deadlock_benchmark(cfg);
    }

    std::cout << "========================================================\n";
    std::cout << "Benchmark run completed successfully.\n";
    std::cout << "========================================================\n";

    return 0;
}
