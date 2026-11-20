#pragma once

#include "allocator/iallocator.hpp"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * BuddyAllocator implements memory allocation using binary buddy system:
 * - Block sizes are strictly powers of two.
 * - Array of free lists, one per block size order.
 * - Splitting: large blocks repeatedly halved until minimum power-of-two size is reached.
 * - Merging: buddy address calculated via (offset ^ block_size) bitwise XOR trick.
 * - Tracks internal waste resulting from power-of-two ceiling rounding.
 */
class BuddyAllocator : public IAllocator {
public:
    explicit BuddyAllocator(
        size_t total_size = 1024 * 1024,
        size_t min_block_size = 16
    );

    long allocate(size_t size) override;
    bool free(long offset) override;
    AllocStats stats() const override;
    std::string name() const override;
    std::vector<MemoryBlock> get_blocks() const override;

    bool check_invariants(std::string* error_msg = nullptr) const;

private:
    struct AllocInfo {
        size_t reserved_size{0};
        size_t requested_size{0};
        size_t order{0};
    };

    size_t total_size_;
    size_t min_block_size_;
    size_t num_orders_;

    // free_lists_[order] contains offsets of available free blocks of size (min_block_size_ << order)
    std::vector<std::vector<size_t>> free_lists_;

    // Map offset -> AllocInfo
    std::unordered_map<long, AllocInfo> allocated_;

    size_t used_bytes_{0};
    size_t internal_waste_{0};
    size_t failed_allocs_{0};
};
