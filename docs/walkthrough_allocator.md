git add -A# Presenter Walkthrough: Dynamic Memory Allocator

This walkthrough is written for a student presenting the **Dynamic Memory Allocator** subsystem to an evaluator or technical audience. It breaks down the architecture file-by-file, illustrates operations with worked numerical memory traces, and provides concise answers to typical defense questions.

---

## 1. File-by-File Breakdown

### `include/allocator/iallocator.hpp`
- **Role**: Pure abstract interface defining the contract for memory management simulations.
- **Contract**:
  - `long allocate(size_t size)`: Allocates `size` contiguous bytes in simulated RAM. Returns the byte offset $\ge 0$ on success, or `-1` if insufficient contiguous memory exists.
  - `bool free(long offset)`: Releases the block at `offset`. Returns `true` on success, or `false` on invalid address / double free.
  - `AllocStats stats() const`: Returns memory metrics snapshot:
    - `total`, `used`, `free_total`: Total, allocated, and free bytes.
    - `largest_free_block`, `free_block_count`: Contiguity measures.
    - `internal_waste`: Bytes allocated in excess of requested size due to alignment, power-of-2 padding, or quantization.
    - `external_fragmentation`: Defined strictly as $1.0 - \frac{\text{largest\_free\_block}}{\text{free\_total}}$ (equals 0.0 when memory is completely contiguous, approaches 1.0 when free space is scattered into tiny non-serviceable slivers).
    - `failed_allocs`: Count of requests that returned `-1`.

---

### `include/allocator/free_list_allocator.hpp` & `src/allocator/free_list_allocator.cpp`
- **Class**: `FreeListAllocator : public IAllocator`
- **Strategies Supported**: `FirstFit`, `BestFit`, `WorstFit`.
- **What It Stores**:
  - `FreeBlock* head_sentinel_`, `FreeBlock* tail_sentinel_`: Boundary sentinels of a doubly linked list of free blocks kept **strictly sorted in ascending order of memory address offset**.
    ```cpp
    struct FreeBlock {
        size_t offset{0};
        size_t size{0};
        FreeBlock* prev{nullptr};
        FreeBlock* next{nullptr};
    };
    ```
  - `std::unordered_map<long, AllocRecord> allocated_`: Tracks active allocations (`{size, requested_size}`).
- **How Operations Work**:
  - `allocate(size)`:
    1. Scans free list from `head_sentinel_->next`:
       - **FirstFit**: Picks the very first block where `curr->size >= size`.
       - **BestFit**: Scans all free blocks to find the block minimizing excess: `min(curr->size - size)`.
       - **WorstFit**: Scans all free blocks to find the largest block: `max(curr->size)`.
    2. If no candidate fits, increments `failed_allocs_` and returns `-1`.
    3. If `candidate->size == size` (exact fit), unlinks the node completely.
    4. If `candidate->size > size` (split), shifts `candidate->offset += size` and shrinks `candidate->size -= size`.
    5. Records allocation in `allocated_`, updates `used_bytes_`, and returns original candidate offset.
  - `free(offset)`:
    1. Validates offset in `allocated_`.
    2. Walks address-sorted list to find the correct insertion location where `curr->offset > offset`.
    3. Slices in `new_block(offset, block_size)` before `curr`.
    4. **Bidirectional Coalescing**:
       - **Right Coalesce**: If `new_block->offset + new_block->size == curr->offset`, merges `curr` into `new_block`, advances pointers, and deletes `curr`.
       - **Left Coalesce**: If `left->offset + left->size == new_block->offset`, merges `new_block` into `left`, advances pointers, and deletes `new_block`.
    5. Merging runs in $\mathcal{O}(1)$ relative to the insertion position.

---

