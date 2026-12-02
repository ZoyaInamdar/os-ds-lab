#include <cmath>
#include <iostream>
#include <vector>

#include "analysis/features.hpp"
#include "analysis/mattson.hpp"
#include "analysis/recommender.hpp"
#include "common/test_util.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "workloads/paging_workloads.hpp"

using namespace analysis;

TEST_CASE("Analysis_TinyHandComputed_StackDistances") {
    // Reference string: 1, 2, 3, 1, 4, 1
    // Hand trace:
    // 1: cold miss (INF), stack: [1]
    // 2: cold miss (INF), stack: [2, 1]
    // 3: cold miss (INF), stack: [3, 2, 1]
    // 1: hit at pos 3 -> dist 3, stack: [1, 3, 2]
    // 4: cold miss (INF), stack: [4, 1, 3, 2]
    // 1: hit at pos 2 -> dist 2, stack: [1, 4, 3, 2]
    const std::vector<int> ref = {1, 2, 3, 1, 4, 1};

    auto simple_res = compute_mrc_simple(ref, 4);
    auto fast_res = compute_mrc_fast(ref, 4);

    const std::vector<size_t> expected_dists = {
        INFINITE_DISTANCE, INFINITE_DISTANCE, INFINITE_DISTANCE, 3, INFINITE_DISTANCE, 2};

    CHECK_EQ(simple_res.stack_distances.size(), ref.size());
    CHECK_EQ(fast_res.stack_distances.size(), ref.size());

    for (size_t i = 0; i < ref.size(); ++i) {
        CHECK_EQ(simple_res.stack_distances[i], expected_dists[i]);
        CHECK_EQ(fast_res.stack_distances[i], expected_dists[i]);
    }

    CHECK_EQ(fast_res.cold_misses, 4UL);

    // Frame 1: 0 hits -> miss ratio 1.0 (6/6)
    CHECK(std::abs(fast_res.miss_ratio(1) - 1.0) < 1e-9);
    CHECK(std::abs(fast_res.hit_ratio(1) - 0.0) < 1e-9);

    // Frame 2: 1 hit (access 6, dist 2) -> miss ratio 5/6 = 0.8333333333
    CHECK(std::abs(fast_res.miss_ratio(2) - (5.0 / 6.0)) < 1e-9);
    CHECK(std::abs(fast_res.hit_ratio(2) - (1.0 / 6.0)) < 1e-9);

    // Frame 3: 2 hits (access 4 [dist 3] and access 6 [dist 2]) -> miss ratio 4/6
    CHECK(std::abs(fast_res.miss_ratio(3) - (4.0 / 6.0)) < 1e-9);
    CHECK(std::abs(fast_res.hit_ratio(3) - (2.0 / 6.0)) < 1e-9);

    // Frame 4: 2 hits -> miss ratio 4/6
    CHECK(std::abs(fast_res.miss_ratio(4) - (4.0 / 6.0)) < 1e-9);
    CHECK(std::abs(fast_res.hit_ratio(4) - (2.0 / 6.0)) < 1e-9);
}

TEST_CASE("Analysis_FastAndSimple_Agree_AllStrings") {
    const std::vector<size_t> lengths = {20, 100, 500};
    const std::vector<int> alphabets = {5, 20, 50};

    uint64_t seed = 777ULL;
    for (size_t len : lengths) {
        for (int k : alphabets) {
            auto ref = workloads::generate_uniform_random(len, k, seed++);
            auto res_simple = compute_mrc_simple(ref, 30);
            auto res_fast = compute_mrc_fast(ref, 30);

            CHECK_EQ(res_simple.stack_distances.size(), res_fast.stack_distances.size());
            for (size_t i = 0; i < ref.size(); ++i) {
                CHECK_EQ(res_simple.stack_distances[i], res_fast.stack_distances[i]);
            }
            CHECK_EQ(res_simple.cold_misses, res_fast.cold_misses);
            for (size_t f = 1; f <= 30; ++f) {
                CHECK(std::abs(res_simple.miss_ratio(f) - res_fast.miss_ratio(f)) < 1e-12);
                CHECK(std::abs(res_simple.hit_ratio(f) - res_fast.hit_ratio(f)) < 1e-12);
            }
        }
    }
}

