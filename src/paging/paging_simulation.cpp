#include "paging/paging_simulation.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/timer.hpp"

PagingMetrics run_paging_simulation(IPageReplacer& replacer, const std::vector<int>& ref_string) {
    PagingMetrics metrics;
    if (ref_string.empty()) {
        return metrics;
    }

    Timer timer;
    for (int page : ref_string) {
        bool hit = replacer.access(page);
        if (hit) {
            metrics.hits++;
        } else {
            metrics.faults++;
        }
    }
    uint64_t total_ns = timer.elapsed_ns();

    size_t total_accesses = metrics.hits + metrics.faults;
    if (total_accesses > 0) {
        metrics.hit_ratio = static_cast<double>(metrics.hits) / static_cast<double>(total_accesses);
        metrics.ns_per_access = static_cast<double>(total_ns) / static_cast<double>(total_accesses);
    }

    return metrics;
}
