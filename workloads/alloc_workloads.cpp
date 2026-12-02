#include "workloads/alloc_workloads.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/rng.hpp"

namespace workloads {

std::vector<AllocStep> generate_random_alloc_free(size_t num_ops, size_t min_sz, size_t max_sz,
                                                  uint64_t seed) {
    if (num_ops == 0) return {};
    RNG rng(seed);
    std::vector<AllocStep> steps;
    steps.reserve(num_ops);

    size_t active_count = 0;

    for (size_t i = 0; i < num_ops; ++i) {
        // Biased towards allocate if few active, towards free if many active
        double alloc_prob = (active_count < 10) ? 0.8 : ((active_count > 100) ? 0.3 : 0.55);
        if (rng.bernoulli(alloc_prob) || active_count == 0) {
            size_t sz = rng.uniform_int<size_t>(min_sz, max_sz);
            steps.push_back({AllocAction::Allocate, sz, 0});
            active_count++;
        } else {
            size_t target = rng.uniform_int<size_t>(0, active_count - 1);
            steps.push_back({AllocAction::Free, 0, target});
            active_count--;
        }
    }

    return steps;
}

std::vector<AllocStep> generate_many_small_then_large(size_t num_small, size_t small_sz,
                                                      size_t large_sz, uint64_t seed) {
    (void)seed;
    std::vector<AllocStep> steps;
    steps.reserve(num_small * 2 + 10);

    // 1. Allocate many small blocks
    for (size_t i = 0; i < num_small; ++i) {
        steps.push_back({AllocAction::Allocate, small_sz, 0});
    }

    // 2. Free every other block (checkerboard pattern)
    // When popping from an active list, freeing from index 0 repeatedly frees every other if
    // handled sequentially
    for (size_t i = 0; i < num_small / 2; ++i) {
        steps.push_back({AllocAction::Free, 0, i});
    }

    // 3. Try to allocate several large blocks
    for (size_t i = 0; i < 5; ++i) {
        steps.push_back({AllocAction::Allocate, large_sz, 0});
    }

    return steps;
}

std::vector<AllocStep> generate_steady_state_churn(size_t num_ops, size_t target_active,
                                                   size_t min_sz, size_t max_sz, uint64_t seed) {
    if (num_ops == 0) return {};
    RNG rng(seed);
    std::vector<AllocStep> steps;
    steps.reserve(num_ops + target_active);

    // Ramp up to target active
    for (size_t i = 0; i < target_active; ++i) {
        size_t sz = rng.uniform_int<size_t>(min_sz, max_sz);
        steps.push_back({AllocAction::Allocate, sz, 0});
    }

    size_t active = target_active;
    for (size_t i = 0; i < num_ops; ++i) {
        if (i % 2 == 0 && active > 0) {
            size_t target = rng.uniform_int<size_t>(0, active - 1);
            steps.push_back({AllocAction::Free, 0, target});
            active--;
        } else {
            size_t sz = rng.uniform_int<size_t>(min_sz, max_sz);
            steps.push_back({AllocAction::Allocate, sz, 0});
            active++;
        }
    }

    return steps;
}

std::vector<AllocStep> generate_worst_case_alternating(size_t num_pairs, size_t sz1, size_t sz2,
                                                       uint64_t seed) {
    (void)seed;
    std::vector<AllocStep> steps;
    steps.reserve(num_pairs * 3);

    // Alternate allocating sz1, sz2
    for (size_t i = 0; i < num_pairs; ++i) {
        steps.push_back({AllocAction::Allocate, sz1, 0});
        steps.push_back({AllocAction::Allocate, sz2, 0});
    }

    // Free all sz1 allocations to fragment the address space
    for (size_t i = 0; i < num_pairs; ++i) {
        steps.push_back({AllocAction::Free, 0, 0});
    }

    return steps;
}

}  // namespace workloads
