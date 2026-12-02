#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "common/rng.hpp"
#include "common/test_util.hpp"
#include "scheduler/avl_scheduler.hpp"
#include "scheduler/heap_scheduler.hpp"
#include "scheduler/round_robin_scheduler.hpp"
#include "scheduler/simulator.hpp"
#include "scheduler/sorted_list_scheduler.hpp"
#include "workloads/process_workloads.hpp"

TEST_CASE("Scheduler_HandComputed_4Process_SJF_NonPreemptive") {
    // Hand-computed 4-process example:
    // P1: arrival=0, burst=6
    // P2: arrival=1, burst=4
    // P3: arrival=2, burst=8
    // P4: arrival=3, burst=3
    std::vector<Process> procs = {{1, 0, 6, 6, 1, -1, -1, ProcState::New},
                                  {2, 1, 4, 4, 1, -1, -1, ProcState::New},
                                  {3, 2, 8, 8, 1, -1, -1, ProcState::New},
                                  {4, 3, 3, 3, 1, -1, -1, ProcState::New}};

    HeapScheduler heap_s(SchedKeyType::BurstTime);
    SortedListScheduler list_s(SchedKeyType::BurstTime);
    AvlScheduler avl_s(SchedKeyType::BurstTime);

    auto m_heap = run_scheduler_simulation(heap_s, procs, SimulationMode::NonPreemptive);
    auto m_list = run_scheduler_simulation(list_s, procs, SimulationMode::NonPreemptive);
    auto m_avl = run_scheduler_simulation(avl_s, procs, SimulationMode::NonPreemptive);

    // Verify exact hand-calculated metrics:
    // P1 runs t=0..6  (W=0, T=6)
    // P4 runs t=6..9  (W=3, T=6)
    // P2 runs t=9..13 (W=8, T=12)
    // P3 runs t=13..21(W=11, T=19)
    // Total Waiting = 22 -> Avg Waiting = 5.5
    // Total Turnaround = 43 -> Avg Turnaround = 10.75
    // Context switches = 3 (P1->P4, P4->P2, P2->P3)
    // Total simulated time = 21
    CHECK_DOUBLE_CLOSE(m_heap.avg_waiting_time, 5.5, 1e-6);
    CHECK_DOUBLE_CLOSE(m_heap.avg_turnaround_time, 10.75, 1e-6);
    CHECK_DOUBLE_CLOSE(m_heap.avg_response_time, 5.5, 1e-6);
    CHECK_EQ(m_heap.context_switches, 3);
    CHECK_EQ(m_heap.total_simulated_time, 21);

    // All three implementations must match exactly
    CHECK_DOUBLE_CLOSE(m_list.avg_waiting_time, 5.5, 1e-6);
    CHECK_DOUBLE_CLOSE(m_avl.avg_waiting_time, 5.5, 1e-6);
    CHECK_EQ(m_list.context_switches, 3);
    CHECK_EQ(m_avl.context_switches, 3);
}

TEST_CASE("Scheduler_HandComputed_4Process_SRTF_Preemptive") {
    std::vector<Process> procs = {{1, 0, 6, 6, 1, -1, -1, ProcState::New},
                                  {2, 1, 4, 4, 1, -1, -1, ProcState::New},
                                  {3, 2, 8, 8, 1, -1, -1, ProcState::New},
                                  {4, 3, 3, 3, 1, -1, -1, ProcState::New}};

    HeapScheduler heap_s(SchedKeyType::RemainingTime);
    SortedListScheduler list_s(SchedKeyType::RemainingTime);
    AvlScheduler avl_s(SchedKeyType::RemainingTime);

    auto m_heap = run_scheduler_simulation(heap_s, procs, SimulationMode::PreemptiveSRTF);
    auto m_list = run_scheduler_simulation(list_s, procs, SimulationMode::PreemptiveSRTF);
    auto m_avl = run_scheduler_simulation(avl_s, procs, SimulationMode::PreemptiveSRTF);

    // Preemptive Shortest Remaining Time First:
    // t=0: P1 arrives (rem=6), runs t=0..1
    // t=1: P2 arrives (rem=4), preempts P1 (rem=5). P2 runs t=1..5 (finishes)
    // t=5: P4 picked (rem=3), runs t=5..8 (finishes)
    // t=8: P1 resumed (rem=5), runs t=8..13 (finishes)
    // t=13: P3 picked (rem=8), runs t=13..21 (finishes)
    // Waiting times: P2=0, P4=2, P1=7, P3=11 -> sum=20 -> avg = 5.0
    // Turnaround: P2=4, P4=5, P1=13, P3=19 -> sum=41 -> avg = 10.25
    // Context switches = 4
    CHECK_DOUBLE_CLOSE(m_heap.avg_waiting_time, 5.0, 1e-6);
    CHECK_DOUBLE_CLOSE(m_heap.avg_turnaround_time, 10.25, 1e-6);
    CHECK_EQ(m_heap.context_switches, 4);
    CHECK_EQ(m_heap.total_simulated_time, 21);

    CHECK_DOUBLE_CLOSE(m_list.avg_waiting_time, 5.0, 1e-6);
    CHECK_DOUBLE_CLOSE(m_avl.avg_waiting_time, 5.0, 1e-6);
    CHECK_EQ(m_list.context_switches, 4);
    CHECK_EQ(m_avl.context_switches, 4);
}

