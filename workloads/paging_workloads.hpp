#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace workloads {

// Uniform random reference string
std::vector<int> generate_uniform_random(size_t num_accesses, int num_pages, uint64_t seed = 42ULL);

// 80/20 locality: 80% of accesses to 20% of pages
std::vector<int> generate_locality_heavy(size_t num_accesses, int num_pages, uint64_t seed = 42ULL,
                                         double hot_access_prob = 0.8, double hot_page_ratio = 0.2);

// Sequential loops: 0, 1, ..., loop_size - 1 repeated
std::vector<int> generate_sequential_loops(size_t num_accesses, int loop_size,
                                           uint64_t seed = 42ULL);

// Working set shift: accesses localized within a window that periodically shifts
std::vector<int> generate_working_set_shift(size_t num_accesses, int total_pages,
                                            int working_set_size, size_t phase_length,
                                            uint64_t seed = 42ULL);

}  // namespace workloads
