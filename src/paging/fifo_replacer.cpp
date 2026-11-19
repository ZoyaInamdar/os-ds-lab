#include "paging/fifo_replacer.hpp"
#include <stdexcept>

FifoReplacer::FifoReplacer(size_t capacity)
    : capacity_(capacity), queue_(capacity, -1) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }
}

bool FifoReplacer::access(int page) {
    // O(1) membership check using hash set
    if (resident_set_.find(page) != resident_set_.end()) {
        return true; // Cache hit: FIFO ordering remains unchanged
    }

    // Cache fault: check if frames are full
    if (count_ == capacity_) {
        // Evict the oldest resident page at the head of the circular queue in O(1)
        int victim = queue_[head_];
        head_ = (head_ + 1) % capacity_;
        resident_set_.erase(victim);
        count_--;
    }

    // Enqueue the new page at the tail of the circular queue in O(1)
    queue_[tail_] = page;
    tail_ = (tail_ + 1) % capacity_;
    count_++;
    resident_set_.insert(page);

    return false;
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
