#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "scheduler/ischeduler.hpp"
#include "scheduler/sched_common.hpp"

/**
 * HeapScheduler implements IScheduler using a binary min-heap.
 * - Keyed by configurable SchedKeyType (e.g. remaining time or priority).
 * - Ties are broken by PID (lower PID first).
 * - Maintains a pid -> heap index map updated on every swap, ensuring remove(pid)
 *   runs in O(log n) time rather than O(n).
 */
class HeapScheduler : public IScheduler {
   public:
    explicit HeapScheduler(SchedKeyType key_type = SchedKeyType::RemainingTime);

    void add(Process* p) override;
    Process* pick_next() override;
    bool remove(Pid pid) override;
    bool empty() const override;
    size_t size() const override;
    std::string name() const override;
    std::vector<Pid> get_ready_pids() const override;

   private:
    void swap_nodes(size_t i, size_t j);
    void sift_up(size_t i);
    void sift_down(size_t i);

    SchedKeyType key_type_; //which scheduling key we are gonna use
    std::vector<Process*> heap_;//stores process pointers in heap order
    std::unordered_map<Pid, size_t> pid_to_idx_;//stores pid in its curr index in heap
};
