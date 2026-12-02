# os-ds-lab: Operating System Data Structure Laboratory

A high-performance C++17 user-space operating system simulator designed to compare different fundamental data structure implementations of identical OS components under standardized, reproducible workloads.

---

## Architecture Overview

```mermaid
graph TD
    CLI["Interactive CLI (os_cli)"] --> IntEngine["Integrated Simulation Engine"]
    Bench["Benchmark Harness (os_bench)"] --> Workloads["Workload Generators"]
    
    subgraph OS_Components["Core OS Component Interfaces"]
        ISched["IScheduler"]
        IAlloc["IAllocator"]
        IPage["IPageReplacer"]
        IDead["IDeadlockDetector"]
    end

    IntEngine --> ISched
    IntEngine --> IAlloc
    IntEngine --> IPage
    IntEngine --> IDead

    Workloads --> ISched
    Workloads --> IAlloc
    Workloads --> IPage
    Workloads --> IDead

    subgraph SchedImpls["Scheduler Implementations"]
        ISched --> Heap["HeapScheduler (Binary Min-Heap)"]
        ISched --> List["SortedListScheduler (Sorted DLL)"]
        ISched --> AVL["AvlScheduler (Balanced AVL Tree)"]
        ISched --> RR["RoundRobinScheduler (FIFO Quantum Queue)"]
    end

    subgraph AllocImpls["Memory Allocator Implementations"]
        IAlloc --> FL_FF["FreeList: FirstFit"]
        IAlloc --> FL_BF["FreeList: BestFit"]
        IAlloc --> FL_WF["FreeList: WorstFit"]
        IAlloc --> Buddy["BuddyAllocator (Binary Power-of-2)"]
        IAlloc --> Bitmap["BitmapAllocator (Fixed Units)"]
    end

    subgraph PageImpls["Page Replacer Implementations"]
        IPage --> FIFO["FifoReplacer (Circular Queue)"]
        IPage --> LRU["LruReplacer (Custom DLL + Map)"]
        IPage --> Clock["ClockReplacer (Second-Chance Buffer)"]
        IPage --> Opt["OptimalReplacer (Bélády MIN Offline)"]
    end

    subgraph DeadlockImpls["Deadlock Detector Implementations"]
        IDead --> AdjList["AdjListDetector (DFS 3-Coloring)"]
        IDead --> AdjMat["AdjMatrixDetector (Bit Matrix DFS)"]
        Banker["BankersAlgorithm (Safety & Resource-Request)"]
    end
```

---

## Prerequisites

- **C++ Compiler**: Modern C++17 compliant compiler (`Clang` $\ge$ 10 or `GCC` $\ge$ 9)
- **CMake**: Version 3.16+
- **Make** or **Ninja**

---

## Build Instructions

### Release Build (Recommended)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4
```

### Debug Build (With Full Debug Symbols & Invariant Checks)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j 4
```

### Sanitizer Builds (UBSan & ASan)
The project supports first-class sanitizer builds configured via `-DOS_SANITIZE=none|ubsan|asan`. **All 33 unit and integration tests pass cleanly (33/33) under both UBSan and ASan.**

```bash
# 1. UndefinedBehaviorSanitizer (UBSan) - Clean 33/33 pass
cmake -B build_ubsan -DOS_SANITIZE=ubsan -DCMAKE_BUILD_TYPE=Debug
cmake --build build_ubsan -j 4
./build_ubsan/os_tests

# 2. AddressSanitizer (ASan) - Clean 38/38 pass
# NOTE for macOS users: Default Apple Clang has an ASan runtime startup issue on macOS.
# Use Homebrew LLVM (Clang 15+) to build and run AddressSanitizer:
cmake -B build_asan2 -DOS_SANITIZE=asan -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++
cmake --build build_asan2 -j 4
./build_asan2/os_tests
```

---

## Running

### 1. Run Comprehensive Unit & Integration Tests
```bash
./build/os_tests
```
Executes all 38 test suites covering unit algorithms, edge cases, cross-validation invariance, full multi-subsystem simulation, and step-by-step trace serialization.

### 2. Run Interactive Shell (`os_cli`)
```bash
./build/os_cli
```

### 3. Run Benchmark Harness (`os_bench`)
```bash
# Run all benchmarks across all components (3 trials per workload, seed 1337)
./build/os_bench --component all --trials 3 --seed 1337 --out results/

# Run individual component sweep
./build/os_bench --component paging --trials 5 --out results/
./build/os_bench --component scheduler --trials 3 --out results/
./build/os_bench --component allocator --trials 3 --out results/
./build/os_bench --component deadlock --trials 3 --out results/
```

