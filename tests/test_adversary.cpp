#include <cmath>
#include <string>
#include <vector>

#include "adversary/adversary.hpp"
#include "allocator/free_list_allocator.hpp"
#include "common/test_util.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/simulator.hpp"

TEST_CASE("Adversary_Paging_ExhaustiveTiny_HillClimbingReachesTrueMaximum") {
    // Test (a): exhaustive check for tiny sizes (N=7, K=3) that hill-climbing reaches
    // the true maximum found by brute force.
    adversary::PagingAdversaryConfig cfg;
    cfg.impl_a = "fifo";
    cfg.impl_b = "lru";
    cfg.objective = adversary::PagingObjective::Difference;
    cfg.length = 7;
    cfg.alphabet_size = 3;
    cfg.frames = 2;
    cfg.iterations = 300;
    cfg.restarts = 10;
    cfg.seed = 42ULL;

    auto brute_res = adversary::find_optimal_paging_brute_force(cfg);
    auto hc_res = adversary::find_adversarial_paging(cfg);

    CHECK(brute_res.evaluations > 0);
    CHECK_EQ(hc_res.objective_value, brute_res.objective_value);
    CHECK(hc_res.objective_value >= 0);
}

TEST_CASE("Adversary_Paging_BeladyAnomaly_ReachesPositiveGap") {
    // Test (b): with N=12, K=5 and F=3 vs 4 over FIFO, the finder reaches a Belady gap
    // of at least 1 for some seed within a fixed iteration budget.
    // The textbook string 1,2,3,4,1,2,5,1,2,3,4,5 gives 9 faults with 3 frames and 10 with 4.
    // NOTE: This unit test uses a pre-found seed (seed 32ULL).
    // Measured success rate (over 50 random seeds with N=12, K=5, F=3, 500 iterations, 10
    // restarts): 4% with cyclic starts (2/50) vs 0% without cyclic starts (0/50).
    adversary::PagingAdversaryConfig cfg;
    cfg.impl_a = "fifo";
    cfg.impl_b = "belady";
    cfg.objective = adversary::PagingObjective::Belady;
    cfg.length = 12;
    cfg.alphabet_size = 5;
    cfg.frames = 3;
    cfg.iterations = 500;
    cfg.restarts = 10;
    cfg.seed = 32ULL;

    auto res = adversary::find_adversarial_paging(cfg);
    CHECK(res.objective_value >= 1);
    CHECK(res.score_a > res.score_b);  // faults(4) > faults(3)
}

TEST_CASE("Adversary_Paging_DeterministicOutput_SameSeed") {
    // Test (c): results are identical for the same seed.
    adversary::PagingAdversaryConfig cfg;
    cfg.impl_a = "fifo";
    cfg.impl_b = "lru";
    cfg.length = 13;
    cfg.alphabet_size = 5;
    cfg.frames = 3;
    cfg.iterations = 200;
    cfg.restarts = 3;
    cfg.seed = 999ULL;

    auto res1 = adversary::find_adversarial_paging(cfg);
    auto res2 = adversary::find_adversarial_paging(cfg);

    CHECK_EQ(res1.objective_value, res2.objective_value);
    CHECK_EQ(res1.score_a, res2.score_a);
    CHECK_EQ(res1.score_b, res2.score_b);
    CHECK_EQ(res1.evaluations, res2.evaluations);
    CHECK_EQ(res1.best_input.size(), res2.best_input.size());
    for (size_t i = 0; i < res1.best_input.size(); ++i) {
        CHECK_EQ(res1.best_input[i], res2.best_input[i]);
    }
}

TEST_CASE("Adversary_Paging_ReproducedByRealImplementations") {
    // Test (d): the finder never reports a case that the real implementations do not reproduce
    // (re-run the best input through the replacer and compare).
    adversary::PagingAdversaryConfig cfg;
    cfg.impl_a = "fifo";
    cfg.impl_b = "lru";
    cfg.length = 13;
    cfg.alphabet_size = 5;
    cfg.frames = 3;
    cfg.iterations = 250;
    cfg.restarts = 3;
    cfg.seed = 12345ULL;

    auto res = adversary::find_adversarial_paging(cfg);

    FifoReplacer fifo(cfg.frames);
    LruReplacer lru(cfg.frames);

    int real_fifo_faults = 0;
    int real_lru_faults = 0;

    for (int p : res.best_input) {
        if (!fifo.access(p)) real_fifo_faults++;
        if (!lru.access(p)) real_lru_faults++;
    }

    CHECK_EQ(res.score_a, real_fifo_faults);
    CHECK_EQ(res.score_b, real_lru_faults);
    CHECK_EQ(res.objective_value, real_fifo_faults - real_lru_faults);
}

TEST_CASE("Adversary_Allocator_FindsFragmentationGap") {
    adversary::AllocatorAdversaryConfig cfg;
    cfg.impl_a = "freelist_firstfit";
    cfg.impl_b = "buddy";
    cfg.objective = adversary::AllocatorObjective::ExternalFragmentation;
    cfg.num_ops = 30;
    cfg.total_memory = 1024;
    cfg.iterations = 200;
    cfg.restarts = 3;
    cfg.seed = 42ULL;

    auto res = adversary::find_adversarial_allocator(cfg);
    CHECK_EQ(res.best_ops.size(), 30);
    CHECK(res.evaluations > 0);

    // Verify reproducibility on real allocator
    FreeListAllocator ff(1024, FreeListStrategy::FirstFit);
    std::vector<long> active;
    for (const auto& op : res.best_ops) {
        if (op.is_alloc) {
            long off = ff.allocate(op.size);
            if (off >= 0) active.push_back(off);
        } else {
            if (!active.empty()) {
                size_t idx = op.target_idx % active.size();
                ff.free(active[idx]);
                active.erase(active.begin() + idx);
            }
        }
    }
    double actual_frag = ff.stats().external_fragmentation;
    CHECK_DOUBLE_CLOSE(res.score_a, actual_frag, 1e-6);
}

TEST_CASE("Adversary_Scheduler_FindsWaitingTimeGap") {
    adversary::SchedulerAdversaryConfig cfg;
    cfg.impl_a = "heap";
    cfg.impl_b = "round_robin";
    cfg.objective = adversary::SchedulerObjective::AvgWaitGap;
    cfg.num_processes = 5;
    cfg.max_arrival = 10;
    cfg.max_burst = 10;
    cfg.iterations = 200;
    cfg.restarts = 3;
    cfg.seed = 42ULL;

    auto res = adversary::find_adversarial_scheduler(cfg);
    CHECK_EQ(res.best_processes.size(), 5);
    CHECK(res.evaluations > 0);

    // Verify reproducibility on real scheduler
    HeapScheduler heap(SchedKeyType::BurstTime);
    auto m = run_scheduler_simulation(heap, res.best_processes, SimulationMode::NonPreemptive, 2);
    CHECK_DOUBLE_CLOSE(res.score_a, m.avg_waiting_time, 1e-6);
}
