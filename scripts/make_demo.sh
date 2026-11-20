#!/usr/bin/env bash
set -euo pipefail

# Determine repository root
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
cd "${REPO_ROOT}"

echo "=========================================================="
echo "os-ds-lab: Make Standalone Web Demo Bundle"
echo "Root: ${REPO_ROOT}"
echo "=========================================================="

# 1. Build targets
echo "[1/4] Building project targets..."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j 4

# 2. Generate demo execution traces
echo "[2/4] Generating demo traces into web/traces/..."
mkdir -p web/traces
./build/os_cli --trace-all web/traces/

# 3. Ensure benchmark CSV results exist
echo "[3/4] Checking benchmark CSV results..."
mkdir -p results
if [ ! -f results/paging.csv ] || [ ! -f results/scheduler.csv ] || [ ! -f results/allocator.csv ] || [ ! -f results/deadlock.csv ]; then
    echo "Benchmark CSVs missing. Running benchmark suite..."
    ./build/os_bench --component all --trials 3 --seed 1337 --out results/
else
    echo "Found existing benchmark CSVs in results/."
fi

# 4. Package demo bundle
echo "[4/4] Packaging web/demo_bundle.js..."
python3 -c "
import glob, json, os

traces = {}
for p in sorted(glob.glob('web/traces/*.json')):
    fname = os.path.basename(p)
    with open(p, 'r', encoding='utf-8') as f:
        traces[fname] = json.load(f)

csvs = {}
for p in sorted(glob.glob('results/*.csv')):
    fname = os.path.basename(p)
    with open(p, 'r', encoding='utf-8') as f:
        csvs[fname] = f.read()

bundle = {'traces': traces, 'csvs': csvs}
with open('web/demo_bundle.js', 'w', encoding='utf-8') as f:
    f.write('// Auto-generated demo bundle by scripts/make_demo.sh\n')
    f.write('window.DEMO_BUNDLE = ')
    json.dump(bundle, f, indent=2)
    f.write(';\n')

print(f'Successfully bundled {len(traces)} traces and {len(csvs)} benchmark CSVs into web/demo_bundle.js')
"

echo "=========================================================="
echo "Demo bundle ready! You can now double-click or open web/index.html directly:"
echo "  open web/index.html"
echo "=========================================================="