### `include/allocator/buddy_allocator.hpp` & `src/allocator/buddy_allocator.cpp`
- **Class**: `BuddyAllocator : public IAllocator` (Binary Buddy System)
- **What It Stores**:
  - `size_t total_size_`: Total capacity (must be a power of two, e.g. 1 MB).
  - `size_t min_block_size_`: Minimum allocation unit (default 16 bytes, power of two).
  - `size_t num_orders_`: Number of power-of-2 orders ($\log_2(\text{total\_size} / \text{min\_block\_size}) + 1$).
  - `std::vector<std::vector<size_t>> free_lists_`: An array of free lists, where `free_lists_[k]` holds offsets of free blocks of size $\text{min\_block\_size} \times 2^k$.
  - `std::unordered_map<long, AllocInfo> allocated_`: Maps offset to `{reserved_size, requested_size, order}`.
- **How Operations Work**:
  - `allocate(size)`:
    1. Rounds `size` up to the next power of 2, identifying `target_order`.
    2. Finds the smallest available order $k \ge \text{target\_order}$ where `free_lists_[k]` is non-empty.
    3. Pops `block_offset` from `free_lists_[k]`.
    4. **Recursive Halving (Downward Split)**: While $k > \text{target\_order}$, decrements $k$, cuts the block in half, and pushes the upper buddy (`block_offset + half_size`) into `free_lists_[k]`.
    5. Registers allocation, tracks `internal_waste += (reserved_size - size)`.
  - `free(offset)`:
    1. Looks up `info.order` from `allocated_`.
    2. **XOR Buddy Merging**:
       - Block size at current order is $S = \text{min\_block\_size} \ll \text{order}$.
       - Mutual buddy address is calculated via bitwise XOR:
         $$\text{buddy\_offset} = \text{curr\_offset} \oplus S$$
       - Checks if `buddy_offset` is present in `free_lists_[order]`.
       - If present: buddy is free! Removes buddy from list, merges into parent at $\min(\text{curr\_offset}, \text{buddy\_offset})$, increments `order`, and repeats up the hierarchy.
       - If absent: buddy is either currently allocated or split into smaller children; halts merging and inserts `curr_offset` into `free_lists_[order]`.

---

### `include/allocator/bitmap_allocator.hpp` & `src/allocator/bitmap_allocator.cpp`
- **Class**: `BitmapAllocator : public IAllocator`
- **What It Stores**:
  - `size_t unit_size_`: Allocation tracking granularity (default 64 bytes).
  - `size_t total_units_`: $\text{total\_size} / \text{unit\_size}$.
  - `std::vector<bool> bitmap_`: Contiguous bit vector where `false` = unit free, `true` = unit used.
  - `std::unordered_map<long, AllocInfo> allocated_`: Maps starting offset to `{reserved_size, requested_size, units}`.
- **How Operations Work**:
  - `allocate(size)`:
    1. Calculates units required: $\text{units\_needed} = \lceil \text{size} / \text{unit\_size} \rceil$.
    2. Scans `bitmap_` linearly for a contiguous run of `units_needed` consecutive `false` bits.
    3. If found, sets bits to `true`, computes `offset = run_start * unit_size`, and records internal waste $( \text{units\_needed} \times \text{unit\_size} - \text{size} )$.
  - `free(offset)`:
    1. Confirms `offset % unit_size == 0` and validates key in `allocated_`.
    2. Computes `start_unit = offset / unit_size`.
    3. Clears bits in `bitmap_[start_unit ... start_unit + units - 1]` to `false`.

---

## 2. Worked Numerical Example: 1024-Byte RAM

Assume a small 1024-byte RAM ($[0, 1023]$):
- `BuddyAllocator`: `min_block_size = 64` (Orders: 0=64, 1=128, 2=256, 3=512, 4=1024).
- `BitmapAllocator`: `unit_size = 64` (16 total units).
- `FreeListAllocator`: Initial single block $[0, 1024)$.

### Sequence of Operations:
1. **Alloc A (100 bytes)**
2. **Alloc B (200 bytes)**
3. **Alloc C (60 bytes)**
4. **Free B**
5. **Alloc D (150 bytes)**

---

### Step-by-Step Breakdown

#### 1. FreeList (FirstFit vs BestFit)
- **Alloc A (100 B)**:
  - Takes 100 B from offset 0. Free block becomes $[100, 1024)$ (size 924).
