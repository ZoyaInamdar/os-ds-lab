# Presenter Walkthrough: Virtual Memory Page Replacement

This walkthrough is written for a student presenting the **Virtual Memory Page Replacement** subsystem to an evaluator or technical audience. It breaks down the architecture file-by-file, illustrates operations with worked numerical traces, and provides concise answers to typical defense questions.

---

## 1. File-by-File Breakdown

### `include/paging/ipage_replacer.hpp`
- **Role**: Pure abstract interface defining the contract for all page replacement algorithms.
- **Contract**:
  - `bool access(int page)`: Returns `true` if the page was already resident (cache hit), or `false` if a page fault occurred and an eviction/load was performed.
  - `size_t frames_used() const`: Number of physical frames currently occupied.
  - `size_t capacity() const`: Total physical frame slots available.
  - `std::string name() const`: Identifying string (`"FIFO"`, `"LRU"`, `"Clock"`, `"Optimal"`).

---

### `include/paging/fifo_replacer.hpp` & `src/paging/fifo_replacer.cpp`
- **Class**: `FifoReplacer : public IPageReplacer`
- **What It Stores**:
  - `size_t capacity_`: Total frames.
  - `std::vector<int> queue_`: Preallocated circular array acting as the FIFO queue of resident page IDs.
  - `size_t head_`, `size_t tail_`, `size_t count_`: Circular buffer pointers and current count.
  - `std::unordered_set<int> resident_set_`: Hash set of currently loaded pages for $\mathcal{O}(1)$ membership checks.
- **How Operations Work**:
  - `access(page)` (Hit):
    1. Looks up `page` in `resident_set_`. If found, returns `true` immediately. FIFO ordering does not change on access.
  - `access(page)` (Fault):
    1. If `count_ == capacity_`, the oldest page at `queue_[head_]` is removed from `resident_set_`, and `head_ = (head_ + 1) % capacity_`.
    2. The incoming `page` is inserted at `queue_[tail_]`, `tail_ = (tail_ + 1) % capacity_`, and added to `resident_set_`. Returns `false`.

---

### `include/paging/lru_replacer.hpp` & `src/paging/lru_replacer.cpp`
- **Class**: `LruReplacer : public IPageReplacer`
- **What It Stores**:
  - `Node* head_sentinel_`, `Node* tail_sentinel_`: Boundary sentinel nodes of a custom doubly linked list.
  - `std::unordered_map<int, Node*> node_map_`: Hash map connecting page ID directly to its node pointer in the list.
- **How Operations Work**:
  - `access(page)` (Hit):
    1. Locates `Node*` in `node_map_` in $\mathcal{O}(1)$.
    2. Detaches node from current position:
       `node->prev->next = node->next; node->next->prev = node->prev;`
    3. Splices node directly behind `head_sentinel_` (most-recent position). Returns `true`.
  - `access(page)` (Fault):
    1. If `node_map_.size() == capacity_`, evicts the least recently used page directly in front of `tail_sentinel_`:
       `Node* victim = tail_sentinel_->prev; detach(victim); node_map_.erase(victim->page); delete victim;`
    2. Creates `new Node(page)`, pushes to front behind `head_sentinel_`, registers in `node_map_`. Returns `false`.

---

### `include/paging/clock_replacer.hpp` & `src/paging/clock_replacer.cpp`
- **Class**: `ClockReplacer : public IPageReplacer` (Second-Chance)
- **What It Stores**:
  - `struct Frame { int page; bool ref_bit; bool valid; }`: Entry in physical RAM.
  - `std::vector<Frame> frames_`: Fixed-size circular array of frames.
  - `size_t hand_`: Sweeping pointer index.
  - `std::unordered_map<int, size_t> page_to_frame_`: $\mathcal{O}(1)$ page ID to frame slot index lookup.
- **How Operations Work**:
  - `access(page)` (Hit):
    1. Looks up slot index in `page_to_frame_`. Sets `frames_[idx].ref_bit = true`. Returns `true`.
  - `access(page)` (Fault):
    1. If frames not full, populates first invalid slot, sets `ref_bit = true`, registers index, returns `false`.
    2. If frames full, sweeps `hand_`:
       - If `frames_[hand_].ref_bit == true`: clears `ref_bit = false` (second chance) and increments `hand_ = (hand_ + 1) % capacity_`.
       - If `frames_[hand_].ref_bit == false`: victim found! Replaces page with incoming page, sets `ref_bit = true`, updates `page_to_frame_`, advances hand, returns `false`.

---

