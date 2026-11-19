# os-ds-lab

An operating system simulator (user-space, terminal-based, no real kernel code) designed to compare different data-structure implementations of the same OS component under identical workloads and benchmark how they differ.

## Core Design Rule

Every OS component has one abstract interface and 2–4 interchangeable implementations:
- **Scheduler (`IScheduler`)**: Ready queue data structure comparisons (FIFO linked list, Priority Queue heap, Multilevel Feedback Queue, etc.)
- **Memory Allocator (`IAllocator`)**: Dynamic memory allocation and free-list management (First-Fit, Best-Fit, Buddy System, etc.)
- **Page Replacement (`IPageReplacer`)**: Virtual memory page replacement algorithms (FIFO, LRU with manual doubly linked list, Clock/Second-Chance, Optimal, etc.)
- **Deadlock Detector (`IDeadlockDetector`)**: Resource Allocation Graph cycle detection algorithms (DFS cycle finder, Tarjan's SCC, Banker's safety state)

The same workload runs unchanged against every implementation of an interface. All random workloads accept an explicit seed (`std::mt19937_64`) for exact reproducibility.

## Project Structure

```text
os-ds-lab/
├── CMakeLists.txt          # Root build configuration
├── README.md               # Project documentation and build instructions
├── .gitignore              # Ignored build artifacts and result files
├── include/
│   ├── common/             # Shared types, timer, seeded RNG, CSV logger, test runner
│   ├── scheduler/          # IScheduler interface and implementations
│   ├── allocator/          # IAllocator interface and implementations
│   ├── paging/             # IPageReplacer interface and implementations
│   └── deadlock/           # IDeadlockDetector interface and implementations
├── src/                    # Source implementations mirroring include/
├── workloads/              # Synthetic and trace workload generators
├── harness/                # Benchmark driver and metrics collector
├── cli/                    # Interactive demo terminal program
├── tests/                  # Unit and integration test suites
├── scripts/                # Python visualization scripts (matplotlib, pandas)
├── results/                # Output CSV benchmark logs
└── docs/                   # Architectural notes and component analysis
```

## Prerequisites

- **C++ Compiler**: Modern C++17 compiler (`clang++` $\ge$ 10 or `g++` $\ge$ 9)
- **CMake**: Version 3.16 or higher
- **Make / Ninja**: Build generator
- **Python 3** (Optional, for plotting): `pandas`, `matplotlib`

## Building

### Release Build (Default)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

### Debug Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## Running

### Run Unit Tests
```bash
./build/os_tests
```

### Run Benchmark Harness
```bash
./build/os_bench
```

### Run Interactive CLI
```bash
./build/os_cli
```

## CSV Benchmark Metrics Format

Every benchmark trial emits rows in long-format:
```text
component,implementation,workload,seed,trial,param,metric,value
```
- `component`: OS component name (`scheduler`, `allocator`, `paging`, `deadlock`).
- `implementation`: Data structure variant (e.g. `lru`, `fifo`, `buddy`).
- `workload`: Workload generator profile (e.g. `random`, `zipfian`, `bursty`).
- `seed`: 64-bit integer PRNG seed (`std::mt19937_64`).
- `trial`: Trial index for repeated runs.
- `param`: Varied independent parameter (e.g. `frames=4`, `block_size=64`).
- `metric`: Measured metric (e.g. `page_faults`, `latency_ns`, `fragmentation`).
- `value`: Numeric outcome of the metric.
