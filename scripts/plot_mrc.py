#!/usr/bin/env python3
"""
scripts/plot_mrc.py

Overlays Mattson LRU Miss-Ratio / Hit-Ratio Curves with measured
FIFO, LRU, Clock, and Optimal hit ratios per frame count across all four paging workloads.
"""

import sys
import os
import csv
from collections import defaultdict

def parse_csv(filepath):
    if not os.path.exists(filepath):
        return []
    records = []
    with open(filepath, 'r', newline='') as f:
        reader = csv.DictReader(f)
        for row in reader:
            records.append(row)
    return records

def extract_frames(param_str):
    # e.g. "frames=16"
    if "frames=" in param_str:
        return int(param_str.split("frames=")[1])
    return None

def main():
    mrc_csv_path = sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith("--") else "results/mrc.csv"
    paging_csv_path = sys.argv[2] if len(sys.argv) > 2 and not sys.argv[2].startswith("--") else "results/paging.csv"
    out_dir = "results"

    print("==========================================================")
    print("os-ds-lab: Miss-Ratio Curve (MRC) & Policy Overlay Plotter")
    print(f"MRC Source    : {mrc_csv_path}")
    print(f"Paging Source : {paging_csv_path}")
    print("==========================================================")

    mrc_rows = parse_csv(mrc_csv_path)
    paging_rows = parse_csv(paging_csv_path)

    if not mrc_rows and not paging_rows:
        print("Error: No data found in specified CSV paths. Run os_bench first.")
        sys.exit(1)

    # 1. Aggregate MRC data: workload -> frame -> list of hit_ratio
    mrc_data = defaultdict(lambda: defaultdict(list))
    for r in mrc_rows:
        if r.get("metric") == "hit_ratio":
            w = r.get("workload")
            f = extract_frames(r.get("param", ""))
            if f is not None:
                val = float(r.get("value", 0.0))
                mrc_data[w][f].append(val)

    # 2. Aggregate measured policies: workload -> impl -> frame -> list of hit_ratio
    paging_data = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
    for r in paging_rows:
        if r.get("metric") == "hit_ratio":
            w = r.get("workload")
            impl = r.get("implementation")
            f = extract_frames(r.get("param", ""))
            if f is not None:
                val = float(r.get("value", 0.0))
                paging_data[w][impl][f].append(val)

    workloads = sorted(list(set(list(mrc_data.keys()) + list(paging_data.keys()))))
    if not workloads:
        workloads = ["uniform_random", "locality_heavy", "sequential_loops", "working_set_shift"]

    # Textual comparison tables
    for w in workloads:
        print(f"\n[WORKLOAD: {w}]")
        print(f"{'Frames':<8} | {'MattsonLRU':<12} | {'FIFO':<10} | {'LRU':<10} | {'Clock':<10} | {'Optimal':<10}")
        print("-" * 74)

        common_frames = [3, 4, 8, 16, 32, 64]
        for f in common_frames:
            mrc_vals = mrc_data[w].get(f, [])
            mrc_avg = sum(mrc_vals) / len(mrc_vals) if mrc_vals else 0.0

            fifo_vals = paging_data[w]["FIFO"].get(f, [])
            fifo_avg = sum(fifo_vals) / len(fifo_vals) if fifo_vals else 0.0

            lru_vals = paging_data[w]["LRU"].get(f, [])
            lru_avg = sum(lru_vals) / len(lru_vals) if lru_vals else 0.0

            clock_vals = paging_data[w]["Clock"].get(f, [])
            clock_avg = sum(clock_vals) / len(clock_vals) if clock_vals else 0.0

            opt_vals = paging_data[w]["Optimal"].get(f, [])
            opt_avg = sum(opt_vals) / len(opt_vals) if opt_vals else 0.0

            print(f"{f:<8} | {mrc_avg:<12.4f} | {fifo_avg:<10.4f} | {lru_avg:<10.4f} | {clock_avg:<10.4f} | {opt_avg:<10.4f}")

    # Generate matplotlib plot if available
    try:
        import matplotlib
        matplotlib.use('Agg')
        import matplotlib.pyplot as plt

        os.makedirs(out_dir, exist_ok=True)
        fig, axes = plt.subplots(2, 2, figsize=(14, 10))
        axes = axes.flatten()

        colors = {
            "MattsonLRU": "#2B6CB0",
            "FIFO": "#D69E2E",
            "LRU": "#319795",
            "Clock": "#805AD5",
            "Optimal": "#38A169"
        }

        for idx, w in enumerate(workloads[:4]):
            ax = axes[idx]
            ax.set_title(f"Paging MRC & Policy Overlay: {w}", fontsize=12, fontweight="bold")
            ax.set_xlabel("Frame Count", fontsize=10)
            ax.set_ylabel("Hit Ratio", fontsize=10)
            ax.set_ylim(-0.02, 1.02)
            ax.grid(True, linestyle="--", alpha=0.5)

            # Continuous Mattson curve
            if w in mrc_data:
                f_keys = sorted(mrc_data[w].keys())
                hr_vals = [sum(mrc_data[w][f]) / len(mrc_data[w][f]) for f in f_keys]
                ax.plot(f_keys, hr_vals, label="Mattson LRU (MRC)", color=colors["MattsonLRU"], linewidth=2.5, linestyle="-")

            # Discrete policy markers
            for impl in ["Optimal", "LRU", "Clock", "FIFO"]:
                if impl in paging_data[w]:
                    f_keys = sorted(paging_data[w][impl].keys())
                    hr_vals = [sum(paging_data[w][impl][f]) / len(paging_data[w][impl][f]) for f in f_keys]
                    marker = "o" if impl == "LRU" else ("s" if impl == "FIFO" else ("^" if impl == "Clock" else "*"))
                    ax.plot(f_keys, hr_vals, label=f"Measured {impl}", color=colors.get(impl, "#718096"),
                            marker=marker, markersize=6, linestyle="--" if impl != "Optimal" else "-.", alpha=0.85)

            ax.legend(loc="lower right", fontsize=8)

        plt.tight_layout()
        out_png = os.path.join(out_dir, "mrc_overlay.png")
        plt.savefig(out_png, dpi=150)
        print(f"\nSaved graphical overlay plot -> {out_png}")

    except ImportError:
        print("\nNote: matplotlib not installed; printed tabular hit-ratio comparisons above.")

    print("\n==========================================================")
    print("Miss-Ratio Curve analysis completed successfully.")
    print("==========================================================")

if __name__ == "__main__":
    main()
