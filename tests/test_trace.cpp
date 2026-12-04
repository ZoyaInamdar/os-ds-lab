#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "common/json.hpp"
#include "common/test_util.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "trace/trace_runner.hpp"

using os_json::JsonValue;

TEST_CASE("Trace_ValidJsonStructure_AllComponents") {
    // 1. Paging
    trace::TraceConfig p_cfg{"paging", "fifo", "demo_13", 42ULL, 200};
    JsonValue p_json = trace::generate_trace(p_cfg);
    std::string p_dump = p_json.dump();
    JsonValue p_parsed = JsonValue::parse(p_dump);
    CHECK(p_parsed.is_object());
    CHECK_EQ(p_parsed.get("component").as_string(), "paging");
    CHECK(p_parsed.has_key("summary"));
    CHECK(p_parsed.has_key("steps"));
    CHECK(p_parsed.get("steps").is_array());
    CHECK_EQ(p_parsed.get("steps").as_array().size(), 13);

    // 2. Scheduler
    trace::TraceConfig s_cfg{"scheduler", "heap", "demo_small", 42ULL, 200};
    JsonValue s_json = trace::generate_trace(s_cfg);
    std::string s_dump = s_json.dump();
    JsonValue s_parsed = JsonValue::parse(s_dump);
    CHECK_EQ(s_parsed.get("component").as_string(), "scheduler");
    CHECK(s_parsed.has_key("ticks"));
    CHECK(s_parsed.has_key("processes"));
    CHECK(s_parsed.get("ticks").is_array());
    CHECK(s_parsed.get("processes").is_array());

    // 3. Allocator
    trace::TraceConfig a_cfg{"allocator", "freelist_firstfit", "demo_frag", 42ULL, 200};
    JsonValue a_json = trace::generate_trace(a_cfg);
    std::string a_dump = a_json.dump();
    JsonValue a_parsed = JsonValue::parse(a_dump);
    CHECK_EQ(a_parsed.get("component").as_string(), "allocator");
    CHECK(a_parsed.has_key("summary"));
    CHECK(a_parsed.has_key("steps"));
    CHECK(a_parsed.get("steps").is_array());
    CHECK_EQ(a_parsed.get("steps").as_array().size(), 5);

    // 4. Deadlock
    trace::TraceConfig d_cfg{"deadlock", "adj_list", "dining_philosophers_deadlocked", 42ULL, 200};
    JsonValue d_json = trace::generate_trace(d_cfg);
    std::string d_dump = d_json.dump();
    JsonValue d_parsed = JsonValue::parse(d_dump);
    CHECK_EQ(d_parsed.get("component").as_string(), "deadlock");
    CHECK(d_parsed.has_key("summary"));
    CHECK(d_parsed.has_key("steps"));
    CHECK(d_parsed.get("summary").get("deadlock_detected").as_bool());
}

TEST_CASE("Trace_DeterministicOutput_SameSeed") {
    trace::TraceConfig cfg{"scheduler", "heap", "many_short", 999ULL, 100};
    JsonValue json1 = trace::generate_trace(cfg);
    JsonValue json2 = trace::generate_trace(cfg);

    CHECK_EQ(json1.dump(), json2.dump());

    trace::TraceConfig cfg_alloc{"allocator", "buddy", "random_alloc_free", 777ULL, 50};
    JsonValue a1 = trace::generate_trace(cfg_alloc);
    JsonValue a2 = trace::generate_trace(cfg_alloc);
    CHECK_EQ(a1.dump(), a2.dump());
}

TEST_CASE("Trace_PagingFaultCount_MatchesReplacerOwnCount") {
    // Test on FIFO
    trace::TraceConfig fifo_cfg{"paging", "fifo", "demo_13", 42ULL, 200};
    JsonValue fifo_trace = trace::generate_trace(fifo_cfg);

    size_t trace_fault_count = 0;
    for (const auto& step : fifo_trace.get("steps").as_array()) {
        if (!step.get("hit").as_bool()) {
            trace_fault_count++;
        }
    }
    CHECK_EQ(trace_fault_count, 10);
    CHECK_EQ(fifo_trace.get("summary").get("faults").as_int(), 10);

    // Test on LRU
    trace::TraceConfig lru_cfg{"paging", "lru", "demo_13", 42ULL, 200};
    JsonValue lru_trace = trace::generate_trace(lru_cfg);

    size_t lru_fault_count = 0;
    for (const auto& step : lru_trace.get("steps").as_array()) {
        if (!step.get("hit").as_bool()) {
            lru_fault_count++;
        }
    }
    CHECK_EQ(lru_fault_count, 9);
    CHECK_EQ(lru_trace.get("summary").get("faults").as_int(), 9);

    // Assert first divergence between FIFO and LRU frame contents on demo_13
    const auto& fifo_steps = fifo_trace.get("steps").as_array();
    const auto& lru_steps = lru_trace.get("steps").as_array();
    CHECK_EQ(fifo_steps.size(), 13);
    CHECK_EQ(lru_steps.size(), 13);

    size_t first_divergence_access = 0;
    for (size_t i = 0; i < fifo_steps.size(); ++i) {
        std::vector<int> f_frames;
        for (const auto& v : fifo_steps[i].get("frames").as_array()) f_frames.push_back(v.as_int());
        std::sort(f_frames.begin(), f_frames.end());

        std::vector<int> l_frames;
        for (const auto& v : lru_steps[i].get("frames").as_array()) l_frames.push_back(v.as_int());
        std::sort(l_frames.begin(), l_frames.end());

        if (f_frames != l_frames) {
            first_divergence_access = i + 1;  // 1-based access number
            break;
        }
    }
    CHECK_EQ(first_divergence_access, 6);
    // At access 6 (step index 5), FIFO evicted 0, LRU evicted 1
    CHECK_EQ(fifo_steps[5].get("evicted").as_int(), 0);
    CHECK_EQ(lru_steps[5].get("evicted").as_int(), 1);
    // At access 7 (step index 6, page 0), FIFO faults and LRU hits
    CHECK_EQ(fifo_steps[6].get("hit").as_bool(), false);
    CHECK_EQ(lru_steps[6].get("hit").as_bool(), true);
}

