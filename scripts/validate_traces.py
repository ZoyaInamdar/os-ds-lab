#!/usr/bin/env python3
"""
scripts/validate_traces.py
Node-free trace sanity check and schema validation.
Validates all JSON execution traces in web/traces/ (and demo_bundle.js) against
the exact OS trace schemas specified for Phase 10a.
"""

import sys
import os
import glob
import json
import re

def validate_paging_trace(data, filename):
    assert "summary" in data, f"{filename}: missing 'summary'"
    s = data["summary"]
    for k in ["total_accesses", "hits", "faults", "hit_ratio", "capacity"]:
        assert k in s, f"{filename}: summary missing '{k}'"
    
    assert "steps" in data, f"{filename}: missing 'steps'"
    assert isinstance(data["steps"], list), f"{filename}: 'steps' must be a list"
    assert len(data["steps"]) > 0, f"{filename}: 'steps' list is empty"
    
    for i, step in enumerate(data["steps"]):
        assert "step" in step and isinstance(step["step"], int), f"{filename} step {i}: invalid 'step'"
        assert "page" in step and isinstance(step["page"], int), f"{filename} step {i}: invalid 'page'"
        assert "hit" in step and isinstance(step["hit"], bool), f"{filename} step {i}: invalid 'hit'"
        assert "frames" in step and isinstance(step["frames"], list), f"{filename} step {i}: invalid 'frames'"
        assert "evicted" in step, f"{filename} step {i}: missing 'evicted'"
        if step["evicted"] is not None:
            assert isinstance(step["evicted"], int), f"{filename} step {i}: 'evicted' must be int or null"

def validate_scheduler_trace(data, filename):
    assert "summary" in data, f"{filename}: missing 'summary'"
    s = data["summary"]
    for k in ["avg_waiting_time", "avg_turnaround_time", "avg_response_time", "context_switches", "total_simulated_time"]:
        assert k in s, f"{filename}: summary missing '{k}'"
    
    assert "ticks" in data, f"{filename}: missing 'ticks'"
    assert isinstance(data["ticks"], list), f"{filename}: 'ticks' must be a list"
    assert len(data["ticks"]) > 0, f"{filename}: 'ticks' list is empty"
    
    for i, tick in enumerate(data["ticks"]):
        assert "tick" in tick and isinstance(tick["tick"], int), f"{filename} tick {i}: invalid 'tick'"
        assert "running_pid" in tick, f"{filename} tick {i}: missing 'running_pid'"
        if tick["running_pid"] is not None:
            assert isinstance(tick["running_pid"], int), f"{filename} tick {i}: 'running_pid' must be int or null"
        assert "ready_queue" in tick and isinstance(tick["ready_queue"], list), f"{filename} tick {i}: invalid 'ready_queue'"
        assert "event" in tick and isinstance(tick["event"], str), f"{filename} tick {i}: invalid 'event'"
        assert "finished" in tick and isinstance(tick["finished"], list), f"{filename} tick {i}: invalid 'finished'"
        
    assert "processes" in data, f"{filename}: missing 'processes' table"
    assert isinstance(data["processes"], list), f"{filename}: 'processes' must be a list"
    for j, p in enumerate(data["processes"]):
        for k in ["pid", "arrival", "burst", "start", "finish", "waiting", "turnaround"]:
            assert k in p and isinstance(p[k], int), f"{filename} proc {j}: invalid or missing '{k}'"

def validate_allocator_trace(data, filename):
    assert "summary" in data, f"{filename}: missing 'summary'"
    s = data["summary"]
    for k in ["total", "used", "free_total", "internal_waste", "external_fragmentation"]:
        assert k in s, f"{filename}: summary missing '{k}'"
        
    assert "steps" in data, f"{filename}: missing 'steps'"
    assert isinstance(data["steps"], list), f"{filename}: 'steps' must be a list"
    assert len(data["steps"]) > 0, f"{filename}: 'steps' list is empty"
    
    for i, step in enumerate(data["steps"]):
        assert "step" in step and isinstance(step["step"], int), f"{filename} step {i}: invalid 'step'"
        assert "op" in step and step["op"] in ["alloc", "free"], f"{filename} step {i}: invalid 'op' (must be 'alloc' or 'free')"
        assert "requested_size" in step and isinstance(step["requested_size"], int), f"{filename} step {i}: invalid 'requested_size'"
        assert "offset" in step and isinstance(step["offset"], int), f"{filename} step {i}: invalid 'offset'"
        assert "success" in step and isinstance(step["success"], bool), f"{filename} step {i}: invalid 'success'"
        assert "blocks" in step and isinstance(step["blocks"], list), f"{filename} step {i}: invalid 'blocks'"
        for b in step["blocks"]:
            assert "offset" in b and isinstance(b["offset"], int)
            assert "size" in b and isinstance(b["size"], int)
            assert "used" in b and isinstance(b["used"], bool)

