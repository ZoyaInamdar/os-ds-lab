#include "deadlock/adj_list_detector.hpp"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "common/opcount.hpp"

void AdjListDetector::add_process(Pid p) { adj_[{true, p}]; }

void AdjListDetector::add_resource(int r) { adj_[{false, r}]; }

void AdjListDetector::add_request_edge(Pid p, int r) {
    adj_[{true, p}].insert({false, r});
    adj_[{false, r}];  // Ensure resource node exists
}

void AdjListDetector::add_assignment_edge(int r, Pid p) {
    adj_[{false, r}].insert({true, p});
    adj_[{true, p}];  // Ensure process node exists
}

void AdjListDetector::remove_edge_request(Pid p, int r) {
    auto it = adj_.find({true, p});
    if (it != adj_.end()) {
        it->second.erase({false, r});
    }
}

void AdjListDetector::remove_edge_assignment(int r, Pid p) {
    auto it = adj_.find({false, r});
    if (it != adj_.end()) {
        it->second.erase({true, p});
    }
}

bool AdjListDetector::dfs(const NodeKey& curr, std::map<NodeKey, int>& color,
                          std::vector<NodeKey>& path, std::vector<Pid>& cycle_pids) {
    OS_COUNT_HASH(1);
    color[curr] = 1;  // Gray (currently exploring on recursion stack)
    OS_COUNT_PTR(1);
    path.push_back(curr);

    OS_COUNT_HASH(1);
    const auto& neighbors = adj_[curr];
    for (const auto& next : neighbors) {
        OS_COUNT_PTR(1);
        OS_COUNT_HASH(1);
        int next_color = color[next];
        OS_COUNT_CMP(1);
        if (next_color == 1) {
            // Cycle detected! Back-edge to an ancestor on the recursion stack
            auto it = std::find(path.begin(), path.end(), next);
            for (auto iter = it; iter != path.end(); ++iter) {
                if (iter->is_process) {
                    cycle_pids.push_back(iter->id);
                }
            }
            std::sort(cycle_pids.begin(), cycle_pids.end());
            return true;
        } else if (next_color == 0) {
            if (dfs(next, color, path, cycle_pids)) {
                return true;
            }
        }
    }

    path.pop_back();
    OS_COUNT_HASH(1);
    color[curr] = 2;  // Black (fully explored)
    return false;
}

std::vector<Pid> AdjListDetector::detect() {
    OS_COUNT_MEM_SET(memory_bytes());
    // 0 = White, 1 = Gray, 2 = Black
    std::map<NodeKey, int> color;
    for (const auto& kv : adj_) {
        color[kv.first] = 0;
    }

    std::vector<NodeKey> path;
    std::vector<Pid> cycle_pids;

    // Deterministic traversal in sorted node order
    for (const auto& kv : adj_) {
        if (color[kv.first] == 0) {
            if (dfs(kv.first, color, path, cycle_pids)) {
                return cycle_pids;
            }
        }
    }

    return {};
}

std::string AdjListDetector::name() const { return "AdjListDetector"; }

std::vector<GraphNode> AdjListDetector::get_nodes() const {
    std::vector<GraphNode> nodes;
    for (const auto& kv : adj_) {
        nodes.push_back({kv.first.id, kv.first.is_process ? "process" : "resource"});
    }
    return nodes;
}

std::vector<GraphEdge> AdjListDetector::get_edges() const {
    std::vector<GraphEdge> edges;
    for (const auto& kv : adj_) {
        const auto& u = kv.first;
        for (const auto& v : kv.second) {
            edges.push_back({u.id, v.id, u.is_process ? "request" : "assignment"});
        }
    }
    return edges;
}

size_t AdjListDetector::memory_bytes() const {
    size_t bytes = sizeof(*this);
    for (const auto& kv : adj_) {
        // Map node overhead: key, set container, and RB-tree node pointers
        bytes += sizeof(NodeKey) + sizeof(std::set<NodeKey>) + 32;
        // Each neighbor in the set: NodeKey + 3 pointer node overhead
        bytes += kv.second.size() * (sizeof(NodeKey) + 24);
    }
    return bytes;
}
