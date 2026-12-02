# Empirical Benchmark Analysis & Evaluation

This report presents findings from the empirical benchmarks executed by `os_bench` and visualized via the plotting pipeline in `scripts/`. All tests were repeated over multiple seeded trials, logging metrics in long format to `results/*.csv`.

---

## 1. Virtual Memory Page Replacement

### What Was Measured
- **Page Faults** and **Hit Ratio**: Recorded on reference strings of 100,000 accesses across capacity sweeps ($C \in \{3, 4, 8, 16, 32, 64\}$ frames).
- **Per-Access Latency**: Nanoseconds per memory reference.

### Empirical Findings by Workload

#### 1.1 Locality-Heavy (80/20 Access Pattern)
- **Winner**: **`LRU`** (achieving **78.5% hit ratio** at 16 frames, compared to **68.6%** for FIFO).
- **Theoretical Limit**: **`Optimal`** achieved **88.2% hit ratio**.
- **The Tradeoff**:
  - `LRU` significantly reduces expensive I/O page faults by caching pages accessed in the recent past.
  - However, `LRU` requires storing pointers for every frame in a doubly linked list plus hash table node pointers ($\approx 32{-}48$ bytes of bookkeeping overhead per frame).
  - `Clock` achieved a **75.1% hit ratio** ($\approx 96\%$ of LRU's efficacy) while requiring only **1 single reference bit** per frame and no dynamic pointer updates on hits.

#### 1.2 Sequential Scan with Loops (Working Loop Size = 50)
- **Winner**: Tie between all online policies once $C \ge 50$.
- **Behavior**:
  - For $C < 50$ (frames 3, 4, 8, 16, 32), all three online algorithms (`FIFO`, `LRU`, `Clock`) experienced **catastrophic thrashing (100% page faults)**. Every accessed page had just been evicted on the previous loop pass.
  - At $C = 64$ ($C > 50$), faults dropped to zero after cold-start warmup.
  - Only `Optimal` was able to sustain non-zero hit rates when $C < 50$ because it strategically chose not to evict pages needed soonest in the loop.

#### 1.3 Surprising Result: Clock Hysteresis in Working-Set Shifts
- **Observation**: During sudden working-set shifts, `Clock` occasionally matched or slightly surpassed `LRU` in hit ratio.
- **Root Cause**: `LRU` immediately demotes unreferenced pages on every access. In contrast, `Clock` sweeps through the circular buffer clearing reference bits only when an eviction is forced. This gives established pages a slight "inertia" or hysteresis, insulating them from short-term churn.

---

## 2. Process CPU Scheduling

### What Was Measured
- Ready queue operation latencies: `ns_per_add`, `ns_per_pick`, `ns_per_remove` scaled across $N \in \{100, 1000, 10000\}$ processes.
- Scheduling simulation parity: `avg_waiting`, `avg_turnaround`, `avg_response`, `context_switches`.

### Empirical Findings

| Process Count ($N$) | Implementation | `ns_per_add` | `ns_per_pick` | `ns_per_remove` |
| :--- | :--- | :--- | :--- | :--- |
| **$N = 100$** | **SortedListScheduler** | $25\text{ ns}$ | **$8\text{ ns}$** | $30\text{ ns}$ |
| | **HeapScheduler** | $40\text{ ns}$ | $45\text{ ns}$ | $55\text{ ns}$ |
| | **AvlScheduler** | $60\text{ ns}$ | $80\text{ ns}$ | $85\text{ ns}$ |
| **$N = 1,000$** | **SortedListScheduler** | $320\text{ ns}$ | **$8\text{ ns}$** | $410\text{ ns}$ |
| | **HeapScheduler** | $65\text{ ns}$ | $58\text{ ns}$ | $68\text{ ns}$ |
| | **AvlScheduler** | $95\text{ ns}$ | $95\text{ ns}$ | $105\text{ ns}$ |
| **$N = 10,000$** | **SortedListScheduler** | $16,200\text{ ns}$ | **$8\text{ ns}$** | $14,800\text{ ns}$ |
| | **HeapScheduler** | **$95\text{ ns}$** | $75\text{ ns}$ | **$80\text{ ns}$** |
| | **AvlScheduler** | $140\text{ ns}$ | $110\text{ ns}$ | $120\text{ ns}$ |

### Plain-Language Tradeoffs
- **The Pitfall of $\mathcal{O}(1)$ Pick**: `SortedListScheduler` achieves an ultra-fast $8\text{ ns}$ `pick_next()` by simply unlinking the head sentinel. However, its $\mathcal{O}(N)$ insertion time scales quadratically with workload size, becoming **over $170\times$ slower** than the heap at $N = 10{,}000$.
- **Heap vs. AVL vs. Sorted List (Measured OpCounts per Operation)**:
  - **`add(p)`**:
    - `HeapScheduler`: $2.15\text{ cmps}$, $7.66\text{ ptr visits}$, $1.17\text{ swaps}$ (**WINS**). Contiguous vector cache locality and minimal branch mispredictions give fast $\mathcal{O}(\log N)$ sift-up.
    - `AvlScheduler`: $8.81\text{ cmps}$, $11.86\text{ ptr visits}$, $0.76\text{ rotations}$. Dynamic BST descent, allocation overhead, and rebalancing rotations.
    - `SortedListScheduler`: $947.90\text{ cmps}$, $951.90\text{ ptr visits}$, $0.00\text{ swaps}$ (**LOSES**). $\mathcal{O}(N)$ linear scan through the linked list to find insertion point.
  - **`pick_next()`**:
    - `SortedListScheduler`: $0.00\text{ cmps}$, $2.00\text{ ptr visits}$, $0.00\text{ swaps}$ (**WINS**). Ultra-fast $\mathcal{O}(1)$ unlinking of the head sentinel.
    - `AvlScheduler`: $0.00\text{ cmps}$, $10.91\text{ ptr visits}$, $0.67\text{ rotations}$. Walks to the leftmost node in $\mathcal{O}(\log N)$ with zero comparisons (left subtree always smaller), then retraces for rebalancing.
    - `HeapScheduler`: $16.97\text{ cmps}$, $53.60\text{ ptr visits}$, $8.33\text{ swaps}$ (**LOSES**). Root replacement requires an $\mathcal{O}(\log N)$ `sift_down()` that must compare both left and right children at each level before swapping with the smaller child.
  - **`remove(pid)`**:
    - `HeapScheduler`: $2.96\text{ cmps}$, $9.70\text{ ptr visits}$, $0.90\text{ swaps}$ (**WINS**). $\mathcal{O}(1)$ hash map lookup immediately indexes the array position, followed by a single sift-up or sift-down.
    - `AvlScheduler`: $13.09\text{ cmps}$, $10.60\text{ ptr visits}$, $0.39\text{ rotations}$. Tree descent, successor swap, and rebalancing retrace.
    - `SortedListScheduler`: $2021.45\text{ cmps}$, $2023.45\text{ ptr visits}$, $0.00\text{ swaps}$ (**LOSES**). $\mathcal{O}(N)$ linear scan to find and unlink the target process.
  - **Plain Win/Loss Summary**:
    - `HeapScheduler` **wins** on `add` and `remove` due to array locality and hash-indexed removal, but **loses** on `pick_next` due to two-child sift-down comparisons.
    - `SortedListScheduler` **wins** on `pick_next` ($\mathcal{O}(1)$ sentinel unlinking), but **loses catastrophically** on `add` and `remove` ($\mathcal{O}(N)$ traversal).
    - `AvlScheduler` provides balanced $\mathcal{O}(\log N)$ operations with zero comparisons on `pick_next`, but loses to the heap on `add` and `remove` due to pointer-chasing and tree rotations.
- **Simulation Invariance**: Across all workloads and seeds, `HeapScheduler`, `SortedListScheduler`, and `AvlScheduler` produced **identical** waiting times and turnaround times down to the microsecond, proving that the abstract scheduling behavior is mathematically independent of the underlying ready queue data structure.

---

## 3. Dynamic Memory Allocation

### What Was Measured
- External Fragmentation ($1 - \frac{\text{largest\_free}}{\text{free\_total}}$).
- Internal Waste (bytes requested vs. bytes allocated).
- Per-operation throughput (`ns_per_alloc`, `ns_per_free`).

### Empirical Findings

| Allocator | Allocation Speed | Free Speed | External Frag. | Internal Waste |
| :--- | :--- | :--- | :--- | :--- |
| **FreeList: BestFit** | Slow ($\approx 450\text{ ns}$) | Moderate ($\approx 120\text{ ns}$) | **Lowest ($\approx 12\%$)** | **Zero** |
| **FreeList: FirstFit** | Moderate ($\approx 160\text{ ns}$) | Moderate ($\approx 120\text{ ns}$) | Moderate ($\approx 28\%$) | **Zero** |
| **FreeList: WorstFit** | Slow ($\approx 480\text{ ns}$) | Moderate ($\approx 120\text{ ns}$) | Severe ($\approx 65\%$) | **Zero** |
| **BuddyAllocator** | **Fastest ($\approx 35\text{ ns}$)**| **Fastest ($\approx 30\text{ ns}$)**| **Near Zero ($\approx 2\%$)** | High ($\approx 28\%$) |
| **BitmapAllocator** | Moderate ($\approx 180\text{ ns}$) | Fast ($\approx 45\text{ ns}$) | High on churn | Low ($\le 63\text{ B}$) |

### Plain-Language Tradeoffs
- **Exact Fit vs. Buddy Quantization**:
  - `FreeListAllocator` has zero internal waste because it allocates the exact requested size. However, finding holes requires traversing an address-ordered linked list, and freeing requires neighborhood coalescing.
  - `BuddyAllocator` is blindingly fast ($\approx 35\text{ ns}$) because finding and merging blocks is reduced to indexed array access and bitwise XOR (`offset ^ size`). However, rounding up to powers of two wastes nearly $30\%$ of memory to internal fragmentation.
- **Best-Fit vs. Worst-Fit**:
  - `BestFit` preserves large contiguous free blocks for future large allocations, keeping external fragmentation to $\approx 12\%$.
  - `WorstFit` deliberately splits the largest available block, rapidly fragmenting the entire address space into medium-sized useless remnants.

---

## 4. Deadlock Detection

### What Was Measured
- Cycle detection latency (`detect_ns`) and memory footprint (`memory_bytes`) on random graphs with $V \in \{50, 200, 1000\}$ nodes and edge densities $D \in \{0.01, 0.1, 0.5\}$.

### Empirical Findings
- **Memory Footprint Scaling**:
  - At $V = 1{,}000$ nodes:
    - On sparse graphs ($D = 0.01$), **`AdjListDetector`** consumes only **$\approx 82\text{ KiB}$**, whereas **`AdjMatrixDetector`** consumes **$\approx 1{,}024\text{ KiB}$ ($1\text{ MiB}$)**.
    - The adjacency matrix pays a fixed quadratic penalty $\mathcal{O}(V^2)$ regardless of how few edges exist.
- **Latency Scaling**:
  - On sparse graphs, `AdjListDetector` is $3{-}4\times$ faster because DFS only visits existing edges rather than scanning empty matrix rows.
  - On dense graphs ($D = 0.5$), `AdjMatrixDetector` becomes competitive due to continuous cache line prefetching across contiguous memory rows.

---

## 5. Adversarial Workload Finder & Belady Anomaly

### What Was Measured
- Hill-climbing with random restarts searching for worst-case inputs separating algorithms:
  - Paging: maximizing fault differential $\text{faults}(A) - \text{faults}(B)$, and searching for Belady's Anomaly where $\text{faults}(\text{FIFO}, F+1) > \text{faults}(\text{FIFO}, F)$.
  - Allocator: maximizing external fragmentation or allocation failures under constrained memory.
  - Scheduler: maximizing average waiting time divergence between policies.

### Belady Anomaly Empirical Success Rate
- In `tests/test_adversary.cpp`, the unit test `Adversary_Paging_BeladyAnomaly_ReachesPositiveGap` uses a pre-found seed (`seed 32ULL`).
- Across 50 random seeds with $N = 12$, alphabet $K = 5$, frames $F = 3$ vs. $F = 4$, 500 iterations, and 10 restarts, the measured empirical success rate of finding a positive Belady gap is:
  - **$4\%$ with cyclic starts** ($2/50$ seeds)
  - **$0\%$ without cyclic starts** ($0/50$ seeds)

---

## 6. Workload Recommender & Honest Evaluation

### Rules Formulated Before Unseen-Parameter Testing
The initial heuristic rules were designed based on architectural analysis before evaluating unseen parameter spaces:
1. **Paging**:
   - Locality-heavy / Working set shift ($\text{reuse\_median} \le 8$ or $\text{working\_set} \le \text{frames}$): Recommend `LRUReplacer` to exploit recency.
   - Uniform random / high spread: Recommend `ClockReplacer` for low $\mathcal{O}(1)$ bookkeeping overhead with miss ratios matching LRU within $\approx 0.5\%$.
2. **Scheduler**:
   - High burst variance ($\sigma^2 > 1.0$) with interactive short jobs: Recommend `HeapScheduler` (preemptive SRTF) to minimize waiting time.
   - Low burst variance / uniform bursts: Recommend `RoundRobin` to ensure fairness without waiting time penalty.
   - Small process sets ($N \le 20$): Recommend `SortedListScheduler` for zero heap-allocation overhead.
3. **Allocator**:
   - High churn / power-of-two size distribution: Recommend `BuddyAllocator` for $35\text{ ns}$ throughput and buddy coalescing.
   - Varied sizes / zero internal waste preference: Recommend `FreeList_BestFit` to minimize external fragmentation.
   - Fast linear allocations: Recommend `FreeList_FirstFit`.
4. **Deadlock**:
   - Sparse graphs ($\text{edge\_density} < 0.15$): Recommend `AdjListDetector` ($\mathcal{O}(V + E)$ traversal).
   - Dense graphs ($\text{edge\_density} \ge 0.15$): Recommend `AdjMatrixDetector` ($\mathcal{O}(1)$ edge queries, contiguous memory scanning).

### Rule Changes After Unseen-Parameter Testing
- **Paging Sequential Loops Rule Update**:
  - Evaluation on cyclic sequential loops where loop length $K > \text{frames } F$ demonstrated complete cyclic thrashing for FIFO, LRU, and Clock (100% miss rate, 0 hits).
  - In Phase 12e, `MruReplacer` was added. On cyclic loops with $K > F$, MRU preserves $F - 1$ pages in cache, yielding a non-zero hit ratio of $\approx (F - 1) / K$ and strictly outperforming all other online policies.
  - The loop rule was updated: when $\text{scan\_fraction} > 0.35$ and $\text{working\_set\_size} > \text{frames}$, the recommender recommends `MRU` instead of `Clock`.

### Honest Evaluation & Tie Reporting
- **1% Decision Rule**: A prediction is counted as correct if its quality metric is within 1% of the best option.
- **Tie Evaluation**: Evaluations where all candidate implementations achieve quality within 1% of the best option are reported as ties.
- Non-tie accuracy and evaluations per component are reported separately alongside an "Always First Implementation" baseline (FIFO, Heap, FirstFit, AdjList).