def validate_deadlock_trace(data, filename):
    assert "summary" in data, f"{filename}: missing 'summary'"
    s = data["summary"]
    has_valid_summary = any(k in s for k in ["deadlock_detected", "deadlocks_detected", "deadlock_found", "total_steps", "detection_time_us"])
    assert has_valid_summary, f"{filename}: invalid summary keys {list(s.keys())}"
    
    assert "steps" in data, f"{filename}: missing 'steps'"
    assert isinstance(data["steps"], list), f"{filename}: 'steps' must be a list"
    assert len(data["steps"]) > 0, f"{filename}: 'steps' list is empty"
    
    for i, step in enumerate(data["steps"]):
        assert "step" in step and isinstance(step["step"], int), f"{filename} step {i}: invalid 'step'"
        assert "event" in step and isinstance(step["event"], str), f"{filename} step {i}: invalid 'event'"
        assert "nodes" in step and isinstance(step["nodes"], list), f"{filename} step {i}: invalid 'nodes'"
        for n in step["nodes"]:
            assert "id" in n and "type" in n and n["type"] in ["process", "resource"]
        assert "edges" in step and isinstance(step["edges"], list), f"{filename} step {i}: invalid 'edges'"
        for e in step["edges"]:
            assert "from" in e and "to" in e and "kind" in e and e["kind"] in ["request", "assignment"]
        assert "cycle" in step and isinstance(step["cycle"], list), f"{filename} step {i}: invalid 'cycle'"

def validate_trace_object(data, filename):
    # Verify header metadata
    for key in ["component", "implementation", "workload", "seed", "summary"]:
        assert key in data, f"{filename}: missing root property '{key}'"
    
    comp = data["component"]
    if comp == "paging":
        validate_paging_trace(data, filename)
    elif comp == "scheduler":
        validate_scheduler_trace(data, filename)
    elif comp == "allocator":
        validate_allocator_trace(data, filename)
    elif comp == "deadlock":
        validate_deadlock_trace(data, filename)
    else:
        raise AssertionError(f"{filename}: unrecognized component '{comp}'")

def validate_csv_content(csv_text, name):
    lines = csv_text.strip().splitlines()
    assert len(lines) >= 2, f"CSV {name} has fewer than 2 lines"
    header = lines[0].strip().split(",")
    expected = ["component", "implementation", "workload", "seed", "trial", "param", "metric", "value"]
    assert header == expected, f"CSV {name} header mismatch: {header} vs {expected}"

def validate_bundle_file(bundle_path):
    print(f"Validating bundle: {bundle_path}...")
    with open(bundle_path, "r", encoding="utf-8") as f:
        content = f.read()
    
    # Extract JSON after window.DEMO_BUNDLE =
    prefix = "window.DEMO_BUNDLE = "
    idx = content.find(prefix)
    assert idx != -1, f"{bundle_path}: missing '{prefix}' assignment"
    json_part = content[idx + len(prefix):].rstrip().rstrip(";")
    
    bundle = json.loads(json_part)
    assert "traces" in bundle and isinstance(bundle["traces"], dict), "Bundle missing 'traces' dict"
    assert "csvs" in bundle and isinstance(bundle["csvs"], dict), "Bundle missing 'csvs' dict"
    
    assert len(bundle["traces"]) >= 13, f"Bundle has only {len(bundle['traces'])} traces (expected >= 13)"
    for trace_name, trace_data in bundle["traces"].items():
        validate_trace_object(trace_data, f"bundle:{trace_name}")
        
    assert len(bundle["csvs"]) >= 4, f"Bundle has only {len(bundle['csvs'])} CSVs (expected >= 4)"
    for csv_name, csv_str in bundle["csvs"].items():
        validate_csv_content(csv_str, f"bundle:{csv_name}")
    print(f"  ✓ Bundle passed validation ({len(bundle['traces'])} traces, {len(bundle['csvs'])} CSVs).")

