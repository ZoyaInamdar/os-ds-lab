#include "analysis/features.hpp"
#include "analysis/mattson.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <unordered_set>

namespace analysis {

std::string PagingFeatures::to_string() const {
    std::ostringstream oss;
    oss << "PagingFeatures[total=" << total_accesses
        << ", distinct=" << distinct_pages
        << ", ws=" << working_set_size
        << ", reuse_median=" << std::fixed << std::setprecision(2) << reuse_distance_median
        << ", frac_le_8=" << fraction_distance_le_8
        << ", scan_frac=" << scan_fraction
        << ", cold_frac=" << cold_miss_fraction << "]";
    return oss.str();
}

std::string AllocatorFeatures::to_string() const {
    std::ostringstream oss;
    oss << "AllocatorFeatures[ops=" << total_operations
        << ", allocs=" << total_allocations
        << ", frees=" << total_deallocations
        << ", mean_sz=" << std::fixed << std::setprecision(1) << mean_alloc_size
        << ", spread=" << std::setprecision(3) << request_size_spread
        << ", pow2_frac=" << power_of_two_fraction << "]";
    return oss.str();
}

std::string SchedulerFeatures::to_string() const {
    std::ostringstream oss;
    oss << "SchedulerFeatures[procs=" << total_processes
        << ", mean_burst=" << std::fixed << std::setprecision(2) << mean_burst
        << ", burst_var=" << burst_variance
        << ", burst_spread=" << burst_spread
        << ", arr_gap=" << mean_arrival_gap << "]";
    return oss.str();
}

std::string DeadlockFeatures::to_string() const {
    std::ostringstream oss;
    oss << "DeadlockFeatures[procs=" << process_count
        << ", res=" << resource_count
        << ", edges=" << edge_count
        << ", density=" << std::fixed << std::setprecision(4) << edge_density
        << ", max_deg=" << max_degree << "]";
    return oss.str();
}

PagingFeatures extract_paging_features(const std::vector<int>& ref_string) {
    PagingFeatures feat;
    feat.total_accesses = ref_string.size();
    if (ref_string.empty()) return feat;

    std::unordered_set<int> unique_pages(ref_string.begin(), ref_string.end());
    feat.distinct_pages = unique_pages.size();
    feat.working_set_size = feat.distinct_pages;

    // Scan fraction (runs of p_t == p_{t-1} + 1)
    size_t scan_runs = 0;
    for (size_t i = 1; i < ref_string.size(); ++i) {
        if (ref_string[i] == ref_string[i - 1] + 1) {
            scan_runs++;
        }
    }
    feat.scan_fraction = (ref_string.size() > 1) ? (static_cast<double>(scan_runs) / static_cast<double>(ref_string.size() - 1)) : 0.0;

    // Stack distances via fast Mattson
    auto mrc = compute_mrc_fast(ref_string);
    feat.cold_miss_fraction = static_cast<double>(mrc.cold_misses) / static_cast<double>(feat.total_accesses);

    std::vector<size_t> finite_dists;
    finite_dists.reserve(ref_string.size());
    size_t count_le_8 = 0;

    for (size_t d : mrc.stack_distances) {
        if (d != INFINITE_DISTANCE) {
            finite_dists.push_back(d);
            if (d <= 8) {
                count_le_8++;
            }
        }
    }

    feat.fraction_distance_le_8 = static_cast<double>(count_le_8) / static_cast<double>(feat.total_accesses);

    if (!finite_dists.empty()) {
        std::sort(finite_dists.begin(), finite_dists.end());
        size_t mid = finite_dists.size() / 2;
        if (finite_dists.size() % 2 == 1) {
            feat.reuse_distance_median = static_cast<double>(finite_dists[mid]);
        } else {
            feat.reuse_distance_median = static_cast<double>(finite_dists[mid - 1] + finite_dists[mid]) / 2.0;
        }
    }

    return feat;
}

AllocatorFeatures extract_allocator_features(const std::vector<workloads::AllocStep>& steps) {
    AllocatorFeatures feat;
    feat.total_operations = steps.size();
    if (steps.empty()) return feat;

    std::vector<double> sizes;
    sizes.reserve(steps.size());
    size_t pow2_count = 0;

    for (const auto& step : steps) {
        if (step.action == workloads::AllocAction::Allocate) {
            feat.total_allocations++;
            sizes.push_back(static_cast<double>(step.size));
            if (step.size > 0 && (step.size & (step.size - 1)) == 0) {
                pow2_count++;
            }
        } else {
            feat.total_deallocations++;
        }
    }

    if (!sizes.empty()) {
        double sum = 0.0;
        for (double s : sizes) sum += s;
        feat.mean_alloc_size = sum / static_cast<double>(sizes.size());

        double var_sum = 0.0;
        for (double s : sizes) {
            double diff = s - feat.mean_alloc_size;
            var_sum += diff * diff;
        }
        feat.stddev_alloc_size = std::sqrt(var_sum / static_cast<double>(sizes.size()));
        feat.request_size_spread = (feat.mean_alloc_size > 0.0) ? (feat.stddev_alloc_size / feat.mean_alloc_size) : 0.0;
        feat.power_of_two_fraction = static_cast<double>(pow2_count) / static_cast<double>(sizes.size());
    }

    return feat;
}

SchedulerFeatures extract_scheduler_features(const std::vector<Process>& procs) {
    SchedulerFeatures feat;
    feat.total_processes = procs.size();
    if (procs.empty()) return feat;

    double burst_sum = 0.0;
    for (const auto& p : procs) {
        burst_sum += static_cast<double>(p.burst);
    }
    feat.mean_burst = burst_sum / static_cast<double>(procs.size());

    double var_sum = 0.0;
    for (const auto& p : procs) {
        double diff = static_cast<double>(p.burst) - feat.mean_burst;
        var_sum += diff * diff;
    }
    feat.burst_variance = var_sum / static_cast<double>(procs.size());
    feat.burst_stddev = std::sqrt(feat.burst_variance);
    feat.burst_spread = (feat.mean_burst > 0.0) ? (feat.burst_stddev / feat.mean_burst) : 0.0;

    if (procs.size() > 1) {
        double arr_gap_sum = 0.0;
        for (size_t i = 1; i < procs.size(); ++i) {
            arr_gap_sum += static_cast<double>(procs[i].arrival - procs[i - 1].arrival);
        }
        feat.mean_arrival_gap = arr_gap_sum / static_cast<double>(procs.size() - 1);
    }

    return feat;
}

DeadlockFeatures extract_deadlock_features(size_t num_procs, size_t num_resources,
                                          const std::vector<std::pair<int, int>>& request_edges,
                                          const std::vector<std::pair<int, int>>& assignment_edges) {
    DeadlockFeatures feat;
    feat.process_count = num_procs;
    feat.resource_count = num_resources;
    feat.edge_count = request_edges.size() + assignment_edges.size();

    size_t total_bipartite_possible = num_procs * num_resources;
    if (total_bipartite_possible > 0) {
        feat.edge_density = static_cast<double>(feat.edge_count) / static_cast<double>(total_bipartite_possible);
    }

    std::map<int, size_t> p_deg;
    std::map<int, size_t> r_deg;
    for (const auto& e : request_edges) {
        p_deg[e.first]++;
        r_deg[e.second]++;
    }
    for (const auto& e : assignment_edges) {
        r_deg[e.first]++;
        p_deg[e.second]++;
    }

    size_t max_d = 0;
    for (const auto& kv : p_deg) max_d = std::max(max_d, kv.second);
    for (const auto& kv : r_deg) max_d = std::max(max_d, kv.second);
    feat.max_degree = max_d;

    return feat;
}

} // namespace analysis
