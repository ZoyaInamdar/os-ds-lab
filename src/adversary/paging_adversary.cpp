#include "adversary/paging_adversary.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common/rng.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "paging/optimal_replacer.hpp"

namespace adversary {

static std::unique_ptr<IPageReplacer> make_replacer(const std::string& name, size_t capacity,
                                                    const std::vector<int>& future_refs) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    if (lower == "fifo") {
        return std::make_unique<FifoReplacer>(capacity);
    } else if (lower == "clock") {
        return std::make_unique<ClockReplacer>(capacity);
    } else if (lower == "optimal" || lower == "opt") {
        return std::make_unique<OptimalReplacer>(capacity, future_refs);
    } else {
        return std::make_unique<LruReplacer>(capacity);
    }
}

static int count_faults(const std::string& impl, size_t capacity, const std::vector<int>& ref_str) {
    auto replacer = make_replacer(impl, capacity, ref_str);
    int faults = 0;
    for (int page : ref_str) {
        if (!replacer->access(page)) {
            faults++;
        }
    }
    return faults;
}

std::string PagingAdversaryResult::format_input() const {
    std::ostringstream oss;
    oss << "[";
    for (size_t i = 0; i < best_input.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << best_input[i];
    }
    oss << "]";
    return oss.str();
}

os_json::JsonValue PagingAdversaryResult::to_trace_json(const std::string& which) const {
    std::string impl_name = (which == "b" && config.objective != PagingObjective::Belady)
                                ? config.impl_b
                                : config.impl_a;
    size_t cap = config.frames;
    if (config.objective == PagingObjective::Belady && which == "a") {
        cap = config.frames + 1;
    }

    auto replacer = make_replacer(impl_name, cap, best_input);

    size_t total_accesses = best_input.size();
    size_t hits = 0;
    size_t faults = 0;

    os_json::JsonValue steps = os_json::JsonValue::array();
    std::unordered_map<int, size_t> last_access_step;

    for (size_t i = 0; i < total_accesses; ++i) {
        int page = best_input[i];
        bool hit = replacer->access(page);
        if (hit)
            hits++;
        else
            faults++;

        int evicted = replacer->last_evicted();
        auto frames = replacer->get_frames();

        os_json::JsonValue step_obj = os_json::JsonValue::object();
        step_obj.set("step", static_cast<long long>(i));
        step_obj.set("page", page);
        step_obj.set("hit", hit);

        os_json::JsonValue frames_arr = os_json::JsonValue::array();
        for (int f : frames) {
            frames_arr.push_back(f);
        }
        step_obj.set("frames", frames_arr);

        if (evicted >= 0) {
            step_obj.set("evicted", evicted);
            if (last_access_step.count(evicted)) {
                size_t prev_step = last_access_step[evicted];
                step_obj.set("last_used_step", static_cast<long long>(prev_step + 1));
                size_t ago = i - prev_step;
                step_obj.set("reason", "Evicted page " + std::to_string(evicted) +
                                           " (last accessed " + std::to_string(ago) +
                                           " steps ago).");
            } else {
                step_obj.set("reason", "Evicted page " + std::to_string(evicted) + ".");
            }
        } else {
            step_obj.set("evicted", nullptr);
            if (hit) {
                step_obj.set("reason", "Page " + std::to_string(page) + " is resident (hit).");
            } else {
                step_obj.set("reason",
                             "Page " + std::to_string(page) + " loaded into empty frame.");
            }
        }

        last_access_step[page] = i;
        steps.push_back(step_obj);
    }

    double hit_ratio = (total_accesses > 0) ? (static_cast<double>(hits) / total_accesses) : 0.0;

    os_json::JsonValue summary = os_json::JsonValue::object();
    summary.set("total_accesses", static_cast<long long>(total_accesses));
    summary.set("hits", static_cast<long long>(hits));
    summary.set("faults", static_cast<long long>(faults));
    summary.set("hit_ratio", hit_ratio);
    summary.set("capacity", static_cast<long long>(cap));

    os_json::JsonValue root = os_json::JsonValue::object();
    root.set("component", "paging");
    root.set("implementation", replacer->name());
    root.set("workload", "adversarial");
    root.set("seed", static_cast<long long>(seed));
    root.set("max_steps", static_cast<long long>(total_accesses));
    root.set("summary", summary);
    root.set("steps", steps);

    return root;
}

void PagingAdversaryResult::export_trace_to_file(const std::string& filepath,
                                                 const std::string& which) const {
    auto json_data = to_trace_json(which);
    std::ofstream ofs(filepath);
    if (!ofs.is_open()) {
        throw std::runtime_error("Failed to open file for trace export: " + filepath);
    }
    ofs << json_data.dump(2);
}

static std::pair<int, std::pair<int, int>> eval_objective(const PagingAdversaryConfig& config,
                                                          const std::vector<int>& ref_str) {
    if (config.objective == PagingObjective::Belady || config.impl_b == "belady") {
        int fa = count_faults(config.impl_a, config.frames + 1, ref_str);
        int fb = count_faults(config.impl_a, config.frames, ref_str);
        return {fa - fb, {fa, fb}};
    } else {
        int fa = count_faults(config.impl_a, config.frames, ref_str);
        int fb = count_faults(config.impl_b, config.frames, ref_str);
        return {fa - fb, {fa, fb}};
    }
}

