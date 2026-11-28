#include <algorithm>
#include "paging/optimal_replacer.hpp"
#include "common/opcount.hpp"
#include <limits>
#include <stdexcept>
#include <cstddef>
#include <string>
#include <vector>

OptimalReplacer::OptimalReplacer(size_t capacity, const std::vector<int>& ref_string)
    : capacity_(capacity), ref_string_(ref_string) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }

    // Precompute occurrence indices for each page
    for (size_t i = 0; i < ref_string_.size(); ++i) {
        future_occurrences_[ref_string_[i]].push_back(i);
    }
}

bool OptimalReplacer::access(int page) {
    // Advance occurrence cursor for the current page past current position
    OS_COUNT_HASH(1);
    auto occ_it = future_occurrences_.find(page);
    if (occ_it != future_occurrences_.end()) {
        auto& list = occ_it->second;
        size_t& idx = occurrence_cursor_[page];
        while (idx < list.size() && list[idx] <= cursor_) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            idx++;
        }
    }

    OS_COUNT_HASH(1);
    if (resident_pages_.find(page) != resident_pages_.end()) {
        // Cache Hit
        last_evicted_ = -1;
        cursor_++;
        return true;
    }

    // Cache Fault: check capacity
    if (resident_pages_.size() < capacity_) {
        last_evicted_ = -1;
        OS_COUNT_HASH(1);
        resident_pages_.insert(page);
        cursor_++;
        OS_COUNT_MEM_SET(resident_pages_.size() * 16);
        return false;
    }

    // Eviction needed: find resident page with farthest next occurrence
    int victim = -1;
    size_t farthest_time = 0;

    for (int resident : resident_pages_) {
        OS_COUNT_HASH(1);
        auto it = future_occurrences_.find(resident);
        if (it == future_occurrences_.end()) {
            victim = resident;
            break;
        }

        const auto& list = it->second;
        size_t next_idx_ptr = occurrence_cursor_[resident];
        // Advance pointer if behind current cursor
        while (next_idx_ptr < list.size() && list[next_idx_ptr] <= cursor_) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            next_idx_ptr++;
        }
        occurrence_cursor_[resident] = next_idx_ptr;

        if (next_idx_ptr >= list.size()) {
            // This page is never accessed again in the future! Perfect victim.
            victim = resident;
            break;
        } else {
            size_t next_use_time = list[next_idx_ptr];
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (next_use_time > farthest_time) {
                farthest_time = next_use_time;
                victim = resident;
            }
        }
    }

    if (victim != -1) {
        last_evicted_ = victim;
        OS_COUNT_ROT_SWAP(1);
        OS_COUNT_HASH(1);
        resident_pages_.erase(victim);
    } else {
        // Fallback (e.g. if all are somehow equal): erase any
        victim = *resident_pages_.begin();
        last_evicted_ = victim;
        OS_COUNT_ROT_SWAP(1);
        OS_COUNT_HASH(1);
        resident_pages_.erase(victim);
    }

    OS_COUNT_HASH(1);
    resident_pages_.insert(page);
    cursor_++;
    OS_COUNT_MEM_SET(resident_pages_.size() * 16);
    return false;
}

std::vector<int> OptimalReplacer::get_frames() const {
    std::vector<int> frames(resident_pages_.begin(), resident_pages_.end());
    std::sort(frames.begin(), frames.end());
    return frames;
}

size_t OptimalReplacer::frames_used() const {
    return resident_pages_.size();
}

size_t OptimalReplacer::capacity() const {
    return capacity_;
}

std::string OptimalReplacer::name() const {
    return "Optimal";
}
