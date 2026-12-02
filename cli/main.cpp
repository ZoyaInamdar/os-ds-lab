#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "adversary/adversary.hpp"
#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "analysis/features.hpp"
#include "analysis/mattson.hpp"
#include "analysis/recommender.hpp"
#include "common/csv_logger.hpp"
#include "common/timer.hpp"
#include "common/types.hpp"
#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "deadlock/bankers_algorithm.hpp"
#include "integration/integrated_simulation.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/optimal_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/simulator.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "trace/trace_runner.hpp"
#include "workloads/alloc_workloads.hpp"
#include "workloads/deadlock_workloads.hpp"
#include "workloads/paging_workloads.hpp"
#include "workloads/process_workloads.hpp"

namespace cli {

void print_table(const std::vector<std::string>& headers,
                 const std::vector<std::vector<std::string>>& rows) {
    if (headers.empty()) return;

    size_t cols = headers.size();
    std::vector<size_t> col_widths(cols, 0);

    for (size_t c = 0; c < cols; ++c) {
        col_widths[c] = headers[c].length();
    }
    for (const auto& row : rows) {
        for (size_t c = 0; c < cols && c < row.size(); ++c) {
            col_widths[c] = std::max(col_widths[c], row[c].length());
        }
    }

    auto print_divider = [&]() {
        std::cout << "+";
        for (size_t c = 0; c < cols; ++c) {
            std::cout << std::string(col_widths[c] + 2, '-') << "+";
        }
        std::cout << "\n";
    };

    print_divider();
    std::cout << "|";
    for (size_t c = 0; c < cols; ++c) {
        std::cout << " " << std::left << std::setw(static_cast<int>(col_widths[c])) << headers[c]
                  << " |";
    }
    std::cout << "\n";
    print_divider();

    for (const auto& row : rows) {
        std::cout << "|";
        for (size_t c = 0; c < cols; ++c) {
            std::string val = (c < row.size()) ? row[c] : "";
            std::cout << " " << std::left << std::setw(static_cast<int>(col_widths[c])) << val
                      << " |";
        }
        std::cout << "\n";
    }
    print_divider();
}

std::vector<std::string> tokenize(const std::string& line) {
    std::istringstream iss(line);
    std::vector<std::string> tokens;
    std::string token;
    while (iss >> token) {
        tokens.push_back(token);
    }
    return tokens;
}

}  // namespace cli

class CLIRunner {
   public:
    CLIRunner() {
        active_sched_ = "heap";
        active_alloc_ = "buddy";
        active_paging_ = "lru";
        active_deadlock_ = "adj_list";
    }

    int cmd_adversary(const std::vector<std::string>& tokens) {
        if (tokens.size() < 2) {
            std::cerr << "Usage: os_cli adversary [paging|allocator|scheduler|belady-eval] "
                         "[options...]\n";
            return 2;
        }
        std::string comp = tokens[1];
        if (comp == "belady-eval" ||
            (comp == "paging" && tokens.size() > 2 && tokens[2] == "belady-eval")) {
            size_t num_seeds = 50;
            if (tokens.size() > 2 && tokens[2] != "belady-eval") {
                try {
                    num_seeds = std::stoul(tokens[2]);
                } catch (...) {
                    return 2;
                }
            } else if (tokens.size() > 3) {
                try {
                    num_seeds = std::stoul(tokens[3]);
                } catch (...) {
                    return 2;
                }
            }
            std::cout << "[Adversary] Evaluating Belady Search over " << num_seeds
                      << " seeds (fixed budget)...\n";
            auto b_eval = adversary::evaluate_belady_search(num_seeds);
            std::vector<std::string> headers = {"Metric", "With Cyclic Starts",
                                                "Without Cyclic Starts (Uniform)"};
            std::vector<std::vector<std::string>> rows = {
                {"Seeds Tested", std::to_string(b_eval.num_seeds),
                 std::to_string(b_eval.num_seeds)},
                {"Anomalies Found", std::to_string(b_eval.success_with_cyclic),
                 std::to_string(b_eval.success_without_cyclic)},
                {"Success Rate",
                 std::to_string(static_cast<int>(b_eval.success_rate_with_cyclic * 100)) + "%",
                 std::to_string(static_cast<int>(b_eval.success_rate_without_cyclic * 100)) + "%"}};
            cli::print_table(headers, rows);
            return 0;
        }
        if (comp == "paging") {
            if (tokens.size() < 9) {
                std::cerr << "Usage: os_cli adversary paging <implA> <implB> <N> <K> <F> <iters> "
                             "<seed> [--restarts R] [--out file.json]\n";
                return 2;
            }
            adversary::PagingAdversaryConfig cfg;
            cfg.impl_a = tokens[2];
            cfg.impl_b = tokens[3];
            try {
                cfg.length = std::stoul(tokens[4]);
                cfg.alphabet_size = std::stoul(tokens[5]);
                cfg.frames = std::stoul(tokens[6]);
                cfg.iterations = std::stoul(tokens[7]);
                cfg.seed = std::stoull(tokens[8]);
            } catch (...) {
                std::cerr << "Usage: os_cli adversary paging <implA> <implB> <N> <K> <F> <iters> "
                             "<seed> [--restarts R] [--out file.json]\n";
                return 2;
            }
            cfg.restarts = 5;
            if (cfg.impl_b == "belady") {
                cfg.objective = adversary::PagingObjective::Belady;
            } else {
                cfg.objective = adversary::PagingObjective::Difference;
            }

            std::string out_file = "";
            std::string out_file_b = "";
            for (size_t i = 9; i < tokens.size(); ++i) {
                if (tokens[i] == "--restarts" && i + 1 < tokens.size()) {
                    try {
                        cfg.restarts = std::stoul(tokens[i + 1]);
                    } catch (...) {
                        return 2;
                    }
                    i++;
                } else if (tokens[i] == "--out" && i + 1 < tokens.size()) {
                    out_file = tokens[i + 1];
                    i++;
                } else if (tokens[i] == "--out-b" && i + 1 < tokens.size()) {
                    out_file_b = tokens[i + 1];
                    i++;
                } else {
                    std::cerr << "Usage: os_cli adversary paging <implA> <implB> <N> <K> <F> "
                                 "<iters> <seed> [--restarts R] [--out file.json]\n";
                    return 2;
                }
            }

            auto res = adversary::find_adversarial_paging(cfg);

            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Component", "paging"},
                {"Objective", (cfg.objective == adversary::PagingObjective::Belady)
                                  ? "Belady Anomaly (faults(F+1) - faults(F))"
                                  : ("Difference (" + cfg.impl_a + " vs " + cfg.impl_b + ")")},
                {"Implementation A",
                 cfg.impl_a + " (" +
                     std::to_string(cfg.objective == adversary::PagingObjective::Belady
                                        ? cfg.frames + 1
                                        : cfg.frames) +
                     " frames)"},
                {"Implementation B",
                 (cfg.objective == adversary::PagingObjective::Belady ? cfg.impl_a : cfg.impl_b) +
                     " (" + std::to_string(cfg.frames) + " frames)"},
                {"Best Input Found", res.format_input()},
                {"Score A (Faults)", std::to_string(res.score_a)},
                {"Score B (Faults)", std::to_string(res.score_b)},
                {"Objective Value (Gap)", std::to_string(res.objective_value)},
                {"Evaluations", std::to_string(res.evaluations)},
                {"Seed", std::to_string(res.seed)}};
            cli::print_table(headers, rows);

            if (!out_file.empty()) {
                try {
                    res.export_trace_to_file(out_file, "a");
                    std::cout << "Successfully exported trace JSON A to " << out_file << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON A: " << e.what() << "\n";
                }
            }
            if (!out_file_b.empty()) {
                try {
                    res.export_trace_to_file(out_file_b, "b");
                    std::cout << "Successfully exported trace JSON B to " << out_file_b << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON B: " << e.what() << "\n";
                }
            }
            return 0;
        } else if (comp == "allocator") {
            if (tokens.size() < 7) {
                std::cerr << "Usage: os_cli adversary allocator <implA> <implB> <num_ops> <iters> "
                             "<seed> [--total-mem M] [--restarts R] [--out file.json]\n";
                return 2;
            }
            adversary::AllocatorAdversaryConfig cfg;
            cfg.impl_a = tokens[2];
            cfg.impl_b = tokens[3];
            try {
                cfg.num_ops = std::stoul(tokens[4]);
                cfg.iterations = std::stoul(tokens[5]);
                cfg.seed = std::stoull(tokens[6]);
            } catch (...) {
                std::cerr << "Usage: os_cli adversary allocator <implA> <implB> <num_ops> <iters> "
                             "<seed> [--total-mem M] [--restarts R] [--out file.json]\n";
                return 2;
            }
            cfg.total_memory = 1024;
            cfg.restarts = 5;
            cfg.objective = adversary::AllocatorObjective::ExternalFragmentation;

            std::string out_file = "";
            std::string out_file_b = "";
            for (size_t i = 7; i < tokens.size(); ++i) {
                if (tokens[i] == "--restarts" && i + 1 < tokens.size()) {
                    try {
                        cfg.restarts = std::stoul(tokens[i + 1]);
                    } catch (...) {
                        return 2;
                    }
                    i++;
                } else if (tokens[i] == "--total-mem" && i + 1 < tokens.size()) {
                    try {
                        cfg.total_memory = std::stoul(tokens[i + 1]);
                    } catch (...) {
                        return 2;
                    }
                    i++;
                } else if (tokens[i] == "--out" && i + 1 < tokens.size()) {
                    out_file = tokens[i + 1];
                    i++;
                } else if (tokens[i] == "--out-b" && i + 1 < tokens.size()) {
                    out_file_b = tokens[i + 1];
                    i++;
                } else {
                    std::cerr
                        << "Usage: os_cli adversary allocator <implA> <implB> <num_ops> <iters> "
                           "<seed> [--total-mem M] [--restarts R] [--out file.json]\n";
                    return 2;
                }
            }

            auto res = adversary::find_adversarial_allocator(cfg);

            size_t unusable_a = res.stats_a.internal_waste +
                                (res.stats_a.free_total > res.stats_a.largest_free_block
                                     ? res.stats_a.free_total - res.stats_a.largest_free_block
                                     : 0);
            size_t unusable_b = res.stats_b.internal_waste +
                                (res.stats_b.free_total > res.stats_b.largest_free_block
                                     ? res.stats_b.free_total - res.stats_b.largest_free_block
                                     : 0);

            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Component", "allocator"},
                {"Objective",
                 "External Fragmentation Gap (" + cfg.impl_a + " vs " + cfg.impl_b + ")"},
                {"Implementation A", cfg.impl_a},
                {"Implementation B", cfg.impl_b},
                {"Best Input Found", res.format_input()},
                {"Score A (Ext Frag)", std::to_string(res.score_a * 100.0) + "%"},
                {"Score B (Ext Frag)", std::to_string(res.score_b * 100.0) + "%"},
                {"Objective Value (Gap)", std::to_string(res.objective_value * 100.0) + "%"},
                {"Internal Waste A", std::to_string(res.stats_a.internal_waste) + " bytes"},
                {"Internal Waste B", std::to_string(res.stats_b.internal_waste) + " bytes"},
                {"Total Unusable Memory A", std::to_string(unusable_a) + " bytes"},
                {"Total Unusable Memory B", std::to_string(unusable_b) + " bytes"},
                {"Evaluations", std::to_string(res.evaluations)},
                {"Seed", std::to_string(res.seed)}};
            cli::print_table(headers, rows);

