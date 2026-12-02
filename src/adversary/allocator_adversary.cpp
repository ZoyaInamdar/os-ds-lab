#include "adversary/allocator_adversary.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "common/rng.hpp"

namespace adversary {

static std::unique_ptr<IAllocator> make_allocator(const std::string& name, size_t total_ram) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "freelist_bestfit" || lower == "bestfit") {
        return std::make_unique<FreeListAllocator>(total_ram, FreeListStrategy::BestFit);
    } else if (lower == "freelist_worstfit" || lower == "worstfit") {
        return std::make_unique<FreeListAllocator>(total_ram, FreeListStrategy::WorstFit);
    } else if (lower == "buddy") {
        return std::make_unique<BuddyAllocator>(total_ram, 16);
    } else if (lower == "bitmap") {
        return std::make_unique<BitmapAllocator>(total_ram, 64);
    } else {
        return std::make_unique<FreeListAllocator>(total_ram, FreeListStrategy::FirstFit);
    }
}

struct AllocSimStats {
    double external_frag{0.0};
    size_t failed_allocs{0};
    AllocStats final_stats;
};

static AllocSimStats run_alloc_ops(IAllocator& alloc, const std::vector<AllocatorOp>& ops) {
    std::vector<long> active_offsets;
    for (const auto& op : ops) {
        if (op.is_alloc) {
            long off = alloc.allocate(op.size);
            if (off >= 0) {
                active_offsets.push_back(off);
            }
        } else {
            if (!active_offsets.empty()) {
                size_t idx = op.target_idx % active_offsets.size();
                long off = active_offsets[idx];
                alloc.free(off);
                active_offsets.erase(active_offsets.begin() + idx);
            }
        }
    }
    AllocStats st = alloc.stats();
    return {st.external_fragmentation, st.failed_allocs, st};
}

std::string AllocatorAdversaryResult::format_input() const {
    std::ostringstream oss;
    oss << best_ops.size() << " ops (";
    size_t alloc_count = 0;
    size_t free_count = 0;
    for (const auto& op : best_ops) {
        if (op.is_alloc)
            alloc_count++;
        else
            free_count++;
    }
    oss << alloc_count << " allocs, " << free_count << " frees)";
    return oss.str();
}

os_json::JsonValue AllocatorAdversaryResult::to_trace_json(const std::string& which) const {
    std::string impl_name =
        (which == "b" && !config.impl_b.empty()) ? config.impl_b : config.impl_a;
    auto allocator = make_allocator(impl_name, config.total_memory);

    std::vector<long> active_offsets;
    os_json::JsonValue steps = os_json::JsonValue::array();

    for (size_t i = 0; i < best_ops.size(); ++i) {
        const auto& op = best_ops[i];
        std::string op_str = op.is_alloc ? "alloc" : "free";
        long offset = -1;
        bool success = false;
        size_t requested_size = op.size;

        if (op.is_alloc) {
            offset = allocator->allocate(op.size);
            if (offset >= 0) {
                success = true;
                active_offsets.push_back(offset);
            }
        } else {
            if (!active_offsets.empty()) {
                size_t idx = op.target_idx % active_offsets.size();
                offset = active_offsets[idx];
                active_offsets.erase(active_offsets.begin() + idx);
                success = allocator->free(offset);
            }
        }

        os_json::JsonValue step_obj = os_json::JsonValue::object();
        step_obj.set("step", static_cast<long long>(i));
        step_obj.set("op", op_str);
        step_obj.set("requested_size", static_cast<long long>(requested_size));
        step_obj.set("offset", static_cast<long long>(offset));
        step_obj.set("success", success);

        if (op_str == "alloc") {
            if (success) {
                step_obj.set("reason", "Allocated " + std::to_string(requested_size) +
                                           " bytes at offset " + std::to_string(offset) + ".");
            } else {
                step_obj.set("reason", "Failed to allocate " + std::to_string(requested_size) +
                                           " bytes (insufficient contiguous memory).");
            }
        } else {
            if (success) {
                step_obj.set("reason", "Freed block at offset " + std::to_string(offset) + ".");
            } else {
                step_obj.set("reason",
                             "Failed to free block at offset " + std::to_string(offset) + ".");
            }
        }

        auto blocks = allocator->get_blocks();
        os_json::JsonValue blocks_arr = os_json::JsonValue::array();
        for (const auto& b : blocks) {
            os_json::JsonValue b_obj = os_json::JsonValue::object();
            b_obj.set("offset", static_cast<long long>(b.offset));
            b_obj.set("size", static_cast<long long>(b.size));
            b_obj.set("used", b.used);
            blocks_arr.push_back(b_obj);
        }
        step_obj.set("blocks", blocks_arr);
        steps.push_back(step_obj);
    }

    AllocStats st = allocator->stats();
    os_json::JsonValue summary = os_json::JsonValue::object();
    summary.set("total", static_cast<long long>(st.total));
    summary.set("used", static_cast<long long>(st.used));
    summary.set("free_total", static_cast<long long>(st.free_total));
    summary.set("largest_free_block", static_cast<long long>(st.largest_free_block));
    summary.set("internal_waste", static_cast<long long>(st.internal_waste));
    summary.set("external_fragmentation", st.external_fragmentation);
    summary.set("failed_allocs", static_cast<long long>(st.failed_allocs));

    os_json::JsonValue root = os_json::JsonValue::object();
    root.set("component", "allocator");
    root.set("implementation", allocator->name());
    root.set("workload", "adversarial");
    root.set("seed", static_cast<long long>(seed));
    root.set("max_steps", static_cast<long long>(best_ops.size()));
    root.set("summary", summary);
    root.set("steps", steps);

    return root;
}

