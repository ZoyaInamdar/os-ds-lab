#include "adversary/scheduler_adversary.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/rng.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/simulator.hpp"
#include "scheduler/sorted_list_scheduler.hpp"

namespace adversary {

static std::unique_ptr<IScheduler> make_scheduler(const std::string& name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "sorted_list") {
        return std::make_unique<SortedListScheduler>(SchedKeyType::BurstTime);
    } else if (lower == "avl") {
        return std::make_unique<AvlScheduler>(SchedKeyType::BurstTime);
    } else if (lower == "round_robin" || lower == "rr") {
        return std::make_unique<RoundRobinScheduler>(2);
    } else {
        return std::make_unique<HeapScheduler>(SchedKeyType::BurstTime);
    }
}

static SimulationMode get_mode_for_scheduler(const std::string& name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "round_robin" || lower == "rr") {
        return SimulationMode::RoundRobin;
    }
    return SimulationMode::NonPreemptive;
}

struct SchedScore {
    double avg_wait{0.0};
    double max_wait{0.0};
    SchedulerMetrics metrics;
};

static SchedScore run_sched(const std::string& impl, const std::vector<Process>& procs) {
    auto sched = make_scheduler(impl);
    SimulationMode mode = get_mode_for_scheduler(impl);
    auto m = run_scheduler_simulation(*sched, procs, mode, 2);

    double max_w = 0.0;
    for (const auto& p : m.completed_processes) {
        int turnaround = p.finish_time - p.arrival;
        int wait = turnaround - p.burst;
        if (wait > max_w) {
            max_w = static_cast<double>(wait);
        }
    }

    return {m.avg_waiting_time, max_w, m};
}

std::string SchedulerAdversaryResult::format_input() const {
    std::ostringstream oss;
    oss << best_processes.size() << " procs [";
    for (size_t i = 0; i < best_processes.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << "P" << best_processes[i].pid << "(arr=" << best_processes[i].arrival
            << ",bst=" << best_processes[i].burst << ")";
    }
    oss << "]";
    return oss.str();
}

