#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "allocator/iallocator.hpp"
#include "common/types.hpp"
#include "deadlock/ideadlock_detector.hpp"
#include "paging/ipage_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "scheduler/ischeduler.hpp"
#include "scheduler/simulator.hpp"

struct IntegratedConfig {
    size_t num_processes{8};
    size_t num_resources{4};
    size_t total_memory{1024 * 1024};
    size_t page_frames{8};
    uint64_t seed{42ULL};
    int max_ticks{300};
};

struct DeadlockEvent {
    int tick{0};
    std::vector<Pid> cycle_pids;
    Pid victim_pid{0};
};

struct IntegratedMetrics {
    int total_ticks{0};
    size_t processes_admitted{0};
    size_t processes_completed{0};
    size_t processes_deadlock_killed{0};
    size_t deadlocks_detected{0};
    std::vector<DeadlockEvent> deadlock_events;
    std::vector<std::string> timeline;

    SchedulerMetrics sched_metrics;
    AllocStats final_alloc_stats;
    PagingMetrics paging_metrics;
};

IntegratedMetrics run_integrated_simulation(IScheduler& scheduler, IAllocator& allocator,
                                            IPageReplacer& replacer, IDeadlockDetector& detector,
                                            const IntegratedConfig& config = IntegratedConfig{});
