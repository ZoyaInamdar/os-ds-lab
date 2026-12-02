# 10-Minute Presentation & Live Demo Script

This document provides a minute-by-minute presentation and demonstration script for **os-ds-lab**, divided into two synchronized halves:
1. **Part 1: Interactive Terminal CLI (`os_cli`)** (Minutes 0:00 – 5:00)
2. **Part 2: Interactive Web Visualizer (`web/index.html` & `web/extras.html`)** (Minutes 5:00 – 10:00)

---

## Presentation Outline

| Time | Segment | Medium | Key Actions & Focus |
| :---: | :--- | :---: | :--- |
| **0:00 – 1:30** | Architecture & Philosophy | CLI | Core abstraction rule, 4 subsystems, hand-written DS registry (`components`) |
| **1:30 – 3:30** | Comparative Algorithmic Analysis | CLI | Side-by-side sweeps: Paging hit rates, allocator fragmentation (`compare`) |
| **3:30 – 5:00** | Integrated Simulation & Deadlock | CLI | Multi-subsystem event timeline (`simulate 42`), cycle recovery (`deadlock-demo`) |
| **5:00 – 6:30** | Core 4-Component Timing Diagrams | Web (`index.html`) | Launching `open web/index.html`, dual-lane paging/memory/deadlock step comparison |
| **6:30 – 8:30** | Guided Tour & Worst-Case Inputs | Web (`extras.html`) | Clicking **Analytics, worst case & tour**, running the 15-step **Tour**, Bélády's anomaly |
| **8:30 – 10:00**| MRC, Pareto Trade-offs & Results | Web (`extras.html`) | Miss-ratio curve slider, Pareto frontier op-counts, empirical benchmark sweeps |

---

## Part 1: Interactive CLI Walkthrough (0:00 – 5:00)

### 1. Launch & Component Registry (0:00 – 1:30)

**Action**: Launch the interactive terminal shell.
```bash
./build/os_cli
```

**Talking Points**:
> *"Welcome to os-ds-lab. This is a user-space C++17 simulator designed to rigorously compare data structure implementations of identical operating system subsystems under standardized, reproducible workloads.
> Our invariant: every subsystem exposes a clean abstract interface, and all implementations compete against the exact same workloads without alteration."*

**Action**: Inspect the registered algorithms.
```text
os-ds-lab> components
```

**Points to Highlight**:
- Show the 4 core subsystems: **Scheduler** (`IScheduler`), **Allocator** (`IAllocator`), **Paging** (`IPageReplacer`), and **Deadlock Detector** (`IDeadlockDetector`).
- Emphasize that all data structures are built from scratch: binary heaps with hash maps, balanced AVL trees, custom doubly-linked lists with sentinels, circular clock buffers, and bit matrices.

---

### 2. Side-by-Side Algorithmic Comparisons (1:30 – 3:30)

#### Paging Subsystem Sweep
**Action**: Compare page replacement algorithms on locality-heavy memory accesses.
```text
os-ds-lab> compare paging locality_heavy
```
- **Explain the Output**:
  - **FIFO**: $\approx 68.6\%$ hit ratio (suffers from age-based eviction).
  - **Clock**: $\approx 75.1\%$ hit ratio (second-chance approximation).
  - **LRU**: $\approx 78.5\%$ hit ratio (strict recency tracking).
  - **Optimal (Bélády MIN)**: $\approx 88.2\%$ hit ratio (theoretical upper bound).
- **Key Takeaway**:
  > *"Clock captures 96% of LRU's hit rate with a simple circular buffer and 1-bit use flag, avoiding LRU's pointer rewiring on every hit."*

#### Memory Allocator Sweep
**Action**: Compare memory allocators under dynamic fragmentation stress.
```text
os-ds-lab> compare allocator
```
- **Explain the Output**:
  - **`FirstFit` / `BestFit`**: Variable free-list holes; BestFit minimizes external fragmentation to $\approx 12\%$, with zero internal waste.
  - **`Buddy`**: Rounds allocations up to powers of two. Incurs internal waste ($\approx 25\%$), but delivers over $10\times$ higher throughput via instantaneous $O(\log N)$ bitwise XOR coalescing (`offset ^ size`).

