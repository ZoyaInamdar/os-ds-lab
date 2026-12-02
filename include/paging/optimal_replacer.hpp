#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "paging/ipage_replacer.hpp"

/**
 * OptimalReplacer (Bélády's Optimal / MIN algorithm):
 * - Offline theoretical upper bound baseline.
 * - Takes the complete future reference string up front.
 * - When eviction is required, evicts the resident page that will NOT be used
 *   for the longest period of time in the future.
 */
class OptimalReplacer : public IPageReplacer {
   public:
    OptimalReplacer(size_t capacity, const std::vector<int>& ref_string);

    bool access(int page) override;
    size_t frames_used() const override;
    size_t capacity() const override;
    std::string name() const override;
    std::vector<int> get_frames() const override;
    int last_evicted() const override { return last_evicted_; }

   private:
    size_t capacity_;
    int last_evicted_{-1};
    std::vector<int> ref_string_;
    size_t cursor_{0};
    std::unordered_set<int> resident_pages_;

    // Precomputed list of future access indices for each page to allow O(1) next-use query
    std::unordered_map<int, std::vector<size_t>> future_occurrences_;
    std::unordered_map<int, size_t> occurrence_cursor_;
};
