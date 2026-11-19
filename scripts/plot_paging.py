#!/usr/bin/env python3
import os
import sys
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

def main():
    csv_file = sys.argv[1] if len(sys.argv) > 1 else "results/paging.csv"
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "results/plots"
    os.makedirs(out_dir, exist_ok=True)

    if not os.path.exists(csv_file):
        print(f"Error: {csv_file} not found.")
        sys.exit(1)

    df = pd.read_csv(csv_file)
    df_faults = df[df["metric"] == "page_faults"].copy()
    df_faults["frames"] = df_faults["param"].str.extract(r'frames=(\d+)').astype(int)

    workloads = df_faults["workload"].unique()
    policies = sorted(df_faults["implementation"].unique())

    colors = {
        "FIFO": "#e74c3c",
        "LRU": "#2980b9",
        "Clock": "#27ae60",
        "Optimal": "#8e44ad"
    }

    # Generate one plot per workload
    for w in workloads:
        w_df = df_faults[df_faults["workload"] == w]
        plt.figure(figsize=(8, 5))

        for pol in policies:
            pol_df = w_df[w_df["implementation"] == pol]
            if pol_df.empty:
                continue

            grouped = pol_df.groupby("frames")["value"].agg(["mean", "std"]).reset_index()
            # If std is NaN (1 trial), fill with 0
            grouped["std"] = grouped["std"].fillna(0)

            plt.errorbar(
                grouped["frames"],
                grouped["mean"],
                yerr=grouped["std"],
                label=pol,
                marker='o',
                linewidth=2,
                capsize=4,
                color=colors.get(pol, None)
            )

        plt.title(f"Page Replacement Faults vs Frames\n(Workload: {w})", fontsize=13, fontweight='bold')
        plt.xlabel("Allocated Frame Count (Capacity)", fontsize=11)
        plt.ylabel("Total Page Faults (100k Accesses)", fontsize=11)
        plt.grid(True, linestyle="--", alpha=0.6)
        plt.legend(title="Algorithm", loc="best")
        plt.tight_layout()

        out_path = os.path.join(out_dir, f"paging_{w}.png")
        plt.savefig(out_path, dpi=150)
        plt.close()
        print(f"Saved: {out_path}")

    # Generate a unified 2x2 grid overview figure
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    axes = axes.flatten()

    for idx, w in enumerate(workloads):
        ax = axes[idx]
        w_df = df_faults[df_faults["workload"] == w]

        for pol in policies:
            pol_df = w_df[w_df["implementation"] == pol]
            if pol_df.empty:
                continue
            grouped = pol_df.groupby("frames")["value"].agg(["mean", "std"]).reset_index()
            grouped["std"] = grouped["std"].fillna(0)
            ax.errorbar(
                grouped["frames"],
                grouped["mean"],
                yerr=grouped["std"],
                label=pol,
                marker='o',
                linewidth=1.8,
                capsize=3,
                color=colors.get(pol, None)
            )

        ax.set_title(f"Workload: {w}", fontsize=11, fontweight='bold')
        ax.set_xlabel("Frames", fontsize=10)
        ax.set_ylabel("Page Faults", fontsize=10)
        ax.grid(True, linestyle="--", alpha=0.6)
        ax.legend(loc="best", fontsize=9)

    plt.suptitle("Comparative Evaluation of Page Replacement Algorithms", fontsize=15, fontweight='bold')
    plt.tight_layout()
    overview_path = os.path.join(out_dir, "paging_all_workloads.png")
    plt.savefig(overview_path, dpi=150)
    plt.close()
    print(f"Saved: {overview_path}")

if __name__ == "__main__":
    main()
