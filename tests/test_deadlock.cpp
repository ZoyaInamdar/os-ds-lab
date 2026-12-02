#include <cstdint>
#include <vector>

#include "common/test_util.hpp"
#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "deadlock/bankers_algorithm.hpp"
#include "workloads/deadlock_workloads.hpp"

TEST_CASE("Deadlock_HandDrawn_2Process_Cycle") {
    // P1 holds R1, requests R2
    // P2 holds R2, requests R1
    AdjListDetector list_det;
    AdjMatrixDetector mat_det;

    for (auto* det : std::vector<IDeadlockDetector*>{&list_det, &mat_det}) {
        det->add_process(1);
        det->add_process(2);
        det->add_resource(1);
        det->add_resource(2);

        det->add_assignment_edge(1, 1);  // R1 -> P1 (R1 held by P1)
        det->add_request_edge(1, 2);     // P1 -> R2 (P1 waits for R2)
        det->add_assignment_edge(2, 2);  // R2 -> P2 (R2 held by P2)
        det->add_request_edge(2, 1);     // P2 -> R1 (P2 waits for R1)
    }

    auto cycle_list = list_det.detect();
    auto cycle_mat = mat_det.detect();

    std::vector<Pid> expected = {1, 2};
    CHECK_EQ(cycle_list, expected);
    CHECK_EQ(cycle_mat, expected);

    // Break deadlock by removing P2's request edge
    list_det.remove_edge_request(2, 1);
    mat_det.remove_edge_request(2, 1);

    CHECK_EQ(list_det.detect().size(), 0);
    CHECK_EQ(mat_det.detect().size(), 0);
}

TEST_CASE("Deadlock_NoDeadlock_DAG") {
    AdjListDetector list_det;
    AdjMatrixDetector mat_det;

    for (auto* det : std::vector<IDeadlockDetector*>{&list_det, &mat_det}) {
        workloads::build_chain_graph(*det, 50);
    }

    CHECK(list_det.detect().empty());
    CHECK(mat_det.detect().empty());
}

TEST_CASE("Deadlock_3Process_Cycle") {
    // P1 -> R1 -> P2 -> R2 -> P3 -> R3 -> P1
    AdjListDetector list_det;
    AdjMatrixDetector mat_det;

    for (auto* det : std::vector<IDeadlockDetector*>{&list_det, &mat_det}) {
        det->add_process(10);
        det->add_process(20);
        det->add_process(30);
        det->add_resource(1);
        det->add_resource(2);
        det->add_resource(3);

        det->add_request_edge(10, 1);
        det->add_assignment_edge(1, 20);

        det->add_request_edge(20, 2);
        det->add_assignment_edge(2, 30);

        det->add_request_edge(30, 3);
        det->add_assignment_edge(3, 10);
    }

    auto cycle_list = list_det.detect();
    auto cycle_mat = mat_det.detect();

    std::vector<Pid> expected = {10, 20, 30};
    CHECK_EQ(cycle_list, expected);
    CHECK_EQ(cycle_mat, expected);
}

TEST_CASE("Deadlock_DiningPhilosophers_DeadlockedVsNonDeadlocked") {
    // Deadlocked variant (5 philosophers, symmetric)
    AdjListDetector list_deadlocked;
    AdjMatrixDetector mat_deadlocked;
    workloads::build_dining_philosophers(list_deadlocked, 5, true);
    workloads::build_dining_philosophers(mat_deadlocked, 5, true);

    auto d_list = list_deadlocked.detect();
    auto d_mat = mat_deadlocked.detect();
    std::vector<Pid> expected = {1, 2, 3, 4, 5};
    CHECK_EQ(d_list, expected);
    CHECK_EQ(d_mat, expected);

    // Non-deadlocked variant (asymmetric philosopher breaks circular wait)
    AdjListDetector list_safe;
    AdjMatrixDetector mat_safe;
    workloads::build_dining_philosophers(list_safe, 5, false);
    workloads::build_dining_philosophers(mat_safe, 5, false);

    CHECK(list_safe.detect().empty());
    CHECK(mat_safe.detect().empty());
}

TEST_CASE("Deadlock_BankersAlgorithm_TextbookExample") {
    // Classic Silberschatz Operating Systems textbook example:
    // 5 processes (0..4) and 3 resource types (A, B, C)
    std::vector<Pid> pids = {0, 1, 2, 3, 4};
    std::vector<int> available = {3, 3, 2};

    std::vector<std::vector<int>> max = {
        {7, 5, 3},  // P0
        {3, 2, 2},  // P1
        {9, 0, 2},  // P2
        {2, 2, 2},  // P3
        {4, 3, 3}   // P4
    };

    std::vector<std::vector<int>> alloc = {
        {0, 1, 0},  // P0
        {2, 0, 0},  // P1
        {3, 0, 2},  // P2
        {2, 1, 1},  // P3
        {0, 0, 2}   // P4
    };

    BankersAlgorithm banker(pids, available, max, alloc);

    // 1. Initial state must be safe
    std::vector<Pid> safe_seq;
    CHECK(banker.is_safe(&safe_seq));
    CHECK_EQ(safe_seq.size(), 5);

    // 2. Process 1 requests (1, 0, 2): must be GRANTED
    CHECK(banker.request(1, {1, 0, 2}));
    CHECK_EQ(banker.available(), (std::vector<int>{2, 3, 0}));
    CHECK(banker.is_safe());

    // 3. Process 4 requests (3, 3, 0): cannot be granted because available is only (2, 3, 0)
    CHECK(!banker.request(4, {3, 3, 0}));

    // 4. Process 0 requests (0, 5, 0): cannot be granted because its need is only (7, 4, 3)
    // (exceeds max claim)
    CHECK(!banker.request(0, {0, 5, 0}));
}

TEST_CASE("Deadlock_RandomCrossCheck_1000Graphs") {
    // Both detectors must agree on EVERY single random graph
    for (uint64_t seed = 1; seed <= 1000; ++seed) {
        AdjListDetector list_det;
        AdjMatrixDetector mat_det;

        int num_p = 4 + (seed % 8);  // 4 to 11 processes
        int num_r = 3 + (seed % 6);  // 3 to 8 resources
        double density = 0.05 + (static_cast<double>(seed % 35) / 100.0);

        workloads::build_random_graph(list_det, num_p, num_r, density, seed);
        workloads::build_random_graph(mat_det, num_p, num_r, density, seed);

        auto c_list = list_det.detect();
        auto c_mat = mat_det.detect();

        CHECK_EQ(c_list, c_mat);
    }
}