TEST_CASE("Analysis_MattsonVsRealLruReplacer_ExactMatch_20RandomStrings") {
    // Verify on 20 distinct random strings of length 300 with varying page sets
    const size_t num_strings = 20;
    const size_t ref_len = 300;
    const size_t max_frames_to_test = 15;

    for (size_t s = 1; s <= num_strings; ++s) {
        uint64_t seed = 1000ULL + s * 17ULL;
        int alphabet_size = 10 + static_cast<int>(s % 15);
        auto ref = workloads::generate_uniform_random(ref_len, alphabet_size, seed);

        auto mrc = compute_mattson_mrc(ref, max_frames_to_test);

        for (size_t f = 1; f <= max_frames_to_test; ++f) {
            LruReplacer real_lru(f);
            auto sim_res = run_paging_simulation(real_lru, ref);

            double real_miss_ratio =
                static_cast<double>(sim_res.faults) / static_cast<double>(ref_len);
            double mrc_miss_ratio = mrc.miss_ratio(f);

            CHECK(std::abs(mrc_miss_ratio - real_miss_ratio) < 1e-12);
            CHECK(std::abs(mrc.hit_ratio(f) - sim_res.hit_ratio) < 1e-12);
        }
    }
}

TEST_CASE("Analysis_Recommender_Evaluation_Deterministic") {
    const std::vector<uint64_t> test_seeds = {2001, 2002, 2003};
    auto report1 = evaluate_recommender(test_seeds);
    auto report2 = evaluate_recommender(test_seeds);

    CHECK_EQ(report1.total_evaluations, report2.total_evaluations);
    CHECK_EQ(report1.correct_predictions, report2.correct_predictions);
    CHECK(std::abs(report1.accuracy - report2.accuracy) < 1e-12);

    CHECK(report1.accuracy >= 0.70);  // Must achieve strong held-out predictive accuracy
    CHECK(report1.total_evaluations > 0);

    // Verify per-component reports exist and have regret percentages and units
    CHECK_EQ(report1.component_reports.size(), 4UL);
    for (const auto& kv : report1.component_reports) {
        const auto& cr = kv.second;
        CHECK(!cr.component.empty());
        CHECK(!cr.quality_metric_name.empty());
        CHECK(!cr.quality_metric_units.empty());
        CHECK(cr.total > 0);
        CHECK(cr.avg_regret_percent >= 0.0);
    }

    // Verify baseline comparisons exist
    CHECK(report1.accuracy >= report1.baseline_first.overall_accuracy);

    // Verify unseen parameters evaluation
    CHECK(report1.unseen_params_accuracy >= 0.60);

    for (size_t i = 0; i < report1.instances.size(); ++i) {
        CHECK_EQ(report1.instances[i].predicted_impl, report2.instances[i].predicted_impl);
        CHECK_EQ(report1.instances[i].actual_best_impl, report2.instances[i].actual_best_impl);
        CHECK_EQ(report1.instances[i].is_correct, report2.instances[i].is_correct);
        CHECK(std::abs(report1.instances[i].regret - report2.instances[i].regret) < 1e-12);
    }
}

TEST_CASE("Analysis_MattsonVsLru_BenchmarkScale_ExactHitCount_AllWorkloads") {
    const size_t benchmark_len = 100000;
    const int num_pages = 100;
    const uint64_t seed = 1338ULL;
    const size_t max_frames = 64;

    const std::vector<std::string> workloads = {"uniform_random", "locality_heavy",
                                                "sequential_loops", "working_set_shift"};

    for (const auto& w_name : workloads) {
        std::vector<int> ref;
        if (w_name == "uniform_random") {
            ref = workloads::generate_uniform_random(benchmark_len, num_pages, seed);
        } else if (w_name == "locality_heavy") {
            ref = workloads::generate_locality_heavy(benchmark_len, num_pages, seed, 0.8, 0.2);
        } else if (w_name == "sequential_loops") {
            ref = workloads::generate_sequential_loops(benchmark_len, 50, seed);
        } else {
            ref = workloads::generate_working_set_shift(benchmark_len, num_pages, 20, 10000, seed);
        }

        auto mrc = compute_mattson_mrc(ref, max_frames);

        for (size_t f = 1; f <= max_frames; ++f) {
            LruReplacer lru(f);
            auto sim = run_paging_simulation(lru, ref);

            // Assert EXACT integer equality of hit count and miss count
            CHECK_EQ(mrc.hit_count(f), sim.hits);
            CHECK_EQ(mrc.miss_count(f), sim.faults);

            // Hit ratio equality within floating point precision
            CHECK(std::abs(mrc.hit_ratio(f) - sim.hit_ratio) < 1e-12);
            CHECK(std::abs(mrc.miss_ratio(f) - (static_cast<double>(sim.faults) /
                                                static_cast<double>(benchmark_len))) < 1e-12);
        }
    }
}
