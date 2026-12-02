#include <cstdlib>
#include <memory>
#include <vector>

#include "allocator/bitmap_allocator.hpp"
#include "allocator/buddy_allocator.hpp"
#include "allocator/free_list_allocator.hpp"
#include "common/test_util.hpp"
#include "deadlock/adj_list_detector.hpp"
#include "deadlock/adj_matrix_detector.hpp"
#include "integration/integrated_simulation.hpp"
#include "paging/clock_replacer.hpp"
#include "paging/fifo_replacer.hpp"
#include "paging/lru_replacer.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#ifndef _WIN32
#include <sys/wait.h>
#endif
#include <cstddef>
#include <cstdint>

TEST_CASE("Integration_DeterministicSimulation_RepeatableOutput") {
    uint64_t seed = 9999ULL;
    IntegratedConfig cfg;
    cfg.seed = seed;
    cfg.num_processes = 6;
    cfg.num_resources = 3;
    cfg.page_frames = 4;
    cfg.max_ticks = 150;

    // Run 1
    HeapScheduler sched1;
    BuddyAllocator alloc1(512 * 1024, 16);
    LruReplacer page1(cfg.page_frames);
    AdjListDetector dead1;
    auto res1 = run_integrated_simulation(sched1, alloc1, page1, dead1, cfg);

    // Run 2 (identical config and seed)
    HeapScheduler sched2;
    BuddyAllocator alloc2(512 * 1024, 16);
    LruReplacer page2(cfg.page_frames);
    AdjListDetector dead2;
    auto res2 = run_integrated_simulation(sched2, alloc2, page2, dead2, cfg);

    CHECK_EQ(res1.total_ticks, res2.total_ticks);
    CHECK_EQ(res1.processes_admitted, res2.processes_admitted);
    CHECK_EQ(res1.processes_completed, res2.processes_completed);
    CHECK_EQ(res1.processes_deadlock_killed, res2.processes_deadlock_killed);
    CHECK_EQ(res1.deadlocks_detected, res2.deadlocks_detected);

    CHECK_EQ(res1.timeline.size(), res2.timeline.size());
    for (size_t i = 0; i < res1.timeline.size(); ++i) {
        CHECK_EQ(res1.timeline[i], res2.timeline[i]);
    }

    CHECK_DOUBLE_CLOSE(res1.sched_metrics.avg_waiting_time, res2.sched_metrics.avg_waiting_time,
                       1e-6);
    CHECK_DOUBLE_CLOSE(res1.sched_metrics.avg_turnaround_time,
                       res2.sched_metrics.avg_turnaround_time, 1e-6);
    CHECK_EQ(res1.sched_metrics.context_switches, res2.sched_metrics.context_switches);

    CHECK_EQ(res1.final_alloc_stats.used, res2.final_alloc_stats.used);
    CHECK_EQ(res1.final_alloc_stats.free_total, res2.final_alloc_stats.free_total);

    CHECK_EQ(res1.paging_metrics.hits, res2.paging_metrics.hits);
    CHECK_EQ(res1.paging_metrics.faults, res2.paging_metrics.faults);
}

TEST_CASE("Integration_AllCombinations_RunWithoutCrashing") {
    // 4 Schedulers x 5 Allocators x 3 PageReplacers x 2 DeadlockDetectors = 120 combinations!
    IntegratedConfig cfg;
    cfg.seed = 42ULL;
    cfg.num_processes = 4;
    cfg.num_resources = 2;
    cfg.page_frames = 4;
    cfg.max_ticks = 40;

    auto create_scheduler = [](int idx) -> std::unique_ptr<IScheduler> {
        switch (idx) {
            case 0:
                return std::make_unique<HeapScheduler>();
            case 1:
                return std::make_unique<SortedListScheduler>();
            case 2:
                return std::make_unique<AvlScheduler>();
            default:
                return std::make_unique<RoundRobinScheduler>(2);
        }
    };

    auto create_allocator = [](int idx) -> std::unique_ptr<IAllocator> {
        switch (idx) {
            case 0:
                return std::make_unique<FreeListAllocator>(256 * 1024, FreeListStrategy::FirstFit);
            case 1:
                return std::make_unique<FreeListAllocator>(256 * 1024, FreeListStrategy::BestFit);
            case 2:
                return std::make_unique<FreeListAllocator>(256 * 1024, FreeListStrategy::WorstFit);
            case 3:
                return std::make_unique<BuddyAllocator>(256 * 1024, 16);
            default:
                return std::make_unique<BitmapAllocator>(256 * 1024, 64);
        }
    };

    auto create_replacer = [](int idx) -> std::unique_ptr<IPageReplacer> {
        switch (idx) {
            case 0:
                return std::make_unique<FifoReplacer>(4);
            case 1:
                return std::make_unique<LruReplacer>(4);
            default:
                return std::make_unique<ClockReplacer>(4);
        }
    };

    auto create_detector = [](int idx) -> std::unique_ptr<IDeadlockDetector> {
        if (idx == 0) return std::make_unique<AdjListDetector>();
        return std::make_unique<AdjMatrixDetector>();
    };

    size_t successful_combos = 0;
    for (int s = 0; s < 4; ++s) {
        for (int a = 0; a < 5; ++a) {
            for (int p = 0; p < 3; ++p) {
                for (int d = 0; d < 2; ++d) {
                    auto sched = create_scheduler(s);
                    auto alloc = create_allocator(a);
                    auto replacer = create_replacer(p);
                    auto detector = create_detector(d);

                    auto res = run_integrated_simulation(*sched, *alloc, *replacer, *detector, cfg);
                    CHECK(res.total_ticks > 0);
                    successful_combos++;
                }
            }
        }
    }

    CHECK_EQ(successful_combos, 120);
}

TEST_CASE("Integration_CLI_BadArguments_ExitCode2") {
    // Bad command option
    int rc1 = std::system("./build/os_cli --unknown-cmd > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code1 = WEXITSTATUS(rc1);
#else
    int exit_code1 = rc1;
#endif
    CHECK_EQ(exit_code1, 2);

    // Bad argument to mrc
    int rc2 = std::system("./build/os_cli mrc --bad-param > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code2 = WEXITSTATUS(rc2);
#else
    int exit_code2 = rc2;
#endif
    CHECK_EQ(exit_code2, 2);

    // Bad argument to --mrc (must behave identically to mrc)
    int rc3 = std::system("./build/os_cli --mrc --bad-param > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code3 = WEXITSTATUS(rc3);
#else
    int exit_code3 = rc3;
#endif
    CHECK_EQ(exit_code3, 2);

    // Invalid workload name to mrc
    int rc4 = std::system("./build/os_cli mrc nonexistent_workload > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code4 = WEXITSTATUS(rc4);
#else
    int exit_code4 = rc4;
#endif
    CHECK_EQ(exit_code4, 2);

    // Valid mrc command should succeed (exit code 0)
    int rc5 = std::system("./build/os_cli mrc locality_heavy 42 50 100 16 > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code5 = WEXITSTATUS(rc5);
#else
    int exit_code5 = rc5;
#endif
    CHECK_EQ(exit_code5, 0);

    // Valid --mrc command should succeed identically (exit code 0)
    int rc6 = std::system("./build/os_cli --mrc locality_heavy 42 50 100 16 > /dev/null 2>&1");
#ifndef _WIN32
    int exit_code6 = WEXITSTATUS(rc6);
#else
    int exit_code6 = rc6;
#endif
    CHECK_EQ(exit_code6, 0);
}
