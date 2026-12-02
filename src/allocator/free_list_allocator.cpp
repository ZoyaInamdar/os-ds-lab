#include "allocator/free_list_allocator.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/opcount.hpp"

FreeListAllocator::FreeListAllocator(size_t total_size, FreeListStrategy strategy)
    : total_size_(total_size), strategy_(strategy) {
    if (total_size == 0) {
        throw std::invalid_argument("Total size must be greater than 0");
    }

    head_sentinel_ = new FreeBlock(0, 0);
    tail_sentinel_ = new FreeBlock(0, 0);
    head_sentinel_->next = tail_sentinel_;
    tail_sentinel_->prev = head_sentinel_;

    // Initialize with a single large free block covering the entire simulated RAM
    FreeBlock* initial_block = new FreeBlock(0, total_size);
    initial_block->prev = head_sentinel_;
    initial_block->next = tail_sentinel_;
    head_sentinel_->next = initial_block;
    tail_sentinel_->prev = initial_block;
}

FreeListAllocator::~FreeListAllocator() {
    FreeBlock* curr = head_sentinel_;
    while (curr != nullptr) {
        FreeBlock* next = curr->next;
        delete curr;
        curr = next;
    }
}

long FreeListAllocator::allocate(size_t size) {
    if (size == 0 || size > total_size_) {
        failed_allocs_++;
        return -1;
    }

    FreeBlock* candidate = nullptr;

    if (strategy_ == FreeListStrategy::FirstFit) {
        FreeBlock* curr = head_sentinel_->next;
        while (curr != tail_sentinel_) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (curr->size >= size) {
                candidate = curr;
                break;
            }
            curr = curr->next;
        }
    } else if (strategy_ == FreeListStrategy::BestFit) {
        size_t min_excess = std::numeric_limits<size_t>::max();
        FreeBlock* curr = head_sentinel_->next;
        while (curr != tail_sentinel_) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (curr->size >= size) {
                size_t excess = curr->size - size;
                OS_COUNT_CMP(1);
                if (excess < min_excess) {
                    min_excess = excess;
                    candidate = curr;
                }
            }
            curr = curr->next;
        }
    } else if (strategy_ == FreeListStrategy::WorstFit) {
        size_t max_size = 0;
        FreeBlock* curr = head_sentinel_->next;
        while (curr != tail_sentinel_) {
            OS_COUNT_PTR(1);
            OS_COUNT_CMP(1);
            if (curr->size >= size && curr->size > max_size) {
                max_size = curr->size;
                candidate = curr;
            }
            curr = curr->next;
        }
    }

    if (!candidate) {
        failed_allocs_++;
        return -1;
    }

    long allocated_offset = static_cast<long>(candidate->offset);
    size_t allocated_size = size;

    if (candidate->size == size) {
        // Exact fit: unlink candidate completely
        OS_COUNT_PTR(2);
        candidate->prev->next = candidate->next;
        candidate->next->prev = candidate->prev;
        delete candidate;
    } else {
        // Split block: shift remaining block forward
        OS_COUNT_ROT_SWAP(1);
        candidate->offset += size;
        candidate->size -= size;
    }

    OS_COUNT_HASH(1);
    allocated_[allocated_offset] = {allocated_size, size};
    used_bytes_ += allocated_size;
    OS_COUNT_MEM_SET(allocated_.size() * 32);

    return allocated_offset;
}

bool FreeListAllocator::free(long offset) {
    if (offset < 0 || static_cast<size_t>(offset) >= total_size_) {
        return false;
    }

    OS_COUNT_HASH(1);
    auto it = allocated_.find(offset);
    if (it == allocated_.end()) {
        return false;  // Double free or invalid offset
    }

    size_t block_size = it->second.size;
    allocated_.erase(it);
    used_bytes_ -= block_size;
    OS_COUNT_MEM_SET(allocated_.size() * 32);

    // Find position in address-sorted linked list
    FreeBlock* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (curr->offset >= static_cast<size_t>(offset)) {
            break;
        }
        curr = curr->next;
    }

    // Insert new free block right before curr
    OS_COUNT_PTR(4);
    FreeBlock* new_block = new FreeBlock(static_cast<size_t>(offset), block_size);
    new_block->prev = curr->prev;
    new_block->next = curr;
    curr->prev->next = new_block;
    curr->prev = new_block;

    // Coalesce with right neighbor if adjacent
    if (curr != tail_sentinel_) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (new_block->offset + new_block->size == curr->offset) {
            OS_COUNT_ROT_SWAP(1);
            OS_COUNT_PTR(2);
            new_block->size += curr->size;
            new_block->next = curr->next;
            curr->next->prev = new_block;
            delete curr;
        }
    }

    // Coalesce with left neighbor if adjacent
    FreeBlock* left = new_block->prev;
    if (left != head_sentinel_) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (left->offset + left->size == new_block->offset) {
            OS_COUNT_ROT_SWAP(1);
            OS_COUNT_PTR(2);
            left->size += new_block->size;
            left->next = new_block->next;
            new_block->next->prev = left;
            delete new_block;
        }
    }

    return true;
}

