#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/test_util.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/mru_replacer.hpp"
#include "paging/optimal_replacer.hpp"
#include "paging/paging_simulation.hpp"
#include "workloads/paging_workloads.hpp"

TEST_CASE("Paging_StandardReferenceString_FaultCounts") {
    // Reference string from classic OS literature:
    // 7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2
    const std::vector<int> ref_string = {7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2};
    const size_t frames = 3;

    FifoReplacer fifo(frames);
    LruReplacer lru(frames);
    ClockReplacer clock(frames);
    OptimalReplacer optimal(frames, ref_string);

    auto m_fifo = run_paging_simulation(fifo, ref_string);
    auto m_lru = run_paging_simulation(lru, ref_string);
    auto m_clock = run_paging_simulation(clock, ref_string);
    auto m_optimal = run_paging_simulation(optimal, ref_string);

    // Assert exact verified counts: FIFO = 10 faults, LRU = 9 faults
    CHECK_EQ(m_fifo.faults, 10);
    CHECK_EQ(m_fifo.hits, 3);

    CHECK_EQ(m_lru.faults, 9);
    CHECK_EQ(m_lru.hits, 4);

    // Optimal must have fewer or equal faults than every other policy
    CHECK(m_optimal.faults <= m_fifo.faults);
    CHECK(m_optimal.faults <= m_lru.faults);
    CHECK(m_optimal.faults <= m_clock.faults);
}

TEST_CASE("Paging_Belady_Anomaly_FIFO") {
    // String: 1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5
    // With 3 frames: 9 faults
    // With 4 frames: 10 faults (demonstrating Belady's Anomaly where more frames -> more faults!)
    const std::vector<int> belady_string = {1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5};

    FifoReplacer fifo_3(3);
    auto m3 = run_paging_simulation(fifo_3, belady_string);
    CHECK_EQ(m3.faults, 9);

    FifoReplacer fifo_4(4);
    auto m4 = run_paging_simulation(fifo_4, belady_string);
    CHECK_EQ(m4.faults, 10);

    // Verify Belady's anomaly holds: faults with 4 frames > faults with 3 frames
    CHECK(m4.faults > m3.faults);

    // Verify that stack algorithms like LRU do NOT suffer from Belady's anomaly
    LruReplacer lru_3(3);
    auto lru_m3 = run_paging_simulation(lru_3, belady_string);

    LruReplacer lru_4(4);
    auto lru_m4 = run_paging_simulation(lru_4, belady_string);

    CHECK(lru_m4.faults <= lru_m3.faults);
}

TEST_CASE("Paging_EdgeCase_SingleFrame") {
    // With 1 frame, any access different from the immediately preceding one is a fault
    const std::vector<int> seq = {1, 2, 2, 3, 3, 3, 1};
    // Accesses:
    // 1 -> fault (cold)
    // 2 -> fault
    // 2 -> hit
    // 3 -> fault
    // 3 -> hit
    // 3 -> hit
    // 1 -> fault
    // Total faults: 4, hits: 3
    FifoReplacer fifo(1);
    LruReplacer lru(1);
    ClockReplacer clock(1);
    OptimalReplacer opt(1, seq);

    auto m_fifo = run_paging_simulation(fifo, seq);
    auto m_lru = run_paging_simulation(lru, seq);
    auto m_clock = run_paging_simulation(clock, seq);
    auto m_opt = run_paging_simulation(opt, seq);

    CHECK_EQ(m_fifo.faults, 4);
    CHECK_EQ(m_fifo.hits, 3);
    CHECK_EQ(m_lru.faults, 4);
    CHECK_EQ(m_lru.hits, 3);
    CHECK_EQ(m_clock.faults, 4);
    CHECK_EQ(m_clock.hits, 3);
    CHECK_EQ(m_opt.faults, 4);
    CHECK_EQ(m_opt.hits, 3);
}

TEST_CASE("Paging_EdgeCase_FramesExceedDistinctPages") {
    // When capacity >= distinct pages, there are only cold-start faults and 0 evictions
    const std::vector<int> seq = {1, 2, 3, 1, 2, 3, 1, 2, 3};  // 3 distinct pages
    const size_t frames = 5;

    FifoReplacer fifo(frames);
    LruReplacer lru(frames);
    ClockReplacer clock(frames);
    OptimalReplacer opt(frames, seq);

    auto m_fifo = run_paging_simulation(fifo, seq);
    auto m_lru = run_paging_simulation(lru, seq);
    auto m_clock = run_paging_simulation(clock, seq);
    auto m_opt = run_paging_simulation(opt, seq);

    CHECK_EQ(m_fifo.faults, 3);
    CHECK_EQ(m_fifo.hits, 6);
    CHECK_EQ(m_lru.faults, 3);
    CHECK_EQ(m_lru.hits, 6);
    CHECK_EQ(m_clock.faults, 3);
    CHECK_EQ(m_clock.hits, 6);
    CHECK_EQ(m_opt.faults, 3);
    CHECK_EQ(m_opt.hits, 6);
}

