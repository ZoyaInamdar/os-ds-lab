#include <vector>

#include "common/opcount.hpp"
#include "common/test_util.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "workloads/process_workloads.hpp"

TEST_CASE("OpCount_HandComputed_SortedListTinyCase") {
    // Test (b): hand-computed count for a tiny case.
    // Inserting 3 known items (bursts: 10, 5, 8) into SortedListScheduler:
    // - p1(10): list is empty, 0 comparisons.
    // - p2(5): compares 5 < 10 (1 cmp, inserted at head).
    // - p3(8): compares 8 < 5 (false, 1 cmp), then 8 < 10 (true, 1 cmp). Total for p3 = 2 cmps.
    // Total exact comparisons: 0 + 1 + 2 = 3.
    SortedListScheduler list(SchedKeyType::BurstTime);

    Process p1;
    p1.pid = 1;
    p1.burst = 10;
    p1.remaining = 10;
    Process p2;
    p2.pid = 2;
    p2.burst = 5;
    p2.remaining = 5;
    Process p3;
    p3.pid = 3;
    p3.burst = 8;
    p3.remaining = 8;

    OS_OPCOUNTS_RESET();
    list.add(&p1);
    list.add(&p2);
    list.add(&p3);
    auto snap = OS_OPCOUNTS_SNAPSHOT();

#ifdef OS_COUNT_OPS
    CHECK_EQ(snap.comparisons, 3ULL);
    CHECK(snap.pointer_visits > 0);
#else
    CHECK_EQ(snap.comparisons, 0ULL);
#endif
}

TEST_CASE("OpCount_HeapVsAvl_ExpectedDirectionAndDeterminism") {
    // Test (c): heap vs AVL counts differ in expected direction for N=10,000,
    // and counts are reproducible across runs.
    const size_t N = 10000;
    auto procs1 = workloads::generate_many_short_jobs(N, 42ULL);
    auto procs2 = workloads::generate_many_short_jobs(N, 42ULL);

    // Run 1: Heap
    HeapScheduler heap1(SchedKeyType::RemainingTime);
    OS_OPCOUNTS_RESET();
    for (auto& p : procs1) {
        heap1.add(&p);
    }
    auto snap_heap1 = OS_OPCOUNTS_SNAPSHOT();

    // Run 2: Heap (reproducibility check)
    HeapScheduler heap2(SchedKeyType::RemainingTime);
    OS_OPCOUNTS_RESET();
    for (auto& p : procs2) {
        heap2.add(&p);
    }
    auto snap_heap2 = OS_OPCOUNTS_SNAPSHOT();

    // Run 1: AVL
    AvlScheduler avl1(SchedKeyType::RemainingTime);
    OS_OPCOUNTS_RESET();
    for (auto& p : procs1) {
        avl1.add(&p);
    }
    auto snap_avl1 = OS_OPCOUNTS_SNAPSHOT();

    // Run 2: AVL (reproducibility check)
    AvlScheduler avl2(SchedKeyType::RemainingTime);
    OS_OPCOUNTS_RESET();
    for (auto& p : procs2) {
        avl2.add(&p);
    }
    auto snap_avl2 = OS_OPCOUNTS_SNAPSHOT();

    (void)snap_heap1;
    (void)snap_heap2;
    (void)snap_avl1;
    (void)snap_avl2;

#ifdef OS_COUNT_OPS
    // In random data, AVL tree insertion traverses from root to leaf making ~log2(N)
    // comparisons per insert (~130,000 total cmps).
    // Binary heap insertion percolates up only ~1-2 levels on average (~20,000 cmps).
    CHECK(snap_avl1.comparisons > snap_heap1.comparisons);

    // AVL performs tree rotations
    CHECK(snap_avl1.rotations_swaps > 0);

    // Heap performs array swaps
    CHECK(snap_heap1.rotations_swaps > 0);

    // Assert exact determinism
    CHECK_EQ(snap_heap1.comparisons, snap_heap2.comparisons);
    CHECK_EQ(snap_heap1.pointer_visits, snap_heap2.pointer_visits);
    CHECK_EQ(snap_heap1.rotations_swaps, snap_heap2.rotations_swaps);

    CHECK_EQ(snap_avl1.comparisons, snap_avl2.comparisons);
    CHECK_EQ(snap_avl1.pointer_visits, snap_avl2.pointer_visits);
    CHECK_EQ(snap_avl1.rotations_swaps, snap_avl2.rotations_swaps);
#else
    CHECK_EQ(snap_heap1.comparisons, 0ULL);
    CHECK_EQ(snap_avl1.comparisons, 0ULL);
#endif
}
