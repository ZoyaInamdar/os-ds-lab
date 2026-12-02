#include "workloads/paging_workloads.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/rng.hpp"

namespace workloads {

std::vector<int> generate_uniform_random(size_t num_accesses, int num_pages, uint64_t seed) {
    if (num_accesses == 0 || num_pages <= 0) {
        return {};
    }
    RNG rng(seed);
    std::vector<int> result;
    result.reserve(num_accesses);
    for (size_t i = 0; i < num_accesses; ++i) {
        result.push_back(rng.uniform_int<int>(0, num_pages - 1));
    }
    return result;
}

std::vector<int> generate_locality_heavy(size_t num_accesses, int num_pages, uint64_t seed,
                                         double hot_access_prob, double hot_page_ratio) {
    if (num_accesses == 0 || num_pages <= 0) {
        return {};
    }
    RNG rng(seed);
    int hot_page_count = std::max(1, static_cast<int>(num_pages * hot_page_ratio));
    if (hot_page_count >= num_pages) {
        hot_page_count = num_pages - 1;
    }

    std::vector<int> result;
    result.reserve(num_accesses);

    for (size_t i = 0; i < num_accesses; ++i) {
        if (hot_page_count > 0 && rng.bernoulli(hot_access_prob)) {
            // Access hot subset [0, hot_page_count - 1]
            result.push_back(rng.uniform_int<int>(0, hot_page_count - 1));
        } else {
            // Access cold subset [hot_page_count, num_pages - 1]
            result.push_back(rng.uniform_int<int>(hot_page_count, num_pages - 1));
        }
    }
    return result;
}

std::vector<int> generate_sequential_loops(size_t num_accesses, int loop_size, uint64_t seed) {
    (void)seed;  // Loop pattern is deterministic given loop_size
    if (num_accesses == 0 || loop_size <= 0) {
        return {};
    }
    std::vector<int> result;
    result.reserve(num_accesses);
    for (size_t i = 0; i < num_accesses; ++i) {
        result.push_back(static_cast<int>(i % loop_size));
    }
    return result;
}

std::vector<int> generate_working_set_shift(size_t num_accesses, int total_pages,
                                            int working_set_size, size_t phase_length,
                                            uint64_t seed) {
    if (num_accesses == 0 || total_pages <= 0 || working_set_size <= 0) {
        return {};
    }
    RNG rng(seed);
    std::vector<int> result;
    result.reserve(num_accesses);

    int max_start = std::max(0, total_pages - working_set_size);
    int current_base = rng.uniform_int<int>(0, max_start);

    for (size_t i = 0; i < num_accesses; ++i) {
        // Shift working set periodically
        if (i > 0 && phase_length > 0 && (i % phase_length == 0)) {
            current_base = rng.uniform_int<int>(0, max_start);
        }

        int offset = rng.uniform_int<int>(0, working_set_size - 1);
        int page = (current_base + offset) % total_pages;
        result.push_back(page);
    }

    return result;
}

}  // namespace workloads
