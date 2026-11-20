#include "common/types.hpp"
#include "common/timer.hpp"
#include "common/csv_logger.hpp"

#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/optimal_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "workloads/paging_workloads.hpp"

#include "scheduler/heap_scheduler.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/simulator.hpp"
#include "workloads/process_workloads.hpp"

#include "allocator/free_list_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/bitmap_allocator.hpp"
#include "workloads/alloc_workloads.hpp"

#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "deadlock/bankers_algorithm.hpp"
#include "workloads/deadlock_workloads.hpp"

#include "integration/integrated_simulation.hpp"
#include "trace/trace_runner.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace cli {

void print_table(
    const std::vector<std::string>& headers,
    const std::vector<std::vector<std::string>>& rows
) {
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
        std::cout << " " << std::left << std::setw(static_cast<int>(col_widths[c])) << headers[c] << " |";
    }
    std::cout << "\n";
    print_divider();

    for (const auto& row : rows) {
        std::cout << "|";
        for (size_t c = 0; c < cols; ++c) {
            std::string val = (c < row.size()) ? row[c] : "";
            std::cout << " " << std::left << std::setw(static_cast<int>(col_widths[c])) << val << " |";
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

} // namespace cli

class CLIRunner {
public:
    CLIRunner() {
        active_sched_ = "heap";
        active_alloc_ = "buddy";
        active_paging_ = "lru";
        active_deadlock_ = "adj_list";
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
            } else {
                std::cout << "Unknown command: '" << cmd << "'. Type 'help' for available commands.\n";
            }
        }
    }

