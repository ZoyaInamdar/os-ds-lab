#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <vector>

namespace analysis {

constexpr size_t INFINITE_DISTANCE = std::numeric_limits<size_t>::max();

struct MrcResult {
    std::vector<size_t>
        stack_distances;  // 1-indexed stack distance per access, or INFINITE_DISTANCE
    std::vector<size_t> distance_histogram;  // Histogram: index d holds count of accesses with
                                             // distance d; index 0 holds cold misses
    std::vector<double> miss_ratios;  // 1-indexed: miss_ratios[f] is miss ratio with f frames
    std::vector<double> hit_ratios;   // 1-indexed: hit_ratios[f] is hit ratio with f frames
    size_t cold_misses{0};
    size_t total_accesses{0};
    size_t max_finite_distance{0};

    double miss_ratio(size_t frames) const;
    double hit_ratio(size_t frames) const;
    size_t hit_count(size_t frames) const;
    size_t miss_count(size_t frames) const;
};

// Simple O(N * D) version for reference and verification
MrcResult compute_mrc_simple(const std::vector<int>& ref_string, size_t max_frames = 0);

// Fast O(N log N) version using a Fenwick tree (Binary Indexed Tree)
MrcResult compute_mrc_fast(const std::vector<int>& ref_string, size_t max_frames = 0);

// Default Mattson stack algorithm entry point (uses fast algorithm)
inline MrcResult compute_mattson_mrc(const std::vector<int>& ref_string, size_t max_frames = 0) {
    return compute_mrc_fast(ref_string, max_frames);
}

}  // namespace analysis
