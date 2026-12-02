#include <cstddef>
#include <string>
#include <vector>

#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "common/test_util.hpp"
#include "workloads/alloc_workloads.hpp"

TEST_CASE("Allocator_ExactFit") {
    // 1 MiB total size
    const size_t total_sz = 1024 * 1024;
    FreeListAllocator alloc(total_sz, FreeListStrategy::FirstFit);

    long offset = alloc.allocate(total_sz);
    CHECK_EQ(offset, 0);

    AllocStats st = alloc.stats();
    CHECK_EQ(st.used, total_sz);
    CHECK_EQ(st.free_total, 0);
    CHECK_EQ(st.largest_free_block, 0);
    CHECK_EQ(st.free_block_count, 0);

    // Next allocation must fail
    long fail_offset = alloc.allocate(1);
    CHECK_EQ(fail_offset, -1);
    CHECK_EQ(alloc.stats().failed_allocs, 1);

    // Freeing returns memory
    CHECK(alloc.free(offset));
    st = alloc.stats();
    CHECK_EQ(st.used, 0);
    CHECK_EQ(st.free_total, total_sz);
    CHECK_EQ(st.free_block_count, 1);
    CHECK_EQ(st.largest_free_block, total_sz);
}

TEST_CASE("Allocator_CoalesceBothSides") {
    const size_t total_sz = 3000;
    FreeListAllocator alloc(total_sz, FreeListStrategy::FirstFit);

    // Allocate three contiguous blocks: A (1000), B (1000), C (1000)
    long offA = alloc.allocate(1000);
    long offB = alloc.allocate(1000);
    long offC = alloc.allocate(1000);

    CHECK_EQ(offA, 0);
    CHECK_EQ(offB, 1000);
    CHECK_EQ(offC, 2000);
    CHECK_EQ(alloc.stats().used, 3000);
    CHECK_EQ(alloc.stats().free_block_count, 0);

    // Free A: free list has [0, 1000)
    CHECK(alloc.free(offA));
    CHECK_EQ(alloc.stats().free_block_count, 1);

    // Free C: free list has [0, 1000) and [2000, 3000)
    CHECK(alloc.free(offC));
    CHECK_EQ(alloc.stats().free_block_count, 2);
    CHECK_EQ(alloc.stats().largest_free_block, 1000);

    // Free B: B is adjacent to both A on left and C on right
    // Coalescing must merge all three into a single [0, 3000) block
    CHECK(alloc.free(offB));
    AllocStats st = alloc.stats();
    CHECK_EQ(st.free_block_count, 1);
    CHECK_EQ(st.largest_free_block, 3000);
    CHECK_EQ(st.free_total, 3000);
    CHECK_EQ(st.used, 0);

    std::string err;
    CHECK(alloc.check_invariants(&err));
}

TEST_CASE("Allocator_DoubleFreeReturnsFalse") {
    FreeListAllocator fl(1024);
    BuddyAllocator ba(1024, 16);
    BitmapAllocator bm(1024, 64);

    long off_fl = fl.allocate(100);
    long off_ba = ba.allocate(100);
    long off_bm = bm.allocate(100);

    CHECK(off_fl >= 0);
    CHECK(off_ba >= 0);
    CHECK(off_bm >= 0);

    // First free succeeds
    CHECK(fl.free(off_fl));
    CHECK(ba.free(off_ba));
    CHECK(bm.free(off_bm));

    // Double free must return false
    CHECK(!fl.free(off_fl));
    CHECK(!ba.free(off_ba));
    CHECK(!bm.free(off_bm));

    // Arbitrary invalid offsets must return false
    CHECK(!fl.free(-1));
    CHECK(!ba.free(-1));
    CHECK(!bm.free(-1));

    CHECK(!fl.free(999999));
    CHECK(!ba.free(999999));
    CHECK(!bm.free(999999));
}

TEST_CASE("Allocator_AllocateUntilFull_FreeAll_ReturnsSingleBlock") {
    // Test on all allocators
    auto test_roundtrip = [](IAllocator& alloc, size_t total, size_t block_sz) {
        std::vector<long> handles;
        while (true) {
            long off = alloc.allocate(block_sz);
            if (off == -1) break;
            handles.push_back(off);
        }

        CHECK(handles.size() > 0);

        for (long off : handles) {
            CHECK(alloc.free(off));
        }

        AllocStats st = alloc.stats();
        CHECK_EQ(st.used, 0);
        CHECK_EQ(st.free_total, total);
        CHECK_EQ(st.free_block_count, 1);
        CHECK_EQ(st.largest_free_block, total);
    };

    FreeListAllocator fl(4096, FreeListStrategy::BestFit);
    test_roundtrip(fl, 4096, 256);

    BuddyAllocator ba(4096, 32);
    test_roundtrip(ba, 4096, 128);

    BitmapAllocator bm(4096, 64);
    test_roundtrip(bm, 4096, 64);
}