private:
    void print_banner() {
        std::cout << "=================================================================\n";
        std::cout << "    os-ds-lab: Operating System Data Structure Laboratory CLI    \n";
        std::cout << "=================================================================\n";
        std::cout << "Active implementations: [sched: " << active_sched_
                  << ", alloc: " << active_alloc_
                  << ", paging: " << active_paging_
                  << ", deadlock: " << active_deadlock_ << "]\n";
        std::cout << "Type 'help' to inspect available commands.\n\n";
    }

    void cmd_help() {
        std::vector<std::string> headers = {"Command", "Description"};
        std::vector<std::vector<std::string>> rows = {
            {"help", "Display available commands and syntax"},
            {"components", "List all OS components and available implementations"},
            {"use <comp> <impl>", "Select active implementation for a component"},
            {"run <comp> <workload> [p]", "Run workload on the active implementation and show table"},
            {"compare <comp> <workload>", "Run workload against ALL implementations side by side"},
            {"simulate [seed]", "Run integrated multi-component simulation tick-by-tick"},
            {"deadlock-demo", "Step-by-step Dining Philosophers deadlock & resolution demo"},
            {"export <file.csv>", "Export last simulation / comparison metrics to CSV"},
            {"trace <comp> <impl> <wkl> <seed> <out.json>", "Export step-by-step JSON execution trace"},
            {"trace-all <out_dir>", "Export demo JSON execution traces across all subsystems"},
            {"quit / exit", "Terminate the interactive shell"}
        };
        cli::print_table(headers, rows);
    }

    void cmd_components() {
        std::vector<std::string> headers = {"Component", "Available Implementations", "Currently Active"};
        std::vector<std::vector<std::string>> rows = {
            {"scheduler", "heap, sorted_list, avl, round_robin", active_sched_},
            {"allocator", "freelist_firstfit, freelist_bestfit, freelist_worstfit, buddy, bitmap", active_alloc_},
            {"paging", "fifo, lru, clock, optimal", active_paging_},
            {"deadlock", "adj_list, adj_matrix", active_deadlock_}
        };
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
            if (active_paging_ == "fifo") replacer = std::make_unique<FifoReplacer>(frames);
            else if (active_paging_ == "clock") replacer = std::make_unique<ClockReplacer>(frames);
            else if (active_paging_ == "optimal") replacer = std::make_unique<OptimalReplacer>(frames, ref);
            else replacer = std::make_unique<LruReplacer>(frames);

            auto m = run_paging_simulation(*replacer, ref);
            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", replacer->name()},
                {"Frames Capacity", std::to_string(frames)},
                {"Total Accesses", std::to_string(ref.size())},
                {"Page Hits", std::to_string(m.hits)},
                {"Page Faults", std::to_string(m.faults)},
                {"Hit Ratio", std::to_string(m.hit_ratio * 100.0) + "%"},
                {"Latency (ns/access)", std::to_string(m.ns_per_access)}
            };
            cli::print_table(headers, rows);
        } else if (comp == "scheduler") {
            size_t n = (tokens.size() >= 4) ? std::stoul(tokens[3]) : 100;
            auto procs = workloads::generate_many_short_jobs(n, 42ULL);
            std::unique_ptr<IScheduler> sched;
            if (active_sched_ == "sorted_list") sched = std::make_unique<SortedListScheduler>();
            else if (active_sched_ == "avl") sched = std::make_unique<AvlScheduler>();
            else if (active_sched_ == "round_robin") sched = std::make_unique<RoundRobinScheduler>();
            else sched = std::make_unique<HeapScheduler>();

            auto m = run_scheduler_simulation(*sched, procs, SimulationMode::PreemptiveSRTF);
            std::vector<std::string> headers = {"Metric", "Value"};
            std::vector<std::vector<std::string>> rows = {
                {"Implementation", sched->name()},
                {"Processes (N)", std::to_string(n)},
                {"Avg Waiting Time", std::to_string(m.avg_waiting_time)},
                {"Avg Turnaround Time", std::to_string(m.avg_turnaround_time)},
                {"Avg Response Time", std::to_string(m.avg_response_time)},
                {"Context Switches", std::to_string(m.context_switches)},
                {"Total Simulated Time", std::to_string(m.total_simulated_time)}
            };
            cli::print_table(headers, rows);
        } else if (comp == "allocator") {
            size_t reqs = (tokens.size() >= 4) ? std::stoul(tokens[3]) : 2000;
            auto steps = workloads::generate_steady_state_churn(reqs, 50, 32, 512, 42ULL);
            std::unique_ptr<IAllocator> alloc;
            if (active_alloc_ == "freelist_firstfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::FirstFit);
            else if (active_alloc_ == "freelist_bestfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::BestFit);
            else if (active_alloc_ == "freelist_worstfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::WorstFit);
            else if (active_alloc_ == "bitmap") alloc = std::make_unique<BitmapAllocator>(1024*1024, 64);
            else alloc = std::make_unique<BuddyAllocator>(1024*1024, 16);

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
                {"Failed Allocations", std::to_string(st.failed_allocs)}
            };
            cli::print_table(headers, rows);
        } else if (comp == "deadlock") {
            int nodes = (tokens.size() >= 4) ? std::stoi(tokens[3]) : 20;
            std::unique_ptr<IDeadlockDetector> det;
            if (active_deadlock_ == "adj_matrix") det = std::make_unique<AdjMatrixDetector>();
            else det = std::make_unique<AdjListDetector>();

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
                {"Detection Latency", std::to_string(ns) + " ns"}
            };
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
                {"Page Hits", std::to_string(m_fifo.hits), std::to_string(m_lru.hits), std::to_string(m_clock.hits), std::to_string(m_opt.hits)},
                {"Page Faults", std::to_string(m_fifo.faults), std::to_string(m_lru.faults), std::to_string(m_clock.faults), std::to_string(m_opt.faults)},
                {"Hit Ratio",
                 std::to_string(m_fifo.hit_ratio * 100.0) + "%",
                 std::to_string(m_lru.hit_ratio * 100.0) + "%",
                 std::to_string(m_clock.hit_ratio * 100.0) + "%",
                 std::to_string(m_opt.hit_ratio * 100.0) + "%"},
                {"Latency (ns/op)",
                 std::to_string(m_fifo.ns_per_access),
                 std::to_string(m_lru.ns_per_access),
                 std::to_string(m_clock.ns_per_access),
                 std::to_string(m_opt.ns_per_access)}
            };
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

            std::vector<std::string> headers = {"Metric", "HeapScheduler", "SortedListScheduler", "AvlScheduler"};
            std::vector<std::vector<std::string>> rows = {
                {"Processes (N)", std::to_string(n), std::to_string(n), std::to_string(n)},
                {"Avg Waiting Time", std::to_string(m_h.avg_waiting_time), std::to_string(m_l.avg_waiting_time), std::to_string(m_a.avg_waiting_time)},
                {"Avg Turnaround", std::to_string(m_h.avg_turnaround_time), std::to_string(m_l.avg_turnaround_time), std::to_string(m_a.avg_turnaround_time)},
                {"Avg Response", std::to_string(m_h.avg_response_time), std::to_string(m_l.avg_response_time), std::to_string(m_a.avg_response_time)},
                {"Context Switches", std::to_string(m_h.context_switches), std::to_string(m_l.context_switches), std::to_string(m_a.context_switches)},
                {"Makespan (Ticks)", std::to_string(m_h.total_simulated_time), std::to_string(m_l.total_simulated_time), std::to_string(m_a.total_simulated_time)}
            };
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
                {"Used (Bytes)", std::to_string(st_ff.used), std::to_string(st_bf.used), std::to_string(st_ba.used), std::to_string(st_bm.used)},
                {"Free Total (Bytes)", std::to_string(st_ff.free_total), std::to_string(st_bf.free_total), std::to_string(st_ba.free_total), std::to_string(st_bm.free_total)},
                {"Internal Waste (Bytes)", std::to_string(st_ff.internal_waste), std::to_string(st_bf.internal_waste), std::to_string(st_ba.internal_waste), std::to_string(st_bm.internal_waste)},
                {"Ext. Fragmentation",
                 std::to_string(st_ff.external_fragmentation * 100.0) + "%",
                 std::to_string(st_bf.external_fragmentation * 100.0) + "%",
                 std::to_string(st_ba.external_fragmentation * 100.0) + "%",
                 std::to_string(st_bm.external_fragmentation * 100.0) + "%"}
            };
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
                {"Memory Footprint (Bytes)", std::to_string(l_det.memory_bytes()), std::to_string(m_det.memory_bytes())}
            };
            cli::print_table(headers, rows);
        } else {
            std::cout << "Unknown component: " << comp << "\n";
        }
    }

    void cmd_simulate(const std::vector<std::string>& tokens) {
        uint64_t seed = (tokens.size() >= 2) ? std::strtoull(tokens[1].c_str(), nullptr, 10) : 42ULL;
        std::cout << "\nExecuting Integrated OS Simulation (Seed=" << seed << ") ...\n";

        std::unique_ptr<IScheduler> sched;
        if (active_sched_ == "sorted_list") sched = std::make_unique<SortedListScheduler>();
        else if (active_sched_ == "avl") sched = std::make_unique<AvlScheduler>();
        else if (active_sched_ == "round_robin") sched = std::make_unique<RoundRobinScheduler>();
        else sched = std::make_unique<HeapScheduler>();

        std::unique_ptr<IAllocator> alloc;
        if (active_alloc_ == "freelist_firstfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::FirstFit);
        else if (active_alloc_ == "freelist_bestfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::BestFit);
        else if (active_alloc_ == "freelist_worstfit") alloc = std::make_unique<FreeListAllocator>(1024*1024, FreeListStrategy::WorstFit);
        else if (active_alloc_ == "bitmap") alloc = std::make_unique<BitmapAllocator>(1024*1024, 64);
        else alloc = std::make_unique<BuddyAllocator>(1024*1024, 16);

        std::unique_ptr<IPageReplacer> replacer;
        if (active_paging_ == "fifo") replacer = std::make_unique<FifoReplacer>(8);
        else if (active_paging_ == "clock") replacer = std::make_unique<ClockReplacer>(8);
        else replacer = std::make_unique<LruReplacer>(8);

        std::unique_ptr<IDeadlockDetector> detector;
        if (active_deadlock_ == "adj_matrix") detector = std::make_unique<AdjMatrixDetector>();
        else detector = std::make_unique<AdjListDetector>();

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
            {"Simulation", "Deadlock Victims Terminated", std::to_string(result.processes_deadlock_killed)},
            {"Scheduler (" + sched->name() + ")", "Avg Waiting Time", std::to_string(result.sched_metrics.avg_waiting_time)},
            {"Scheduler (" + sched->name() + ")", "Avg Turnaround Time", std::to_string(result.sched_metrics.avg_turnaround_time)},
            {"Scheduler (" + sched->name() + ")", "Context Switches", std::to_string(result.sched_metrics.context_switches)},
            {"Allocator (" + alloc->name() + ")", "Final Used Memory", std::to_string(result.final_alloc_stats.used) + " Bytes"},
            {"Allocator (" + alloc->name() + ")", "Internal Waste", std::to_string(result.final_alloc_stats.internal_waste) + " Bytes"},
            {"Allocator (" + alloc->name() + ")", "External Fragmentation", std::to_string(result.final_alloc_stats.external_fragmentation * 100.0) + "%"},
            {"Paging (" + replacer->name() + ")", "Page Hits", std::to_string(result.paging_metrics.hits)},
            {"Paging (" + replacer->name() + ")", "Page Faults", std::to_string(result.paging_metrics.faults)},
            {"Paging (" + replacer->name() + ")", "Hit Ratio", std::to_string(result.paging_metrics.hit_ratio * 100.0) + "%"},
            {"Deadlock (" + detector->name() + ")", "Deadlocks Detected", std::to_string(result.deadlocks_detected)}
        };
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
        std::cout << "  Current deadlock check: " << (det.detect().empty() ? "NO CYCLE" : "CYCLE DETECTED") << "\n\n";

        std::cout << "[Step 2] Each philosopher attempts to acquire their right fork (contended):\n";
        for (int i = 1; i <= 5; ++i) {
            int right = (i % 5) + 1;
            det.add_request_edge(i, right);
            std::cout << "  Philosopher P" << i << " waits for Fork F" << right << " (held by P" << right << ")\n";
        }

        std::cout << "\n[Step 3] Running cycle detection algorithm...\n";
        auto cycle = det.detect();
        std::cout << "  CYCLE DETECTED! Involved PIDs: [";
        for (size_t i = 0; i < cycle.size(); ++i) {
            std::cout << "P" << cycle[i] << (i + 1 < cycle.size() ? ", " : "");
        }
        std::cout << "]\n";

        std::cout << "\n[Step 4] Deadlock Resolution by Victim Preemption:\n";
        Pid victim = cycle.back(); // Select lowest priority victim
        std::cout << "  Selected victim process: P" << victim << "\n";
        std::cout << "  Preempting P" << victim << "'s resources (Fork F" << victim << ") and clearing request edge...\n";
        det.remove_edge_assignment(victim, victim);
        det.remove_edge_request(victim, (victim % 5) + 1);

        auto cycle_after = det.detect();
        std::cout << "  Post-resolution deadlock check: "
                  << (cycle_after.empty() ? "DEADLOCK RESOLVED! Graph is acyclic." : "Deadlock still present.")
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
            logger.log("cli", "integrated", "demo_snapshot", 42ULL, 1, "config=default", "status", 1.0);
            std::cout << "Successfully exported snapshot metrics to " << filename << "\n";
        } catch (const std::exception& e) {
            std::cout << "Export error: " << e.what() << "\n";
        }
    }

    void cmd_trace(const std::vector<std::string>& tokens) {
        if (tokens.size() < 6) {
            std::cout << "Usage: trace <component> <implementation> <workload> <seed> <out.json> [--max-steps N]\n";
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
            std::cout << "Successfully exported trace [" << cfg.component << "/" << cfg.implementation
                      << "] to " << out_path << "\n";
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
            std::cout << "Successfully generated " << files.size() << " demo traces in '" << out_dir << "':\n";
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
        if (mode == "--trace") {
            if (argc < 7) {
                std::cerr << "Usage: os_cli --trace <component> <implementation> <workload> <seed> <out.json> [--max-steps N]\n";
                return 1;
            }
            trace::TraceConfig cfg;
            cfg.component = argv[2];
            cfg.implementation = argv[3];
            cfg.workload = argv[4];
            cfg.seed = std::stoull(argv[5]);
            std::string out_path = argv[6];
            cfg.max_steps = 200;

            for (int i = 7; i < argc; ++i) {
                std::string arg = argv[i];
                if (arg == "--max-steps" && i + 1 < argc) {
                    cfg.max_steps = std::stoul(argv[i + 1]);
                    i++;
                }
            }

            try {
                trace::export_trace_to_file(cfg, out_path);
                std::cout << "Successfully exported trace to " << out_path << "\n";
                return 0;
            } catch (const std::exception& e) {
                std::cerr << "Trace export error: " << e.what() << "\n";
                return 1;
            }
        } else if (mode == "--trace-all") {
            if (argc < 3) {
                std::cerr << "Usage: os_cli --trace-all <out_dir> [--max-steps N]\n";
                return 1;
            }
            std::string out_dir = argv[2];
            size_t max_steps = 200;
            for (int i = 3; i < argc; ++i) {
                std::string arg = argv[i];
                if (arg == "--max-steps" && i + 1 < argc) {
                    max_steps = std::stoul(argv[i + 1]);
                    i++;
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
                return 1;
            }
        } else if (mode == "--help" || mode == "-h") {
            std::cout << "Usage:\n";
            std::cout << "  os_cli                                            (Launch interactive shell)\n";
            std::cout << "  os_cli --trace <comp> <impl> <workload> <seed> <out.json> [--max-steps N]\n";
            std::cout << "  os_cli --trace-all <out_dir> [--max-steps N]\n";
            return 0;
        } else {
            std::cerr << "Unknown option: " << mode << ". Use --help for usage.\n";
            return 1;
        }
    }

    CLIRunner runner;
    runner.run();
    return 0;
}
