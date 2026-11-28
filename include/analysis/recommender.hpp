#pragma once

#include "analysis/features.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace analysis {

struct Recommendation {
    std::string component;
    std::string recommended_implementation;
    std::string reasoning;
    double confidence{1.0};
};

struct EvalInstance {
    std::string component;
    std::string workload;
    uint64_t seed{0};
    std::string param;
    std::string predicted_impl;
    std::string actual_best_impl;
    bool is_correct{false};
    double regret{0.0};
    std::string regret_metric;
    std::string failure_reason;
};

struct RecommenderEvaluationReport {
    size_t total_evaluations{0};
    size_t correct_predictions{0};
    double accuracy{0.0}; // correct / total
    double avg_regret{0.0};
    std::map<std::string, double> component_accuracy;
    std::map<std::string, double> component_avg_regret;
    std::vector<EvalInstance> instances;
    std::vector<std::string> honest_failure_notes;

    std::string format_summary() const;
};

// Component recommendation rules
Recommendation recommend_paging(const PagingFeatures& feat, size_t frames);
Recommendation recommend_allocator(const AllocatorFeatures& feat, size_t total_mem);
Recommendation recommend_scheduler(const SchedulerFeatures& feat);
Recommendation recommend_deadlock(const DeadlockFeatures& feat);

// Held-out seed evaluation harness
RecommenderEvaluationReport evaluate_recommender(
    const std::vector<uint64_t>& held_out_seeds = {2001, 2002, 2003, 2004, 2005}
);

} // namespace analysis
