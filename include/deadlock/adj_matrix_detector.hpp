#pragma once

#include "deadlock/ideadlock_detector.hpp"
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <cstddef>

/**
 * AdjMatrixDetector implements IDeadlockDetector using an adjacency matrix.
 * - Same resource allocation graph semantics as AdjListDetector.
 * - Constructs an adjacency matrix over all registered process and resource nodes.
 * - DFS cycle detection with White/Gray/Black coloring guarantees identical output
 *   to AdjListDetector on all inputs.
 */
class AdjMatrixDetector : public IDeadlockDetector {
public:
    AdjMatrixDetector() = default;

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
        bool is_process{true};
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
        size_t u,
        const std::vector<std::vector<bool>>& matrix,
        const std::vector<NodeKey>& nodes,
        std::vector<int>& color,
        std::vector<size_t>& path,
        std::vector<Pid>& cycle_pids
    );

    std::set<NodeKey> node_set_;
    std::set<std::pair<NodeKey, NodeKey>> edge_set_;
};
