#!/usr/bin/env python3
import os
import sys
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

def main():
    csv_file = sys.argv[1] if len(sys.argv) > 1 else "results/deadlock.csv"
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "results/plots"
    os.makedirs(out_dir, exist_ok=True)

    if not os.path.exists(csv_file):
        print(f"Error: {csv_file} not found.")
        sys.exit(1)

    df = pd.read_csv(csv_file)
    rand_df = df[df["workload"] == "random_graph"].copy()

    # Extract nodes and density from param "nodes=X_density=Y"
    rand_df["nodes"] = rand_df["param"].str.extract(r'nodes=(\d+)').astype(int)
    rand_df["density"] = rand_df["param"].str.extract(r'density=([0-9.]+)').astype(float)

    densities = sorted(rand_df["density"].unique())

    # Figure 1: Detection Time by Density
    fig, axes = plt.subplots(1, len(densities), figsize=(16, 5), sharey=True)
    if len(densities) == 1:
        axes = [axes]

    colors = {
        "AdjListDetector": "#2980b9",
        "AdjMatrixDetector": "#d35400"
    }

    for idx, d in enumerate(densities):
        ax = axes[idx]
        d_df = rand_df[(rand_df["density"] == d) & (rand_df["metric"] == "detect_ns")]

        for impl in sorted(d_df["implementation"].unique()):
            sub = d_df[d_df["implementation"] == impl]
            grouped = sub.groupby("nodes")["value"].agg(["mean", "std"]).reset_index()
            grouped["std"] = grouped["std"].fillna(0)

            ax.errorbar(
                grouped["nodes"],
                grouped["mean"],
                yerr=grouped["std"],
                label=impl,
                marker='o',
                linewidth=2,
                capsize=3,
                color=colors.get(impl, None)
            )

        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_title(f"Edge Density = {d}", fontsize=11, fontweight='bold')
        ax.set_xlabel("Graph Node Count (V)", fontsize=10)
        if idx == 0:
            ax.set_ylabel("Detection Latency (ns, log scale)", fontsize=10)
        ax.grid(True, which="both", linestyle="--", alpha=0.5)
        ax.legend(loc="best", fontsize=9)

    plt.suptitle("Deadlock Detection Latency: Adjacency List vs Adjacency Matrix", fontsize=14, fontweight='bold')
    plt.tight_layout()
    out_time_path = os.path.join(out_dir, "deadlock_time_by_density.png")
    plt.savefig(out_time_path, dpi=150)
    plt.close()
    print(f"Saved: {out_time_path}")

    # Figure 2: Memory Footprint (List O(V + E) vs Matrix O(V^2))
    fig2, axes2 = plt.subplots(1, len(densities), figsize=(16, 5), sharey=True)
    if len(densities) == 1:
        axes2 = [axes2]

    for idx, d in enumerate(densities):
        ax = axes2[idx]
        d_df = rand_df[(rand_df["density"] == d) & (rand_df["metric"] == "memory_bytes")]

        for impl in sorted(d_df["implementation"].unique()):
            sub = d_df[d_df["implementation"] == impl]
            grouped = sub.groupby("nodes")["value"].agg(["mean", "std"]).reset_index()
            grouped["std"] = grouped["std"].fillna(0)

            ax.plot(
                grouped["nodes"],
                grouped["mean"] / 1024.0, # KiB
                label=impl,
                marker='s',
                linewidth=2,
                color=colors.get(impl, None)
            )

        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_title(f"Memory Footprint (Density = {d})", fontsize=11, fontweight='bold')
        ax.set_xlabel("Graph Node Count (V)", fontsize=10)
        if idx == 0:
            ax.set_ylabel("Memory (KiB, log scale)", fontsize=10)
        ax.grid(True, which="both", linestyle="--", alpha=0.5)
        ax.legend(loc="best", fontsize=9)

    plt.suptitle("Deadlock Detector Memory Footprint: O(V + E) vs O(V^2)", fontsize=14, fontweight='bold')
    plt.tight_layout()
    out_mem_path = os.path.join(out_dir, "deadlock_memory_by_density.png")
    plt.savefig(out_mem_path, dpi=150)
    plt.close()
    print(f"Saved: {out_mem_path}")

if __name__ == "__main__":
    main()