PagingAdversaryResult find_adversarial_paging(const PagingAdversaryConfig& config) {
    PagingAdversaryResult result;
    result.config = config;
    result.seed = config.seed;

    if (config.length == 0 || config.alphabet_size == 0 || config.frames == 0) {
        return result;
    }

    RNG rng(config.seed);
    size_t N = config.length;
    int K = static_cast<int>(config.alphabet_size);
    size_t restarts = std::max<size_t>(1, config.restarts);
    size_t iterations = config.iterations;

    int best_score = -999999;
    std::vector<int> global_best;
    std::pair<int, int> best_individual_scores{0, 0};
    size_t total_evals = 0;

    for (size_t r = 0; r < restarts; ++r) {
        // Generate initial sequence: alternate uniform random and permutation cycles if enabled
        std::vector<int> current(N);
        if (config.allow_cyclic_starts && (r % 2 == 1) && K > 0) {
            std::vector<int> perm(K);
            for (int i = 0; i < K; ++i) perm[i] = i + 1;
            rng.shuffle(perm.begin(), perm.end());
            for (size_t i = 0; i < N; ++i) {
                current[i] = perm[i % K];
            }
        } else {
            for (size_t i = 0; i < N; ++i) {
                current[i] = rng.uniform_int<int>(1, K);
            }
        }

        auto eval_res = eval_objective(config, current);
        total_evals++;
        int current_score = eval_res.first;

        if (global_best.empty() || current_score > best_score) {
            best_score = current_score;
            global_best = current;
            best_individual_scores = eval_res.second;
        }

        // Hill-climb
        for (size_t iter = 0; iter < iterations; ++iter) {
            std::vector<int> candidate = current;
            int mutation_op = rng.uniform_int<int>(0, 2);

            if (mutation_op == 0) {
                // Change one access
                size_t idx = rng.uniform_int<size_t>(0, N - 1);
                int new_val = rng.uniform_int<int>(1, K);
                candidate[idx] = new_val;
            } else if (mutation_op == 1) {
                // Swap two accesses
                if (N >= 2) {
                    size_t i = rng.uniform_int<size_t>(0, N - 1);
                    size_t j = rng.uniform_int<size_t>(0, N - 1);
                    std::swap(candidate[i], candidate[j]);
                }
            } else {
                // Insert / delete maintaining length N
                if (N >= 2) {
                    size_t del_idx = rng.uniform_int<size_t>(0, N - 1);
                    candidate.erase(candidate.begin() + del_idx);
                    size_t ins_idx = rng.uniform_int<size_t>(0, N - 1);
                    int new_val = rng.uniform_int<int>(1, K);
                    candidate.insert(candidate.begin() + ins_idx, new_val);
                }
            }

            auto cand_res = eval_objective(config, candidate);
            total_evals++;
            int cand_score = cand_res.first;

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

    result.best_input = global_best;
    result.objective_value = best_score;
    result.score_a = best_individual_scores.first;
    result.score_b = best_individual_scores.second;
    result.evaluations = total_evals;

    return result;
}

PagingAdversaryResult find_optimal_paging_brute_force(const PagingAdversaryConfig& config) {
    PagingAdversaryResult result;
    result.config = config;
    result.seed = config.seed;

    size_t N = config.length;
    int K = static_cast<int>(config.alphabet_size);

    int best_score = -999999;
    std::vector<int> best_str;
    std::pair<int, int> best_pair{0, 0};
    size_t evals = 0;

    std::vector<int> current(N, 1);

    auto recurse = [&](auto self, size_t pos) -> void {
        if (pos == N) {
            evals++;
            auto res = eval_objective(config, current);
            if (res.first > best_score) {
                best_score = res.first;
                best_str = current;
                best_pair = res.second;
            }
            return;
        }
        for (int val = 1; val <= K; ++val) {
            current[pos] = val;
            self(self, pos + 1);
        }
    };

    recurse(recurse, 0);

    result.best_input = best_str;
    result.objective_value = best_score;
    result.score_a = best_pair.first;
    result.score_b = best_pair.second;
    result.evaluations = evals;

    return result;
}

BeladyEvaluationResult evaluate_belady_search(size_t num_seeds, uint64_t base_seed) {
    BeladyEvaluationResult res;
    res.num_seeds = num_seeds;
    res.success_with_cyclic = 0;
    res.success_without_cyclic = 0;

    PagingAdversaryConfig cfg;
    cfg.impl_a = "fifo";
    cfg.impl_b = "belady";
    cfg.objective = PagingObjective::Belady;
    cfg.length = 12;
    cfg.alphabet_size = 5;
    cfg.frames = 3;
    cfg.iterations = 500;
    cfg.restarts = 10;

    for (size_t s = 0; s < num_seeds; ++s) {
        cfg.seed = base_seed + s;

        // Run with cyclic starts enabled
        cfg.allow_cyclic_starts = true;
        auto r_cyclic = find_adversarial_paging(cfg);
        if (r_cyclic.objective_value > 0) {
            res.success_with_cyclic++;
        }

        // Run without cyclic starts (pure uniform random)
        cfg.allow_cyclic_starts = false;
        auto r_nocyclic = find_adversarial_paging(cfg);
        if (r_nocyclic.objective_value > 0) {
            res.success_without_cyclic++;
        }
    }

    if (num_seeds > 0) {
        res.success_rate_with_cyclic =
            static_cast<double>(res.success_with_cyclic) / static_cast<double>(num_seeds);
        res.success_rate_without_cyclic =
            static_cast<double>(res.success_without_cyclic) / static_cast<double>(num_seeds);
    }

    return res;
}

}  // namespace adversary
