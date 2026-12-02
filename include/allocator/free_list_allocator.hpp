#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "allocator/iallocator.hpp"

enum class FreeListStrategy { FirstFit, BestFit, WorstFit };

/**
 * FreeListAllocator manages simulated RAM using a hand-written doubly linked list
 * of free blocks maintained in sorted order by physical memory offset.
 * - Supports FirstFit, BestFit, and WorstFit placement strategies.
 * - free(offset) coalesces with adjacent free neighbors on both left and right in O(1)
 *   relative to the insertion node.
 * - Maintains real-time AllocStats and invariant validation.
 */
class FreeListAllocator : public IAllocator {
   public:
    explicit FreeListAllocator(size_t total_size = 1024 * 1024,
                               FreeListStrategy strategy = FreeListStrategy::FirstFit);
    ~FreeListAllocator() override;

    // Non-copyable
    FreeListAllocator(const FreeListAllocator&) = delete;
    FreeListAllocator& operator=(const FreeListAllocator&) = delete;

    long allocate(size_t size) override;
    bool free(long offset) override;
    AllocStats stats() const override;
    std::string name() const override;
    std::vector<MemoryBlock> get_blocks() const override;

    FreeListStrategy strategy() const { return strategy_; }
    bool check_invariants(std::string* error_msg = nullptr) const;

   private:
    struct FreeBlock {
        size_t offset{0};
        size_t size{0};
        FreeBlock* prev{nullptr};
        FreeBlock* next{nullptr};
        FreeBlock(size_t off, size_t sz) : offset(off), size(sz) {}
    };

    struct AllocRecord {
        size_t size{0};
        size_t requested_size{0};
    };

    void recompute_stats();

    size_t total_size_;
    FreeListStrategy strategy_;

    FreeBlock* head_sentinel_{nullptr};
    FreeBlock* tail_sentinel_{nullptr};

    std::unordered_map<long, AllocRecord> allocated_;

    size_t used_bytes_{0};
    size_t internal_waste_{0};
    size_t failed_allocs_{0};
};