os_json::JsonValue SchedulerAdversaryResult::to_trace_json(const std::string& which) const {
    std::string impl_name =
        (which == "b" && !config.impl_b.empty()) ? config.impl_b : config.impl_a;
    auto scheduler = make_scheduler(impl_name);
    SimulationMode mode = get_mode_for_scheduler(impl_name);

    std::vector<Process> procs = best_processes;
    for (auto& p : procs) {
        p.remaining = p.burst;
        p.state = ProcState::Ready;
        p.start_time = -1;
        p.finish_time = -1;
    }

    size_t n = procs.size();
    size_t completed = 0;
    int clock = 0;
    Process* running = nullptr;
    Pid last_running_pid = -1;
    size_t context_switches = 0;
    std::vector<bool> admitted(n, false);
    std::vector<Pid> finished_pids;

    os_json::JsonValue ticks = os_json::JsonValue::array();
    size_t max_ticks = 500;

    int current_slice = 0;
    const int rr_quantum = 2;

    while (completed < n && static_cast<size_t>(clock) < max_ticks) {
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

        // 2. Quantum expiration in Round Robin
        if (mode == SimulationMode::RoundRobin && running != nullptr &&
            current_slice >= rr_quantum) {
            if (running->remaining > 0) {
                running->state = ProcState::Ready;
                scheduler->add(running);
                if (!event.empty()) event += "; ";
                event += "Quantum expired P" + std::to_string(running->pid);
                running = nullptr;
                current_slice = 0;
            }
        }

        // 3. Dispatch
        if (running == nullptr) {
            running = scheduler->pick_next();
            current_slice = 0;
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

        // Record tick
        os_json::JsonValue tick_obj = os_json::JsonValue::object();
        tick_obj.set("tick", clock);
        if (running != nullptr) {
            tick_obj.set("running_pid", running->pid);
        } else {
            tick_obj.set("running_pid", nullptr);
        }

        auto ready_pids = scheduler->get_ready_pids();
        os_json::JsonValue rq_arr = os_json::JsonValue::array();
        for (Pid rpid : ready_pids) {
            rq_arr.push_back(rpid);
        }
        tick_obj.set("ready_queue", rq_arr);
        tick_obj.set("event", event);

        os_json::JsonValue fin_arr = os_json::JsonValue::array();
        for (Pid fpid : finished_pids) {
            fin_arr.push_back(fpid);
        }
        tick_obj.set("finished", fin_arr);
        ticks.push_back(tick_obj);

        // 4. Execute
        if (running != nullptr) {
            running->state = ProcState::Running;
            if (running->start_time == -1) {
                running->start_time = clock;
            }
            running->remaining--;
            current_slice++;

            if (running->remaining == 0) {
                running->finish_time = clock + 1;
                running->state = ProcState::Terminated;
                finished_pids.push_back(running->pid);
                completed++;
                running = nullptr;
                current_slice = 0;
            }
        }

        clock++;
    }

    double total_waiting = 0.0;
    double total_turnaround = 0.0;
    double total_response = 0.0;
    size_t evaluated_count = 0;

    os_json::JsonValue proc_table = os_json::JsonValue::array();
    for (const auto& p : procs) {
        if (p.finish_time > 0) {
            int turnaround = p.finish_time - p.arrival;
            int waiting = turnaround - p.burst;
            int response = (p.start_time >= 0) ? (p.start_time - p.arrival) : 0;

            total_waiting += waiting;
            total_turnaround += turnaround;
            total_response += response;
            evaluated_count++;

            os_json::JsonValue p_obj = os_json::JsonValue::object();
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

    os_json::JsonValue summary = os_json::JsonValue::object();
    summary.set("avg_waiting_time", evaluated_count > 0 ? (total_waiting / evaluated_count) : 0.0);
    summary.set("avg_turnaround_time",
                evaluated_count > 0 ? (total_turnaround / evaluated_count) : 0.0);
    summary.set("avg_response_time",
                evaluated_count > 0 ? (total_response / evaluated_count) : 0.0);
    summary.set("context_switches", static_cast<long long>(context_switches));
    summary.set("total_simulated_time", clock);

    os_json::JsonValue root = os_json::JsonValue::object();
    root.set("component", "scheduler");
    root.set("implementation", scheduler->name());
    root.set("workload", "adversarial");
    root.set("seed", static_cast<long long>(seed));
    root.set("max_steps", static_cast<long long>(max_ticks));
    root.set("summary", summary);
    root.set("ticks", ticks);
    root.set("processes", proc_table);

    return root;
}

void SchedulerAdversaryResult::export_trace_to_file(const std::string& filepath,
                                                    const std::string& which) const {
    auto json_data = to_trace_json(which);
    std::ofstream ofs(filepath);
    if (!ofs.is_open()) {
        throw std::runtime_error("Failed to open file for trace export: " + filepath);
    }
    ofs << json_data.dump(2);
}

static std::pair<double, std::pair<double, double>> eval_sched_objective(
    const SchedulerAdversaryConfig& config, const std::vector<Process>& procs) {
    auto sa = run_sched(config.impl_a, procs);
    double score_a =
        (config.objective == SchedulerObjective::AvgWaitGap) ? sa.avg_wait : sa.max_wait;

    if (!config.impl_b.empty() && config.impl_b != config.impl_a) {
        auto sb = run_sched(config.impl_b, procs);
        double score_b =
            (config.objective == SchedulerObjective::AvgWaitGap) ? sb.avg_wait : sb.max_wait;
        return {score_a - score_b, {score_a, score_b}};
    } else {
        return {score_a, {score_a, 0.0}};
    }
}

SchedulerAdversaryResult find_adversarial_scheduler(const SchedulerAdversaryConfig& config) {
    SchedulerAdversaryResult result;
    result.config = config;
    result.seed = config.seed;

    if (config.num_processes == 0) {
        return result;
    }

    RNG rng(config.seed);
    size_t num_procs = config.num_processes;
    size_t restarts = std::max<size_t>(1, config.restarts);
    size_t iterations = config.iterations;

    double best_score = -1e9;
    std::vector<Process> global_best;
    std::pair<double, double> best_individual_scores{0.0, 0.0};
    size_t total_evals = 0;

    auto random_process = [&](Pid pid) -> Process {
        Process p;
        p.pid = pid;
        p.arrival = rng.uniform_int<int>(0, config.max_arrival);
        p.burst = rng.uniform_int<int>(1, config.max_burst);
        p.remaining = p.burst;
        p.priority = 1;
        p.state = ProcState::Ready;
        p.start_time = -1;
        p.finish_time = -1;
        return p;
    };

    for (size_t r = 0; r < restarts; ++r) {
        std::vector<Process> current(num_procs);
        for (size_t i = 0; i < num_procs; ++i) {
            current[i] = random_process(static_cast<Pid>(i + 1));
        }

        auto eval_res = eval_sched_objective(config, current);
        total_evals++;
        double current_score = eval_res.first;

        if (global_best.empty() || current_score > best_score) {
            best_score = current_score;
            global_best = current;
            best_individual_scores = eval_res.second;
        }

        for (size_t iter = 0; iter < iterations; ++iter) {
            std::vector<Process> candidate = current;
            int mutation_op = rng.uniform_int<int>(0, 2);

            if (mutation_op == 0) {
                // Mutate arrival time
                size_t idx = rng.uniform_int<size_t>(0, num_procs - 1);
                int delta = rng.uniform_int<int>(-2, 2);
                int new_arr = std::clamp(candidate[idx].arrival + delta, 0, config.max_arrival);
                candidate[idx].arrival = new_arr;
            } else if (mutation_op == 1) {
                // Mutate burst time
                size_t idx = rng.uniform_int<size_t>(0, num_procs - 1);
                int delta = rng.uniform_int<int>(-2, 2);
                int new_burst = std::clamp(candidate[idx].burst + delta, 1, config.max_burst);
                candidate[idx].burst = new_burst;
                candidate[idx].remaining = new_burst;
            } else {
                // Swap arrival or burst between two processes
                if (num_procs >= 2) {
                    size_t i = rng.uniform_int<size_t>(0, num_procs - 1);
                    size_t j = rng.uniform_int<size_t>(0, num_procs - 1);
                    if (rng.bernoulli(0.5)) {
                        std::swap(candidate[i].arrival, candidate[j].arrival);
                    } else {
                        std::swap(candidate[i].burst, candidate[j].burst);
                        candidate[i].remaining = candidate[i].burst;
                        candidate[j].remaining = candidate[j].burst;
                    }
                }
            }

            auto cand_res = eval_sched_objective(config, candidate);
            total_evals++;
            double cand_score = cand_res.first;

            if (cand_score >= current_score) {
                current = candidate;
                current_score = cand_score;
                if (cand_score > best_score) {
                    best_score = cand_score;
                    global_best = candidate;
                    best_individual_scores = cand_res.second;
                }
            }
        }
    }

    result.best_processes = global_best;
    result.objective_value = best_score;
    result.score_a = best_individual_scores.first;
    result.score_b = best_individual_scores.second;
    result.evaluations = total_evals;

    return result;
}

}  // namespace adversary
