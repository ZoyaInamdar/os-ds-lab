#pragma once

#include <cstddef>
#include <string>
#include <unordered_set>
#include <vector>

#include "paging/ipage_replacer.hpp"

/**
 * FifoReplacer maintains a First-In-First-Out queue of resident pages.
 * - Circular queue (fixed-capacity vector) tracks order of arrival.
 * - std::unordered_set<int> provides O(1) membership check on access.
 * - Eviction removes the oldest page at the front of the queue in O(1).
 */
class FifoReplacer : public IPageReplacer {
   public:
    explicit FifoReplacer(size_t capacity);

    bool access(int page) override;
    size_t frames_used() const override;
    size_t capacity() const override;
    std::string name() const override;
    std::vector<int> get_frames() const override;
    int last_evicted() const override { return last_evicted_; }

   private:
    size_t capacity_;
    std::vector<int> queue_;
    size_t head_{0};
    size_t tail_{0};
    size_t count_{0};
    int last_evicted_{-1};
    std::unordered_set<int> resident_set_;
};
