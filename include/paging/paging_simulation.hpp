#pragma once

#include <cstddef>
#include <vector>

#include "paging/ipage_replacer.hpp"

struct PagingMetrics {
    size_t faults{0};
    size_t hits{0};
    double hit_ratio{0.0};
    double ns_per_access{0.0};
};

PagingMetrics run_paging_simulation(IPageReplacer& replacer, const std::vector<int>& ref_string);
