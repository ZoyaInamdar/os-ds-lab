#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "analysis/features.hpp"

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
    double regret{0.0};          // Raw regret in component quality units
    double regret_percent{0.0};  // Regret as percentage of best option
    std::string regret_metric;
    std::string failure_reason;
    bool is_tie{false};
};

struct ComponentReport {
    std::string component;
    std::string quality_metric_name;
    std::string quality_metric_units;
    size_t total{0};
    size_t correct{0};
    double accuracy{0.0};
    double avg_regret_raw{0.0};      // Raw units
    double avg_regret_percent{0.0};  // Percentage of best option
};

struct BaselineComparison {
    std::string name;
    double overall_accuracy{0.0};
    std::map<std::string, double> component_accuracy;
    std::map<std::string, double> component_avg_regret_raw;
    std::map<std::string, double> component_avg_regret_percent;
};

struct RecommenderEvaluationReport {
    // 1% Decision Rule: Prediction is counted correct when within 1% of the best quality
    std::string decision_rule{
        "A prediction is counted as correct when within 1% of the best quality."};

    size_t total_evaluations{0};
    size_t correct_predictions{0};
    double accuracy{0.0};  // correct / total

    // Ties statistics (evaluations where all options are within 1% of the best quality)
    size_t tie_evaluations{0};
    double tie_percentage{0.0};
    size_t non_tie_evaluations{0};
    size_t non_tie_correct{0};
    double non_tie_accuracy{0.0};

    // Explicit metrics defining the winner for each component
    std::map<std::string, std::string> component_winner_metrics;

    // Per-component breakdown with raw units and percentage of best
    std::map<std::string, ComponentReport> component_reports;

    // Baseline comparisons
    BaselineComparison baseline_first;  // Always first implementation
    BaselineComparison baseline_lru;    // Always LRU for paging, standard heuristic for others

    // Separate unseen parameters evaluation (generalization beyond initial tuning thresholds)
    std::vector<EvalInstance> unseen_param_instances;
    double unseen_params_accuracy{0.0};
    std::map<std::string, ComponentReport> unseen_param_reports;

    std::vector<EvalInstance> instances;
    std::vector<std::string> honest_failure_notes;

    std::string format_summary() const;
};

// Component recommendation rules
Recommendation recommend_paging(const PagingFeatures& feat, size_t frames);
Recommendation recommend_allocator(const AllocatorFeatures& feat, size_t total_mem);
Recommendation recommend_scheduler(const SchedulerFeatures& feat);
Recommendation recommend_deadlock(const DeadlockFeatures& feat);

// Held-out evaluation harness
RecommenderEvaluationReport evaluate_recommender(const std::vector<uint64_t>& held_out_seeds = {
                                                     2001, 2002, 2003, 2004, 2005});

}  // namespace analysis
