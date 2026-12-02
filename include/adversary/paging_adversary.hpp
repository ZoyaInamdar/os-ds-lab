#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/json.hpp"

namespace adversary {

enum class PagingObjective {
    Difference,  // faults(A, F) - faults(B, F)
    Belady       // faults(A, F+1) - faults(A, F)
};

struct PagingAdversaryConfig {
    std::string impl_a{"fifo"};
    std::string impl_b{"lru"};  // or "belady"
    PagingObjective objective{PagingObjective::Difference};
    size_t length{13};        // N: length of reference string
    size_t alphabet_size{5};  // K: alphabet size (pages 1..K)
    size_t frames{3};         // F: frame count
    size_t iterations{500};
    size_t restarts{5};
    uint64_t seed{42ULL};
    bool allow_cyclic_starts{true};
};

struct PagingAdversaryResult {
    PagingAdversaryConfig config;
    std::vector<int> best_input;
    int score_a{0};
    int score_b{0};
    int objective_value{0};
    size_t evaluations{0};
    uint64_t seed{0};

    std::string format_input() const;
    os_json::JsonValue to_trace_json(const std::string& which = "a") const;
    void export_trace_to_file(const std::string& filepath, const std::string& which = "a") const;
};

/**
 * Searches for an adversarial reference string using seeded hill-climbing with random restarts.
 */
PagingAdversaryResult find_adversarial_paging(const PagingAdversaryConfig& config);

/**
 * Exhaustive brute-force search over all K^N reference strings (for small N, K).
 */
PagingAdversaryResult find_optimal_paging_brute_force(const PagingAdversaryConfig& config);

struct BeladyEvaluationResult {
    size_t num_seeds{50};
    size_t success_with_cyclic{0};
    size_t success_without_cyclic{0};
    double success_rate_with_cyclic{0.0};
    double success_rate_without_cyclic{0.0};
};

/**
 * Runs Belady anomaly search over multiple seeds with fixed budget,
 * once with and once without cyclic starting permutations.
 */
BeladyEvaluationResult evaluate_belady_search(size_t num_seeds = 50, uint64_t base_seed = 1);

}  // namespace adversary
