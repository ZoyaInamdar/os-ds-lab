#!/usr/bin/env python3
import os
import sys
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

def main():
    csv_file = sys.argv[1] if len(sys.argv) > 1 else "results/allocator.csv"
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "results/plots"
    os.makedirs(out_dir, exist_ok=True)

    if not os.path.exists(csv_file):
        print(f"Error: {csv_file} not found.")
        sys.exit(1)

    df = pd.read_csv(csv_file)
    df["requests"] = df["param"].str.extract(r'requests=(\d+)').astype(int)

    # 1. External fragmentation comparison across strategies
    fig, axes = plt.subplots(1, 3, figsize=(18, 5))

    # Subplot 1: External fragmentation vs request count
    ax1 = axes[0]
    frag_df = df[df["metric"] == "external_fragmentation"]
    for impl in sorted(frag_df["implementation"].unique()):
        sub = frag_df[frag_df["implementation"] == impl]
        grouped = sub.groupby("requests")["value"].agg(["mean", "std"]).reset_index()
        grouped["std"] = grouped["std"].fillna(0)
        ax1.errorbar(
            grouped["requests"],
            grouped["mean"],
            yerr=grouped["std"],
            label=impl,
            marker='o',
            capsize=3,
            linewidth=1.8
        )
    ax1.set_xscale("log")
    ax1.set_title("External Fragmentation vs Requests", fontsize=11, fontweight='bold')
    ax1.set_xlabel("Request Count (Log Scale)", fontsize=10)
    ax1.set_ylabel("External Fragmentation (1 - largest/free)", fontsize=10)
    ax1.grid(True, linestyle="--", alpha=0.5)
    ax1.legend(loc="best", fontsize=8)

    # Subplot 2: Allocation & Free latency per strategy
    ax2 = axes[1]
    time_alloc_df = df[df["metric"] == "ns_per_alloc"]
    time_free_df = df[df["metric"] == "ns_per_free"]

    alloc_summary = time_alloc_df.groupby("implementation")["value"].mean()
    free_summary = time_free_df.groupby("implementation")["value"].mean()

    strategies = sorted(alloc_summary.index)
    x = range(len(strategies))
    width = 0.35

    ax2.bar([p - width/2 for p in x], [alloc_summary[s] for s in strategies], width, label="Allocate (ns/op)", color="#3498db")
    ax2.bar([p + width/2 for p in x], [free_summary[s] for s in strategies], width, label="Free (ns/op)", color="#2ecc71")

    ax2.set_xticks(list(x))
    ax2.set_xticklabels(strategies, rotation=35, ha='right', fontsize=9)
    ax2.set_title("Mean Operation Latency per Allocator", fontsize=11, fontweight='bold')
    ax2.set_ylabel("Latency (ns)", fontsize=10)
    ax2.grid(True, linestyle="--", alpha=0.5, axis='y')
    ax2.legend(loc="best", fontsize=9)

    # Subplot 3: Internal waste comparison
    ax3 = axes[2]
    waste_df = df[df["metric"] == "internal_waste"]
    waste_summary = waste_df.groupby("implementation")["value"].mean() / 1024.0 # KiB

    ax3.bar(strategies, [waste_summary.get(s, 0.0) for s in strategies], color="#e67e22", width=0.5)
    ax3.set_xticks(list(x))
    ax3.set_xticklabels(strategies, rotation=35, ha='right', fontsize=9)
    ax3.set_title("Mean Internal Waste (KiB)", fontsize=11, fontweight='bold')
    ax3.set_ylabel("Internal Waste (KiB)", fontsize=10)
    ax3.grid(True, linestyle="--", alpha=0.5, axis='y')

    plt.suptitle("Memory Allocator Performance, Fragmentation & Overhead", fontsize=14, fontweight='bold')
    plt.tight_layout()

    out_path = os.path.join(out_dir, "allocator_comparison.png")
    plt.savefig(out_path, dpi=150)
    plt.close()
    print(f"Saved: {out_path}")

if __name__ == "__main__":
    main()
