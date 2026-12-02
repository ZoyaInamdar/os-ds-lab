#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/json.hpp"
#include "common/types.hpp"

namespace adversary {

enum class SchedulerObjective {
    AvgWaitGap,  // avg_waiting_time(A) - avg_waiting_time(B)
    Starvation   // max_waiting_time(A) - max_waiting_time(B) (or max_waiting_time(A))
};

struct SchedulerAdversaryConfig {
    std::string impl_a{"heap"};
    std::string impl_b{"round_robin"};
    SchedulerObjective objective{SchedulerObjective::AvgWaitGap};
    size_t num_processes{5};
    int max_arrival{15};
    int max_burst{15};
    size_t iterations{500};
    size_t restarts{5};
    uint64_t seed{42ULL};
};

struct SchedulerAdversaryResult {
    SchedulerAdversaryConfig config;
    std::vector<Process> best_processes;
    double score_a{0.0};
    double score_b{0.0};
    double objective_value{0.0};
    size_t evaluations{0};
    uint64_t seed{0};

    std::string format_input() const;
    os_json::JsonValue to_trace_json(const std::string& which = "a") const;
    void export_trace_to_file(const std::string& filepath, const std::string& which = "a") const;
};

/**
 * Searches for an adversarial scheduler workload using seeded hill-climbing with random restarts.
 */
SchedulerAdversaryResult find_adversarial_scheduler(const SchedulerAdversaryConfig& config);

}  // namespace adversary
