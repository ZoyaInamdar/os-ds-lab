# Interactive Web Visualizer Architecture & Guide

`os-ds-lab` features an interactive, zero-build web visualizer located at [`web/index.html`](file:///Users/zoya/DS-CP/web/index.html). It renders step-by-step execution traces and benchmark analytics across all four OS subsystems.

---

## 1. Subsystem Views Overview

```mermaid
graph TD
    Visualizer["web/index.html"] --> PagingView["1. Paging View"]
    Visualizer --> SchedView["2. Scheduler View"]
    Visualizer --> MemView["3. Memory View"]
    Visualizer --> DeadlockView["4. Deadlock View"]
    Visualizer --> ResultsView["5. Results & Benchmark Analytics"]

    subgraph PagingFeatures["Paging Visual Elements"]
        PagingView --> PFrames["Frame Buffer Slots"]
        PagingView --> PTape["Reference String Tape"]
        PagingView --> PEvict["Fading Evicted Frame Badge"]
        PagingView --> PCompare["Synchronized Dual-Replacer Compare"]
    end

    subgraph SchedFeatures["Scheduler Visual Elements"]
        SchedView --> SGantt["Tick-by-Tick Gantt Chart"]
        SchedView --> SQueue["Live Ready Queue Pill Badges"]
        SchedView --> STable["Process Turnaround Table"]
    end

    subgraph MemFeatures["Memory Visual Elements"]
        MemView --> MBar["Physical RAM Continuous Bar"]
        MemView --> MHover["Offset & Size Tooltip Inspector"]
        MemView --> MPulse["Changed Block Pulse Highlight"]
        MemView --> MMeters["Waste & Fragmentation Meters"]
    end

    subgraph DeadlockFeatures["Deadlock Visual Elements"]
        DeadlockView --> DCanvas["Concentric Bipartite Canvas"]
        DeadlockView --> DEdges["Assignment vs Request Edge Styles"]
        DeadlockView --> DCycle["Glowing Crimson Cycle Highlight"]
        DeadlockView --> DBanner["AdjList vs AdjMatrix Metrics Banner"]
    end

    subgraph ResultsFeatures["Analytics Elements"]
        ResultsView --> RCharts["Chart.js Line & Grouped Bar Plots"]
        ResultsView --> RStats["Multi-Trial Mean & Error Bars"]
        ResultsView --> RFilter["Component, Workload & Metric Filters"]
    end
```

---

### View 1: Paging Subsystem (`Paging` Tab)
- **Visual Elements**:
  - **Incoming Page Box**: Displays current virtual page number accessed at the current step.
  - **Status Flash**: Emerald green border and glow on **HIT**; crimson red border and glow on **FAULT**.
  - **Frame Buffer**: Grid of resident page boxes showing slot occupancy.
  - **Evicted Badge**: Fades in with the evicted page number when a page replacement occurs.
  - **Reference String Tape**: Horizontal tape of page access requests with a glowing target indicator over the active reference.
  - **Compare Mode**: Dual staging grids stepping in sync with a live difference counter (e.g., *"LRU has 1 fewer fault than FIFO"*).

### View 2: Scheduler Subsystem (`Scheduler` Tab)
- **Visual Elements**:
  - **Live Gantt Chart**: Horizontal timeline filling tick by tick with color-coded blocks for each active PID (and slate grey for idle ticks).
  - **Ready Queue Inspector**: Live badges showing process IDs currently queued in the ready queue, ordered by priority / remaining burst.
  - **Process Turnaround Table**: Live-updating table reporting Arrival Time, Burst Time, Start Time, Finish Time, Waiting Time, and Turnaround Time per job.
  - **Compare Mode**: Synchronized dual Gantt charts comparing CPU allocation policies (e.g. Min-Heap vs AVL Tree).

### View 3: Memory Allocator Subsystem (`Memory` Tab)
- **Visual Elements**:
  - **Physical RAM Bar**: A continuous horizontal representation of simulated memory address space ($0 \to \text{Total Bytes}$).
  - **Block Distinction**: Active allocations rendered in distinct theme colors; free blocks rendered in slate grey (`#334155`).
  - **Interactive Hover**: Displays exact byte range `[offset, offset + size)` and size in bytes.
  - **Change Highlighting**: Block operated on during the current step pulses with an animated neon border.
  - **Dynamic Meters**: Live displays of Total In Use, Free Total, Largest Free Hole, Internal Waste, and External Fragmentation percentage.
  - **Compare Mode**: Visualizes side-by-side memory fragmentation differences (e.g., Free-List First-Fit holes vs Buddy Allocator power-of-two blocks).

### View 4: Deadlock Detection Subsystem (`Deadlock` Tab)
- **Visual Elements**:
  - **Concentric Circular Layout**: Processes ($P_i$) laid out on an outer ring ($\text{radius} = 150\text{px}$) as cyan circles; resources ($R_j$) laid out on an inner ring ($\text{radius} = 85\text{px}$) as amber squares with an angular offset to minimize crossing edges.
  - **Edge Semantics**:
    - **Assignment Edges** ($R \to P$): Solid emerald green lines (`#34d399`) with directional arrowheads.
    - **Request Edges** ($P \to R$): Dashed sky-blue lines (`#38bdf8`) with directional arrowheads.
  - **Deadlock Cycle Illumination**: Cycle edges illuminate in glowing red (`#ef4444`, line width $3.5\text{px}$, blur glow $14\text{px}$); deadlocked processes display red warning rings.
  - **Deadlocked PIDs Container**: Live list of cycle member PIDs.
  - **Performance Comparison Banner**: Displays detection latency ($\mu\text{s}$) and memory overhead ($\text{bytes}$) comparing [`AdjListDetector`](file:///Users/zoya/DS-CP/include/deadlock/adj_list_detector.hpp) and [`AdjMatrixDetector`](file:///Users/zoya/DS-CP/include/deadlock/adj_matrix_detector.hpp).

### View 5: Empirical Results & Analytics (`Results` Tab)
- **Interactive Chart.js Plots**: Dynamic line and grouped bar charts parsed directly from long-format benchmark CSVs (`results/*.csv`).
- **Statistical Aggregation**: Computes arithmetic mean and standard deviation across trials for each parameter value.
- **Customizable Controls**: Dropdowns for Subsystem, Workload, Metric (e.g., `fault_rate`, `avg_waiting_time`, `external_fragmentation`, `detection_time_us`), and Chart Type.
- **Offline & HTTP Dual Ingestion**: Loads official data from `demo_bundle.js` offline (`file://`) or via HTTP `fetch()`, with a custom CSV file picker for external benchmarks.

---

## 2. Guided Tour Engine (`✨ Tour`)

The visualizer includes an automated 11-step interactive presentation tour accessible via the top bar **`✨ Tour`** button:

| Step | Subsystem | Algorithm / Setup | Key Concept Demonstrated |
| :---: | :--- | :--- | :--- |
| **1** | Paging | FIFO | Chronological eviction: oldest page evicted regardless of future reuse |
| **2** | Paging | LRU vs FIFO (Compare) | Synchronized recency tracking: LRU achieves fewer faults on the same sequence |
| **3** | Paging | Clock (Second-Chance) | Circular hand with 1-bit use flags approximating LRU at $O(1)$ hardware cost |
| **4** | Paging | Bélády's Optimal (MIN) | Offline lookahead establishing the theoretical lower bound (9 faults) |
| **5** | Scheduler | Min-Heap (SRTF) | Shortest Remaining Time First dispatches short jobs to minimize average wait time |
| **6** | Scheduler | Heap vs AVL Tree (Compare) | Identical dispatch decisions; AVL provides strict $O(\log N)$ worst-case cancellation |
| **7** | Allocator | Free-List First-Fit | Freeing a middle block leaves an isolated hole, creating external fragmentation |
| **8** | Allocator | First-Fit vs Buddy (Compare) | Buddy trades internal waste (power-of-2 rounding) for instantaneous coalescing |
| **9** | Deadlock | Dining Philosophers (Deadlocked) | Circular wait condition: all philosophers grab left fork, forming a red cycle |
| **10**| Deadlock | Dining Philosophers (Safe) | Asymmetric resource hierarchy breaks circular wait, guaranteeing progress |
| **11**| Results | Empirical Benchmarking | Multi-trial sweeps with error bars across parameter variations |

---

## 3. How to Add a New Trace Type

Follow these steps to add a new subsystem trace or workload to the visualizer:

### Step 1: Define the Trace Schema in C++
In [`include/trace/trace_runner.hpp`](file:///Users/zoya/DS-CP/include/trace/trace_runner.hpp) and [`src/trace/trace_runner.cpp`](file:///Users/zoya/DS-CP/src/trace/trace_runner.cpp):
1. Ensure your component has an additive inspection hook if needed (e.g. `get_frames()`, `get_blocks()`).
2. Implement a `generate_<component>_trace(const TraceConfig& config)` generator returning an `os_json::JsonValue` object.
3. Every trace root object must contain:
   ```json
   {
     "component": "<component_name>",
     "implementation": "<impl_name>",
     "workload": "<workload_name>",
     "seed": 42,
     "max_steps": 200,
     "summary": { ... },
     "steps": [ ... ]
   }
   ```

### Step 2: Register the Trace in `generate_all_demo_traces`
In [`src/trace/trace_runner.cpp`](file:///Users/zoya/DS-CP/src/trace/trace_runner.cpp), add your trace configuration into `generate_all_demo_traces()`:
```cpp
TraceConfig my_cfg;
my_cfg.component = "your_component";
my_cfg.implementation = "your_impl";
my_cfg.workload = "your_workload";
export_trace_to_file(my_cfg, out_dir + "/your_component_your_impl_demo.json");
```

### Step 3: Add Validation Rules to the Sanity Checker
In [`scripts/validate_traces.py`](file:///Users/zoya/DS-CP/scripts/validate_traces.py):
1. Add a validator function `validate_<your_component>_trace(data, filename)`.
2. Check that all expected summary metrics and step properties exist with valid types.
3. Call `validate_<your_component>_trace` from `validate_trace_object()`.

### Step 4: Register in `web/index.html`
1. Add an `<option>` to `<select id="traceSelect">`:
   ```html
   <option value="traces/your_trace.json">Your Algorithm Name</option>
   ```
2. If rendering an existing subsystem (Paging, Scheduler, Memory, Deadlock), the existing rendering engine automatically renders the new trace.
3. If creating a brand new subsystem tab:
   - Add a `<button class="tab-btn" data-tab="your_component">` in `<nav class="tabs">`.
   - Add a `<div class="tab-panel" id="panel-your_component">` container.
   - Implement `renderYourComponentView(trace, stageId)` in JavaScript.

### Step 5: Regenerate the Standalone Demo Bundle
Run the bundle script:
```bash
./scripts/make_demo.sh
./scripts/validate_traces.py
```
This automatically updates `web/traces/`, writes `web/demo_bundle.js`, and verifies all JSON schemas!
