#include "deadlock/bankers_algorithm.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include "common/opcount.hpp"

BankersAlgorithm::BankersAlgorithm(const std::vector<Pid>& pids, const std::vector<int>& available,
                                   const std::vector<std::vector<int>>& max_matrix,
                                   const std::vector<std::vector<int>>& alloc_matrix)
    : pids_(pids), available_(available), max_(max_matrix), allocation_(alloc_matrix) {
    size_t n = pids_.size();
    size_t m = available_.size();

    if (max_.size() != n || allocation_.size() != n) {
        throw std::invalid_argument("Matrix row count does not match number of processes");
    }

    need_.assign(n, std::vector<int>(m, 0));
    for (size_t i = 0; i < n; ++i) {
        if (max_[i].size() != m || allocation_[i].size() != m) {
            throw std::invalid_argument(
                "Matrix column count does not match number of resource types");
        }
        for (size_t j = 0; j < m; ++j) {
            if (max_[i][j] < allocation_[i][j]) {
                throw std::invalid_argument("Allocation cannot exceed maximum demand");
            }
            need_[i][j] = max_[i][j] - allocation_[i][j];
        }
    }
}

bool BankersAlgorithm::is_safe(std::vector<Pid>* safe_sequence) const {
    size_t n = pids_.size();
    size_t m = available_.size();

    std::vector<int> work = available_;
    std::vector<bool> finish(n, false);
    std::vector<Pid> seq;
    seq.reserve(n);

    size_t completed = 0;
    while (completed < n) {
        bool found = false;
        for (size_t i = 0; i < n; ++i) {
            OS_COUNT_PTR(1);
            if (!finish[i]) {
                bool can_satisfy = true;
                for (size_t j = 0; j < m; ++j) {
                    OS_COUNT_PTR(2);
                    OS_COUNT_CMP(1);
                    if (need_[i][j] > work[j]) {
                        can_satisfy = false;
                        break;
                    }
                }

                if (can_satisfy) {
                    for (size_t j = 0; j < m; ++j) {
                        OS_COUNT_PTR(2);
                        work[j] += allocation_[i][j];
                    }
                    finish[i] = true;
                    seq.push_back(pids_[i]);
                    completed++;
                    found = true;
                    break;
                }
            }
        }

        if (!found) {
            return false;  // Deadlock potential detected: no process can finish
        }
    }

    if (safe_sequence) {
        *safe_sequence = seq;
    }
    return true;
}

bool BankersAlgorithm::request(Pid pid, const std::vector<int>& req) {
    auto it = std::find(pids_.begin(), pids_.end(), pid);
    if (it == pids_.end()) {
        return false;
    }

    size_t i = std::distance(pids_.begin(), it);
    size_t m = available_.size();
    if (req.size() != m) {
        return false;
    }

    // Check 1: req <= need
    for (size_t j = 0; j < m; ++j) {
        if (req[j] > need_[i][j]) {
            return false;  // Error: process exceeded its maximum claim
        }
    }

    // Check 2: req <= available
    for (size_t j = 0; j < m; ++j) {
        if (req[j] > available_[j]) {
            return false;  // Must wait: resources currently unavailable
        }
    }

    // Speculatively allocate
    for (size_t j = 0; j < m; ++j) {
        available_[j] -= req[j];
        allocation_[i][j] += req[j];
        need_[i][j] -= req[j];
    }

    // Check if speculative state is safe
    if (is_safe()) {
        return true;  // Granted
    }

    // Unsafe: rollback state
    for (size_t j = 0; j < m; ++j) {
        available_[j] += req[j];
        allocation_[i][j] -= req[j];
        need_[i][j] += req[j];
    }
    return false;
}
