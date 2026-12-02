#include "allocator/bitmap_allocator.hpp"

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/opcount.hpp"

BitmapAllocator::BitmapAllocator(size_t total_size, size_t unit_size)
    : total_size_(total_size), unit_size_(unit_size) {
    if (total_size == 0 || unit_size == 0 || total_size < unit_size) {
        throw std::invalid_argument("Invalid total_size or unit_size in BitmapAllocator");
    }
    total_units_ = total_size_ / unit_size_;
    bitmap_.assign(total_units_, false);
}

long BitmapAllocator::allocate(size_t size) {
    if (size == 0 || size > total_size_) {
        failed_allocs_++;
        return -1;
    }

    size_t units_needed = (size + unit_size_ - 1) / unit_size_;
    if (units_needed > total_units_) {
        failed_allocs_++;
        return -1;
    }

    // Scan for a contiguous run of units_needed free units
    size_t run_length = 0;
    size_t run_start = 0;
    bool found = false;

    for (size_t i = 0; i < total_units_; ++i) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (!bitmap_[i]) {
            if (run_length == 0) {
                run_start = i;
            }
            run_length++;
            OS_COUNT_CMP(1);
            if (run_length == units_needed) {
                found = true;
                break;
            }
        } else {
            run_length = 0;
        }
    }

    if (!found) {
        failed_allocs_++;
        return -1;
    }

    // Mark units as used
    OS_COUNT_PTR(units_needed);
    for (size_t i = run_start; i < run_start + units_needed; ++i) {
        bitmap_[i] = true;
    }

    size_t reserved_size = units_needed * unit_size_;
    size_t waste = reserved_size - size;

    used_bytes_ += reserved_size;
    internal_waste_ += waste;

    long offset = static_cast<long>(run_start * unit_size_);
    OS_COUNT_HASH(1);
    allocated_[offset] = {reserved_size, size, units_needed};
    OS_COUNT_MEM_SET(bitmap_.capacity() / 8 + allocated_.size() * 32);

    return offset;
}

bool BitmapAllocator::free(long offset) {
    if (offset < 0 || static_cast<size_t>(offset) >= total_size_) {
        return false;
    }
    if (static_cast<size_t>(offset) % unit_size_ != 0) {
        return false;
    }

    OS_COUNT_HASH(1);
    auto it = allocated_.find(offset);
    if (it == allocated_.end()) {
        return false;  // Double free or invalid offset
    }

    AllocInfo info = it->second;
    allocated_.erase(it);
    OS_COUNT_MEM_SET(bitmap_.capacity() / 8 + allocated_.size() * 32);

    used_bytes_ -= info.reserved_size;
    internal_waste_ -= (info.reserved_size - info.requested_size);

    size_t start_unit = static_cast<size_t>(offset) / unit_size_;
    OS_COUNT_PTR(info.units);
    for (size_t i = start_unit; i < start_unit + info.units; ++i) {
        bitmap_[i] = false;
    }

    return true;
}

AllocStats BitmapAllocator::stats() const {
    AllocStats st;
    st.total = total_size_;
    st.used = used_bytes_;
    st.free_total = total_size_ - used_bytes_;
    st.internal_waste = internal_waste_;
    st.failed_allocs = failed_allocs_;

    size_t largest_units = 0;
    size_t free_runs = 0;
    size_t current_run = 0;

    for (size_t i = 0; i < total_units_; ++i) {
        if (!bitmap_[i]) {
            current_run++;
        } else {
            if (current_run > 0) {
                free_runs++;
                if (current_run > largest_units) {
                    largest_units = current_run;
                }
                current_run = 0;
            }
        }
    }
    if (current_run > 0) {
        free_runs++;
        if (current_run > largest_units) {
            largest_units = current_run;
        }
    }

    st.largest_free_block = largest_units * unit_size_;
    st.free_block_count = free_runs;

    if (st.free_total == 0) {
        st.external_fragmentation = 0.0;
    } else {
        st.external_fragmentation =
            1.0 - (static_cast<double>(st.largest_free_block) / static_cast<double>(st.free_total));
    }

    return st;
}

std::string BitmapAllocator::name() const { return "BitmapAllocator"; }

std::vector<MemoryBlock> BitmapAllocator::get_blocks() const {
    std::vector<MemoryBlock> blocks;
    if (total_units_ == 0) return blocks;
    size_t start_unit = 0;
    bool curr_used = bitmap_[0];
    for (size_t i = 1; i < total_units_; ++i) {
        if (bitmap_[i] != curr_used) {
            blocks.push_back({start_unit * unit_size_, (i - start_unit) * unit_size_, curr_used});
            start_unit = i;
            curr_used = bitmap_[i];
        }
    }
    blocks.push_back(
        {start_unit * unit_size_, (total_units_ - start_unit) * unit_size_, curr_used});
    return blocks;
}

bool BitmapAllocator::check_invariants(std::string* error_msg) const {
    size_t free_units = 0;
    for (bool bit : bitmap_) {
        if (!bit) free_units++;
    }

    size_t free_bytes = free_units * unit_size_;
    if (used_bytes_ + free_bytes != total_size_) {
        if (error_msg) {
            std::ostringstream oss;
            oss << "used (" << used_bytes_ << ") + free (" << free_bytes << ") != total ("
                << total_size_ << ")";
            *error_msg = oss.str();
        }
        return false;
    }

    // Verify allocated map matches bitmap bits
    std::vector<bool> expected_bitmap(total_units_, false);
    for (const auto& kv : allocated_) {
        size_t off = static_cast<size_t>(kv.first);
        size_t start_u = off / unit_size_;
        size_t units = kv.second.units;

        for (size_t u = start_u; u < start_u + units; ++u) {
            if (u >= total_units_) {
                if (error_msg) *error_msg = "Allocation extends beyond bitmap units";
                return false;
            }
            if (expected_bitmap[u]) {
                if (error_msg) *error_msg = "Overlapping allocation units in bitmap";
                return false;
            }
            expected_bitmap[u] = true;
        }
    }

    if (bitmap_ != expected_bitmap) {
        if (error_msg) *error_msg = "Bitmap state does not match tracked allocations";
        return false;
    }

    return true;
}
