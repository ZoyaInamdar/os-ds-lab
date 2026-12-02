#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "scheduler/ischeduler.hpp"

/**
 * RoundRobinScheduler implements IScheduler as a FIFO queue of ready processes
 * with a configurable time quantum. Serves as a baseline scheduler.
 */
class RoundRobinScheduler : public IScheduler {
   public:
    explicit RoundRobinScheduler(int quantum = 2);
    ~RoundRobinScheduler() override;

    // Non-copyable
    RoundRobinScheduler(const RoundRobinScheduler&) = delete;
    RoundRobinScheduler& operator=(const RoundRobinScheduler&) = delete;

    void add(Process* p) override;
    Process* pick_next() override;
    bool remove(Pid pid) override;
    bool empty() const override;
    size_t size() const override;
    std::string name() const override;
    std::vector<Pid> get_ready_pids() const override;

    int quantum() const { return quantum_; }
    void set_quantum(int q) { quantum_ = q; }

   private:
    struct Node {
        Process* p{nullptr};
        Node* prev{nullptr};
        Node* next{nullptr};
        explicit Node(Process* proc) : p(proc) {}
    };

    int quantum_{2};
    Node* head_sentinel_{nullptr};
    Node* tail_sentinel_{nullptr};
    size_t size_{0};
};
