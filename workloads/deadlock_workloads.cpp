#include "workloads/deadlock_workloads.hpp"
#include "common/rng.hpp"
#include <cstdint>

namespace workloads {

void build_dining_philosophers(
    IDeadlockDetector& detector,
    int num_philosophers,
    bool deadlocked
) {
    if (num_philosophers < 2) return;

    for (int i = 1; i <= num_philosophers; ++i) {
        detector.add_process(i);
        detector.add_resource(i);
    }

    for (int i = 1; i <= num_philosophers; ++i) {
        int left_fork = i;
        int right_fork = (i % num_philosophers) + 1;

        if (!deadlocked && i == num_philosophers) {
            // Asymmetric philosopher breaks circular wait by requesting right fork before holding left
            detector.add_assignment_edge(right_fork, i);
            detector.add_request_edge(i, left_fork);
        } else {
            // Standard symmetric hold left, request right
            detector.add_assignment_edge(left_fork, i);
            detector.add_request_edge(i, right_fork);
        }
    }
}

void build_random_graph(
    IDeadlockDetector& detector,
    int num_procs,
    int num_resources,
    double edge_density,
    uint64_t seed
) {
    RNG rng(seed);

    for (int p = 1; p <= num_procs; ++p) {
        detector.add_process(p);
    }
    for (int r = 1; r <= num_resources; ++r) {
        detector.add_resource(r);
    }

    for (int p = 1; p <= num_procs; ++p) {
        for (int r = 1; r <= num_resources; ++r) {
            if (rng.bernoulli(edge_density)) {
                detector.add_request_edge(p, r);
            }
            if (rng.bernoulli(edge_density)) {
                detector.add_assignment_edge(r, p);
            }
        }
    }
}

void build_chain_graph(
    IDeadlockDetector& detector,
    int length
) {
    for (int i = 1; i <= length; ++i) {
        detector.add_process(i);
        detector.add_resource(i);
    }

    // P1 -> R1 -> P2 -> R2 -> ... -> P_n (No cycle)
    for (int i = 1; i < length; ++i) {
        detector.add_request_edge(i, i);
        detector.add_assignment_edge(i, i + 1);
    }
}

} // namespace workloads