AllocStats FreeListAllocator::stats() const {
    AllocStats st;
    st.total = total_size_;
    st.used = used_bytes_;
    st.free_total = total_size_ - used_bytes_;
    st.internal_waste = internal_waste_;
    st.failed_allocs = failed_allocs_;

    size_t largest = 0;
    size_t count = 0;
    FreeBlock* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        if (curr->size > largest) {
            largest = curr->size;
        }
        count++;
        curr = curr->next;
    }

    st.largest_free_block = largest;
    st.free_block_count = count;

    if (st.free_total == 0) {
        st.external_fragmentation = 0.0;
    } else {
        st.external_fragmentation =
            1.0 - (static_cast<double>(largest) / static_cast<double>(st.free_total));
    }

    return st;
}

std::string FreeListAllocator::name() const {
    switch (strategy_) {
        case FreeListStrategy::FirstFit:
            return "FreeList_FirstFit";
        case FreeListStrategy::BestFit:
            return "FreeList_BestFit";
        case FreeListStrategy::WorstFit:
            return "FreeList_WorstFit";
    }
    return "FreeList";
}

std::vector<MemoryBlock> FreeListAllocator::get_blocks() const {
    std::vector<MemoryBlock> blocks;
    for (const auto& kv : allocated_) {
        blocks.push_back({static_cast<size_t>(kv.first), kv.second.size, true});
    }
    FreeBlock* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        blocks.push_back({curr->offset, curr->size, false});
        curr = curr->next;
    }
    std::sort(blocks.begin(), blocks.end(),
              [](const MemoryBlock& a, const MemoryBlock& b) { return a.offset < b.offset; });
    return blocks;
}

bool FreeListAllocator::check_invariants(std::string* error_msg) const {
    // 1. Check used + free = total
    size_t free_sum = 0;
    FreeBlock* curr = head_sentinel_->next;
    FreeBlock* prev = head_sentinel_;

    while (curr != tail_sentinel_) {
        free_sum += curr->size;
        if (curr->prev != prev) {
            if (error_msg) *error_msg = "Corrupted prev pointer in free list";
            return false;
        }
        if (prev != head_sentinel_ && prev->offset + prev->size > curr->offset) {
            if (error_msg) *error_msg = "Overlapping free blocks detected";
            return false;
        }
        if (prev != head_sentinel_ && prev->offset + prev->size == curr->offset) {
            if (error_msg) *error_msg = "Uncoalesced adjacent free blocks detected";
            return false;
        }
        prev = curr;
        curr = curr->next;
    }

    if (used_bytes_ + free_sum != total_size_) {
        if (error_msg) {
            std::ostringstream oss;
            oss << "used (" << used_bytes_ << ") + free (" << free_sum << ") != total ("
                << total_size_ << ")";
            *error_msg = oss.str();
        }
        return false;
    }

    // 2. Check allocated blocks non-overlapping and bounded
    std::vector<std::pair<size_t, size_t>> alloc_ranges;
    alloc_ranges.reserve(allocated_.size());
    for (const auto& kv : allocated_) {
        size_t off = static_cast<size_t>(kv.first);
        size_t sz = kv.second.size;
        if (off + sz > total_size_) {
            if (error_msg) *error_msg = "Allocated block out of bounds";
            return false;
        }
        alloc_ranges.push_back({off, sz});
    }
    std::sort(alloc_ranges.begin(), alloc_ranges.end());

    for (size_t i = 1; i < alloc_ranges.size(); ++i) {
        if (alloc_ranges[i - 1].first + alloc_ranges[i - 1].second > alloc_ranges[i].first) {
            if (error_msg) *error_msg = "Overlapping allocated blocks detected";
            return false;
        }
    }

    return true;
}
