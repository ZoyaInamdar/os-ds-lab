#include "paging/fifo_replacer.hpp"
#include "common/opcount.hpp"
#include <stdexcept>
#include <cstddef>
#include <string>
#include <vector>

FifoReplacer::FifoReplacer(size_t capacity)
    : capacity_(capacity), queue_(capacity, -1) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }
}

bool FifoReplacer::access(int page) {
    last_evicted_ = -1;
    // O(1) membership check using hash set
    OS_COUNT_HASH(1);
    if (resident_set_.find(page) != resident_set_.end()) {
        return true; // Cache hit: FIFO ordering remains unchanged
    }

    // Cache fault: check if frames are full
    if (count_ == capacity_) {
        // Evict the oldest resident page at the head of the circular queue in O(1)
        OS_COUNT_PTR(1);
        int victim = queue_[head_];
        last_evicted_ = victim;
        head_ = (head_ + 1) % capacity_;
        OS_COUNT_HASH(1);
        resident_set_.erase(victim);
        count_--;
    }

    // Enqueue the new page at the tail of the circular queue in O(1)
    OS_COUNT_PTR(1);
    queue_[tail_] = page;
    tail_ = (tail_ + 1) % capacity_;
    count_++;
    OS_COUNT_HASH(1);
    resident_set_.insert(page);
    OS_COUNT_MEM_SET(capacity_ * sizeof(int) + resident_set_.size() * 16);

    return false;
}

std::vector<int> FifoReplacer::get_frames() const {
    std::vector<int> frames;
    frames.reserve(count_);
    for (size_t i = 0; i < count_; ++i) {
        frames.push_back(queue_[(head_ + i) % capacity_]);
    }
    return frames;
}

size_t FifoReplacer::frames_used() const {
    return count_;
}

size_t FifoReplacer::capacity() const {
    return capacity_;
}

std::string FifoReplacer::name() const {
    return "FIFO";
}
