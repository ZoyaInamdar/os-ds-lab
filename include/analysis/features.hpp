#pragma once

#include "common/types.hpp"
#include "workloads/alloc_workloads.hpp"
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace analysis {

struct PagingFeatures {
    size_t total_accesses{0};
    size_t distinct_pages{0};
    size_t working_set_size{0};
    double reuse_distance_median{0.0};
    double fraction_distance_le_8{0.0};
    double scan_fraction{0.0};
    double cold_miss_fraction{0.0};

    std::string to_string() const;
};

struct AllocatorFeatures {
    size_t total_operations{0};
    size_t total_allocations{0};
    size_t total_deallocations{0};
    double mean_alloc_size{0.0};
    double stddev_alloc_size{0.0};
    double request_size_spread{0.0}; // stddev / mean
    double power_of_two_fraction{0.0};

    std::string to_string() const;
};

struct SchedulerFeatures {
    size_t total_processes{0};
    double mean_burst{0.0};
    double burst_variance{0.0};
    double burst_stddev{0.0};
    double burst_spread{0.0}; // stddev / mean
    double mean_arrival_gap{0.0};

    std::string to_string() const;
};

struct DeadlockFeatures {
    size_t process_count{0};
    size_t resource_count{0};
    size_t edge_count{0};
    double edge_density{0.0}; // edges / (processes * resources)
    size_t max_degree{0};

    std::string to_string() const;
};

// Feature extraction functions
PagingFeatures extract_paging_features(const std::vector<int>& ref_string);

AllocatorFeatures extract_allocator_features(const std::vector<workloads::AllocStep>& steps);

SchedulerFeatures extract_scheduler_features(const std::vector<Process>& procs);

DeadlockFeatures extract_deadlock_features(size_t num_procs, size_t num_resources,
                                          const std::vector<std::pair<int, int>>& request_edges,
                                          const std::vector<std::pair<int, int>>& assignment_edges);

} // namespace analysis
