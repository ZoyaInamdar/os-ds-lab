#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/types.hpp"

namespace workloads {

// Many short jobs (e.g., interactive I/O-bound workload)
std::vector<Process> generate_many_short_jobs(size_t n, uint64_t seed = 42ULL);

// Few long jobs (e.g., batch CPU-bound compute workload)
std::vector<Process> generate_few_long_jobs(size_t n, uint64_t seed = 42ULL);

// Mixed workload: bimodal distribution of short and long jobs
std::vector<Process> generate_mixed_jobs(size_t n, uint64_t seed = 42ULL);

// Burst arrivals: clusters of processes arriving simultaneously at identical timestamps
std::vector<Process> generate_burst_arrivals(size_t n, uint64_t seed = 42ULL);

}  // namespace workloads
