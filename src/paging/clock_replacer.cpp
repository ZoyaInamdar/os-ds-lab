#include "paging/clock_replacer.hpp"
#include "common/opcount.hpp"
#include <stdexcept>
#include <cstddef>
#include <string>
#include <vector>

ClockReplacer::ClockReplacer(size_t capacity)
    : capacity_(capacity), frames_(capacity) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }
}

bool ClockReplacer::access(int page) {
    last_evicted_ = -1;
    OS_COUNT_HASH(1);
    auto it = page_to_frame_.find(page);
    if (it != page_to_frame_.end()) {
        // Cache Hit: set reference bit (giving this page a second chance)
        OS_COUNT_PTR(1);
        frames_[it->second].ref_bit = true;
        return true;
    }

    // Cache Fault: check if there are empty frame slots available
    if (count_ < capacity_) {
        // Locate first unoccupied frame
        for (size_t i = 0; i < capacity_; ++i) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (!frames_[i].valid) {
                frames_[i].page = page;
                frames_[i].ref_bit = true;
                frames_[i].valid = true;
                OS_COUNT_HASH(1);
                page_to_frame_[page] = i;
                count_++;
                OS_COUNT_MEM_SET(capacity_ * sizeof(Frame) + page_to_frame_.size() * 32);
                return false;
            }
        }
    }

    // Frames are full: advance the clock hand looking for a frame with ref_bit == 0
    while (true) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (!frames_[hand_].ref_bit) {
            // Victim found: ref_bit is 0
            int victim_page = frames_[hand_].page;
            last_evicted_ = victim_page;
            OS_COUNT_HASH(1);
            page_to_frame_.erase(victim_page);

            frames_[hand_].page = page;
            frames_[hand_].ref_bit = true;
            OS_COUNT_HASH(1);
            page_to_frame_[page] = hand_;

            // Hand advances past the replaced frame
            hand_ = (hand_ + 1) % capacity_;
            break;
        } else {
            // Second chance granted: clear ref_bit and advance hand
            OS_COUNT_ROT_SWAP(1); // Second-chance sweep
            frames_[hand_].ref_bit = false;
            hand_ = (hand_ + 1) % capacity_;
        }
    }

    OS_COUNT_MEM_SET(capacity_ * sizeof(Frame) + page_to_frame_.size() * 32);
    return false;
}

std::vector<int> ClockReplacer::get_frames() const {
    std::vector<int> frames;
    for (const auto& f : frames_) {
        if (f.valid) {
            frames.push_back(f.page);
        }
    }
    return frames;
}

size_t ClockReplacer::frames_used() const {
    return count_;
}

size_t ClockReplacer::capacity() const {
    return capacity_;
}

std::string ClockReplacer::name() const {
    return "Clock";
}
