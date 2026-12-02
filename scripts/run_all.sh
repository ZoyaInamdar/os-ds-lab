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
mkdir -p results
./build/os_bench --component all --trials 3 --seed 1337 --out results/

# Opcounts benchmark with OS_COUNT_OPS=ON in separate build directory
echo "Building targets with OS_COUNT_OPS=ON in build_opcount/ for opcounts.csv..."
cmake -B build_opcount -DCMAKE_BUILD_TYPE=Release -DOS_COUNT_OPS=ON
cmake --build build_opcount -j 4
./build_opcount/os_bench --opcounts --trials 2 --out results/

# 4. Update & validate standalone web bundle (pure C++)
echo "[4/4] Packaging web/demo_bundle.js and running C++ validator..."
./scripts/make_demo.sh

echo "=========================================================="
echo "Pipeline completed successfully!"
echo "Benchmark CSVs generated in: ${REPO_ROOT}/results/"
echo "Interactive charts ready in: ${REPO_ROOT}/web/extras.html"
ls -lh results/*.csv
echo "=========================================================="
