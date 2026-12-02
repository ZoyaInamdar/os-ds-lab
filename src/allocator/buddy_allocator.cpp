#include "allocator/buddy_allocator.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "common/opcount.hpp"

static bool is_power_of_two(size_t x) { return x > 0 && (x & (x - 1)) == 0; }

BuddyAllocator::BuddyAllocator(size_t total_size, size_t min_block_size)
    : total_size_(total_size), min_block_size_(min_block_size) {
    if (!is_power_of_two(total_size)) {
        throw std::invalid_argument("BuddyAllocator total_size must be a power of two");
    }
    if (!is_power_of_two(min_block_size) || min_block_size > total_size) {
        throw std::invalid_argument(
            "BuddyAllocator min_block_size must be a power of two <= total_size");
    }

    num_orders_ = 0;
    size_t curr = min_block_size;
    while (curr <= total_size) {
        num_orders_++;
        curr <<= 1;
    }

    free_lists_.resize(num_orders_);
    // Order (num_orders_ - 1) initially contains the entire memory space [0, total_size)
    free_lists_[num_orders_ - 1].push_back(0);
}

long BuddyAllocator::allocate(size_t size) {
    if (size == 0 || size > total_size_) {
        failed_allocs_++;
        return -1;
    }

    // Determine target order
    size_t target_order = 0;
    size_t block_sz = min_block_size_;
    while (block_sz < size) {
        OS_COUNT_CMP(1);
        target_order++;
        block_sz <<= 1;
    }

    if (target_order >= num_orders_) {
        failed_allocs_++;
        return -1;
    }

    // Locate the smallest available order >= target_order
    size_t found_order = target_order;
    while (found_order < num_orders_ && free_lists_[found_order].empty()) {
        OS_COUNT_PTR(1);
        found_order++;
    }

    if (found_order >= num_orders_) {
        failed_allocs_++;
        return -1;
    }

    // Pop block from free_lists_[found_order]
    OS_COUNT_PTR(1);
    size_t block_offset = free_lists_[found_order].back();
    free_lists_[found_order].pop_back();

    // Split block downwards until reaching target_order
    while (found_order > target_order) {
        OS_COUNT_ROT_SWAP(1);  // Buddy split
        OS_COUNT_PTR(2);
        found_order--;
        size_t half_size = min_block_size_ << found_order;
        size_t buddy_offset = block_offset + half_size;
        free_lists_[found_order].push_back(buddy_offset);
    }

    size_t reserved_size = min_block_size_ << target_order;
    size_t waste = reserved_size - size;

    used_bytes_ += reserved_size;
    internal_waste_ += waste;

    OS_COUNT_HASH(1);
    allocated_[static_cast<long>(block_offset)] = {reserved_size, size, target_order};
    OS_COUNT_MEM_SET(allocated_.size() * 32 + num_orders_ * sizeof(std::vector<size_t>));

    return static_cast<long>(block_offset);
}

bool BuddyAllocator::free(long offset) {
    if (offset < 0 || static_cast<size_t>(offset) >= total_size_) {
        return false;
    }

    OS_COUNT_HASH(1);
    auto it = allocated_.find(offset);
    if (it == allocated_.end()) {
        return false;  // Double free or invalid offset
    }

    AllocInfo info = it->second;
    allocated_.erase(it);
    OS_COUNT_MEM_SET(allocated_.size() * 32 + num_orders_ * sizeof(std::vector<size_t>));

    used_bytes_ -= info.reserved_size;
    internal_waste_ -= (info.reserved_size - info.requested_size);

    size_t curr_offset = static_cast<size_t>(offset);
    size_t curr_order = info.order;

    // Merge with buddy using address XOR trick
    while (curr_order < num_orders_ - 1) {
        size_t block_sz = min_block_size_ << curr_order;
        size_t buddy_offset = curr_offset ^ block_sz;  // XOR trick

        auto& list = free_lists_[curr_order];
        OS_COUNT_PTR(list.size());
        OS_COUNT_CMP(list.size());
        auto buddy_it = std::find(list.begin(), list.end(), buddy_offset);

        if (buddy_it != list.end()) {
            // Buddy is free! Remove it from free list and merge
            OS_COUNT_ROT_SWAP(1);  // Buddy merge
            list.erase(buddy_it);
            curr_offset = std::min(curr_offset, buddy_offset);
            curr_order++;
        } else {
            // Buddy is not free (either allocated or split)
            break;
        }
    }

    // Return coalesced block to the free list of curr_order
    OS_COUNT_PTR(1);
    free_lists_[curr_order].push_back(curr_offset);

    return true;
}

AllocStats BuddyAllocator::stats() const {
    AllocStats st;
    st.total = total_size_;
    st.used = used_bytes_;
    st.free_total = total_size_ - used_bytes_;
    st.internal_waste = internal_waste_;
    st.failed_allocs = failed_allocs_;

    size_t largest = 0;
    size_t count = 0;

    for (size_t order = 0; order < num_orders_; ++order) {
        size_t block_sz = min_block_size_ << order;
        size_t order_count = free_lists_[order].size();
        count += order_count;
        if (order_count > 0 && block_sz > largest) {
            largest = block_sz;
        }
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

std::string BuddyAllocator::name() const { return "BuddyAllocator"; }

std::vector<MemoryBlock> BuddyAllocator::get_blocks() const {
    std::vector<MemoryBlock> blocks;
    for (const auto& kv : allocated_) {
        blocks.push_back({static_cast<size_t>(kv.first), kv.second.reserved_size, true});
    }
    for (size_t order = 0; order < num_orders_; ++order) {
        size_t sz = min_block_size_ << order;
        for (size_t off : free_lists_[order]) {
            blocks.push_back({off, sz, false});
        }
    }
    std::sort(blocks.begin(), blocks.end(),
              [](const MemoryBlock& a, const MemoryBlock& b) { return a.offset < b.offset; });
    return blocks;
}

bool BuddyAllocator::check_invariants(std::string* error_msg) const {
    size_t free_sum = 0;
    std::vector<std::pair<size_t, size_t>> all_blocks;

    for (size_t order = 0; order < num_orders_; ++order) {
        size_t block_sz = min_block_size_ << order;
        for (size_t off : free_lists_[order]) {
            if (off % block_sz != 0) {
                if (error_msg) *error_msg = "Free block offset not aligned to order block size";
                return false;
            }
            if (off + block_sz > total_size_) {
                if (error_msg) *error_msg = "Free block out of bounds";
                return false;
            }
            free_sum += block_sz;
            all_blocks.push_back({off, block_sz});
        }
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

    for (const auto& kv : allocated_) {
        size_t off = static_cast<size_t>(kv.first);
        size_t sz = kv.second.reserved_size;
        all_blocks.push_back({off, sz});
    }

    std::sort(all_blocks.begin(), all_blocks.end());
    for (size_t i = 1; i < all_blocks.size(); ++i) {
        if (all_blocks[i - 1].first + all_blocks[i - 1].second > all_blocks[i].first) {
            if (error_msg) *error_msg = "Overlapping blocks detected in BuddyAllocator";
            return false;
        }
    }

    return true;
}
