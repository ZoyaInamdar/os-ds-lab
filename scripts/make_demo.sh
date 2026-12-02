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
echo "[1/4] Building project targets (OS_COUNT_OPS=OFF)..."
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOS_COUNT_OPS=OFF
cmake --build build -j 4

# 2. Generate demo execution traces
echo "[2/4] Generating demo traces into web/traces/..."
mkdir -p web/traces
./build/os_cli --trace-all web/traces/
./build/os_cli --adversary paging fifo lru 20 5 3 300 42 --out web/traces/paging_adversarial_fifo.json --out-b web/traces/paging_adversarial_lru.json
./build/os_cli --adversary paging fifo belady 12 5 3 500 32 --out web/traces/paging_belady_fifo_f4.json --out-b web/traces/paging_belady_fifo_f3.json
./build/os_cli --adversary allocator freelist_firstfit freelist_bestfit 20 200 42 --total-mem 1024 --out web/traces/allocator_adversarial_firstfit.json --out-b web/traces/allocator_adversarial_bestfit.json
./build/os_cli --adversary scheduler heap round_robin 8 200 42 --out web/traces/scheduler_adversarial_sjf.json --out-b web/traces/scheduler_adversarial_rr.json

# 3. Ensure benchmark CSV results exist
echo "[3/4] Checking benchmark CSV results..."
mkdir -p results
if [ ! -f results/paging.csv ] || [ ! -f results/scheduler.csv ] || [ ! -f results/allocator.csv ] || [ ! -f results/deadlock.csv ]; then
    echo "Benchmark CSVs missing. Running benchmark suite..."
    ./build/os_bench --component all --trials 3 --seed 1337 --out results/
else
    echo "Found existing benchmark CSVs in results/."
fi
if [ ! -f results/opcounts.csv ]; then
    echo "Opcounts CSV missing. Running opcounts benchmark with OS_COUNT_OPS=ON..."
    cmake -B build_opcount -DCMAKE_BUILD_TYPE=Release -DOS_COUNT_OPS=ON
    cmake --build build_opcount -j 4
    ./build_opcount/os_bench --opcounts --trials 2 --out results/
fi
if [ ! -f results/mrc.csv ]; then
    echo "MRC CSV missing. Running paging benchmark for MRC..."
    ./build/os_bench --component paging --trials 2 --out results/
fi

# 4. Package demo bundle
echo "[4/4] Packaging web/demo_bundle.js..."
python3 -c "
import base64, glob, json, os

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

fonts = {}
for p in sorted(glob.glob('web/fonts/*.*')):
    if p.endswith('.woff2') or p.endswith('.ttf'):
        fname = os.path.basename(p)
        with open(p, 'rb') as f:
            fonts[fname] = base64.b64encode(f.read()).decode('ascii')

bundle = {'traces': traces, 'csvs': csvs, 'fonts': fonts}
with open('web/demo_bundle.js', 'w', encoding='utf-8') as f:
    f.write('// Auto-generated demo bundle by scripts/make_demo.sh\n')
    f.write('window.DEMO_BUNDLE = ')
    json.dump(bundle, f, indent=2)
    f.write(';\n')

print(f'Successfully bundled {len(traces)} traces, {len(csvs)} benchmark CSVs, and {len(fonts)} embedded fonts into web/demo_bundle.js')
"

echo "=========================================================="
echo "Demo bundle ready! You can now double-click or open web/index.html directly:"
echo "  open web/index.html"
echo "=========================================================="