TEST_CASE("Scheduler_CrossValidation_IdenticalMetrics_RandomWorkloads") {
    // Core test: on any random workload, Heap, SortedList, and AVL must produce IDENTICAL schedules
    const uint64_t seeds[] = {101ULL, 202ULL, 303ULL, 404ULL};

    for (uint64_t seed : seeds) {
        std::vector<std::vector<Process>> workloads_to_test = {
            workloads::generate_many_short_jobs(30, seed),
            workloads::generate_few_long_jobs(20, seed), workloads::generate_mixed_jobs(25, seed),
            workloads::generate_burst_arrivals(25, seed)};

        for (const auto& w : workloads_to_test) {
            for (auto mode : {SimulationMode::NonPreemptive, SimulationMode::PreemptiveSRTF}) {
                SchedKeyType k = (mode == SimulationMode::NonPreemptive)
                                     ? SchedKeyType::BurstTime
                                     : SchedKeyType::RemainingTime;

                HeapScheduler heap(k);
                SortedListScheduler list(k);
                AvlScheduler avl(k);

                auto m_h = run_scheduler_simulation(heap, w, mode);
                auto m_l = run_scheduler_simulation(list, w, mode);
                auto m_a = run_scheduler_simulation(avl, w, mode);

                CHECK_DOUBLE_CLOSE(m_h.avg_waiting_time, m_l.avg_waiting_time, 1e-5);
                CHECK_DOUBLE_CLOSE(m_h.avg_waiting_time, m_a.avg_waiting_time, 1e-5);

                CHECK_DOUBLE_CLOSE(m_h.avg_turnaround_time, m_l.avg_turnaround_time, 1e-5);
                CHECK_DOUBLE_CLOSE(m_h.avg_turnaround_time, m_a.avg_turnaround_time, 1e-5);

                CHECK_DOUBLE_CLOSE(m_h.avg_response_time, m_l.avg_response_time, 1e-5);
                CHECK_DOUBLE_CLOSE(m_h.avg_response_time, m_a.avg_response_time, 1e-5);

                CHECK_EQ(m_h.context_switches, m_l.context_switches);
                CHECK_EQ(m_h.context_switches, m_a.context_switches);

                CHECK_EQ(m_h.total_simulated_time, m_l.total_simulated_time);
                CHECK_EQ(m_h.total_simulated_time, m_a.total_simulated_time);

                // Check individual finish times
                for (size_t i = 0; i < w.size(); ++i) {
                    CHECK_EQ(m_h.completed_processes[i].finish_time,
                             m_l.completed_processes[i].finish_time);
                    CHECK_EQ(m_h.completed_processes[i].finish_time,
                             m_a.completed_processes[i].finish_time);
                }
            }
        }
    }
}

TEST_CASE("Scheduler_RemovePid_AllImplementations") {
    std::vector<Process> procs = {{10, 0, 5, 5, 3, -1, -1, ProcState::Ready},
                                  {20, 0, 2, 2, 1, -1, -1, ProcState::Ready},
                                  {30, 0, 8, 8, 4, -1, -1, ProcState::Ready},
                                  {40, 0, 4, 4, 2, -1, -1, ProcState::Ready},
                                  {50, 0, 1, 1, 5, -1, -1, ProcState::Ready}};

    HeapScheduler heap(SchedKeyType::RemainingTime);
    SortedListScheduler list(SchedKeyType::RemainingTime);
    AvlScheduler avl(SchedKeyType::RemainingTime);

    for (auto& p : procs) {
        heap.add(&p);
        list.add(&p);
        avl.add(&p);
    }

    CHECK_EQ(heap.size(), 5);
    CHECK_EQ(list.size(), 5);
    CHECK_EQ(avl.size(), 5);

    // Remove non-existent pid
    CHECK(!heap.remove(999));
    CHECK(!list.remove(999));
    CHECK(!avl.remove(999));

    // Remove middle process (PID 40, rem=4)
    CHECK(heap.remove(40));
    CHECK(list.remove(40));
    CHECK(avl.remove(40));

    CHECK_EQ(heap.size(), 4);
    CHECK_EQ(list.size(), 4);
    CHECK_EQ(avl.size(), 4);

    // Remove min process (PID 50, rem=1)
    CHECK(heap.remove(50));
    CHECK(list.remove(50));
    CHECK(avl.remove(50));

    CHECK_EQ(heap.size(), 3);
    CHECK_EQ(list.size(), 3);
    CHECK_EQ(avl.size(), 3);

    // Remaining must be extracted in identical order: PID 20 (rem=2), PID 10 (rem=5), PID 30
    // (rem=8)
    Process* h1 = heap.pick_next();
    Process* l1 = list.pick_next();
    Process* a1 = avl.pick_next();
    CHECK_EQ(h1->pid, 20);
    CHECK_EQ(l1->pid, 20);
    CHECK_EQ(a1->pid, 20);

    Process* h2 = heap.pick_next();
    Process* l2 = list.pick_next();
    Process* a2 = avl.pick_next();
    CHECK_EQ(h2->pid, 10);
    CHECK_EQ(l2->pid, 10);
    CHECK_EQ(a2->pid, 10);

    Process* h3 = heap.pick_next();
    Process* l3 = list.pick_next();
    Process* a3 = avl.pick_next();
    CHECK_EQ(h3->pid, 30);
    CHECK_EQ(l3->pid, 30);
    CHECK_EQ(a3->pid, 30);

    CHECK(heap.empty());
    CHECK(list.empty());
    CHECK(avl.empty());
}

