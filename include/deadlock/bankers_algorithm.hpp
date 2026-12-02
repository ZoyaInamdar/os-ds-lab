#pragma once

#include <cstddef>
#include <vector>

#include "common/types.hpp"

/**
 * BankersAlgorithm implements Dijkstra's Banker's Algorithm for deadlock avoidance.
 * - Tracks available resources, maximum demand matrix, current allocation matrix, and need matrix.
 * - is_safe() verifies if there exists a safe execution sequence.
 * - request(pid, req) validates that request <= need and request <= available,
 *   and grants the request only if the speculative resulting state is safe.
 */
class BankersAlgorithm {
   public:
    BankersAlgorithm(const std::vector<Pid>& pids, const std::vector<int>& available,
                     const std::vector<std::vector<int>>& max_matrix,
                     const std::vector<std::vector<int>>& alloc_matrix);

    bool is_safe(std::vector<Pid>* safe_sequence = nullptr) const;
    bool request(Pid pid, const std::vector<int>& req);

    const std::vector<Pid>& pids() const { return pids_; }
    const std::vector<int>& available() const { return available_; }
    const std::vector<std::vector<int>>& max_matrix() const { return max_; }
    const std::vector<std::vector<int>>& allocation() const { return allocation_; }
    const std::vector<std::vector<int>>& need() const { return need_; }

   private:
    std::vector<Pid> pids_;
    std::vector<int> available_;
    std::vector<std::vector<int>> max_;
    std::vector<std::vector<int>> allocation_;
    std::vector<std::vector<int>> need_;
};