### 4. Automated Reproduction Pipeline
To build in Release mode, run all tests and benchmarks, and package the offline web demo:
```bash
./scripts/run_all.sh
```

### 5. Interactive Web Visualizer (`web/index.html` & `web/extras.html`) & Demo Bundle
The project includes a two-page, zero-build, completely offline interactive web visualizer (plain HTML5/CSS3/Vanilla JS + Canvas/SVG, with zero network dependencies):
- [`web/index.html`](file:///Users/zoya/DS-CP/web/index.html): Minimal 4-component timing-diagram visualizer (**Paging**, **Scheduler**, **Memory**, **Deadlock**), featuring workload + dual implementation selectors, two side-by-side lanes on a shared step axis with first-divergence marker, step captions, and a transport bar.
- [`web/extras.html`](file:///Users/zoya/DS-CP/web/extras.html): Companion analytics & tour page containing **Worst case** adversarial trace comparisons, interactive **Miss-ratio curve** (Mattson LRU + policy overlays), **Trade-offs** Pareto frontier charts, **Results** benchmark explorer, and the 15-step **Guided Tour**.

Both pages read from [`web/demo_bundle.js`](file:///Users/zoya/DS-CP/web/demo_bundle.js) and link to one another so they work identically via double-click on `file://` without any network access.

#### One-Command Standalone Demo Packaging:
```bash
# 1. Build, generate web/traces/*.json, package web/demo_bundle.js, and validate in C++
./scripts/make_demo.sh

# 2. Or run the C++ validator directly
./build/os_cli --validate

# 3. Open in browser (plain double-click works offline with no server!):
open web/index.html
open web/extras.html
```

#### Key Capabilities:
- **Timing Diagram Layout (`web/index.html`)**: Light theme (`#EEF0F2`), shared horizontal access/tick timeline, dual-encoded SVG hit/fault indicators (filled square for hit, crossed square for fault), and stacked two-implementation comparison with first-divergence highlighting.
- **Paging View (`web/index.html`)**: Shared timeline with frame buffer inspection, evicted page indicators, and running fault divergence counters.
- **Scheduler View (`web/index.html`)**: Live tick-by-tick Gantt chart with PID labels, process palette, hatching for $> 6$ processes, ready queue inspector, and turnaround table.
- **Memory Allocator View (`web/index.html`)**: Continuous physical RAM bar with used/free block inspection, change highlight, and live fragmentation meters.
- **Deadlock Detector View (`web/index.html`)**: Dual-lane inline SVG Resource Allocation Graphs comparing deadlocked vs. safe resource ordering on a shared step axis.
- **Analytics & Guided Tour (`web/extras.html`)**: 15-step curated walkthrough (`Tour`), Worst case adversarial replays (including Bélády's anomaly), draggable Mattson Miss-Ratio Curve, Pareto Trade-offs view, and offline Results benchmark charts.
- **Documentation**: See [`docs/demo_script.md`](file:///Users/zoya/DS-CP/docs/demo_script.md) for a complete 10-minute presentation guide and [`docs/visualizer.md`](file:///Users/zoya/DS-CP/docs/visualizer.md) for view architecture.

#### Fonts:
The web visualizer uses two open-source typefaces stored locally in [`web/fonts/`](file:///Users/zoya/DS-CP/web/fonts/) and embedded as base64 in `web/demo_bundle.js` for completely offline execution without network requests:
- **Atkinson Hyperlegible** (Regular and Bold, `.woff2`): Primary UI and body font, designed for high legibility by the Braille Institute. License: [`web/fonts/Atkinson-Hyperlegible-Font-License-2020-1104.pdf`](file:///Users/zoya/DS-CP/web/fonts/Atkinson-Hyperlegible-Font-License-2020-1104.pdf).
- **JetBrains Mono** (Regular and Bold, `.ttf`): Monospace font used for addresses, page numbers, PIDs, and offsets. License: [`web/fonts/LICENSE-jetbrains-mono.txt`](file:///Users/zoya/DS-CP/web/fonts/LICENSE-jetbrains-mono.txt) (OFL).

If custom font files fail to load, the visualizer automatically falls back to `system-ui` and `monospace` with zero broken layouts.

---

## CLI Command Reference

The interactive CLI (`os_cli`) provides a command-line interface for exploratory analysis:

| Command | Syntax | Description |
| :--- | :--- | :--- |
| `help` | `help` | Lists all commands with usage syntax |
| `components` | `components` | Lists all 4 OS subsystems, available algorithms, and active selections |
| `use` | `use <component> <impl>` | Selects the active implementation for an OS subsystem |
| `run` | `run <comp> <workload> [param]` | Runs the active implementation against a workload and prints metrics |
| `compare` | `compare <component> <workload>`| Runs **every** implementation of a component against the same workload side by side |
| `simulate` | `simulate [seed]` | Runs the tick-by-tick integrated OS simulation, printing an event timeline and unified metrics |
| `deadlock-demo`| `deadlock-demo` | Step-by-step Dining Philosophers deadlock cycle detection and victim preemption demo |
| `export` | `export <file.csv>` | Exports the latest benchmark/simulation snapshot to CSV |
| `trace` | `trace <comp> <impl> <wkl> <seed> <out.json> [--max-steps N]` | Exports step-by-step JSON execution trace for a component |
| `trace-all` | `trace-all <out_dir> [--max-steps N]` | Exports demo JSON traces across all subsystems into a directory |
| `quit` / `exit` | `quit` | Exits the interactive shell |

### Non-Interactive CLI Trace Execution
`os_cli` can also be invoked directly from scripts without entering the interactive shell:
```bash
# Export single execution trace to JSON
./build/os_cli --trace paging fifo demo_13 42 results/trace_paging_fifo.json

# Export all 13 demo workload traces across all 4 subsystems
./build/os_cli --trace-all results/demo_traces/
```

---

## How to Add a New Implementation

To add a new data-structure implementation to any OS subsystem:

1. **Inherit the Component Interface**:
   - `IScheduler` in [`include/scheduler/ischeduler.hpp`](file:///Users/zoya/DS-CP/include/scheduler/ischeduler.hpp)
   - `IAllocator` in [`include/allocator/iallocator.hpp`](file:///Users/zoya/DS-CP/include/allocator/iallocator.hpp)
   - `IPageReplacer` in [`include/paging/ipage_replacer.hpp`](file:///Users/zoya/DS-CP/include/paging/ipage_replacer.hpp)
   - `IDeadlockDetector` in [`include/deadlock/ideadlock_detector.hpp`](file:///Users/zoya/DS-CP/include/deadlock/ideadlock_detector.hpp)

2. **Implement Header and Source**:
   - Place header in `include/<component>/your_name.hpp`.
   - Place implementation in `src/<component>/your_name.cpp`.
   - Implement all pure virtual methods without altering existing interface contracts.

3. **Register in CMake**:
   - Add your source file to the static library target (`os_sched`, `os_alloc`, `os_paging`, or `os_deadlock`) in [`CMakeLists.txt`](file:///Users/zoya/DS-CP/CMakeLists.txt).

4. **Add Unit Tests**:
   - Add unit test cases in `tests/test_<component>.cpp` to verify exact behavioral equivalence and invariant compliance.

5. **Expose in CLI & Harness**:
   - Add an instantiation branch in [`cli/main.cpp`](file:///Users/zoya/DS-CP/cli/main.cpp) and [`harness/main.cpp`](file:///Users/zoya/DS-CP/harness/main.cpp).

---

## Reproducing Empirical Benchmark Results

All random workloads take explicit 64-bit seeds (`std::mt19937_64`) for exact mathematical reproducibility:

```bash
# 1. Clean previous results
rm -rf results/*.csv

# 2. Run the automated pipeline
./scripts/run_all.sh
```
Results will populate in:
- `results/paging.csv` & `results/mrc.csv`: Capacity sweeps across FIFO, LRU, Clock, MRU, and Optimal, plus Mattson's single-pass MRC.
- `results/scheduler.csv`: Process count scaling across Heap, Sorted List, and AVL.
- `results/allocator.csv`: Fragmentation, internal waste, and throughput across FreeList, Buddy, and Bitmap.
- `results/deadlock.csv`: Detection latency and memory scaling across Adjacency List and Matrix detectors.
- `results/opcounts.csv`: Hardware-independent operation counts generated via `OS_COUNT_OPS=ON`.
- [`web/extras.html`](file:///Users/zoya/DS-CP/web/extras.html): Interactive browser charts for all benchmark CSVs, MRC, and Pareto trade-offs.