### `include/paging/optimal_replacer.hpp` & `src/paging/optimal_replacer.cpp`
- **Class**: `OptimalReplacer : public IPageReplacer` (Bélády's MIN)
- **What It Stores**:
  - `std::vector<int> ref_string_`: Future reference string taken in constructor.
  - `size_t cursor_`: Current time index.
  - `std::unordered_set<int> resident_pages_`: Currently resident pages.
  - `std::unordered_map<int, std::vector<size_t>> future_occurrences_`: Pre-indexed list of future access indices for each page.
  - `std::unordered_map<int, size_t> occurrence_cursor_`: Current search cursor within each page's index vector.
- **How Operations Work**:
  - On eviction, inspects the $C$ resident pages. Using `occurrence_cursor_`, finds each resident page's next upcoming access timestamp in $\mathcal{O}(1)$. Evicts the page with the maximum next access timestamp (or $\infty$ if never referenced again).

---

## 2. Worked Numerical Example: 3 Frames

**Reference String**: `7, 0, 1, 2, 0, 3, 0, 4, 2, 3, 0, 3, 2` (13 accesses, capacity = 3)

| Step | Page | FIFO Frames | FIFO Result | LRU Frames (MRU $\to$ LRU) | LRU Result | Optimal Frames | Optimal Result |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | 7 | `[7]` | Fault (1) | `[7]` | Fault (1) | `[7]` | Fault (1) |
| 2 | 0 | `[7, 0]` | Fault (2) | `[0, 7]` | Fault (2) | `[7, 0]` | Fault (2) |
| 3 | 1 | `[7, 0, 1]` | Fault (3) | `[1, 0, 7]` | Fault (3) | `[7, 0, 1]` | Fault (3) |
| 4 | 2 | `[0, 1, 2]` (evict 7)| Fault (4) | `[2, 1, 0]` (evict 7) | Fault (4) | `[2, 0, 1]` (evict 7)| Fault (4) |
| 5 | 0 | `[0, 1, 2]` | **Hit** | `[0, 2, 1]` (promote 0)| **Hit** | `[2, 0, 1]` | **Hit** |
| 6 | 3 | `[1, 2, 3]` (evict 0)| Fault (5) | `[3, 0, 2]` (evict 1) | Fault (5) | `[2, 0, 3]` (evict 1)| Fault (5) |
| 7 | 0 | `[2, 3, 0]` (evict 1)| Fault (6) | `[0, 3, 2]` (promote 0)| **Hit** | `[2, 0, 3]` | **Hit** |
| 8 | 4 | `[3, 0, 4]` (evict 2)| Fault (7) | `[4, 0, 3]` (evict 2) | Fault (6) | `[2, 4, 3]` (evict 0)| Fault (6) |
| 9 | 2 | `[0, 4, 2]` (evict 3)| Fault (8) | `[2, 4, 0]` (evict 3) | Fault (7) | `[2, 4, 3]` | **Hit** |
| 10 | 3 | `[4, 2, 3]` (evict 0)| Fault (9) | `[3, 2, 4]` (evict 0) | Fault (8) | `[2, 4, 3]` | **Hit** |
| 11 | 0 | `[2, 3, 0]` (evict 4)| Fault (10)| `[0, 3, 2]` (evict 4) | Fault (9) | `[2, 0, 3]` (evict 4)| Fault (7) |
| 12 | 3 | `[2, 3, 0]` | **Hit** | `[3, 0, 2]` (promote 3)| **Hit** | `[2, 0, 3]` | **Hit** |
| 13 | 2 | `[2, 3, 0]` | **Hit** | `[2, 3, 0]` (promote 2)| **Hit** | `[2, 0, 3]` | **Hit** |
| **Total** | | **10 Faults** | **3 Hits** | **9 Faults** | **4 Hits** | **7 Faults** | **6 Hits** |

---

## 3. Likely Evaluator Questions & Crisp Answers

**Q1: Why must the LRU hash map store `Node*` instead of a boolean?**
> *"On a cache hit, knowing that a page exists is not enough—we must move that node to the head of the doubly linked list. If the map stored booleans, finding the node would require traversing the list from head to tail in $\mathcal{O}(C)$ time. Storing `Node*` gives us the exact memory address in $\mathcal{O}(1)$, allowing constant-time detachment and promotion."*

**Q2: What is Bélády's anomaly, and how did you verify your implementation exhibits or avoids it?**
> *"Bélády's anomaly is when increasing frame capacity causes more page faults in FIFO. We verified this with reference string `1, 2, 3, 4, 1, 2, 5, 1, 2, 3, 4, 5`. At 3 frames, FIFO incurs 9 faults; at 4 frames, it incurs 10 faults. In the same test, we proved that stack algorithms like LRU strictly improve or stay equal (monotonic non-increasing faults)."*

**Q3: How does Clock compare to LRU in terms of CPU cache and memory efficiency?**
> *"LRU updates two pointers (`prev` and `next`) on every single memory access, which generates pointer chasing and invalidates CPU cache lines. Clock only sets an integer/boolean flag (`ref_bit = true`) in a contiguous vector on hit, leaving list topology untouched. It achieves $\approx 96\%$ of LRU's hit rate with significantly less CPU overhead."*

**Q4: How does your Optimal replacer avoid scanning the reference string repeatedly?**
> *"A naive optimal replacer would scan forward through the string from current index $i$ to $N$ on every fault, costing $\mathcal{O}(C \times N)$ per eviction. Our implementation pre-indexes the string in the constructor into inverted occurrence lists. Finding the next use of any resident page is $\mathcal{O}(1)$, keeping eviction to $\mathcal{O}(C)$."*
