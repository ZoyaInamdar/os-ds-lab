#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "paging/ipage_replacer.hpp"

/**
 * ClockReplacer implements the Second-Chance page replacement algorithm:
 * - Frames arranged in a circular buffer.
 * - Each frame maintains a reference bit.
 * - A moving hand scans frames: if ref_bit == 1, it clears it to 0 (second chance);
 *   if ref_bit == 0, that frame is selected for replacement.
 * - Fast O(1) membership and index lookup via std::unordered_map<int, size_t>.
 */
class ClockReplacer : public IPageReplacer {
   public:
    explicit ClockReplacer(size_t capacity);

    bool access(int page) override;
    size_t frames_used() const override;
    size_t capacity() const override;
    std::string name() const override;
    std::vector<int> get_frames() const override;
    int last_evicted() const override { return last_evicted_; }

   private:
    struct Frame {
        int page{-1};
        bool ref_bit{false};
        bool valid{false};
    };

    size_t capacity_;
    std::vector<Frame> frames_;
    size_t hand_{0};
    size_t count_{0};
    int last_evicted_{-1};
    std::unordered_map<int, size_t> page_to_frame_;
};
