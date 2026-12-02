#pragma once

#include <cstdint>

#include "deadlock/ideadlock_detector.hpp"

namespace workloads {

// Dining philosophers problem:
// - deadlocked: circular hold-and-wait across all philosophers
// - non_deadlocked: asymmetric philosopher breaks circular wait
void build_dining_philosophers(IDeadlockDetector& detector, int num_philosophers = 5,
                               bool deadlocked = true);

// Random resource allocation graph with controllable size and density
void build_random_graph(IDeadlockDetector& detector, int num_procs, int num_resources,
                        double edge_density = 0.2, uint64_t seed = 42ULL);

// Linear chain of alternating process and resource edges (worst case for DFS with 0 cycles)
void build_chain_graph(IDeadlockDetector& detector, int length = 100);

}  // namespace workloads