def main():
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    target_dirs = sys.argv[1:] if len(sys.argv) > 1 else [os.path.join(repo_root, "web", "traces")]
    
    validated_count = 0
    errors = []

    print("==========================================================")
    print("os-ds-lab: JSON Trace & Demo Bundle Schema Sanity Validator")
    print("==========================================================")

    for target in target_dirs:
        if os.path.isfile(target) and target.endswith(".json"):
            files = [target]
        elif os.path.isdir(target):
            files = sorted(glob.glob(os.path.join(target, "*.json")))
        else:
            continue

        for filepath in files:
            fname = os.path.basename(filepath)
            try:
                with open(filepath, "r", encoding="utf-8") as f:
                    data = json.load(f)
                validate_trace_object(data, fname)
                validated_count += 1
                print(f"  ✓ {fname:<45} [{data['component']} - {data['implementation']}]")
            except Exception as e:
                errors.append(f"FAILED {fname}: {e}")
                print(f"  ✗ {fname:<45} ERROR: {e}")

    bundle_path = os.path.join(repo_root, "web", "demo_bundle.js")
    if os.path.isfile(bundle_path):
        try:
            validate_bundle_file(bundle_path)
        except Exception as e:
            errors.append(f"FAILED bundle {bundle_path}: {e}")

    # Specific assertion: first divergence between FIFO and LRU demo traces on demo_13
    traces_dir = os.path.join(repo_root, "web", "traces")
    fifo_file = os.path.join(traces_dir, "paging_fifo_demo.json")
    lru_file = os.path.join(traces_dir, "paging_lru_demo.json")
    if os.path.isfile(fifo_file) and os.path.isfile(lru_file):
        try:
            with open(fifo_file, "r", encoding="utf-8") as f:
                fifo_d = json.load(f)
            with open(lru_file, "r", encoding="utf-8") as f:
                lru_d = json.load(f)

            first_div = None
            for idx, (f_step, l_step) in enumerate(zip(fifo_d["steps"], lru_d["steps"])):
                if sorted(f_step["frames"]) != sorted(l_step["frames"]):
                    first_div = idx + 1
                    break

            assert first_div == 6, f"Expected FIFO vs LRU first divergence at access 6, got {first_div}"
            assert fifo_d["summary"]["faults"] == 10, f"Expected FIFO faults 10, got {fifo_d['summary']['faults']}"
            assert lru_d["summary"]["faults"] == 9, f"Expected LRU faults 9, got {lru_d['summary']['faults']}"
            print(f"  ✓ FIFO vs LRU demo divergence confirmed: first differs at access {first_div}; FIFO faults={fifo_d['summary']['faults']}, LRU faults={lru_d['summary']['faults']}")
        except Exception as e:
            errors.append(f"FAILED divergence assertion: {e}")
            print(f"  ✗ Divergence assertion error: {e}")

    # Validate adversarial trace pairs
    adv_fifo = os.path.join(traces_dir, "paging_adversarial_fifo.json")
    adv_lru = os.path.join(traces_dir, "paging_adversarial_lru.json")
    if os.path.isfile(adv_fifo) and os.path.isfile(adv_lru):
        try:
            with open(adv_fifo, "r", encoding="utf-8") as f:
                af = json.load(f)
            with open(adv_lru, "r", encoding="utf-8") as f:
                al = json.load(f)
            assert len(af["steps"]) == len(al["steps"]), "Adversarial paging step count mismatch"
            assert af["summary"]["faults"] > al["summary"]["faults"], "Adversarial FIFO must have more faults than LRU"
            gap = af["summary"]["faults"] - al["summary"]["faults"]
            print(f"  ✓ Adversarial Paging verified: FIFO faults={af['summary']['faults']}, LRU faults={al['summary']['faults']} (gap={gap})")
        except Exception as e:
            errors.append(f"FAILED adversarial paging check: {e}")

    belady_f4 = os.path.join(traces_dir, "paging_belady_fifo_f4.json")
    belady_f3 = os.path.join(traces_dir, "paging_belady_fifo_f3.json")
    if os.path.isfile(belady_f4) and os.path.isfile(belady_f3):
        try:
            with open(belady_f4, "r", encoding="utf-8") as f:
                b4 = json.load(f)
            with open(belady_f3, "r", encoding="utf-8") as f:
                b3 = json.load(f)
            assert b4["summary"]["faults"] > b3["summary"]["faults"], "Belady anomaly must have faults(F+1) > faults(F)"
            print(f"  ✓ Adversarial Belady anomaly verified: FIFO(4 frames)={b4['summary']['faults']} faults > FIFO(3 frames)={b3['summary']['faults']} faults")
        except Exception as e:
            errors.append(f"FAILED Belady anomaly check: {e}")

    print("==========================================================")
    if errors:
        print(f"VALIDATION FAILED with {len(errors)} error(s):")
        for err in errors:
            print(f"  - {err}")
        sys.exit(1)
    else:
        print(f"SUCCESS: All {validated_count} standalone traces and demo bundle verified perfectly!")
        sys.exit(0)

if __name__ == "__main__":
    main()
