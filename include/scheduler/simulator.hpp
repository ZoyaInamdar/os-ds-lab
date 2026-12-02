#pragma once

#include <cstddef>
#include <vector>

#include "scheduler/ischeduler.hpp"

enum class SimulationMode { NonPreemptive, PreemptiveSRTF, RoundRobin };

struct SchedulerMetrics {
    double avg_waiting_time{0.0};
    double avg_turnaround_time{0.0};
    double avg_response_time{0.0};
    size_t context_switches{0};
    int total_simulated_time{0};
    std::vector<Process> completed_processes;
};

SchedulerMetrics run_scheduler_simulation(IScheduler& scheduler,
                                          const std::vector<Process>& workload,
                                          SimulationMode mode = SimulationMode::NonPreemptive,
                                          int rr_quantum = 2);