TEST_CASE("Scheduler_EmptyEdgeCases") {
    HeapScheduler heap;
    SortedListScheduler list;
    AvlScheduler avl;
    RoundRobinScheduler rr;

    CHECK(heap.empty());
    CHECK_EQ(heap.size(), 0);
    CHECK(heap.pick_next() == nullptr);
    CHECK(!heap.remove(1));

    CHECK(list.empty());
    CHECK_EQ(list.size(), 0);
    CHECK(list.pick_next() == nullptr);
    CHECK(!list.remove(1));

    CHECK(avl.empty());
    CHECK_EQ(avl.size(), 0);
    CHECK(avl.pick_next() == nullptr);
    CHECK(!avl.remove(1));

    CHECK(rr.empty());
    CHECK_EQ(rr.size(), 0);
    CHECK(rr.pick_next() == nullptr);
    CHECK(!rr.remove(1));
}

TEST_CASE("Scheduler_AvlStress_10000_RandomInsertsAndDeletes") {
    AvlScheduler avl(SchedKeyType::RemainingTime);
    RNG rng(777ULL);

    std::vector<Process> process_pool;
    process_pool.reserve(10000);

    std::vector<Pid> active_pids;
    std::string error_msg;

    for (int i = 0; i < 10000; ++i) {
        bool do_insert = active_pids.empty() || rng.bernoulli(0.55);

        if (do_insert) {
            Pid pid = static_cast<Pid>(process_pool.size() + 1);
            int burst = rng.uniform_int<int>(1, 100);
            process_pool.push_back({pid, 0, burst, burst, 1, -1, -1, ProcState::Ready});
            avl.add(&process_pool.back());
            active_pids.push_back(pid);
        } else {
            // Remove random active process
            size_t idx = rng.uniform_int<size_t>(0, active_pids.size() - 1);
            Pid target_pid = active_pids[idx];
            active_pids[idx] = active_pids.back();
            active_pids.pop_back();

            bool removed = avl.remove(target_pid);
            CHECK(removed);
        }

        // Verify AVL invariant periodically
        if (i % 1000 == 0) {
            CHECK(avl.is_balanced(&error_msg));
        }
    }

    CHECK(avl.is_balanced(&error_msg));
    CHECK_EQ(avl.size(), active_pids.size());

    // Drain remaining nodes via pick_next and check order
    int prev_key = -1;
    Pid prev_pid = -1;
    while (!avl.empty()) {
        Process* p = avl.pick_next();
        CHECK(p != nullptr);
        int key = p->remaining;
        if (prev_key != -1) {
            CHECK(key >= prev_key);
            if (key == prev_key) {
                CHECK(p->pid > prev_pid);
            }
        }
        prev_key = key;
        prev_pid = p->pid;
    }
    CHECK(avl.empty());
}

TEST_CASE("Scheduler_RoundRobin_Baseline") {
    std::vector<Process> procs = {{1, 0, 5, 5, 1, -1, -1, ProcState::New},
                                  {2, 0, 3, 3, 1, -1, -1, ProcState::New}};

    RoundRobinScheduler rr(2);  // Quantum = 2
    auto m = run_scheduler_simulation(rr, procs, SimulationMode::RoundRobin, 2);

    // P1 runs t=0..2 (rem=3)
    // P2 runs t=2..4 (rem=1)
    // P1 runs t=4..6 (rem=1)
    // P2 runs t=6..7 (finishes)
    // P1 runs t=7..8 (finishes)
    // Total simulated time = 8
    CHECK_EQ(m.total_simulated_time, 8);
    CHECK(m.context_switches >= 3);
}