TEST_CASE("Trace_Deadlock_DiningDeadlockedVsSafe") {
    // Deadlocked variant must detect cycle
    trace::TraceConfig dead_cfg{"deadlock", "adj_list", "dining_philosophers_deadlocked", 42ULL,
                                200};
    JsonValue dead_json = trace::generate_trace(dead_cfg);
    CHECK(dead_json.get("summary").get("deadlock_detected").as_bool());
    CHECK_EQ(dead_json.get("summary").get("cycle_length").as_int(), 5);

    // Safe variant must not detect cycle
    trace::TraceConfig safe_cfg{"deadlock", "adj_list", "dining_philosophers_safe", 42ULL, 200};
    JsonValue safe_json = trace::generate_trace(safe_cfg);
    CHECK(!safe_json.get("summary").get("deadlock_detected").as_bool());
    CHECK_EQ(safe_json.get("summary").get("cycle_length").as_int(), 0);

    // 3-process cycle vs safe DAG
    JsonValue cycle3 = trace::generate_trace({"deadlock", "adj_list", "cycle_3proc", 42ULL, 200});
    CHECK(cycle3.get("summary").get("deadlock_detected").as_bool());
    CHECK_EQ(cycle3.get("summary").get("cycle_length").as_int(), 3);

    JsonValue dag_safe = trace::generate_trace({"deadlock", "adj_list", "dag_safe", 42ULL, 200});
    CHECK(!dag_safe.get("summary").get("deadlock_detected").as_bool());

    // Banker's safe avoidance vs Greedy unsafe allocation
    JsonValue banker_safe = trace::generate_trace({"deadlock", "bankers", "bankers_textbook", 42ULL, 200});
    CHECK_EQ(banker_safe.get("mode").as_string(), "bankers");
    CHECK(banker_safe.get("summary").get("safe").as_bool());
    CHECK(!banker_safe.get("summary").get("deadlock_detected").as_bool());

    JsonValue banker_unsafe = trace::generate_trace({"deadlock", "bankers_greedy", "bankers_textbook", 42ULL, 200});
    CHECK(!banker_unsafe.get("summary").get("safe").as_bool());
    CHECK(banker_unsafe.get("summary").get("deadlock_detected").as_bool());
}

TEST_CASE("Trace_GenerateAllDemoTraces_WritesAllFiles") {
    std::string test_dir = "results/test_traces_demo";
    auto files = trace::generate_all_demo_traces(test_dir, 50);

    CHECK_EQ(files.size(), 17);
    for (const auto& f : files) {
        CHECK(std::filesystem::exists(f));
        std::ifstream ifs(f);
        std::string content((std::istreambuf_iterator<char>(ifs)),
                            std::istreambuf_iterator<char>());
        CHECK(!content.empty());
        JsonValue parsed = JsonValue::parse(content);
        CHECK(parsed.is_object());
    }

    // Clean up test dir
    std::filesystem::remove_all(test_dir);
}

TEST_CASE("Trace_BundleAndValidateRoundTrip") {
    std::string tmp_root = "results/test_bundle_tmp";
    std::string traces_dir = tmp_root + "/traces";
    std::string csv_dir = tmp_root + "/results";
    std::string fonts_dir = tmp_root + "/fonts";
    std::string bundle_js = tmp_root + "/demo_bundle.js";

    std::filesystem::remove_all(tmp_root);
    std::filesystem::create_directories(csv_dir);
    std::filesystem::create_directories(fonts_dir);

    auto files = trace::generate_all_demo_traces(traces_dir, 50);
    CHECK_EQ(files.size(), 17);

    for (const char* name : {"paging.csv", "scheduler.csv", "allocator.csv", "deadlock.csv"}) {
        std::ofstream ofs(csv_dir + "/" + name);
        ofs << "component,implementation,workload,seed,trial,param,metric,value\n";
        ofs << "paging,FIFO,locality_heavy,42,1,frames=4,hit_ratio,0.5\n";
    }

    trace::build_demo_bundle(traces_dir, csv_dir, fonts_dir, bundle_js);
    CHECK(std::filesystem::exists(bundle_js));
    CHECK(trace::validate_demo_artifacts(traces_dir, bundle_js, tmp_root));

    std::filesystem::remove_all(tmp_root);
}
