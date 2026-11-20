#pragma once

#include "allocator/iallocator.hpp"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * BitmapAllocator divides simulated RAM into fixed-size units (default 64 bytes).
 * - A bit array tracks free/used status for every unit.
 * - Allocation scans for a contiguous run of free units.
 * - Tracks internal waste arising from unit quantization.
 */
class BitmapAllocator : public IAllocator {
public:
    explicit BitmapAllocator(
        size_t total_size = 1024 * 1024,
        size_t unit_size = 64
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
        size_t units{0};
    };

    size_t total_size_;
    size_t unit_size_;
    size_t total_units_;

    std::vector<bool> bitmap_; // false = free, true = used
    std::unordered_map<long, AllocInfo> allocated_;

    size_t used_bytes_{0};
    size_t internal_waste_{0};
    size_t failed_allocs_{0};
};
