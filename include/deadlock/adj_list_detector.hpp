#pragma once

#include "deadlock/ideadlock_detector.hpp"
#include <map>
#include <set>
#include <string>
#include <vector>
#include <cstddef>

/**
 * AdjListDetector implements IDeadlockDetector using an adjacency list.
 * - Resource allocation graph (RAG) nodes represent processes and resources.
 * - Request edges: P -> R (process P waits for resource R).
 * - Assignment edges: R -> P (resource R is held by process P).
 * - detect() uses DFS with 3-color marking (White/Gray/Black) to detect directed cycles.
 * - Returns the list of Pids involved in the cycle.
 */
class AdjListDetector : public IDeadlockDetector {
public:
    AdjListDetector() = default;

    void add_process(Pid p) override;
    void add_resource(int r) override;
    void add_request_edge(Pid p, int r) override;
    void add_assignment_edge(int r, Pid p) override;
    void remove_edge_request(Pid p, int r) override;
    void remove_edge_assignment(int r, Pid p) override;

    std::vector<Pid> detect() override;
    std::string name() const override;
    std::vector<GraphNode> get_nodes() const override;
    std::vector<GraphEdge> get_edges() const override;
    size_t memory_bytes() const;

private:
    struct NodeKey {
        bool is_process{true}; // true = process, false = resource
        int id{0};

        bool operator<(const NodeKey& other) const {
            if (is_process != other.is_process) {
                return is_process > other.is_process; // Processes first, then resources
            }
            return id < other.id;
        }

        bool operator==(const NodeKey& other) const {
            return is_process == other.is_process && id == other.id;
        }
    };

    bool dfs(
        const NodeKey& curr,
        std::map<NodeKey, int>& color,
        std::vector<NodeKey>& path,
        std::vector<Pid>& cycle_pids
    );

    std::map<NodeKey, std::set<NodeKey>> adj_;
};