TEST_CASE("Paging_EdgeCase_EmptyReferenceString") {
    const std::vector<int> empty_seq = {};
    FifoReplacer fifo(4);
    LruReplacer lru(4);
    ClockReplacer clock(4);
    OptimalReplacer opt(4, empty_seq);

    auto m_fifo = run_paging_simulation(fifo, empty_seq);
    auto m_lru = run_paging_simulation(lru, empty_seq);
    auto m_clock = run_paging_simulation(clock, empty_seq);
    auto m_opt = run_paging_simulation(opt, empty_seq);

    CHECK_EQ(m_fifo.faults, 0);
    CHECK_EQ(m_fifo.hits, 0);
    CHECK_DOUBLE_CLOSE(m_fifo.hit_ratio, 0.0, 1e-9);

    CHECK_EQ(m_lru.faults, 0);
    CHECK_EQ(m_lru.hits, 0);

    CHECK_EQ(m_clock.faults, 0);
    CHECK_EQ(m_clock.hits, 0);

    CHECK_EQ(m_opt.faults, 0);
    CHECK_EQ(m_opt.hits, 0);
}

TEST_CASE("Paging_WorkloadGenerators_Determinism") {
    uint64_t seed = 999ULL;
    auto seq1 = workloads::generate_uniform_random(100, 20, seed);
    auto seq2 = workloads::generate_uniform_random(100, 20, seed);
    CHECK_EQ(seq1.size(), 100);
    CHECK_EQ(seq1, seq2);

    auto loc1 = workloads::generate_locality_heavy(100, 50, seed);
    auto loc2 = workloads::generate_locality_heavy(100, 50, seed);
    CHECK_EQ(loc1.size(), 100);
    CHECK_EQ(loc1, loc2);

    auto loop = workloads::generate_sequential_loops(20, 5, seed);
    CHECK_EQ(loop.size(), 20);
    CHECK_EQ(loop[0], 0);
    CHECK_EQ(loop[4], 4);
    CHECK_EQ(loop[5], 0);

    auto ws1 = workloads::generate_working_set_shift(100, 50, 10, 25, seed);
    auto ws2 = workloads::generate_working_set_shift(100, 50, 10, 25, seed);
    CHECK_EQ(ws1.size(), 100);
    CHECK_EQ(ws1, ws2);
}

TEST_CASE("Paging_Mru_EvictionOrderAndLoopHitRate") {
    // 1. Verify MRU eviction order:
    // Capacity 3 frames
    MruReplacer mru(3);
    CHECK(mru.access(1) == false);  // fault, frames: [1]
    CHECK(mru.access(2) == false);  // fault, frames: [2, 1]
    CHECK(mru.access(3) == false);  // fault, frames: [3, 2, 1] - MRU is 3

    // Accessing 4 should evict MRU page 3
    CHECK(mru.access(4) == false);  // fault
    CHECK_EQ(mru.last_evicted(), 3);
    // Now resident: [4, 2, 1] - MRU is 4

    // Access 1: resident hit, promotes 1 to MRU
    CHECK(mru.access(1) == true);
    // Now resident: [1, 4, 2] - MRU is 1

    // Access 5: should evict MRU page 1
    CHECK(mru.access(5) == false);
    CHECK_EQ(mru.last_evicted(), 1);

    // 2. Loop superior hit rate:
    // Sequential cyclic loop of period 5 on 4 frames:
    // 0, 1, 2, 3, 4, 0, 1, 2, 3, 4, ... for 100 accesses
    auto loop_ref = workloads::generate_sequential_loops(100, 5, 42ULL);
    FifoReplacer fifo_loop(4);
    LruReplacer lru_loop(4);
    MruReplacer mru_loop(4);

    auto sim_fifo = run_paging_simulation(fifo_loop, loop_ref);
    auto sim_lru = run_paging_simulation(lru_loop, loop_ref);
    auto sim_mru = run_paging_simulation(mru_loop, loop_ref);

    // FIFO and LRU suffer complete cyclic thrashing (0 hits)
    CHECK_EQ(sim_fifo.hits, 0UL);
    CHECK_EQ(sim_lru.hits, 0UL);

    // MRU preserves F-1 resident frames and hits on every loop pass
    CHECK(sim_mru.hits > 0UL);
    CHECK(sim_mru.hit_ratio > 0.50);
}
