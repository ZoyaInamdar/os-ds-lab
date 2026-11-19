# 10-Minute Presentation & Live CLI Walkthrough

This guide provides a structured, minute-by-minute script for presenting and demonstrating **os-ds-lab** using the interactive terminal shell (`os_cli`).

---

## Presentation Outline

| Minute | Segment | Focus | Key Commands |
| :---: | :--- | :--- | :--- |
| **0:00 - 2:00** | Introduction & Architecture | Overview, core design rule, component registry | `help`, `components` |
| **2:00 - 5:00** | Comparative Side-by-Side Analysis | Paging, scheduler scaling, memory fragmentation | `compare paging`, `compare allocator` |
| **5:00 - 8:00** | Multi-Subsystem Integrated Simulation | CPU, Memory, Paging, and Deadlock running in unison | `simulate 42` |
| **8:00 - 10:00**| Deadlock Cycle Detection & Recovery | Dining philosophers circular wait and victim resolution | `deadlock-demo`, `quit` |

---

## Minute-by-Minute Walkthrough

### 1. Launch & Introduction (0:00 – 2:00)

**Speaker Action**: Launch the interactive CLI.
```bash
./build/os_cli
```

**Talking Points**:
> *"Welcome to os-ds-lab. This is a user-space C++17 operating system simulator designed to compare different data structure implementations of the same fundamental OS components under identical workloads.
> The core rule of the project: every component has one abstract interface and multiple interchangeable implementations. The workload runs completely unchanged against every variant."*

**Speaker Action**: Inspect registered components.
```text
os-ds-lab> components
```

**Point Out**:
- Show the 4 core subsystems: Scheduler, Allocator, Paging, and Deadlock Detector.
- Note that all data structures are hand-written from scratch: binary heaps with reverse index maps, balanced AVL trees, custom doubly linked lists with sentinels, and circular second-chance buffers.

---

### 2. Side-by-Side Comparative Analysis (2:00 – 5:00)

#### Paging Subsystem Demonstration
**Speaker Action**: Run side-by-side comparison on virtual page replacement.
```text
os-ds-lab> compare paging locality_heavy
```

**Talking Points & Output to Highlight**:
- Look at the table:
  - **FIFO**: $\approx 68.6\%$ hit ratio.
  - **Clock (Second-Chance)**: $\approx 75.1\%$ hit ratio.
  - **LRU**: $\approx 78.5\%$ hit ratio.
  - **Optimal (Bélády MIN)**: $\approx 88.2\%$ hit ratio.
- **Narrative**:
  > *"Notice how LRU achieves significantly fewer page faults than FIFO on locality-heavy workloads. But notice Clock: with just a single reference bit and a sweeping hand, it captures 96% of LRU's hit rate without any dynamic pointer rewiring overhead on hits."*

#### Memory Allocator Demonstration
**Speaker Action**: Compare dynamic memory allocation algorithms.
```text
os-ds-lab> compare allocator
```

**Talking Points & Output to Highlight**:
- Compare **`FirstFit`**, **`BestFit`**, **`Buddy`**, and **`Bitmap`**.
- **Point out**:
  - `FreeList_BestFit` has lowest external fragmentation ($\approx 12\%$) and **zero internal waste**.
  - `BuddyAllocator` has **near-zero external fragmentation**, but incurs **internal waste** due to power-of-two ceiling rounding.
  - Explain the trade-off: Buddy is over $10\times$ faster in allocation latency because it uses the bitwise XOR trick (`offset ^ size`) instead of linear linked-list traversal.

---

### 3. Full Integrated OS Simulation (5:00 – 8:00)

**Speaker Action**: Run the full multi-subsystem simulation with a deterministic seed.
```text
os-ds-lab> simulate 42
```

**Talking Points & Output to Highlight**:
- **Point out the Event Timeline Trace**:
  - Processes arrive with varied burst times and priorities.
  - Watch as running processes simultaneously:
    1. Allocate dynamic memory from the memory allocator.
    2. Access virtual pages causing hits and cold-start faults in the page replacer.
    3. Compete for shared resources tracked by the deadlock detector.
- **Point out the Final Metrics Table**:
  - Review how all four subsystems report clean, unified statistics:
    - Scheduler: Average turnaround time, waiting time, context switches.
    - Allocator: Final memory in use, internal waste, external fragmentation.
    - Paging: Overall hit ratio.
    - Deadlock: Total cycle events detected.

---

### 4. Deadlock Detection & Preemption Recovery (8:00 – 10:00)

**Speaker Action**: Execute the step-by-step Dining Philosophers demo.
```text
os-ds-lab> deadlock-demo
```

**Talking Points & Output to Highlight**:
- **Step 1**: 5 philosophers acquire their left forks. Graph remains an acyclic forest (no deadlock).
- **Step 2**: Each philosopher contends for their right fork, creating a circular wait condition.
- **Step 3**: 3-color DFS cycle detector traverses the Resource Allocation Graph and reports the exact back-edge cycle: `[P1, P2, P3, P4, P5]`.
- **Step 4**: The resolution engine identifies the lowest-priority victim (P5), preempts its held fork (F5), clears its request edge, and re-evaluates the graph:
  > *"Notice the post-resolution check: DEADLOCK RESOLVED! The circular wait is broken, and the remaining philosophers can proceed to completion."*

**Speaker Action**: Exit the shell.
```text
os-ds-lab> quit
```

**Concluding Statement**:
> *"In summary, os-ds-lab proves that no single data structure is universally optimal: heaps provide balanced logarithmic scaling, doubly linked lists offer constant-time head extraction at the expense of insertion, binary buddy systems maximize throughput at the cost of internal fragmentation, and adjacency lists minimize memory footprint on sparse graphs. Thank you!"*