            if (!out_file.empty()) {
                try {
                    res.export_trace_to_file(out_file, "a");
                    std::cout << "Successfully exported trace JSON A to " << out_file << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON A: " << e.what() << "\n";
                }
            }
            if (!out_file_b.empty()) {
                try {
                    res.export_trace_to_file(out_file_b, "b");
                    std::cout << "Successfully exported trace JSON B to " << out_file_b << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON B: " << e.what() << "\n";
                }
            }
            return 0;
        } else if (comp == "scheduler") {
            if (tokens.size() < 7) {
                std::cerr << "Usage: os_cli adversary scheduler <implA> <implB> <num_procs> "
                             "<iters> <seed> [--restarts R] [--out file.json]\n";
                return 2;
            }
            adversary::SchedulerAdversaryConfig cfg;
            cfg.impl_a = tokens[2];
            cfg.impl_b = tokens[3];
            try {
                cfg.num_processes = std::stoul(tokens[4]);
                cfg.iterations = std::stoul(tokens[5]);
                cfg.seed = std::stoull(tokens[6]);
            } catch (...) {
                std::cerr << "Usage: os_cli adversary scheduler <implA> <implB> <num_procs> "
                             "<iters> <seed> [--restarts R] [--out file.json]\n";
                return 2;
            }
            cfg.restarts = 5;
            cfg.objective = adversary::SchedulerObjective::AvgWaitGap;

            std::string out_file = "";
            std::string out_file_b = "";
            for (size_t i = 7; i < tokens.size(); ++i) {
                if (tokens[i] == "--restarts" && i + 1 < tokens.size()) {
                    try {
                        cfg.restarts = std::stoul(tokens[i + 1]);
                    } catch (...) {
                        return 2;
                    }
                    i++;
                } else if (tokens[i] == "--out" && i + 1 < tokens.size()) {
                    out_file = tokens[i + 1];
                    i++;
                } else if (tokens[i] == "--out-b" && i + 1 < tokens.size()) {
                    out_file_b = tokens[i + 1];
                    i++;
                } else {
                    std::cerr << "Usage: os_cli adversary scheduler <implA> <implB> <num_procs> "
                                 "<iters> <seed> [--restarts R] [--out file.json]\n";
                    return 2;
                }
            }

            auto res = adversary::find_adversarial_scheduler(cfg);

            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Component", "scheduler"},
                {"Comparison Type",
                 "Policy Comparison (Preemptive SRTF vs Non-preemptive SJF vs Round Robin)"},
                {"Objective",
                 "Average Waiting Time Gap (" + cfg.impl_a + " vs " + cfg.impl_b + ")"},
                {"Implementation A", cfg.impl_a},
                {"Implementation B", cfg.impl_b},
                {"Best Input Found", res.format_input()},
                {"Score A (Avg Wait)", std::to_string(res.score_a) + " ticks"},
                {"Score B (Avg Wait)", std::to_string(res.score_b) + " ticks"},
                {"Objective Value (Gap)", std::to_string(res.objective_value) + " ticks"},
                {"Evaluations", std::to_string(res.evaluations)},
                {"Seed", std::to_string(res.seed)}};
            cli::print_table(headers, rows);

            if (!out_file.empty()) {
                try {
                    res.export_trace_to_file(out_file, "a");
                    std::cout << "Successfully exported trace JSON A to " << out_file << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON A: " << e.what() << "\n";
                }
            }
            if (!out_file_b.empty()) {
                try {
                    res.export_trace_to_file(out_file_b, "b");
                    std::cout << "Successfully exported trace JSON B to " << out_file_b << "\n";
                } catch (const std::exception& e) {
                    std::cout << "Failed to export trace JSON B: " << e.what() << "\n";
                }
            }
            return 0;
        } else {
            std::cerr << "Usage: os_cli adversary [paging|allocator|scheduler|belady-eval] "
                         "[options...]\n";
            return 2;
        }
    }

    void print_recommendation(const analysis::Recommendation& rec) {
        std::vector<std::string> headers = {"Field", "Value"};
        std::vector<std::vector<std::string>> rows = {
            {"Component", rec.component},
            {"Recommended Implementation", rec.recommended_implementation},
            {"Confidence", std::to_string(static_cast<int>(rec.confidence * 100)) + "%"},
            {"Transparent Reasoning", rec.reasoning}};
        cli::print_table(headers, rows);
    }

    int cmd_mrc(const std::vector<std::string>& tokens) {
        std::string workload = "locality_heavy";
        uint64_t seed = 42ULL;
        int num_pages = 50;
        size_t length = 10000;
        size_t max_frames = 32;

        std::vector<std::string> pos_args;
        for (size_t i = 1; i < tokens.size(); ++i) {
            const auto& t = tokens[i];
            if (t == "--workload" && i + 1 < tokens.size()) {
                workload = tokens[++i];
            } else if (t == "--seed" && i + 1 < tokens.size()) {
                try {
                    seed = std::stoull(tokens[++i]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            } else if (t == "--pages" && i + 1 < tokens.size()) {
                try {
                    num_pages = std::stoi(tokens[++i]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            } else if (t == "--length" && i + 1 < tokens.size()) {
                try {
                    length = std::stoul(tokens[++i]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            } else if (t == "--frames" && i + 1 < tokens.size()) {
                try {
                    max_frames = std::stoul(tokens[++i]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            } else if (!t.empty() && t[0] == '-') {
                std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                return 2;
            } else {
                pos_args.push_back(t);
            }
        }

        if (!pos_args.empty()) {
            workload = pos_args[0];
            if (pos_args.size() > 1) {
                try {
                    seed = std::stoull(pos_args[1]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            }
            if (pos_args.size() > 2) {
                try {
                    num_pages = std::stoi(pos_args[2]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            }
            if (pos_args.size() > 3) {
                try {
                    length = std::stoul(pos_args[3]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            }
            if (pos_args.size() > 4) {
                try {
                    max_frames = std::stoul(pos_args[4]);
                } catch (...) {
                    std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                    return 2;
                }
            }
            if (pos_args.size() > 5) {
                std::cerr << "Usage: os_cli mrc [workload] [seed] [pages] [len] [F]\n";
                return 2;
            }
        }

        std::vector<int> ref_string;
        if (workload == "uniform_random") {
            ref_string = workloads::generate_uniform_random(length, num_pages, seed);
        } else if (workload == "locality_heavy") {
            ref_string = workloads::generate_locality_heavy(length, num_pages, seed, 0.8, 0.2);
        } else if (workload == "sequential_loops") {
            ref_string = workloads::generate_sequential_loops(length, num_pages, seed);
        } else if (workload == "working_set_shift") {
            ref_string = workloads::generate_working_set_shift(length, num_pages, 20, 1000, seed);
        } else {
            std::cerr << "Usage: os_cli mrc "
                         "[uniform_random|locality_heavy|sequential_loops|working_set_shift] "
                         "[seed] [pages] [len] [F]\n";
            return 2;
        }

        auto feat = analysis::extract_paging_features(ref_string);
        auto mrc = analysis::compute_mattson_mrc(ref_string, max_frames);

        std::cout << "\n[Mattson Stack Algorithm: Workload Features]\n";
        std::vector<std::string> feat_hdr = {"Feature", "Value"};
        std::vector<std::vector<std::string>> feat_rows = {
            {"Workload", workload},
            {"Total Accesses", std::to_string(feat.total_accesses)},
            {"Distinct Pages", std::to_string(feat.distinct_pages)},
            {"Working Set Size", std::to_string(feat.working_set_size)},
            {"Reuse Distance Median", std::to_string(feat.reuse_distance_median)},
            {"Fraction Distance <= 8", std::to_string(feat.fraction_distance_le_8 * 100.0) + "%"},
            {"Scan Fraction", std::to_string(feat.scan_fraction * 100.0) + "%"},
            {"Cold Miss Fraction", std::to_string(feat.cold_miss_fraction * 100.0) + "%"}};
        cli::print_table(feat_hdr, feat_rows);

        std::cout << "\n[Miss-Ratio Curve (LRU Stack Distance Single Pass)]\n";
        std::vector<std::string> mrc_hdr = {"Frames", "Miss Ratio", "Hit Ratio"};
        std::vector<std::vector<std::string>> mrc_rows;
        for (size_t f = 1; f <= max_frames; ++f) {
            std::ostringstream ss_m, ss_h;
            ss_m << std::fixed << std::setprecision(4) << mrc.miss_ratio(f);
            ss_h << std::fixed << std::setprecision(4) << mrc.hit_ratio(f);
            mrc_rows.push_back({std::to_string(f), ss_m.str(), ss_h.str()});
        }
        cli::print_table(mrc_hdr, mrc_rows);
        return 0;
    }

    int cmd_recommend(const std::vector<std::string>& tokens) {
        std::string target = (tokens.size() > 1) ? tokens[1] : "all";
        if (target == "all" || target == "evaluate") {
            std::cout << "\nRunning Workload Recommender evaluation across held-out seeds "
                         "[2001..2005]...\n";
            auto report = analysis::evaluate_recommender();
            std::cout << report.format_summary() << "\n";
            return 0;
        }

        if (target == "paging") {
            std::string w_name = (tokens.size() > 2) ? tokens[2] : "locality_heavy";
            uint64_t seed = 42ULL;
            size_t frames = 16;
            if (tokens.size() > 3) {
                try {
                    seed = std::stoull(tokens[3]);
                } catch (...) {
                    return 2;
                }
            }
            if (tokens.size() > 4) {
                try {
                    frames = std::stoul(tokens[4]);
                } catch (...) {
                    return 2;
                }
            }
            auto ref = workloads::generate_locality_heavy(5000, 50, seed);
            if (w_name == "uniform_random")
                ref = workloads::generate_uniform_random(5000, 50, seed);
            else if (w_name == "sequential_loops")
                ref = workloads::generate_sequential_loops(5000, 30, seed);
            else if (w_name == "working_set_shift")
                ref = workloads::generate_working_set_shift(5000, 50, 15, 1000, seed);
            auto feat = analysis::extract_paging_features(ref);
            auto rec = analysis::recommend_paging(feat, frames);
            print_recommendation(rec);
            return 0;
        } else if (target == "scheduler") {
            std::string w_name = (tokens.size() > 2) ? tokens[2] : "many_short";
            uint64_t seed = 42ULL;
            if (tokens.size() > 3) {
                try {
                    seed = std::stoull(tokens[3]);
                } catch (...) {
                    return 2;
                }
            }
            auto procs = workloads::generate_many_short_jobs(100, seed);
            if (w_name == "few_long")
                procs = workloads::generate_few_long_jobs(100, seed);
            else if (w_name == "mixed")
                procs = workloads::generate_mixed_jobs(100, seed);
            else if (w_name == "burst_arrivals")
                procs = workloads::generate_burst_arrivals(100, seed);
            auto feat = analysis::extract_scheduler_features(procs);
            auto rec = analysis::recommend_scheduler(feat);
            print_recommendation(rec);
            return 0;
        } else if (target == "allocator") {
            std::string w_name = (tokens.size() > 2) ? tokens[2] : "random_alloc_free";
            uint64_t seed = 42ULL;
            if (tokens.size() > 3) {
                try {
                    seed = std::stoull(tokens[3]);
                } catch (...) {
                    return 2;
                }
            }
            auto steps = workloads::generate_random_alloc_free(400, 16, 256, seed);
            if (w_name == "many_small_then_large")
                steps = workloads::generate_many_small_then_large(100, 32, 1024, seed);
            else if (w_name == "steady_state_churn")
                steps = workloads::generate_steady_state_churn(400, 30, 32, 256, seed);
            else if (w_name == "worst_case_alternating")
                steps = workloads::generate_worst_case_alternating(100, 32, 64, seed);
            auto feat = analysis::extract_allocator_features(steps);
            auto rec = analysis::recommend_allocator(feat, 65536);
            print_recommendation(rec);
            return 0;
        } else if (target == "deadlock") {
            double density = 0.08;
            if (tokens.size() > 2) {
                try {
                    density = std::stod(tokens[2]);
                } catch (...) {
                    std::cerr
                        << "Usage: os_cli recommend [all|paging|scheduler|allocator|deadlock]\n";
                    return 2;
                }
            }
            analysis::DeadlockFeatures feat;
            feat.process_count = 20;
            feat.resource_count = 20;
            feat.edge_density = density;
            auto rec = analysis::recommend_deadlock(feat);
            print_recommendation(rec);
            return 0;
        } else {
            std::cerr << "Usage: os_cli recommend [all|paging|scheduler|allocator|deadlock]\n";
            return 2;
        }
    }

    void run() {
        print_banner();
        std::string line;
        while (true) {
            std::cout << "os-ds-lab> ";
            if (!std::getline(std::cin, line)) {
                break;
            }
            auto tokens = cli::tokenize(line);
            if (tokens.empty()) continue;

            const std::string& cmd = tokens[0];
            if (cmd == "quit" || cmd == "exit") {
                std::cout << "Exiting os-ds-lab shell. Goodbye!\n";
                break;
            } else if (cmd == "help") {
                cmd_help();
            } else if (cmd == "components") {
                cmd_components();
            } else if (cmd == "use") {
                cmd_use(tokens);
            } else if (cmd == "run") {
                cmd_run(tokens);
            } else if (cmd == "compare") {
                cmd_compare(tokens);
            } else if (cmd == "simulate") {
                cmd_simulate(tokens);
            } else if (cmd == "deadlock-demo") {
                cmd_deadlock_demo();
            } else if (cmd == "export") {
                cmd_export(tokens);
            } else if (cmd == "trace") {
                cmd_trace(tokens);
            } else if (cmd == "trace-all") {
                cmd_trace_all(tokens);
            } else if (cmd == "adversary") {
                cmd_adversary(tokens);
            } else if (cmd == "mrc") {
                cmd_mrc(tokens);
            } else if (cmd == "recommend") {
                cmd_recommend(tokens);
            } else {
                std::cout << "Unknown command: '" << cmd
                          << "'. Type 'help' for available commands.\n";
            }
        }
    }

   private:
    void print_banner() {
        std::cout << "=================================================================\n";
        std::cout << "    os-ds-lab: Operating System Data Structure Laboratory CLI    \n";
        std::cout << "=================================================================\n";
        std::cout << "Active implementations: [sched: " << active_sched_
                  << ", alloc: " << active_alloc_ << ", paging: " << active_paging_
                  << ", deadlock: " << active_deadlock_ << "]\n";
        std::cout << "Type 'help' to inspect available commands.\n\n";
    }

    void cmd_help() {
        std::vector<std::string> headers = {"Command", "Description"};
        std::vector<std::vector<std::string>> rows = {
            {"help", "Display available commands and syntax"},
            {"components", "List all OS components and available implementations"},
            {"use <comp> <impl>", "Select active implementation for a component"},
            {"run <comp> <workload> [p]",
             "Run workload on the active implementation and show table"},
            {"compare <comp> <workload>", "Run workload against ALL implementations side by side"},
            {"simulate [seed]", "Run integrated multi-component simulation tick-by-tick"},
            {"deadlock-demo", "Step-by-step Dining Philosophers deadlock & resolution demo"},
            {"export <file.csv>", "Export last simulation / comparison metrics to CSV"},
            {"trace <comp> <impl> <wkl> <seed> <out.json>",
             "Export step-by-step JSON execution trace"},
            {"trace-all <out_dir>", "Export demo JSON execution traces across all subsystems"},
            {"adversary <comp> ...", "Search for adversarial workloads maximizing differences"},
            {"mrc [wkl] [seed] [K] [N] [F]",
             "Compute Mattson LRU Miss-Ratio Curve & workload features"},
            {"recommend [component]",
             "Run transparent rule-based workload recommender (or held-out eval)"},
            {"quit / exit", "Terminate the interactive shell"}};
        cli::print_table(headers, rows);
    }

    void cmd_components() {
        std::vector<std::string> headers = {"Component", "Available Implementations",
                                            "Currently Active"};
        std::vector<std::vector<std::string>> rows = {
            {"scheduler", "heap, sorted_list, avl, round_robin", active_sched_},
            {"allocator", "freelist_firstfit, freelist_bestfit, freelist_worstfit, buddy, bitmap",
             active_alloc_},
            {"paging", "fifo, lru, clock, optimal", active_paging_},
            {"deadlock", "adj_list, adj_matrix", active_deadlock_}};
        cli::print_table(headers, rows);
    }

    void cmd_use(const std::vector<std::string>& tokens) {
        if (tokens.size() < 3) {
            std::cout << "Usage: use <component> <implementation>\n";
            std::cout << "Type 'components' to inspect valid options.\n";
            return;
        }
        std::string comp = tokens[1];
        std::string impl = tokens[2];

        if (comp == "scheduler") {
            if (impl == "heap" || impl == "sorted_list" || impl == "avl" || impl == "round_robin") {
                active_sched_ = impl;
                std::cout << "Active scheduler set to: " << impl << "\n";
            } else {
                std::cout << "Invalid scheduler implementation: " << impl << "\n";
            }
        } else if (comp == "allocator") {
            if (impl == "freelist_firstfit" || impl == "freelist_bestfit" ||
                impl == "freelist_worstfit" || impl == "buddy" || impl == "bitmap") {
                active_alloc_ = impl;
                std::cout << "Active allocator set to: " << impl << "\n";
            } else {
                std::cout << "Invalid allocator implementation: " << impl << "\n";
            }
        } else if (comp == "paging") {
            if (impl == "fifo" || impl == "lru" || impl == "clock" || impl == "optimal") {
                active_paging_ = impl;
                std::cout << "Active paging policy set to: " << impl << "\n";
            } else {
                std::cout << "Invalid paging implementation: " << impl << "\n";
            }
        } else if (comp == "deadlock") {
            if (impl == "adj_list" || impl == "adj_matrix") {
                active_deadlock_ = impl;
                std::cout << "Active deadlock detector set to: " << impl << "\n";
            } else {
                std::cout << "Invalid deadlock implementation: " << impl << "\n";
            }
        } else {
            std::cout << "Unknown component: " << comp << "\n";
        }
    }

    void cmd_run(const std::vector<std::string>& tokens) {
        if (tokens.size() < 3) {
            std::cout << "Usage: run <component> <workload> [param]\n";
            return;
        }
        std::string comp = tokens[1];
        std::string workload = tokens[2];

        if (comp == "paging") {
            size_t frames = (tokens.size() >= 4) ? std::stoul(tokens[3]) : 16;
            auto ref = workloads::generate_locality_heavy(10000, 50, 42ULL);
            std::unique_ptr<IPageReplacer> replacer;
            if (active_paging_ == "fifo")
                replacer = std::make_unique<FifoReplacer>(frames);
            else if (active_paging_ == "clock")
                replacer = std::make_unique<ClockReplacer>(frames);
            else if (active_paging_ == "optimal")
                replacer = std::make_unique<OptimalReplacer>(frames, ref);
            else
                replacer = std::make_unique<LruReplacer>(frames);

            auto m = run_paging_simulation(*replacer, ref);
            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", replacer->name()},
                {"Frames Capacity", std::to_string(frames)},
                {"Total Accesses", std::to_string(ref.size())},
                {"Page Hits", std::to_string(m.hits)},
                {"Page Faults", std::to_string(m.faults)},
                {"Hit Ratio", std::to_string(m.hit_ratio * 100.0) + "%"},
                {"Latency (ns/access)", std::to_string(m.ns_per_access)}};
            cli::print_table(headers, rows);
        } else if (comp == "scheduler") {
            size_t n = (tokens.size() >= 4) ? std::stoul(tokens[3]) : 100;
            auto procs = workloads::generate_many_short_jobs(n, 42ULL);
            std::unique_ptr<IScheduler> sched;
            if (active_sched_ == "sorted_list")
                sched = std::make_unique<SortedListScheduler>();
            else if (active_sched_ == "avl")
                sched = std::make_unique<AvlScheduler>();
            else if (active_sched_ == "round_robin")
                sched = std::make_unique<RoundRobinScheduler>();
            else
                sched = std::make_unique<HeapScheduler>();

            auto m = run_scheduler_simulation(*sched, procs, SimulationMode::PreemptiveSRTF);
            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", sched->name()},
                {"Processes (N)", std::to_string(n)},
                {"Avg Waiting Time", std::to_string(m.avg_waiting_time)},
                {"Avg Turnaround Time", std::to_string(m.avg_turnaround_time)},
                {"Avg Response Time", std::to_string(m.avg_response_time)},
                {"Context Switches", std::to_string(m.context_switches)},
                {"Total Simulated Time", std::to_string(m.total_simulated_time)}};
            cli::print_table(headers, rows);
        } else if (comp == "allocator") {
            size_t reqs = (tokens.size() >= 4) ? std::stoul(tokens[3]) : 2000;
            auto steps = workloads::generate_steady_state_churn(reqs, 50, 32, 512, 42ULL);
            std::unique_ptr<IAllocator> alloc;
            if (active_alloc_ == "freelist_firstfit")
                alloc =
                    std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::FirstFit);
            else if (active_alloc_ == "freelist_bestfit")
                alloc = std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::BestFit);
            else if (active_alloc_ == "freelist_worstfit")
                alloc =
                    std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::WorstFit);
            else if (active_alloc_ == "bitmap")
                alloc = std::make_unique<BitmapAllocator>(1024 * 1024, 64);
            else
                alloc = std::make_unique<BuddyAllocator>(1024 * 1024, 16);

            for (const auto& s : steps) {
                if (s.action == workloads::AllocAction::Allocate) alloc->allocate(s.size);
            }
            AllocStats st = alloc->stats();
            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", alloc->name()},
                {"Total Simulated RAM", std::to_string(st.total) + " B"},
                {"Memory In Use", std::to_string(st.used) + " B"},
                {"Free Total", std::to_string(st.free_total) + " B"},
                {"Largest Free Block", std::to_string(st.largest_free_block) + " B"},
                {"Internal Waste", std::to_string(st.internal_waste) + " B"},
                {"External Fragmentation", std::to_string(st.external_fragmentation * 100.0) + "%"},
                {"Failed Allocations", std::to_string(st.failed_allocs)}};
            cli::print_table(headers, rows);
        } else if (comp == "deadlock") {
            int nodes = (tokens.size() >= 4) ? std::stoi(tokens[3]) : 20;
            std::unique_ptr<IDeadlockDetector> det;
            if (active_deadlock_ == "adj_matrix")
                det = std::make_unique<AdjMatrixDetector>();
            else
                det = std::make_unique<AdjListDetector>();

            workloads::build_dining_philosophers(*det, nodes, true);
            Timer t;
            auto cycle = det->detect();
            uint64_t ns = t.elapsed_ns();

            std::string cycle_str;
            for (size_t i = 0; i < cycle.size(); ++i) {
                if (i > 0) cycle_str += ", ";
                cycle_str += "P" + std::to_string(cycle[i]);
            }

            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", det->name()},
                {"Graph Nodes", std::to_string(nodes)},
                {"Deadlock Detected?", cycle.empty() ? "No" : "Yes (Cycle Found)"},
                {"Deadlocked PIDs", cycle_str},
                {"Detection Latency", std::to_string(ns) + " ns"}};
            cli::print_table(headers, rows);
        } else {
            std::cout << "Unknown component: " << comp << "\n";
        }
    }

    void cmd_compare(const std::vector<std::string>& tokens) {
        if (tokens.size() < 2) {
            std::cout << "Usage: compare <component> [workload]\n";
            return;
        }
        std::string comp = tokens[1];

        if (comp == "paging") {
            const size_t frames = 16;
            auto ref = workloads::generate_locality_heavy(20000, 50, 42ULL);

            FifoReplacer fifo(frames);
            LruReplacer lru(frames);
            ClockReplacer clock(frames);
            OptimalReplacer opt(frames, ref);

            auto m_fifo = run_paging_simulation(fifo, ref);
            auto m_lru = run_paging_simulation(lru, ref);
            auto m_clock = run_paging_simulation(clock, ref);
            auto m_opt = run_paging_simulation(opt, ref);

            std::vector<std::string> headers = {"Metric", "FIFO", "LRU", "Clock", "Optimal"};
            std::vector<std::vector<std::string>> rows = {
                {"Frames Capacity", "16", "16", "16", "16"},
                {"Page Hits", std::to_string(m_fifo.hits), std::to_string(m_lru.hits),
                 std::to_string(m_clock.hits), std::to_string(m_opt.hits)},
                {"Page Faults", std::to_string(m_fifo.faults), std::to_string(m_lru.faults),
                 std::to_string(m_clock.faults), std::to_string(m_opt.faults)},
                {"Hit Ratio", std::to_string(m_fifo.hit_ratio * 100.0) + "%",
                 std::to_string(m_lru.hit_ratio * 100.0) + "%",
                 std::to_string(m_clock.hit_ratio * 100.0) + "%",
                 std::to_string(m_opt.hit_ratio * 100.0) + "%"},
                {"Latency (ns/op)", std::to_string(m_fifo.ns_per_access),
                 std::to_string(m_lru.ns_per_access), std::to_string(m_clock.ns_per_access),
                 std::to_string(m_opt.ns_per_access)}};
            cli::print_table(headers, rows);
        } else if (comp == "scheduler") {
            size_t n = 500;
            auto procs = workloads::generate_many_short_jobs(n, 42ULL);

            HeapScheduler heap;
            SortedListScheduler list;
            AvlScheduler avl;

            auto m_h = run_scheduler_simulation(heap, procs, SimulationMode::PreemptiveSRTF);
            auto m_l = run_scheduler_simulation(list, procs, SimulationMode::PreemptiveSRTF);
            auto m_a = run_scheduler_simulation(avl, procs, SimulationMode::PreemptiveSRTF);

            std::vector<std::string> headers = {"Metric", "HeapScheduler", "SortedListScheduler",
                                                "AvlScheduler"};
            std::vector<std::vector<std::string>> rows = {
                {"Processes (N)", std::to_string(n), std::to_string(n), std::to_string(n)},
                {"Avg Waiting Time", std::to_string(m_h.avg_waiting_time),
                 std::to_string(m_l.avg_waiting_time), std::to_string(m_a.avg_waiting_time)},
                {"Avg Turnaround", std::to_string(m_h.avg_turnaround_time),
                 std::to_string(m_l.avg_turnaround_time), std::to_string(m_a.avg_turnaround_time)},
                {"Avg Response", std::to_string(m_h.avg_response_time),
                 std::to_string(m_l.avg_response_time), std::to_string(m_a.avg_response_time)},
                {"Context Switches", std::to_string(m_h.context_switches),
                 std::to_string(m_l.context_switches), std::to_string(m_a.context_switches)},
                {"Makespan (Ticks)", std::to_string(m_h.total_simulated_time),
                 std::to_string(m_l.total_simulated_time),
                 std::to_string(m_a.total_simulated_time)}};
            cli::print_table(headers, rows);
        } else if (comp == "allocator") {
            size_t ram = 1024 * 1024;
            auto steps = workloads::generate_steady_state_churn(3000, 50, 32, 512, 42ULL);

            FreeListAllocator ff(ram, FreeListStrategy::FirstFit);
            FreeListAllocator bf(ram, FreeListStrategy::BestFit);
            BuddyAllocator ba(ram, 16);
            BitmapAllocator bm(ram, 64);

            for (const auto& s : steps) {
                if (s.action == workloads::AllocAction::Allocate) {
                    ff.allocate(s.size);
                    bf.allocate(s.size);
                    ba.allocate(s.size);
                    bm.allocate(s.size);
                }
            }

            auto st_ff = ff.stats();
            auto st_bf = bf.stats();
            auto st_ba = ba.stats();
            auto st_bm = bm.stats();

            std::vector<std::string> headers = {"Metric", "FirstFit", "BestFit", "Buddy", "Bitmap"};
            std::vector<std::vector<std::string>> rows = {
                {"Used (Bytes)", std::to_string(st_ff.used), std::to_string(st_bf.used),
                 std::to_string(st_ba.used), std::to_string(st_bm.used)},
                {"Free Total (Bytes)", std::to_string(st_ff.free_total),
                 std::to_string(st_bf.free_total), std::to_string(st_ba.free_total),
                 std::to_string(st_bm.free_total)},
                {"Internal Waste (Bytes)", std::to_string(st_ff.internal_waste),
                 std::to_string(st_bf.internal_waste), std::to_string(st_ba.internal_waste),
                 std::to_string(st_bm.internal_waste)},
                {"Ext. Fragmentation", std::to_string(st_ff.external_fragmentation * 100.0) + "%",
                 std::to_string(st_bf.external_fragmentation * 100.0) + "%",
                 std::to_string(st_ba.external_fragmentation * 100.0) + "%",
                 std::to_string(st_bm.external_fragmentation * 100.0) + "%"}};
            cli::print_table(headers, rows);
        } else if (comp == "deadlock") {
            AdjListDetector l_det;
            AdjMatrixDetector m_det;
            workloads::build_random_graph(l_det, 50, 50, 0.1, 42ULL);
            workloads::build_random_graph(m_det, 50, 50, 0.1, 42ULL);

            Timer t_l;
            auto c_l = l_det.detect();
            uint64_t ns_l = t_l.elapsed_ns();

            Timer t_m;
            auto c_m = m_det.detect();
            uint64_t ns_m = t_m.elapsed_ns();

            std::vector<std::string> headers = {"Metric", "AdjListDetector", "AdjMatrixDetector"};
            std::vector<std::vector<std::string>> rows = {
                {"Deadlock Detected?", c_l.empty() ? "No" : "Yes", c_m.empty() ? "No" : "Yes"},
                {"PIDs in Cycle", std::to_string(c_l.size()), std::to_string(c_m.size())},
                {"Detection Latency (ns)", std::to_string(ns_l), std::to_string(ns_m)},
                {"Memory Footprint (Bytes)", std::to_string(l_det.memory_bytes()),
                 std::to_string(m_det.memory_bytes())}};
            cli::print_table(headers, rows);
        } else {
            std::cout << "Unknown component: " << comp << "\n";
        }
    }

    void cmd_simulate(const std::vector<std::string>& tokens) {
        uint64_t seed =
            (tokens.size() >= 2) ? std::strtoull(tokens[1].c_str(), nullptr, 10) : 42ULL;
        std::cout << "\nExecuting Integrated OS Simulation (Seed=" << seed << ") ...\n";

        std::unique_ptr<IScheduler> sched;
        if (active_sched_ == "sorted_list")
            sched = std::make_unique<SortedListScheduler>();
        else if (active_sched_ == "avl")
            sched = std::make_unique<AvlScheduler>();
        else if (active_sched_ == "round_robin")
            sched = std::make_unique<RoundRobinScheduler>();
        else
            sched = std::make_unique<HeapScheduler>();

        std::unique_ptr<IAllocator> alloc;
        if (active_alloc_ == "freelist_firstfit")
            alloc = std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::FirstFit);
        else if (active_alloc_ == "freelist_bestfit")
            alloc = std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::BestFit);
        else if (active_alloc_ == "freelist_worstfit")
            alloc = std::make_unique<FreeListAllocator>(1024 * 1024, FreeListStrategy::WorstFit);
        else if (active_alloc_ == "bitmap")
            alloc = std::make_unique<BitmapAllocator>(1024 * 1024, 64);
        else
            alloc = std::make_unique<BuddyAllocator>(1024 * 1024, 16);

        std::unique_ptr<IPageReplacer> replacer;
        if (active_paging_ == "fifo")
            replacer = std::make_unique<FifoReplacer>(8);
        else if (active_paging_ == "clock")
            replacer = std::make_unique<ClockReplacer>(8);
        else
            replacer = std::make_unique<LruReplacer>(8);

        std::unique_ptr<IDeadlockDetector> detector;
        if (active_deadlock_ == "adj_matrix")
            detector = std::make_unique<AdjMatrixDetector>();
        else
            detector = std::make_unique<AdjListDetector>();

        IntegratedConfig cfg;
        cfg.seed = seed;
        cfg.num_processes = 8;
        cfg.num_resources = 4;
        cfg.page_frames = 8;

        auto result = run_integrated_simulation(*sched, *alloc, *replacer, *detector, cfg);

        std::cout << "\n=== SIMULATION EVENT TIMELINE TRACE ===\n";
        for (const auto& ev : result.timeline) {
            std::cout << "  " << ev << "\n";
        }

        std::cout << "\n=== INTEGRATED SIMULATION FINAL METRICS ===\n";
        std::vector<std::string> headers = {"Subsystem", "Metric", "Value"};
        std::vector<std::vector<std::string>> rows = {
            {"Simulation", "Total Elapsed Ticks", std::to_string(result.total_ticks)},
            {"Simulation", "Processes Admitted", std::to_string(result.processes_admitted)},
            {"Simulation", "Processes Completed", std::to_string(result.processes_completed)},
            {"Simulation", "Deadlock Victims Terminated",
             std::to_string(result.processes_deadlock_killed)},
            {"Scheduler (" + sched->name() + ")", "Avg Waiting Time",
             std::to_string(result.sched_metrics.avg_waiting_time)},
            {"Scheduler (" + sched->name() + ")", "Avg Turnaround Time",
             std::to_string(result.sched_metrics.avg_turnaround_time)},
            {"Scheduler (" + sched->name() + ")", "Context Switches",
             std::to_string(result.sched_metrics.context_switches)},
            {"Allocator (" + alloc->name() + ")", "Final Used Memory",
             std::to_string(result.final_alloc_stats.used) + " Bytes"},
            {"Allocator (" + alloc->name() + ")", "Internal Waste",
             std::to_string(result.final_alloc_stats.internal_waste) + " Bytes"},
            {"Allocator (" + alloc->name() + ")", "External Fragmentation",
             std::to_string(result.final_alloc_stats.external_fragmentation * 100.0) + "%"},
            {"Paging (" + replacer->name() + ")", "Page Hits",
             std::to_string(result.paging_metrics.hits)},
            {"Paging (" + replacer->name() + ")", "Page Faults",
             std::to_string(result.paging_metrics.faults)},
            {"Paging (" + replacer->name() + ")", "Hit Ratio",
             std::to_string(result.paging_metrics.hit_ratio * 100.0) + "%"},
            {"Deadlock (" + detector->name() + ")", "Deadlocks Detected",
             std::to_string(result.deadlocks_detected)}};
        cli::print_table(headers, rows);
    }

    void cmd_deadlock_demo() {
        std::cout << "\n=== DINING PHILOSOPHERS DEADLOCK & RECOVERY DEMO ===\n";
        std::cout << "Simulating 5 philosophers competing for 5 shared forks...\n\n";

        AdjListDetector det;
        for (int i = 1; i <= 5; ++i) {
            det.add_process(i);
            det.add_resource(i);
        }

        std::cout << "[Step 1] Each philosopher picks up their left fork:\n";
        for (int i = 1; i <= 5; ++i) {
            det.add_assignment_edge(i, i);
            std::cout << "  Philosopher P" << i << " acquires Fork F" << i << "\n";
        }
        std::cout << "  Current deadlock check: "
                  << (det.detect().empty() ? "NO CYCLE" : "CYCLE DETECTED") << "\n\n";

        std::cout
            << "[Step 2] Each philosopher attempts to acquire their right fork (contended):\n";
        for (int i = 1; i <= 5; ++i) {
            int right = (i % 5) + 1;
            det.add_request_edge(i, right);
            std::cout << "  Philosopher P" << i << " waits for Fork F" << right << " (held by P"
                      << right << ")\n";
        }

        std::cout << "\n[Step 3] Running cycle detection algorithm...\n";
        auto cycle = det.detect();
        std::cout << "  CYCLE DETECTED! Involved PIDs: [";
        for (size_t i = 0; i < cycle.size(); ++i) {
            std::cout << "P" << cycle[i] << (i + 1 < cycle.size() ? ", " : "");
        }
        std::cout << "]\n";

        std::cout << "\n[Step 4] Deadlock Resolution by Victim Preemption:\n";
        Pid victim = cycle.back();  // Select lowest priority victim
        std::cout << "  Selected victim process: P" << victim << "\n";
        std::cout << "  Preempting P" << victim << "'s resources (Fork F" << victim
                  << ") and clearing request edge...\n";
        det.remove_edge_assignment(victim, victim);
        det.remove_edge_request(victim, (victim % 5) + 1);

        auto cycle_after = det.detect();
        std::cout << "  Post-resolution deadlock check: "
                  << (cycle_after.empty() ? "DEADLOCK RESOLVED! Graph is acyclic."
                                          : "Deadlock still present.")
                  << "\n\n";
    }

    void cmd_export(const std::vector<std::string>& tokens) {
        if (tokens.size() < 2) {
            std::cout << "Usage: export <filename.csv>\n";
            return;
        }
        std::string filename = tokens[1];
        try {
            CSVLogger logger(filename);
            logger.log("cli", "integrated", "demo_snapshot", 42ULL, 1, "config=default", "status",
                       1.0);
            std::cout << "Successfully exported snapshot metrics to " << filename << "\n";
        } catch (const std::exception& e) {
            std::cout << "Export error: " << e.what() << "\n";
        }
    }

    void cmd_trace(const std::vector<std::string>& tokens) {
        if (tokens.size() < 6) {
            std::cout << "Usage: trace <component> <implementation> <workload> <seed> <out.json> "
                         "[--max-steps N]\n";
            return;
        }
        trace::TraceConfig cfg;
        cfg.component = tokens[1];
        cfg.implementation = tokens[2];
        cfg.workload = tokens[3];
        try {
            cfg.seed = std::stoull(tokens[4]);
        } catch (...) {
            std::cout << "Error: invalid seed value '" << tokens[4] << "'\n";
            return;
        }
        std::string out_path = tokens[5];
        cfg.max_steps = 200;

        for (size_t i = 6; i < tokens.size(); ++i) {
            if (tokens[i] == "--max-steps" && i + 1 < tokens.size()) {
                cfg.max_steps = std::stoul(tokens[i + 1]);
                i++;
            }
        }

        try {
            trace::export_trace_to_file(cfg, out_path);
            std::cout << "Successfully exported trace [" << cfg.component << "/"
                      << cfg.implementation << "] to " << out_path << "\n";
        } catch (const std::exception& e) {
            std::cout << "Trace export error: " << e.what() << "\n";
        }
    }

    void cmd_trace_all(const std::vector<std::string>& tokens) {
        if (tokens.size() < 2) {
            std::cout << "Usage: trace-all <out_dir> [--max-steps N]\n";
            return;
        }
        std::string out_dir = tokens[1];
        size_t max_steps = 200;
        for (size_t i = 2; i < tokens.size(); ++i) {
            if (tokens[i] == "--max-steps" && i + 1 < tokens.size()) {
                max_steps = std::stoul(tokens[i + 1]);
                i++;
            }
        }

        try {
            auto files = trace::generate_all_demo_traces(out_dir, max_steps);
            std::cout << "Successfully generated " << files.size() << " demo traces in '" << out_dir
                      << "':\n";
            for (const auto& f : files) {
                std::cout << "  - " << f << "\n";
            }
        } catch (const std::exception& e) {
            std::cout << "trace-all error: " << e.what() << "\n";
        }
    }

    std::string active_sched_;
    std::string active_alloc_;
    std::string active_paging_;
    std::string active_deadlock_;
};

int main(int argc, char* argv[]) {
    if (argc > 1) {
        std::string mode = argv[1];
        if (mode == "--adversary" || mode == "adversary") {
            std::vector<std::string> tokens;
            tokens.push_back("adversary");
            for (int i = 2; i < argc; ++i) {
                tokens.push_back(argv[i]);
            }
            CLIRunner runner;
            return runner.cmd_adversary(tokens);
        } else if (mode == "--trace" || mode == "trace") {
            if (argc < 7) {
                std::cerr << "Usage: os_cli --trace <component> <implementation> <workload> <seed> "
                             "<out.json> [--max-steps N]\n";
                return 2;
            }
            trace::TraceConfig cfg;
            cfg.component = argv[2];
            cfg.implementation = argv[3];
            cfg.workload = argv[4];
            try {
                cfg.seed = std::stoull(argv[5]);
            } catch (...) {
                std::cerr << "Usage: os_cli --trace <component> <implementation> <workload> <seed> "
                             "<out.json> [--max-steps N]\n";
                return 2;
            }
            std::string out_path = argv[6];
            cfg.max_steps = 200;

            for (int i = 7; i < argc; ++i) {
                std::string arg = argv[i];
                if (arg == "--max-steps" && i + 1 < argc) {
                    try {
                        cfg.max_steps = std::stoul(argv[i + 1]);
                    } catch (...) {
                        std::cerr << "Usage: os_cli --trace <component> <implementation> "
                                     "<workload> <seed> <out.json> [--max-steps N]\n";
                        return 2;
                    }
                    i++;
                } else {
                    std::cerr << "Usage: os_cli --trace <component> <implementation> <workload> "
                                 "<seed> <out.json> [--max-steps N]\n";
                    return 2;
                }
            }

            try {
                trace::export_trace_to_file(cfg, out_path);
                std::cout << "Successfully exported trace to " << out_path << "\n";
                return 0;
            } catch (const std::exception& e) {
                std::cerr << "Trace export error: " << e.what() << "\n";
                return 2;
            }
        } else if (mode == "--trace-all" || mode == "trace-all") {
            if (argc < 3) {
                std::cerr << "Usage: os_cli --trace-all <out_dir> [--max-steps N]\n";
                return 2;
            }
            std::string out_dir = argv[2];
            size_t max_steps = 200;
            for (int i = 3; i < argc; ++i) {
                std::string arg = argv[i];
                if (arg == "--max-steps" && i + 1 < argc) {
                    try {
                        max_steps = std::stoul(argv[i + 1]);
                    } catch (...) {
                        std::cerr << "Usage: os_cli --trace-all <out_dir> [--max-steps N]\n";
                        return 2;
                    }
                    i++;
                } else {
                    std::cerr << "Usage: os_cli --trace-all <out_dir> [--max-steps N]\n";
                    return 2;
                }
            }

            try {
                auto files = trace::generate_all_demo_traces(out_dir, max_steps);
                std::cout << "Generated " << files.size() << " demo traces in " << out_dir << "\n";
                for (const auto& f : files) {
                    std::cout << "  - " << f << "\n";
                }
                return 0;
            } catch (const std::exception& e) {
                std::cerr << "Trace-all error: " << e.what() << "\n";
                return 2;
            }
        } else if (mode == "--mrc" || mode == "mrc") {
            std::vector<std::string> tokens;
            tokens.push_back("mrc");
            for (int i = 2; i < argc; ++i) {
                tokens.push_back(argv[i]);
            }
            CLIRunner runner;
            return runner.cmd_mrc(tokens);
        } else if (mode == "--recommend" || mode == "recommend") {
            std::vector<std::string> tokens;
            tokens.push_back("recommend");
            for (int i = 2; i < argc; ++i) {
                tokens.push_back(argv[i]);
            }
            CLIRunner runner;
            return runner.cmd_recommend(tokens);
        } else if (mode == "--bundle" || mode == "bundle") {
            std::string traces_dir = (argc > 2) ? argv[2] : "web/traces";
            std::string results_dir = (argc > 3) ? argv[3] : "results";
            std::string fonts_dir = (argc > 4) ? argv[4] : "web/fonts";
            std::string out_js = (argc > 5) ? argv[5] : "web/demo_bundle.js";
            try {
                trace::build_demo_bundle(traces_dir, results_dir, fonts_dir, out_js);
                return 0;
            } catch (const std::exception& e) {
                std::cerr << "Bundle error: " << e.what() << "\n";
                return 2;
            }
        } else if (mode == "--validate" || mode == "validate") {
            std::string traces_dir = (argc > 2) ? argv[2] : "web/traces";
            std::string bundle_path = (argc > 3) ? argv[3] : "web/demo_bundle.js";
            std::string web_dir = (argc > 4) ? argv[4] : "web";
            bool ok = trace::validate_demo_artifacts(traces_dir, bundle_path, web_dir);
            return ok ? 0 : 1;
        } else if (mode == "--help" || mode == "-h" || mode == "help") {
            std::cout << "Usage: os_cli "
                         "[--adversary|--trace|--trace-all|--bundle|--validate|--mrc|--recommend|"
                         "--help]\n";
            return 0;
        } else {
            std::cerr << "Usage: os_cli "
                         "[--adversary|--trace|--trace-all|--bundle|--validate|--mrc|--recommend|"
                         "--help]\n";
            return 2;
        }
    }

    CLIRunner runner;
    runner.run();
    return 0;
}
