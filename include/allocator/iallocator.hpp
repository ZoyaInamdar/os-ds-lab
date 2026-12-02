#pragma once

#include <cstddef>
#include <string>
#include <vector>

struct AllocStats {
    size_t total{0};
    size_t used{0};
    size_t free_total{0};
    size_t largest_free_block{0};
    size_t free_block_count{0};
    size_t internal_waste{0};
    double external_fragmentation{0.0}; /* 1.0 - largest_free / free_total */
    size_t failed_allocs{0};
};

struct MemoryBlock {
    size_t offset{0};
    size_t size{0};
    bool used{false};
};

class IAllocator {
   public:
    virtual long allocate(size_t size) = 0; /*returns offset into simulated RAM, or -1 on failure*/
    virtual bool free(long offset) = 0;
    virtual AllocStats stats() const = 0;
    virtual std::string name() const = 0;
    virtual std::vector<MemoryBlock> get_blocks() const { return {}; }
    virtual ~IAllocator() = default;
};
