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
- **Python 3** (for visualization): `pandas` and `matplotlib`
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
The project supports sanitizers configured via `-DOS_SANITIZE=none|ubsan|asan`:

```bash
# UndefinedBehaviorSanitizer (UBSan)
cmake -B build_ubsan -DOS_SANITIZE=ubsan -DCMAKE_BUILD_TYPE=Debug
cmake --build build_ubsan && ./build_ubsan/os_tests

# AddressSanitizer (ASan)
# NOTE for macOS users: Default Apple Clang has a known ASan runtime startup issue.
# On macOS, run ASan using Homebrew LLVM (Clang 15+):
cmake -B build_asan -DOS_SANITIZE=asan -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm/bin/clang++
cmake --build build_asan && ./build_asan/os_tests
```

---

## Running

### 1. Run Comprehensive Unit & Integration Tests
```bash
./build/os_tests
```
Executes all 33 test suites covering unit algorithms, edge cases, cross-validation invariance, and full multi-subsystem simulation.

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
To build in Release mode, run all benchmarks, and generate publication-grade PNG plots:
```bash
./scripts/run_all.sh
```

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
| `quit` / `exit` | `quit` | Exits the interactive shell |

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
rm -rf results/*.csv results/plots/*.png

# 2. Run the automated pipeline
./scripts/run_all.sh
```
Results will populate in:
- `results/paging.csv`: Capacity sweeps across FIFO, LRU, Clock, and Optimal.
- `results/scheduler.csv`: Process count scaling across Heap, Sorted List, and AVL.
- `results/allocator.csv`: Fragmentation, internal waste, and throughput across FreeList, Buddy, and Bitmap.
- `results/deadlock.csv`: Detection latency and memory scaling across Adjacency List and Matrix detectors.
- `results/plots/*.png`: Visualization charts with error bars (mean $\pm$ standard deviation).
