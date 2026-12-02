#!/usr/bin/env python3
"""
scripts/plot_pareto.py
Draws trade-off charts (x = cost per operation from opcounts, y = quality metric)
per component and workload, marking the Pareto frontier.
"""

import sys
import os
import csv
from collections import defaultdict

def compute_pareto_frontier(points):
    """
    Given a list of (x, y, label, bytes_val), where lower x and lower y are better,
    returns the subset of non-dominated points sorted by increasing x.
    """
    sorted_pts = sorted(points, key=lambda p: (p[0], p[1]))
    frontier = []
    min_y = float('inf')
    for pt in sorted_pts:
        x, y, label, mem = pt
        if y < min_y:
            frontier.append(pt)
            min_y = y
    return frontier

def main():
    csv_path = "results/opcounts.csv"
    if len(sys.argv) > 1:
        csv_path = sys.argv[1]

    if not os.path.exists(csv_path):
        print(f"Error: {csv_path} not found. Run 'os_bench --opcounts' first.")
        sys.exit(1)

    try:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt
    except ImportError:
        print("Warning: matplotlib not installed. Writing textual Pareto summaries instead.")
        plt = None

    # Parse long CSV format: component,implementation,workload,seed,trial,param,metric,value
    # Group by (component, workload) -> implementation -> metric -> list of values
    data = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    # Track per-operation costs: (component, implementation, op_name) -> metric -> list of values
    op_data = defaultdict(lambda: defaultdict(list))

    with open(csv_path, 'r', newline='') as f:
        reader = csv.reader(f)
        header = next(reader, None)
        for row in reader:
            if len(row) < 8:
                continue
            comp, impl, wkl, seed, trial, param, metric, val_str = row[:8]
            try:
                val = float(val_str)
            except ValueError:
                continue

            if ",op=" in param:
                op_name = param.split(",op=")[1]
                op_data[(comp, impl, op_name)][metric].append(val)
                if not param.endswith(",op=all"):
                    continue

            data[(comp, wkl)][impl][metric].append(val)

    os.makedirs("results", exist_ok=True)
    generated_plots = []

    # Palette
    colors = {
        "HeapScheduler": "#1E40AF",
        "SortedListScheduler": "#60A5FA",
        "AvlScheduler": "#6D28D9",
        "RoundRobinScheduler": "#475569",
        "FIFO": "#1E40AF",
        "LRU": "#6D28D9",
        "Clock": "#60A5FA",
        "Optimal": "#1F8A70",
        "FreeList_FirstFit": "#1E40AF",
        "FreeList_BestFit": "#60A5FA",
        "FreeList_WorstFit": "#475569",
        "BuddyAllocator": "#6D28D9",
        "BitmapAllocator": "#312E81",
        "AdjListDetector": "#1E40AF",
        "AdjMatrixDetector": "#6D28D9"
    }

    print("==========================================================")
    print("os-ds-lab: Pareto Frontier Analysis")
    print(f"Source: {csv_path}")
    print("==========================================================")

    for (comp, wkl), impl_dict in data.items():
        points = []

        # Determine quality metric name
        quality_metric_key = None
        if comp == "scheduler":
            quality_metric_key = "avg_waiting"
        elif comp == "paging":
            quality_metric_key = "page_faults"
        elif comp == "allocator":
            quality_metric_key = "external_fragmentation"
        elif comp == "deadlock":
            quality_metric_key = "ptr_visits_per_op"

        for impl, metrics in impl_dict.items():
            cmps = metrics.get("cmp_per_op", [0.0])
            ptrs = metrics.get("ptr_visits_per_op", [0.0])
            rots = metrics.get("rotations_per_op", [0.0])
            mems = metrics.get("bookkeeping_bytes", [0.0])
            quals = metrics.get(quality_metric_key, [0.0])

            avg_cmp = sum(cmps) / len(cmps) if cmps else 0.0
            avg_ptr = sum(ptrs) / len(ptrs) if ptrs else 0.0
            avg_rot = sum(rots) / len(rots) if rots else 0.0
            avg_mem = sum(mems) / len(mems) if mems else 0.0
            avg_qual = sum(quals) / len(quals) if quals else 0.0

            # Combined cost = comparisons + pointer visits + rotations
            total_cost = avg_cmp + avg_ptr + avg_rot
            points.append((total_cost, avg_qual, impl, avg_mem))

        if not points:
            continue

        frontier = compute_pareto_frontier(points)
        frontier_impls = {p[2] for p in frontier}

        print(f"\n[{comp.upper()} - {wkl}]")
        print(f"  Implementations evaluated: {len(points)}")
        for x, y, name, mem in sorted(points, key=lambda p: p[0]):
            is_p = " *PARETO*" if name in frontier_impls else ""
            print(f"  - {name:<22}: Cost={x:8.2f} ops/call, Quality({quality_metric_key})={y:8.2f}, Mem={mem:8.0f} B{is_p}")

        if plt is not None:
            fig, ax = plt.subplots(figsize=(8, 5))
            fig.patch.set_facecolor('#EEF0F2')
            ax.set_facecolor('#FFFFFF')

            # Scatter points
            for x, y, name, mem in points:
                c = colors.get(name, "#475569")
                size = max(50.0, min(300.0, mem / 10.0 + 50.0))
                ax.scatter(x, y, s=size, color=c, alpha=0.85, edgecolors='#1F2933', linewidth=1.2, zorder=4)
                ax.annotate(f"{name}\n({mem:.0f}B)", (x, y), textcoords="offset points",
                            xytext=(0, 10), ha='center', fontsize=8, color='#1F2933', weight='bold')

            # Plot Pareto Frontier line
            fx = [p[0] for p in frontier]
            fy = [p[1] for p in frontier]
            if len(fx) > 1:
                ax.plot(fx, fy, '--', color='#D1495B', linewidth=2.0, label='Pareto Frontier', zorder=3)

            ax.set_xlabel(f"Total OpCount Cost per Op (Cmp + Pointer Visits + Swaps)", fontsize=10, weight='bold', color='#1F2933')
            ax.set_ylabel(f"Quality Metric: {quality_metric_key} (Lower is Better)", fontsize=10, weight='bold', color='#1F2933')
            ax.set_title(f"Pareto Trade-off: {comp.capitalize()} ({wkl})", fontsize=12, weight='bold', color='#1F2933')
            ax.grid(True, linestyle=':', alpha=0.6, color='#CBD5E1')
            ax.legend(frameon=True, facecolor='#FFFFFF', edgecolor='#CBD5E1')

            plt.tight_layout()
            out_img = f"results/pareto_{comp}_{wkl}.png"
            plt.savefig(out_img, dpi=150)
            plt.close(fig)
            generated_plots.append(out_img)

    if op_data:
        print("\n----------------------------------------------------------")
        print("Hardware-Independent OpCount Breakdown by Operation:")
        print(f"{'Component':<12} | {'Implementation':<22} | {'Operation':<12} | {'Cmp/Op':<8} | {'Ptr/Op':<8} | {'Rot/Op':<8}")
        print("-" * 78)
        for (comp, impl, op), m in sorted(op_data.items()):
            c_val = sum(m.get("cmp_per_op", [0.0])) / len(m.get("cmp_per_op", [1.0])) if m.get("cmp_per_op") else 0.0
            p_val = sum(m.get("ptr_visits_per_op", [0.0])) / len(m.get("ptr_visits_per_op", [1.0])) if m.get("ptr_visits_per_op") else 0.0
            r_val = sum(m.get("rotations_per_op", [0.0])) / len(m.get("rotations_per_op", [1.0])) if m.get("rotations_per_op") else 0.0
            print(f"{comp:<12} | {impl:<22} | {op:<12} | {c_val:8.2f} | {p_val:8.2f} | {r_val:8.2f}")

    print("\n==========================================================")
    if generated_plots:
        print(f"SUCCESS: Generated {len(generated_plots)} Pareto trade-off charts in results/:")
        for p in generated_plots:
            print(f"  - {p}")
    else:
        print("Analysis completed successfully.")
    print("==========================================================")

if __name__ == "__main__":
    main()
