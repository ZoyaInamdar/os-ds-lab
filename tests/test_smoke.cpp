#include "common/test_util.hpp"
#include "common/types.hpp"
#include "common/timer.hpp"
#include "common/rng.hpp"
#include "common/csv_logger.hpp"

#include <cstdio>
#include <fstream>
#include <string>
#include <thread>
#include <vector>
#include <cstdint>

TEST_CASE("SmokeTest_BasicAssertions") {
    int a = 42;
    int b = 42;
    int c = 100;
    CHECK(a == b);
    CHECK_EQ(a, b);
    CHECK_NE(a, c);
}

TEST_CASE("SmokeTest_TypesInitialization") {
    Process p;
    p.pid = 1;
    p.arrival = 0;
    p.burst = 10;
    p.remaining = 10;
    p.priority = 2;
    p.state = ProcState::Ready;

    CHECK_EQ(p.pid, 1);
    CHECK_EQ(p.arrival, 0);
    CHECK_EQ(p.burst, 10);
    CHECK_EQ(p.remaining, 10);
    CHECK_EQ(p.priority, 2);
    CHECK(p.state == ProcState::Ready);
    CHECK_EQ(p.start_time, -1);
    CHECK_EQ(p.finish_time, -1);
}

TEST_CASE("SmokeTest_Timer") {
    Timer timer;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    uint64_t ns = timer.elapsed_ns();
    CHECK(ns > 0);
    CHECK(timer.elapsed_us() > 0.0);
    CHECK(timer.elapsed_ms() > 0.0);
}

TEST_CASE("SmokeTest_RNG_Determinism") {
    uint64_t seed = 42;
    RNG rng1(seed);
    RNG rng2(seed);

    for (int i = 0; i < 20; ++i) {
        CHECK_EQ(rng1.uniform_int<int>(0, 1000), rng2.uniform_int<int>(0, 1000));
    }
}

TEST_CASE("SmokeTest_CSVLogger") {
    const std::string test_csv_path = "results/test_smoke_metrics.csv";
    std::remove(test_csv_path.c_str());

    {
        CSVLogger logger(test_csv_path);
        logger.log("paging", "lru", "random", 12345ULL, 1, "frames=4", "page_faults", 42.0);
        logger.log("paging", "fifo", "random", 12345ULL, 1, "frames=4", "page_faults", 58.0);
    }

    // Verify written contents
    std::ifstream file(test_csv_path);
    CHECK(file.is_open());

    std::string header;
    std::getline(file, header);
    CHECK_EQ(header, "component,implementation,workload,seed,trial,param,metric,value");

    std::string row1;
    std::getline(file, row1);
    CHECK_EQ(row1, "paging,lru,random,12345,1,frames=4,page_faults,42");

    std::string row2;
    std::getline(file, row2);
    CHECK_EQ(row2, "paging,fifo,random,12345,1,frames=4,page_faults,58");

    file.close();
    std::remove(test_csv_path.c_str());
}
