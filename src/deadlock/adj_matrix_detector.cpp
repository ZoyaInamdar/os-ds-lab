#include "deadlock/adj_matrix_detector.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "common/opcount.hpp"

void AdjMatrixDetector::add_process(Pid p) { node_set_.insert({true, p}); }

void AdjMatrixDetector::add_resource(int r) { node_set_.insert({false, r}); }

void AdjMatrixDetector::add_request_edge(Pid p, int r) {
    node_set_.insert({true, p});
    node_set_.insert({false, r});
    edge_set_.insert({{true, p}, {false, r}});
}

void AdjMatrixDetector::add_assignment_edge(int r, Pid p) {
    node_set_.insert({false, r});
    node_set_.insert({true, p});
    edge_set_.insert({{false, r}, {true, p}});
}

void AdjMatrixDetector::remove_edge_request(Pid p, int r) {
    edge_set_.erase({{true, p}, {false, r}});
}

void AdjMatrixDetector::remove_edge_assignment(int r, Pid p) {
    edge_set_.erase({{false, r}, {true, p}});
}

bool AdjMatrixDetector::dfs(size_t u, const std::vector<std::vector<bool>>& matrix,
                            const std::vector<NodeKey>& nodes, std::vector<int>& color,
                            std::vector<size_t>& path, std::vector<Pid>& cycle_pids) {
    OS_COUNT_PTR(1);
    color[u] = 1;  // Gray
    OS_COUNT_PTR(1);
    path.push_back(u);

    size_t n = nodes.size();
    for (size_t v = 0; v < n; ++v) {
        OS_COUNT_PTR(1);  // Matrix cell access
        OS_COUNT_CMP(1);
        if (matrix[u][v]) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (color[v] == 1) {
                // Cycle found!
                auto it = std::find(path.begin(), path.end(), v);
                for (auto iter = it; iter != path.end(); ++iter) {
                    if (nodes[*iter].is_process) {
                        cycle_pids.push_back(nodes[*iter].id);
                    }
                }
                std::sort(cycle_pids.begin(), cycle_pids.end());
                return true;
            } else if (color[v] == 0) {
                if (dfs(v, matrix, nodes, color, path, cycle_pids)) {
                    return true;
                }
            }
        }
    }

    path.pop_back();
    OS_COUNT_PTR(1);
    color[u] = 2;  // Black
    return false;
}

std::vector<Pid> AdjMatrixDetector::detect() {
    OS_COUNT_MEM_SET(memory_bytes());
    size_t n = node_set_.size();
    if (n == 0) return {};

    std::vector<NodeKey> nodes(node_set_.begin(), node_set_.end());
    std::map<NodeKey, size_t> node_to_idx;
    for (size_t i = 0; i < n; ++i) {
        node_to_idx[nodes[i]] = i;
    }

    // Build adjacency matrix
    std::vector<std::vector<bool>> matrix(n, std::vector<bool>(n, false));
    for (const auto& edge : edge_set_) {
        auto it_u = node_to_idx.find(edge.first);
        auto it_v = node_to_idx.find(edge.second);
        if (it_u != node_to_idx.end() && it_v != node_to_idx.end()) {
            matrix[it_u->second][it_v->second] = true;
        }
    }

    std::vector<int> color(n, 0);  // 0 = White, 1 = Gray, 2 = Black
    std::vector<size_t> path;
    std::vector<Pid> cycle_pids;

    for (size_t i = 0; i < n; ++i) {
        if (color[i] == 0) {
            if (dfs(i, matrix, nodes, color, path, cycle_pids)) {
                return cycle_pids;
            }
        }
    }

    return {};
}

std::string AdjMatrixDetector::name() const { return "AdjMatrixDetector"; }

std::vector<GraphNode> AdjMatrixDetector::get_nodes() const {
    std::vector<GraphNode> nodes;
    for (const auto& n : node_set_) {
        nodes.push_back({n.id, n.is_process ? "process" : "resource"});
    }
    return nodes;
}

std::vector<GraphEdge> AdjMatrixDetector::get_edges() const {
    std::vector<GraphEdge> edges;
    for (const auto& e : edge_set_) {
        edges.push_back({e.first.id, e.second.id, e.first.is_process ? "request" : "assignment"});
    }
    return edges;
}

size_t AdjMatrixDetector::memory_bytes() const {
    size_t n = node_set_.size();
    size_t bytes = sizeof(*this);
    // Node set storage
    bytes += node_set_.size() * (sizeof(NodeKey) + 24);
    // Edge set storage
    bytes += edge_set_.size() * (sizeof(std::pair<NodeKey, NodeKey>) + 24);
    // Represented adjacency matrix storage (N x N bits or bytes)
    bytes += n * n * sizeof(bool);
    return bytes;
}
