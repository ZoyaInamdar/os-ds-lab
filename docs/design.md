# Architecture & Data Structure Design

This document details the architectural design, algorithmic mechanics, operation complexities, and design rationale for each subsystem in **os-ds-lab**.

---

## 1. Virtual Memory Page Replacement (`include/paging`)

### Interface: `IPageReplacer`
```cpp
class IPageReplacer {
public:
    virtual bool access(int page) = 0; /* true = hit, false = fault */
    virtual size_t frames_used() const = 0;
    virtual size_t capacity() const = 0;
    virtual std::string name() const = 0;
    virtual ~IPageReplacer() = default;
};
```

### Complexity Comparison

| Algorithm | Access (Hit) | Access (Fault & Evict) | Space Complexity | Primary Data Structure |
| :--- | :--- | :--- | :--- | :--- |
| **FifoReplacer** | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(C)$ | Circular queue + `std::unordered_set` |
| **LruReplacer** | $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(C)$ | Custom Doubly Linked List + `std::unordered_map<int, Node*>` |
| **ClockReplacer** | $\mathcal{O}(1)$ | Amortized $\mathcal{O}(1)$, Worst $\mathcal{O}(C)$ | $\mathcal{O}(C)$ | Circular buffer of `Frame` structs + index map |
| **OptimalReplacer** | $\mathcal{O}(1)$ | $\mathcal{O}(C)$ | $\mathcal{O}(N + C)$ | Pre-indexed occurrence inverted lists |

*(Where $C = \text{Frame Capacity}$, $N = \text{Reference String Length}$)*

### Architectural Details & Rationale

#### 1.1 `FifoReplacer`
- **Data Structure**: A circular ring buffer of capacity $C$ holding page IDs and a hash set for membership check.
- **Why**: Standard queue `std::queue` requires dynamic heap allocations upon each push. A preallocated circular vector has zero allocation overhead during simulation. The hash set eliminates linear scanning for hits.

#### 1.2 `LruReplacer`
- **Data Structure**: A hand-written doubly linked list with head and tail sentinel nodes, coupled with an `std::unordered_map<int, Node*>`.
- **Why Map Stores `Node*` Instead of Booleans**:
  On a cache hit, the accessed page is already resident, but the LRU policy dictates it must be moved to the most-recently-used position (behind `head_sentinel_`). If the map only stored booleans, finding where the page node resides in the list would require an $\mathcal{O}(C)$ linear traversal from head to tail. Storing direct `Node*` pointers gives instantaneous $\mathcal{O}(1)$ random access to the exact node, enabling constant-time pointer rewiring:
  ```cpp
  node->prev->next = node->next;
  node->next->prev = node->prev;
  // Splice behind head sentinel
  node->next = head_sentinel_->next;
  node->prev = head_sentinel_;
  head_sentinel_->next->prev = node;
  head_sentinel_->next = node;
  ```

#### 1.3 `ClockReplacer` (Second-Chance)
- **Data Structure**: A fixed-size vector of `Frame { int page; bool ref_bit; bool valid; }` with a circular advancing hand.
- **Why**: Approximates LRU without the overhead of updating pointers on every cache hit. On a hit, it simply toggles `ref_bit = true` in place. On a fault, the clock hand advances, clearing reference bits until it finds a page with `ref_bit == false`.

#### 1.4 `OptimalReplacer` (Bélády's MIN)
- **Data Structure**: Takes the future reference string upfront; builds an inverted index map `unordered_map<int, vector<size_t>>` mapping each page to its sorted future access timestamps.
- **Why**: Acts as an offline upper bound. When an eviction occurs, checking the next use time for each of the $C$ resident pages takes $\mathcal{O}(C)$ operations, evicting the page referenced farthest in the future.

---

## 2. Process CPU Scheduler (`include/scheduler`)

### Interface: `IScheduler`
```cpp
class IScheduler {
public:
    virtual void add(Process* p) = 0;
    virtual Process* pick_next() = 0; /* removes and returns, nullptr if empty */
    virtual bool remove(Pid pid) = 0;
    virtual bool empty() const = 0;
    virtual size_t size() const = 0;
    virtual std::string name() const = 0;
    virtual ~IScheduler() = default;
};
```

### Complexity Comparison