- **Alloc B (200 B)**:
  - Takes 200 B from offset 100. Free block becomes $[300, 1024)$ (size 724).
- **Alloc C (60 B)**:
  - Takes 60 B from offset 300. Free block becomes $[360, 1024)$ (size 664).
- **Free B (offset 100, 200 B)**:
  - Inserts $[100, 300)$ into free list. Neighbors: Left is allocated A (ends at 100), Right is allocated C (starts at 300). Neither is free, so no coalescing occurs.
  - Free list: $[100, 300)$ (size 200) $\to$ $[360, 1024)$ (size 664).
  - `free_total = 864`, `largest = 664`. External fragmentation: $1 - 664/864 = 0.231$ (23.1%). Internal waste: 0 bytes.
- **Alloc D (150 B)**:
  - **FirstFit**: Checks $[100, 300)$ (size 200 $\ge 150$). Fits! Allocates $[100, 250)$, leaves $[250, 300)$ (size 50). Free list: $[250, 300) \to [360, 1024)$.
  - **BestFit**: Checks $[100, 300)$ (excess = 50) and $[360, 1024)$ (excess = 514). Best fit is $[100, 300)$. Splits identically.

---

#### 2. Buddy Allocator (min_block = 64 B)
- **Initial**: Order 4 (1024 B) contains `[0]`.
- **Alloc A (100 B)**:
  - Needs 128 B (Order 1).
  - Splits Order 4 (1024 B) at 0 $\to$ pushes buddy 512 to Order 3.
  - Splits left half (512 B) at 0 $\to$ pushes buddy 256 to Order 2.
  - Splits left half (256 B) at 0 $\to$ pushes buddy 128 to Order 1.
  - Leaves 128 B at offset 0 for A. Internal waste = $128 - 100 = 28$ B.
  - Free lists: Order 1: `[128]`, Order 2: `[256]`, Order 3: `[512]`.
- **Alloc B (200 B)**:
  - Needs 256 B (Order 2). Takes `[256]` directly. Internal waste = $256 - 200 = 56$ B.
  - Free lists: Order 1: `[128]`, Order 3: `[512]`.
- **Alloc C (60 B)**:
  - Needs 64 B (Order 0).
  - Splits Order 1 `[128]` into Order 0: leaves 64 at offset 128 for C; pushes buddy $128 \oplus 64 = 192$ to Order 0.
  - Internal waste for C = $64 - 60 = 4$ B. Total waste = $28 + 56 + 4 = 88$ B.
  - Free lists: Order 0: `[192]`, Order 3: `[512]`.
- **Free B (offset 256, Order 2, size 256)**:
  - Calculates buddy: $256 \oplus 256 = 0$.
  - Is offset 0 in Order 2 free list? No (it is occupied by A and C).
  - Cannot merge! Pushes `[256]` into Order 2 free list.
  - Free lists: Order 0: `[192]`, Order 2: `[256]`, Order 3: `[512]`.
- **Alloc D (150 B)**:
  - Needs 256 B (Order 2). Takes `[256]` from Order 2. Waste = $256 - 150 = 106$ B.

---

#### 3. Bitmap Allocator (unit = 64 B, 16 units)
- Unit mapping: Unit $i$ spans $[i \times 64, (i+1) \times 64 - 1]$.
- **Alloc A (100 B)**: Needs $\lceil 100 / 64 \rceil = 2$ units (Units 0–1, offsets $[0, 128)$). Waste = $128 - 100 = 28$ B.
- **Alloc B (200 B)**: Needs $\lceil 200 / 64 \rceil = 4$ units (Units 2–5, offsets $[128, 384)$). Waste = $256 - 200 = 56$ B.
- **Alloc C (60 B)**: Needs $\lceil 60 / 64 \rceil = 1$ unit (Unit 6, offsets $[384, 448)$). Waste = $64 - 60 = 4$ B.
- **Free B**: Clears Units 2–5. Bitmap: `[U, U, F, F, F, F, U, F, F, F, F, F, F, F, F, F]`.
- **Alloc D (150 B)**: Needs $\lceil 150 / 64 \rceil = 3$ units. Scans bitmap: finds 4 free units at index 2. Allocates Units 2–4 ($[128, 320)$). Waste = $192 - 150 = 42$ B.

