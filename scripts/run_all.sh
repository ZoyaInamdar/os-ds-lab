#!/usr/bin/env bash
set -euo pipefail

# Determine repository root
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

echo "=========================================================="
echo "os-ds-lab: Full Automated Benchmark & Visualization Pipeline"
echo "Root: ${REPO_ROOT}"
echo "=========================================================="

# 1. Build in Release
echo "[1/4] Building targets in Release mode (OS_COUNT_OPS=OFF)..."
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOS_COUNT_OPS=OFF
cmake --build build -j 4

# 2. Run unit tests
echo "[2/4] Running test suite to ensure green baseline..."
./build/os_tests

# 3. Run benchmarks
echo "[3/4] Running complete benchmark harness across all components..."
mkdir -p results/plots
./build/os_bench --component all --trials 3 --seed 1337 --out results/

# Opcounts benchmark with OS_COUNT_OPS=ON in separate build directory
echo "Building targets with OS_COUNT_OPS=ON in build_opcount/ for opcounts.csv..."
cmake -B build_opcount -DCMAKE_BUILD_TYPE=Release -DOS_COUNT_OPS=ON
cmake --build build_opcount -j 4
./build_opcount/os_bench --opcounts --trials 2 --out results/

# 4. Detect Python with pandas & matplotlib
echo "[4/4] Generating publication-grade visualization plots..."
PY_BIN=""
for candidate in "/usr/local/bin/python3" "/opt/homebrew/bin/python3" "python3"; do
    if command -v "${candidate}" &>/dev/null; then
        if "${candidate}" -c "import pandas, matplotlib" &>/dev/null; then
            PY_BIN="${candidate}"
            break
        fi
    fi
done

if [ -z "${PY_BIN}" ]; then
    echo "Warning: Python 3 with pandas and matplotlib not found. Attempting default python3..."
    PY_BIN="python3"
fi

echo "Using Python binary: ${PY_BIN}"
"${PY_BIN}" scripts/plot_paging.py results/paging.csv results/plots
"${PY_BIN}" scripts/plot_scheduler.py results/scheduler.csv results/plots
"${PY_BIN}" scripts/plot_allocator.py results/allocator.csv results/plots
"${PY_BIN}" scripts/plot_deadlock.py results/deadlock.csv results/plots
if [ -f results/mrc.csv ]; then
    "${PY_BIN}" scripts/plot_mrc.py results/mrc.csv results/paging.csv results/plots || true
fi
if [ -f results/opcounts.csv ]; then
    "${PY_BIN}" scripts/plot_pareto.py results/opcounts.csv results/plots || true
fi

echo "=========================================================="
echo "Pipeline completed successfully!"
echo "Benchmark CSVs generated in: ${REPO_ROOT}/results/"
echo "Plots generated in:          ${REPO_ROOT}/results/plots/"
ls -lh results/*.csv
ls -lh results/plots/*.png
echo "=========================================================="
