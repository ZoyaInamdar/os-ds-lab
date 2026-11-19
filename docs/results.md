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
- **Heap vs. AVL**:
  - `HeapScheduler` is faster in raw throughput because contiguous arrays have superior CPU cache locality compared to pointer-heavy tree nodes.
  - Both structures scale gracefully as $\mathcal{O}(\log N)$, keeping operations under $150\text{ ns}$ regardless of process count.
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
