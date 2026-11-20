#include "common/test_util.hpp"
#include "common/json.hpp"
#include "trace/trace_runner.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"

#include <filesystem>
#include <fstream>
#include <string>
#include <cstddef>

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
}

TEST_CASE("Trace_Deadlock_DiningDeadlockedVsSafe") {
    // Deadlocked variant must detect cycle
    trace::TraceConfig dead_cfg{"deadlock", "adj_list", "dining_philosophers_deadlocked", 42ULL, 200};
    JsonValue dead_json = trace::generate_trace(dead_cfg);
    CHECK(dead_json.get("summary").get("deadlock_detected").as_bool());
    CHECK_EQ(dead_json.get("summary").get("cycle_length").as_int(), 5);

    // Safe variant must not detect cycle
    trace::TraceConfig safe_cfg{"deadlock", "adj_list", "dining_philosophers_safe", 42ULL, 200};
    JsonValue safe_json = trace::generate_trace(safe_cfg);
    CHECK(!safe_json.get("summary").get("deadlock_detected").as_bool());
    CHECK_EQ(safe_json.get("summary").get("cycle_length").as_int(), 0);
}

TEST_CASE("Trace_GenerateAllDemoTraces_WritesAllFiles") {
    std::string test_dir = "results/test_traces_demo";
    auto files = trace::generate_all_demo_traces(test_dir, 50);

    CHECK_EQ(files.size(), 13);
    for (const auto& f : files) {
        CHECK(std::filesystem::exists(f));
        std::ifstream ifs(f);
        std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        CHECK(!content.empty());
        JsonValue parsed = JsonValue::parse(content);
        CHECK(parsed.is_object());
    }

    // Clean up test dir
    std::filesystem::remove_all(test_dir);
}
