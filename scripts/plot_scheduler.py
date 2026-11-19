#!/usr/bin/env python3
import os
import sys
import pandas as pd
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

def main():
    csv_file = sys.argv[1] if len(sys.argv) > 1 else "results/scheduler.csv"
    out_dir = sys.argv[2] if len(sys.argv) > 2 else "results/plots"
    os.makedirs(out_dir, exist_ok=True)

    if not os.path.exists(csv_file):
        print(f"Error: {csv_file} not found.")
        sys.exit(1)

    df = pd.read_csv(csv_file)
    df["processes"] = df["param"].str.extract(r'processes=(\d+)').astype(int)

    op_metrics = ["ns_per_add", "ns_per_pick", "ns_per_remove"]
    pretty_names = {
        "ns_per_add": "Enqueue / Add Latency (ns/op)",
        "ns_per_pick": "Pick Next / Pop Min Latency (ns/op)",
        "ns_per_remove": "Arbitrary Remove(PID) Latency (ns/op)"
    }

    colors = {
        "HeapScheduler": "#e67e22",
        "SortedListScheduler": "#c0392b",
        "AvlScheduler": "#2980b9"
    }

    fig, axes = plt.subplots(1, 3, figsize=(16, 5))

    for idx, metric in enumerate(op_metrics):
        ax = axes[idx]
        m_df = df[df["metric"] == metric]

        for impl in sorted(m_df["implementation"].unique()):
            impl_df = m_df[m_df["implementation"] == impl]
            grouped = impl_df.groupby("processes")["value"].agg(["mean", "std"]).reset_index()
            grouped["std"] = grouped["std"].fillna(0)

            ax.errorbar(
                grouped["processes"],
                grouped["mean"],
                yerr=grouped["std"],
                label=impl,
                marker='s',
                linewidth=2,
                capsize=4,
                color=colors.get(impl, None)
            )

        ax.set_xscale("log")
        ax.set_yscale("log")
        ax.set_title(pretty_names[metric], fontsize=11, fontweight='bold')
        ax.set_xlabel("Process Count (N)", fontsize=10)
        ax.set_ylabel("Latency (ns, log scale)", fontsize=10)
        ax.grid(True, which="both", linestyle="--", alpha=0.5)
        ax.legend(loc="best", fontsize=9)

    plt.suptitle("Scheduler Ready Queue Data Structure Scaling Comparison", fontsize=14, fontweight='bold')
    plt.tight_layout()
    out_path = os.path.join(out_dir, "scheduler_scaling.png")
    plt.savefig(out_path, dpi=150)
    plt.close()
    print(f"Saved: {out_path}")

    # Also plot scheduling simulation turnaround time and context switches
    fig2, axes2 = plt.subplots(1, 2, figsize=(12, 5))

    for idx, metric in enumerate(["avg_turnaround", "context_switches"]):
        ax = axes2[idx]
        m_df = df[df["metric"] == metric]

        for impl in sorted(m_df["implementation"].unique()):
            impl_df = m_df[m_df["implementation"] == impl]
            grouped = impl_df.groupby("processes")["value"].agg(["mean", "std"]).reset_index()
            grouped["std"] = grouped["std"].fillna(0)

            ax.plot(
                grouped["processes"],
                grouped["mean"],
                label=impl,
                marker='o',
                linewidth=2,
                color=colors.get(impl, None)
            )

        ax.set_xscale("log")
        ax.set_title(f"Simulation Outcome: {metric}", fontsize=11, fontweight='bold')
        ax.set_xlabel("Process Count (N)", fontsize=10)
        ax.set_ylabel(metric, fontsize=10)
        ax.grid(True, linestyle="--", alpha=0.5)
        ax.legend(loc="best", fontsize=9)

    plt.suptitle("Scheduler Simulation Parity Across Implementations", fontsize=13, fontweight='bold')
    plt.tight_layout()
    out_path2 = os.path.join(out_dir, "scheduler_metrics.png")
    plt.savefig(out_path2, dpi=150)
    plt.close()
    print(f"Saved: {out_path2}")

if __name__ == "__main__":
    main()