TEST_CASE("Allocator_Buddy_SplittingAndMergingRoundTrip") {
    // 1024 bytes, min block 16 bytes
    BuddyAllocator buddy(1024, 16);

    // Allocate 16 bytes: requires splitting 1024 -> 512 -> 256 -> 128 -> 64 -> 32 -> 16
    long b1 = buddy.allocate(16);
    CHECK_EQ(b1, 0);

    long b2 = buddy.allocate(16);  // buddy of b1 at offset 16
    CHECK_EQ(b2, 16);

    long b3 = buddy.allocate(32);  // at offset 32
    CHECK_EQ(b3, 32);

    long b4 = buddy.allocate(64);  // at offset 64
    CHECK_EQ(b4, 64);

    std::string err;
    CHECK(buddy.check_invariants(&err));

    // Free b1 (buddy b2 is still allocated, so cannot merge yet)
    CHECK(buddy.free(b1));
    CHECK(buddy.check_invariants(&err));

    // Free b2 (now b1 and b2 merge into block of 32 at offset 0)
    CHECK(buddy.free(b2));
    CHECK(buddy.check_invariants(&err));

    // Free b3 (merges with [0, 32) into block of 64 at offset 0)
    CHECK(buddy.free(b3));
    CHECK(buddy.check_invariants(&err));

    // Free b4 (merges with [0, 64) into block of 128 at offset 0, and bubbles all the way up to
    // 1024)
    CHECK(buddy.free(b4));
    CHECK(buddy.check_invariants(&err));

    AllocStats st = buddy.stats();
    CHECK_EQ(st.used, 0);
    CHECK_EQ(st.free_total, 1024);
    CHECK_EQ(st.free_block_count, 1);
    CHECK_EQ(st.largest_free_block, 1024);
}

TEST_CASE("Allocator_Bitmap_BoundaryRuns") {
    // 512 bytes with 64-byte units = 8 units total
    BitmapAllocator bm(512, 64);

    long off1 = bm.allocate(192);  // 3 units (0..2)
    CHECK_EQ(off1, 0);

    long off2 = bm.allocate(128);  // 2 units (3..4)
    CHECK_EQ(off2, 192);

    long off3 = bm.allocate(192);  // 3 units (5..7) -> touches right boundary!
    CHECK_EQ(off3, 320);

    // Memory completely full
    CHECK_EQ(bm.allocate(64), -1);

    // Free middle (off2, units 3..4)
    CHECK(bm.free(off2));
    CHECK_EQ(bm.stats().largest_free_block, 128);

    // Allocate 128: fits right into the middle hole
    long off4 = bm.allocate(128);
    CHECK_EQ(off4, 192);

    // Free all
    CHECK(bm.free(off1));
    CHECK(bm.free(off3));
    CHECK(bm.free(off4));

    CHECK_EQ(bm.stats().used, 0);
    CHECK_EQ(bm.stats().free_block_count, 1);
    CHECK_EQ(bm.stats().largest_free_block, 512);
}

TEST_CASE("Allocator_StressTest_WithInvariantCheckerAfterEveryOp") {
    const size_t total_ram = 64 * 1024;  // 64 KiB
    auto steps = workloads::generate_random_alloc_free(500, 16, 512, 12345ULL);

    auto test_allocator = [&](IAllocator& alloc, auto check_inv_fn) {
        std::vector<long> active_handles;
        std::string err;

        for (const auto& step : steps) {
            if (step.action == workloads::AllocAction::Allocate) {
                long off = alloc.allocate(step.size);
                if (off != -1) {
                    active_handles.push_back(off);
                }
            } else {
                if (!active_handles.empty()) {
                    size_t idx = step.target_handle_index % active_handles.size();
                    long target_off = active_handles[idx];
                    active_handles[idx] = active_handles.back();
                    active_handles.pop_back();

                    CHECK(alloc.free(target_off));
                }
            }

            // Invariant checker runs after every single operation!
            CHECK(check_inv_fn(&err));
        }

        // Clean up remaining allocations
        for (long off : active_handles) {
            CHECK(alloc.free(off));
            CHECK(check_inv_fn(&err));
        }

        AllocStats st = alloc.stats();
        CHECK_EQ(st.used, 0);
        CHECK_EQ(st.free_total, total_ram);
    };

    FreeListAllocator ff(total_ram, FreeListStrategy::FirstFit);
    test_allocator(ff, [&](std::string* err) { return ff.check_invariants(err); });

    FreeListAllocator bf(total_ram, FreeListStrategy::BestFit);
    test_allocator(bf, [&](std::string* err) { return bf.check_invariants(err); });

    FreeListAllocator wf(total_ram, FreeListStrategy::WorstFit);
    test_allocator(wf, [&](std::string* err) { return wf.check_invariants(err); });

    BuddyAllocator ba(total_ram, 16);
    test_allocator(ba, [&](std::string* err) { return ba.check_invariants(err); });

    BitmapAllocator bm(total_ram, 64);
    test_allocator(bm, [&](std::string* err) { return bm.check_invariants(err); });
}
