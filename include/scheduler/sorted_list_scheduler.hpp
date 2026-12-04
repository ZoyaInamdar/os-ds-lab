#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "scheduler/ischeduler.hpp"
#include "scheduler/sched_common.hpp"

/**
 * SortedListScheduler implements IScheduler using a hand-written doubly linked list
 * maintained in sorted order of (key, pid).
 * - add(p): O(n) linear scan to find sorted insertion position.
 * - pick_next(): O(1) removal of the lowest (key, pid) process at the front.
 * - remove(pid): O(n) search and unlink.
 */
class SortedListScheduler : public IScheduler {
   public:
    explicit SortedListScheduler(SchedKeyType key_type = SchedKeyType::RemainingTime);
    ~SortedListScheduler() override;

    // Non-copyable
    SortedListScheduler(const SortedListScheduler&) = delete;
    SortedListScheduler& operator=(const SortedListScheduler&) = delete;

    void add(Process* p) override;
    Process* pick_next() override;
    bool remove(Pid pid) override;
    bool empty() const override;
    size_t size() const override;
    std::string name() const override;
    std::vector<Pid> get_ready_pids() const override;

   private:
    struct Node {
        Process* p{nullptr};
        Node* prev{nullptr};
        Node* next{nullptr};
        explicit Node(Process* proc) : p(proc) {}
    };

    SchedKeyType key_type_;//tells us how to compare processes
    Node* head_sentinel_{nullptr};//dummy node at beg
    Node* tail_sentinel_{nullptr};//dummy node at end
    size_t size_{0};//no of actual process nodes
};