| Implementation | `add(p)` | `pick_next()` | `remove(pid)` | Space Complexity |
| :--- | :--- | :--- | :--- | :--- |
| **HeapScheduler** | $\mathcal{O}(\log N)$ | $\mathcal{O}(\log N)$ | $\mathcal{O}(\log N)$ | $\mathcal{O}(N)$ |
| **SortedListScheduler**| $\mathcal{O}(N)$ | $\mathcal{O}(1)$ | $\mathcal{O}(N)$ | $\mathcal{O}(N)$ |
| **AvlScheduler** | $\mathcal{O}(\log N)$ | $\mathcal{O}(\log N)$ | $\mathcal{O}(\log N)$ | $\mathcal{O}(N)$ |
| **RoundRobinScheduler**| $\mathcal{O}(1)$ | $\mathcal{O}(1)$ | $\mathcal{O}(N)$ | $\mathcal{O}(N)$ |

### Algorithmic Mechanics

#### 2.1 Tie-Breaking Parity Rule
To guarantee deterministic behavior and ensure scheduling decisions across different data structures are 100% comparable, all structures order processes by strict weak ordering `(key, pid)`:
```cpp
bool process_less(const Process* p1, const Process* p2, SchedKeyType key_type) {
    int k1 = get_process_key(p1, key_type);
    int k2 = get_process_key(p2, key_type);
    if (k1 != k2) return k1 < k2;
    return p1->pid < p2->pid; // Tie break: lower PID scheduled first
}
```

#### 2.2 `HeapScheduler`
- **Data Structure**: Binary min-heap in a dynamic contiguous vector.
- **$\mathcal{O}(\log N)$ Removal Invariant**: Standard binary heaps require $\mathcal{O}(N)$ scanning to locate an element for removal. `HeapScheduler` maintains a reverse index `unordered_map<Pid, size_t> pid_to_idx_` that is updated on **every swap** during `sift_up` and `sift_down`. When `remove(pid)` is called, the element's position is resolved in $\mathcal{O}(1)$, swapped with the tail element, and reheapified in $\mathcal{O}(\log N)$.

#### 2.3 `AvlScheduler`
- **Data Structure**: Self-balancing binary search tree maintaining balance factor $\text{bf}(u) = \text{height}(u.\text{left}) - \text{height}(u.\text{right}) \in \{-1, 0, 1\}$.
- **Rotations**: Single left (RR), single right (LL), left-right (LR), and right-left (RL) rotations maintain tree height $\le 1.44 \log_2(N + 2)$, preventing the degenerate $\mathcal{O}(N)$ worst-case chains of un-balanced BSTs.

---

## 3. Dynamic Memory Allocator (`include/allocator`)

### Interface: `IAllocator` & `AllocStats`
```cpp
struct AllocStats {
    size_t total;
    size_t used;
    size_t free_total;
    size_t largest_free_block;
    size_t free_block_count;
    size_t internal_waste;
    double external_fragmentation; /* 1 - largest_free / free_total */
    size_t failed_allocs;
};

class IAllocator {
public:
    virtual long allocate(size_t size) = 0;
    virtual bool free(long offset) = 0;
    virtual AllocStats stats() const = 0;
    virtual std::string name() const = 0;
    virtual ~IAllocator() = default;
};
```

### Complexity Comparison

| Implementation | `allocate(size)` | `free(offset)` | Internal Fragmentation | External Fragmentation |
| :--- | :--- | :--- | :--- | :--- |
| **FreeList: FirstFit** | $\mathcal{O}(K)$ | $\mathcal{O}(K)$ search + $\mathcal{O}(1)$ coalesce | Zero (exact allocation) | Moderate |
| **FreeList: BestFit** | $\mathcal{O}(K)$ scan all | $\mathcal{O}(K)$ search + $\mathcal{O}(1)$ coalesce | Zero | Minimal |
| **FreeList: WorstFit**| $\mathcal{O}(K)$ scan all | $\mathcal{O}(K)$ search + $\mathcal{O}(1)$ coalesce | Zero | High |
| **BuddyAllocator** | $\mathcal{O}(\log_2(M))$ | $\mathcal{O}(\log_2(M))$ XOR merge | High (powers of 2) | Very low |
| **BitmapAllocator** | $\mathcal{O}(U)$ bit scan | $\mathcal{O}(1)$ clear bits | Low ($\le 63$ bytes/alloc)| High |

*(Where $K = \text{Free Block Count}$, $M = \text{RAM Size}$, $U = \text{Total Units} = M / 64$)*

### Algorithmic Mechanics

