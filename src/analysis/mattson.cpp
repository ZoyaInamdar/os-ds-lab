#include "analysis/mattson.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>
#include <vector>

namespace analysis {

namespace {

// Standard Binary Indexed Tree (Fenwick Tree) with 1-based indexing
class FenwickTree {
   public:
    explicit FenwickTree(size_t n) : tree_(n + 2, 0), size_(n + 1) {}

    void add(size_t idx, int delta) {
        for (; idx < size_; idx += (idx & -idx)) {
            tree_[idx] += delta;
        }
    }

    int query(size_t idx) const {
        if (idx >= size_) idx = size_ - 1;
        int sum = 0;
        for (; idx > 0; idx -= (idx & -idx)) {
            sum += tree_[idx];
        }
        return sum;
    }

    int range_query(size_t left, size_t right) const {
        if (left > right) return 0;
        return query(right) - (left > 1 ? query(left - 1) : 0);
    }

   private:
    std::vector<int> tree_;
    size_t size_;
};

void populate_mrc_metrics(MrcResult& res, size_t max_frames) {
    size_t n = res.total_accesses;
    if (n == 0) {
        res.miss_ratios = {0.0};
        res.hit_ratios = {0.0};
        return;
    }

    // Determine max distance present
    size_t max_dist = 0;
    for (size_t d : res.stack_distances) {
        if (d != INFINITE_DISTANCE && d > max_dist) {
            max_dist = d;
        }
    }
    res.max_finite_distance = max_dist;

    size_t hist_size = std::max(max_dist, max_frames);
    res.distance_histogram.assign(hist_size + 1, 0);

    for (size_t d : res.stack_distances) {
        if (d == INFINITE_DISTANCE) {
            res.distance_histogram[0]++;
            res.cold_misses++;
        } else {
            res.distance_histogram[d]++;
        }
    }

    size_t k = (max_frames > 0) ? max_frames : (max_dist > 0 ? max_dist : 1);
    res.miss_ratios.assign(k + 1, 1.0);
    res.hit_ratios.assign(k + 1, 0.0);

    size_t cumulative_hits = 0;
    for (size_t f = 1; f <= k; ++f) {
        if (f < res.distance_histogram.size()) {
            cumulative_hits += res.distance_histogram[f];
        }
        double hit_ratio = static_cast<double>(cumulative_hits) / static_cast<double>(n);
        res.hit_ratios[f] = hit_ratio;
        res.miss_ratios[f] = 1.0 - hit_ratio;
    }
}

}  // anonymous namespace

double MrcResult::miss_ratio(size_t frames) const {
    if (frames == 0) return 1.0;
    if (frames < miss_ratios.size()) {
        return miss_ratios[frames];
    }
    if (!miss_ratios.empty()) {
        return miss_ratios.back();
    }
    return 1.0;
}

double MrcResult::hit_ratio(size_t frames) const {
    if (frames == 0) return 0.0;
    if (frames < hit_ratios.size()) {
        return hit_ratios[frames];
    }
    if (!hit_ratios.empty()) {
        return hit_ratios.back();
    }
    return 0.0;
}

size_t MrcResult::hit_count(size_t frames) const {
    if (frames == 0) return 0;
    size_t hits = 0;
    for (size_t d = 1; d <= frames && d < distance_histogram.size(); ++d) {
        hits += distance_histogram[d];
    }
    return hits;
}

size_t MrcResult::miss_count(size_t frames) const {
    size_t hits = hit_count(frames);
    return (total_accesses >= hits) ? (total_accesses - hits) : 0;
}

MrcResult compute_mrc_simple(const std::vector<int>& ref_string, size_t max_frames) {
    MrcResult res;
    res.total_accesses = ref_string.size();
    res.stack_distances.reserve(ref_string.size());

    if (ref_string.empty()) {
        populate_mrc_metrics(res, max_frames);
        return res;
    }

    std::vector<int> stack;
    stack.reserve(ref_string.size());

    for (int page : ref_string) {
        auto it = std::find(stack.begin(), stack.end(), page);
        if (it == stack.end()) {
            res.stack_distances.push_back(INFINITE_DISTANCE);
            stack.insert(stack.begin(), page);
        } else {
            size_t dist = static_cast<size_t>(std::distance(stack.begin(), it) + 1);
            res.stack_distances.push_back(dist);
            stack.erase(it);
            stack.insert(stack.begin(), page);
        }
    }

    populate_mrc_metrics(res, max_frames);
    return res;
}

MrcResult compute_mrc_fast(const std::vector<int>& ref_string, size_t max_frames) {
    MrcResult res;
    res.total_accesses = ref_string.size();
    res.stack_distances.reserve(ref_string.size());

    if (ref_string.empty()) {
        populate_mrc_metrics(res, max_frames);
        return res;
    }

    size_t n = ref_string.size();
    FenwickTree bit(n);
    std::unordered_map<int, size_t> last_seen;
    last_seen.reserve(n);

    for (size_t t = 1; t <= n; ++t) {
        int page = ref_string[t - 1];
        auto it = last_seen.find(page);
        if (it == last_seen.end()) {
            res.stack_distances.push_back(INFINITE_DISTANCE);
            bit.add(t, 1);
            last_seen[page] = t;
        } else {
            size_t prev_t = it->second;
            int dist = bit.range_query(prev_t, t - 1);
            res.stack_distances.push_back(static_cast<size_t>(dist));
            bit.add(prev_t, -1);
            bit.add(t, 1);
            it->second = t;
        }
    }

    populate_mrc_metrics(res, max_frames);
    return res;
}

}  // namespace analysis
