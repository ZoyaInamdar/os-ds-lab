#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace workloads {

enum class AllocAction { Allocate, Free };

struct AllocStep {
    AllocAction action;
    size_t size{0};
    size_t target_handle_index{0};
};

// Random sizes with random frees
std::vector<AllocStep> generate_random_alloc_free(size_t num_ops, size_t min_sz = 16,
                                                  size_t max_sz = 1024, uint64_t seed = 42ULL);

// Fragmentation stress: allocate many small blocks, free every other one, then request large blocks
std::vector<AllocStep> generate_many_small_then_large(size_t num_small, size_t small_sz = 32,
                                                      size_t large_sz = 4096,
                                                      uint64_t seed = 42ULL);

// Steady-state churn: maintain target active allocations with equal allocate and free rates
std::vector<AllocStep> generate_steady_state_churn(size_t num_ops, size_t target_active = 50,
                                                   size_t min_sz = 64, size_t max_sz = 512,
                                                   uint64_t seed = 42ULL);

// Worst-case alternating pattern to test coalescing and fragmentation extremes
std::vector<AllocStep> generate_worst_case_alternating(size_t num_pairs, size_t sz1 = 64,
                                                       size_t sz2 = 128, uint64_t seed = 42ULL);

}  // namespace workloads