---

## 3. Evaluator Q&A

### Q1: Why does the buddy system use `offset ^ block_size`? Why is that mathematically guaranteed to find the buddy?
> **Answer**:
> In a binary buddy allocator, every block of size $2^k$ is aligned on a $2^k$ boundary, meaning its offset has its lowest $k$ bits as 0. The block and its buddy share identical higher-order bits and differ only in bit position $k$ (the $2^k$ bit).
> Computing `offset ^ (1 << k)` flips exactly that $k$-th bit:
> - If `offset` was the left buddy (bit $k = 0$), XOR sets it to 1, producing the right buddy at `offset + 2^k`.
> - If `offset` was the right buddy (bit $k = 1$), XOR clears it to 0, producing the left buddy at `offset - 2^k`.
> This computes the mutual buddy address in a single $\mathcal{O}(1)$ CPU cycle without branching.

### Q2: Compare external fragmentation vs internal waste across FreeList, Buddy, and Bitmap.
> **Answer**:
> - **FreeListAllocator**: Zero internal waste (allocates exact requested bytes). However, repeated arbitrary allocations and deallocations leave mismatched free holes, leading to moderate external fragmentation (up to 30–50% under churn).
> - **BuddyAllocator**: Zero external fragmentation relative to power-of-2 blocks, and merging is lightning fast. However, it suffers from heavy internal waste (average ~25%, worst-case near 50% when requesting $2^k + 1$ bytes).
> - **BitmapAllocator**: Controlled internal waste capped at strictly $< \text{unit\_size}$ (average 32 bytes per allocation for 64-byte units). However, searching for long runs of contiguous free units becomes slow $\mathcal{O}(M)$ and suffers from external fragmentation when free units are interspersed.

### Q3: In `FreeListAllocator`, why keep free blocks sorted strictly by memory address?
> **Answer**:
> Keeping blocks sorted by physical address makes coalescing adjacent neighbors trivial and fast:
> 1. When freeing a block, we locate its address position in the list.
> 2. The left neighbor in memory is guaranteed to be `new_block->prev`, and the right neighbor is `new_block->next`.
> 3. We check `prev->offset + prev->size == new_block->offset` and `new_block->offset + new_block->size == next->offset`.
> If the list were ordered by size instead (e.g. for faster BestFit search), finding physical neighbors would require either a full $\mathcal{O}(N)$ scan or boundary tags / header structures embedded in every block.

### Q4: Why is FirstFit often faster than BestFit, and why does BestFit sometimes cause worse fragmentation?
> **Answer**:
> - **Speed**: FirstFit terminates as soon as it encounters the first block of sufficient size (often near the front), whereas BestFit must exhaustively inspect every single free block in the entire list to find the minimum excess.
> - **Fragmentation**: While BestFit creates the smallest immediate leftover, those tiny slivers (e.g. 4 or 8 bytes) are often too small to satisfy any subsequent allocation request. Over time, BestFit litters the free list with useless micro-fragments. FirstFit leaves larger remaining chunks that are far more likely to service future requests.

### Q5: How do the invariants guarantee allocator correctness in your test suite?
> **Answer**:
> Every test runs `check_invariants()` after every allocate and free operation:
> - **No Overlaps**: Confirms that no allocated block or free block overlaps with any other block in physical RAM ($[0, \text{total\_size})$).
> - **Conservation of Memory**: Asserts that $\text{used\_bytes} + \sum \text{free\_block\_sizes} == \text{total\_size}$ at all times.
> - **Coalescing Completeness**: Asserts that no two adjacent free blocks exist in the free list without being merged (i.e. `curr->offset + curr->size < curr->next->offset`).
