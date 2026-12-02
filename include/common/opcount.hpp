#pragma once

#include <cstddef>
#include <cstdint>

namespace opcount {

struct OpCountSnapshot {
    uint64_t comparisons{0};
    uint64_t pointer_visits{0};
    uint64_t rotations_swaps{0};
    uint64_t hash_lookups{0};
    uint64_t bookkeeping_bytes{0};

    OpCountSnapshot operator-(const OpCountSnapshot& other) const {
        OpCountSnapshot diff;
        diff.comparisons =
            (comparisons >= other.comparisons) ? (comparisons - other.comparisons) : 0;
        diff.pointer_visits =
            (pointer_visits >= other.pointer_visits) ? (pointer_visits - other.pointer_visits) : 0;
        diff.rotations_swaps = (rotations_swaps >= other.rotations_swaps)
                                   ? (rotations_swaps - other.rotations_swaps)
                                   : 0;
        diff.hash_lookups =
            (hash_lookups >= other.hash_lookups) ? (hash_lookups - other.hash_lookups) : 0;
        diff.bookkeeping_bytes = bookkeeping_bytes;
        return diff;
    }
};

class OpCounts {
   public:
    static OpCounts& instance() {
        static thread_local OpCounts inst;
        return inst;
    }

    void reset() {
        comparisons_ = 0;
        pointer_visits_ = 0;
        rotations_swaps_ = 0;
        hash_lookups_ = 0;
        bookkeeping_bytes_ = 0;
    }

    OpCountSnapshot snapshot() const {
        OpCountSnapshot s;
        s.comparisons = comparisons_;
        s.pointer_visits = pointer_visits_;
        s.rotations_swaps = rotations_swaps_;
        s.hash_lookups = hash_lookups_;
        s.bookkeeping_bytes = bookkeeping_bytes_;
        return s;
    }

    void add_comparisons(uint64_t n = 1) { comparisons_ += n; }
    void add_pointer_visits(uint64_t n = 1) { pointer_visits_ += n; }
    void add_rotations_swaps(uint64_t n = 1) { rotations_swaps_ += n; }
    void add_hash_lookups(uint64_t n = 1) { hash_lookups_ += n; }
    void set_bookkeeping_bytes(uint64_t bytes) { bookkeeping_bytes_ = bytes; }
    void add_bookkeeping_bytes(int64_t delta) {
        if (delta < 0 && static_cast<uint64_t>(-delta) > bookkeeping_bytes_) {
            bookkeeping_bytes_ = 0;
        } else {
            bookkeeping_bytes_ =
                static_cast<uint64_t>(static_cast<int64_t>(bookkeeping_bytes_) + delta);
        }
    }

    uint64_t comparisons() const { return comparisons_; }
    uint64_t pointer_visits() const { return pointer_visits_; }
    uint64_t rotations_swaps() const { return rotations_swaps_; }
    uint64_t hash_lookups() const { return hash_lookups_; }
    uint64_t bookkeeping_bytes() const { return bookkeeping_bytes_; }

   private:
    uint64_t comparisons_{0};
    uint64_t pointer_visits_{0};
    uint64_t rotations_swaps_{0};
    uint64_t hash_lookups_{0};
    uint64_t bookkeeping_bytes_{0};
};

}  // namespace opcount

#ifdef OS_COUNT_OPS
#define OS_COUNT_CMP(n) ::opcount::OpCounts::instance().add_comparisons(n)
#define OS_COUNT_PTR(n) ::opcount::OpCounts::instance().add_pointer_visits(n)
#define OS_COUNT_ROT_SWAP(n) ::opcount::OpCounts::instance().add_rotations_swaps(n)
#define OS_COUNT_HASH(n) ::opcount::OpCounts::instance().add_hash_lookups(n)
#define OS_COUNT_MEM_SET(n) ::opcount::OpCounts::instance().set_bookkeeping_bytes(n)
#define OS_COUNT_MEM_ADD(n) ::opcount::OpCounts::instance().add_bookkeeping_bytes(n)
#define OS_OPCOUNTS_RESET() ::opcount::OpCounts::instance().reset()
#define OS_OPCOUNTS_SNAPSHOT() ::opcount::OpCounts::instance().snapshot()
#else
#define OS_COUNT_CMP(n) ((void)0)
#define OS_COUNT_PTR(n) ((void)0)
#define OS_COUNT_ROT_SWAP(n) ((void)0)
#define OS_COUNT_HASH(n) ((void)0)
#define OS_COUNT_MEM_SET(n) ((void)0)
#define OS_COUNT_MEM_ADD(n) ((void)0)
#define OS_OPCOUNTS_RESET() ((void)0)
#define OS_OPCOUNTS_SNAPSHOT() (::opcount::OpCountSnapshot{})
#endif