#### 3.1 `FreeListAllocator` Coalescing
Free blocks are stored in an address-sorted doubly linked list. When `free(offset)` inserts a newly freed block, it checks both its immediate predecessor and successor:
```cpp
// Right coalesce
if (curr != tail_sentinel_ && (new_block->offset + new_block->size == curr->offset)) {
    new_block->size += curr->size;
    new_block->next = curr->next;
    curr->next->prev = new_block;
    delete curr;
}
// Left coalesce
if (left != head_sentinel_ && (left->offset + left->size == new_block->offset)) {
    left->size += new_block->size;
    left->next = new_block->next;
    new_block->next->prev = left;
    delete new_block;
}
```
This guarantees that no two adjacent free blocks ever remain unmerged.

#### 3.2 `BuddyAllocator` Address XOR Trick
Memory sizes are rounded up to powers of two. For any block at address `offset` of size $2^k$:
$$\text{buddy\_offset} = \text{offset} \oplus 2^k$$
Because buddies differ by exactly bit $k$, checking and merging buddies requires only a single bitwise XOR. Merging proceeds iteratively up to the maximum order in $\mathcal{O}(\log_2(\text{RAM}))$ time.

---

## 4. Deadlock Detection & Avoidance (`include/deadlock`)

### Interface: `IDeadlockDetector`
```cpp
class IDeadlockDetector {
public:
    virtual void add_process(Pid p) = 0;
    virtual void add_resource(int r) = 0;
    virtual void add_request_edge(Pid p, int r) = 0;
    virtual void add_assignment_edge(int r, Pid p) = 0;
    virtual void remove_edge_request(Pid p, int r) = 0;
    virtual void remove_edge_assignment(int r, Pid p) = 0;
    virtual std::vector<Pid> detect() = 0;
    virtual std::string name() const = 0;
    virtual ~IDeadlockDetector() = default;
};
```

### Complexity Comparison

| Implementation | Edge Insert/Remove | Cycle Detection Time | Memory Footprint | Best Suited For |
| :--- | :--- | :--- | :--- | :--- |
| **AdjListDetector** | $\mathcal{O}(\log(\text{deg}))$ | $\mathcal{O}(V + E)$ | $\mathcal{O}(V + E)$ | Sparse resource graphs ($\text{density} < 0.1$) |
| **AdjMatrixDetector**| $\mathcal{O}(1)$ | $\mathcal{O}(V^2)$ | $\mathcal{O}(V^2)$ | Dense resource graphs ($\text{density} > 0.4$) |
| **BankersAlgorithm**| N/A | $\mathcal{O}(P^2 \times R)$ per request | $\mathcal{O}(P \times R)$ | Deadlock avoidance with declared max claims |

### Algorithmic Mechanics

#### 4.1 Banker's Algorithm Time Complexity ($\mathcal{O}(P^2 \times R)$)
In Dijkstra's Banker's Safety Algorithm:
- The outer `while (completed < P)` loop runs at most $P$ iterations (each successful step permanently marks at least one process as finished).
- In the worst case, each step must scan through all $P$ candidate processes.
- For each candidate process, checking if its remaining resource requirements can be satisfied ($\text{Need}[i][j] \le \text{Work}[j]$ for all $j \in [0, R-1]$) takes $\mathcal{O}(R)$ comparisons.
- Therefore, total safety check time complexity is $\mathcal{O}(P \times P \times R) = \mathcal{O}(P^2 \times R)$, where $P$ is the number of processes and $R$ is the number of resource types.
- The `request(pid, req)` operation performs $\mathcal{O}(R)$ vector validations followed by one safety evaluation, giving a total time complexity of $\mathcal{O}(P^2 \times R)$.

#### 4.2 Bipartite RAG & 3-Color DFS
- Resource Allocation Graph consists of bipartite nodes: Process vertices $P$ and Resource vertices $R$.
- Edges: Request $P \to R$ (process waits), Assignment $R \to P$ (resource allocated).
- A cycle alternating $P_1 \to R_1 \to P_2 \dots \to P_1$ represents a circular wait.
- `detect()` uses 3-color DFS marking:
  - **White (0)**: Unvisited.
  - **Gray (1)**: Currently exploring on the active recursion stack.
  - **Black (2)**: Fully traversed and verified acyclic subtree.
  - Any edge pointing to a **Gray** node constitutes a back-edge, immediately proving the existence of a cycle.