---

### 3. Integrated Simulation & Deadlock Preemption (3:30 – 5:00)

**Action**: Run full tick-by-tick simulation.
```text
os-ds-lab> simulate 42
```
- **Explain the Timeline**:
  > *"All 4 subsystems run concurrently in lockstep: running processes request CPU ticks from the scheduler, dynamically allocate memory, fault in virtual pages, and acquire mutex resources."*

**Action**: Run step-by-step Dining Philosophers deadlock demo.
```text
os-ds-lab> deadlock-demo
```
- **Explain the 4-step sequence**:
  1. 5 philosophers claim left forks (acyclic forest).
  2. Each requests right fork (circular wait forms).
  3. 3-color DFS detector reports cycle: `[P1, P2, P3, P4, P5]`.
  4. Victim selection preempts lowest-priority philosopher (P5), immediately resolving deadlock.

**Action**: Exit the CLI.
```text
os-ds-lab> quit
```

---

## Part 2: Interactive Web Visualizer Walkthrough (5:00 – 10:00)

### 4. Launching the Core Component Visualizer (5:00 – 6:30)

**Action**: Open `web/index.html` in your default browser:
```bash
# Offline direct launch (uses web/demo_bundle.js automatically, zero network required):
open web/index.html

# Or via local HTTP server:
python3 -m http.server 8000 --directory web
# Open http://localhost:8000/
```

**Talking Points**:
> *"To keep the core teaching views focused, `web/index.html` shows only the four subsystems — Paging, Scheduler, Memory, and Deadlock — each with a workload selector, two implementations side by side on a shared 1-based step axis, a first-divergence badge, a one-line caption, and a transport scrubber."*

- **Paging View**: Show `FIFO replacer` vs `LRU replacer` on the 13-access demo (`7,0,1,2,0,3,...`). Step to **Access 6** to highlight the amber `First divergence at access 6` marker (`FIFO: 10 faults` vs `LRU: 9 faults` overall).
- **Memory View**: Switch to **Memory** (`Free-list first-fit` vs `Buddy allocator`) to compare external fragmentation holes against power-of-two internal quantization.
- **Deadlock View**: Switch to **Deadlock** (`Deadlocked order` vs `Resource hierarchy safe`) to inspect both Resource Allocation Graphs side by side as inline SVGs.

---

### 5. Analytics, Worst-Case Search & Guided Tour (6:30 – 8:30)

**Action**: Click **`Analytics, worst case & tour ->`** in the header to open [`web/extras.html`](file:///Users/zoya/DS-CP/web/extras.html), then click **`Tour`**.
- **Guided Tour**: Step through the 15-step walkthrough highlighting FIFO vs LRU divergence, Bélády's anomaly (`4` frames causing 10 faults vs `3` frames causing 9 faults), Scheduler convoy starvation, Memory churn, and Dining Philosophers cycle detection.
- **Worst Case View**: Use the **Adversarial scenario** dropdown to inspect inputs discovered by `os_cli --adversary`.

---

### 6. Miss-Ratio Curve, Trade-offs & Results (8:30 – 10:00)

**Action**: Explore the remaining tabs on `web/extras.html`:
- **Miss-ratio curve**: Drag the frame marker (`F = 1..64`) across Mattson's single-pass LRU curve and compare live readouts against Optimal, LRU, Clock, and FIFO.
- **Trade-offs**: View operation cost (`cmp + ptr + rotations`) against quality on the Pareto frontier chart.
- **Results**: Switch between `paging`, `scheduler`, `allocator`, and `deadlock` CSV sweeps in line or bar mode with the parameter summary table below.

**Concluding Statement**:
> *"From theoretical complexity claims in our design specifications, through rigorous C++17 implementations tested under AddressSanitizer and UndefinedBehaviorSanitizer, to step-by-step traces and offline web analytics: os-ds-lab bridges data structure design with real-world operating systems engineering. Thank you!"*
