#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "allocator/iallocator.hpp"
#include "common/json.hpp"

namespace adversary {

enum class AllocatorObjective {
    ExternalFragmentation,  // maximize frag(A) - frag(B) (or frag(A) if single)
    FailedAllocations       // maximize failed_allocs(A) - failed_allocs(B) (or failed_allocs(A))
};

struct AllocatorOp {
    bool is_alloc{true};   // true = allocate, false = free
    size_t size{64};       // bytes requested (for alloc)
    size_t target_idx{0};  // handle index mod active handles (for free)
};

struct AllocatorAdversaryConfig {
    std::string impl_a{"freelist_firstfit"};
    std::string impl_b{"buddy"};
    AllocatorObjective objective{AllocatorObjective::ExternalFragmentation};
    size_t num_ops{40};
    size_t total_memory{1024};
    size_t iterations{500};
    size_t restarts{5};
    uint64_t seed{42ULL};
};

struct AllocatorAdversaryResult {
    AllocatorAdversaryConfig config;
    std::vector<AllocatorOp> best_ops;
    double score_a{0.0};
    double score_b{0.0};
    double objective_value{0.0};
    AllocStats stats_a;
    AllocStats stats_b;
    size_t evaluations{0};
    uint64_t seed{0};

    std::string format_input() const;
    os_json::JsonValue to_trace_json(const std::string& which = "a") const;
    void export_trace_to_file(const std::string& filepath, const std::string& which = "a") const;
};

/**
 * Searches for an adversarial allocator workload using seeded hill-climbing with random restarts.
 */
AllocatorAdversaryResult find_adversarial_allocator(const AllocatorAdversaryConfig& config);

}  // namespace adversary
