#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/json.hpp"

namespace trace {

struct TraceConfig {
    std::string component;       // "paging", "scheduler", "allocator", "deadlock"
    std::string implementation;  // e.g. "fifo", "heap", "buddy", "adj_list"
    std::string workload;        // e.g. "demo_13", "demo_small", "demo_frag", "dining_deadlocked"
    uint64_t seed{42ULL};
    size_t max_steps{200};
};

/**
 * Generates a structured JSON object representing the step-by-step trace
 * according to the requested component and configuration.
 */
os_json::JsonValue generate_trace(const TraceConfig& config);

/**
 * Writes the generated JSON trace to the specified output file path.
 */
void export_trace_to_file(const TraceConfig& config, const std::string& out_path);

/**
 * Generates all demo traces required for Phase 10a into out_dir:
 * - 13-access paging string with FIFO, LRU, Clock, Optimal
 * - Small scheduler workload with Heap, SortedList, AVL
 * - Allocator fragmentation workload with FirstFit, BestFit, Buddy, Bitmap
 * - Dining philosophers deadlocked and safe
 *
 * Returns list of created file paths.
 */
std::vector<std::string> generate_all_demo_traces(const std::string& out_dir,
                                                  size_t max_steps = 200);

/**
 * Packages JSON traces, benchmark CSVs, and binary font files into a standalone
 * JS bundle assigning window.DEMO_BUNDLE.
 */
void build_demo_bundle(const std::string& traces_dir,
                       const std::string& results_dir,
                       const std::string& fonts_dir,
                       const std::string& out_js_path);

/**
 * Validates standalone JSON traces, demo_bundle.js, FIFO-vs-LRU divergence,
 * adversarial invariants, and web/index.html + web/extras.html rules.
 */
bool validate_demo_artifacts(const std::string& traces_dir,
                             const std::string& bundle_path,
                             const std::string& web_dir);

}  // namespace trace