void AllocatorAdversaryResult::export_trace_to_file(const std::string& filepath,
                                                    const std::string& which) const {
    auto json_data = to_trace_json(which);
    std::ofstream ofs(filepath);
    if (!ofs.is_open()) {
        throw std::runtime_error("Failed to open file for trace export: " + filepath);
    }
    ofs << json_data.dump(2);
}

static std::pair<double, std::pair<double, double>> eval_alloc_objective(
    const AllocatorAdversaryConfig& config, const std::vector<AllocatorOp>& ops) {
    auto alloc_a = make_allocator(config.impl_a, config.total_memory);
    auto stats_a = run_alloc_ops(*alloc_a, ops);

    double sa = 0.0;
    if (config.objective == AllocatorObjective::ExternalFragmentation) {
        sa = stats_a.external_frag;
    } else {
        sa = static_cast<double>(stats_a.failed_allocs);
    }

    if (!config.impl_b.empty() && config.impl_b != config.impl_a) {
        auto alloc_b = make_allocator(config.impl_b, config.total_memory);
        auto stats_b = run_alloc_ops(*alloc_b, ops);
        double sb = (config.objective == AllocatorObjective::ExternalFragmentation)
                        ? stats_b.external_frag
                        : static_cast<double>(stats_b.failed_allocs);
        return {sa - sb, {sa, sb}};
    } else {
        return {sa, {sa, 0.0}};
    }
}

AllocatorAdversaryResult find_adversarial_allocator(const AllocatorAdversaryConfig& config) {
    AllocatorAdversaryResult result;
    result.config = config;
    result.seed = config.seed;

    if (config.num_ops == 0 || config.total_memory == 0) {
        return result;
    }

    RNG rng(config.seed);
    const std::vector<size_t> size_pool = {16, 32, 48, 64, 96, 128, 192, 256, 384, 512};
    size_t num_ops = config.num_ops;
    size_t restarts = std::max<size_t>(1, config.restarts);
    size_t iterations = config.iterations;

    double best_score = -1e9;
    std::vector<AllocatorOp> global_best;
    std::pair<double, double> best_individual_scores{0.0, 0.0};
    size_t total_evals = 0;

    auto random_op = [&](size_t step_idx) -> AllocatorOp {
        AllocatorOp op;
        // Bias towards allocate early, and alternate later
        double alloc_prob = (step_idx < num_ops / 3) ? 0.9 : 0.55;
        op.is_alloc = rng.bernoulli(alloc_prob);
        op.size = size_pool[rng.uniform_int<size_t>(0, size_pool.size() - 1)];
        op.target_idx = rng.uniform_int<size_t>(0, 100);
        return op;
    };

    for (size_t r = 0; r < restarts; ++r) {
        std::vector<AllocatorOp> current(num_ops);
        for (size_t i = 0; i < num_ops; ++i) {
            current[i] = random_op(i);
        }

        auto eval_res = eval_alloc_objective(config, current);
        total_evals++;
        double current_score = eval_res.first;

        if (global_best.empty() || current_score > best_score) {
            best_score = current_score;
            global_best = current;
            best_individual_scores = eval_res.second;
        }

        for (size_t iter = 0; iter < iterations; ++iter) {
            std::vector<AllocatorOp> candidate = current;
            int mutation_op = rng.uniform_int<int>(0, 3);

            if (mutation_op == 0) {
                // Toggle is_alloc
                size_t idx = rng.uniform_int<size_t>(0, num_ops - 1);
                candidate[idx].is_alloc = !candidate[idx].is_alloc;
            } else if (mutation_op == 1) {
                // Change size of an alloc op
                size_t idx = rng.uniform_int<size_t>(0, num_ops - 1);
                candidate[idx].size = size_pool[rng.uniform_int<size_t>(0, size_pool.size() - 1)];
                candidate[idx].is_alloc = true;
            } else if (mutation_op == 2) {
                // Change target index of a free op
                size_t idx = rng.uniform_int<size_t>(0, num_ops - 1);
                candidate[idx].target_idx = rng.uniform_int<size_t>(0, 100);
            } else {
                // Swap two ops
                if (num_ops >= 2) {
                    size_t i = rng.uniform_int<size_t>(0, num_ops - 1);
                    size_t j = rng.uniform_int<size_t>(0, num_ops - 1);
                    std::swap(candidate[i], candidate[j]);
                }
            }

            auto cand_res = eval_alloc_objective(config, candidate);
            total_evals++;
            double cand_score = cand_res.first;

            if (cand_score >= current_score) {
                current = candidate;
                current_score = cand_score;
                if (cand_score > best_score) {
                    best_score = cand_score;
                    global_best = candidate;
                    best_individual_scores = cand_res.second;
                }
            }
        }
    }

    result.best_ops = global_best;
    result.objective_value = best_score;
    result.score_a = best_individual_scores.first;
    result.score_b = best_individual_scores.second;
    result.evaluations = total_evals;

    if (!global_best.empty()) {
        auto alloc_a = make_allocator(config.impl_a, config.total_memory);
        auto sim_a = run_alloc_ops(*alloc_a, global_best);
        result.stats_a = sim_a.final_stats;

        auto alloc_b = make_allocator(config.impl_b, config.total_memory);
        auto sim_b = run_alloc_ops(*alloc_b, global_best);
        result.stats_b = sim_b.final_stats;
    }

    return result;
}

}  // namespace adversary
