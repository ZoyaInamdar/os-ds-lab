#include "scheduler/round_robin_scheduler.hpp"
#include <cstddef>
#include <string>
#include <vector>

RoundRobinScheduler::RoundRobinScheduler(int quantum) : quantum_(quantum) {
    head_sentinel_ = new Node(nullptr);
    tail_sentinel_ = new Node(nullptr);
    head_sentinel_->next = tail_sentinel_;
    tail_sentinel_->prev = head_sentinel_;
}

RoundRobinScheduler::~RoundRobinScheduler() {
    Node* curr = head_sentinel_;
    while (curr != nullptr) {
        Node* next = curr->next;
        delete curr;
        curr = next;
    }
}

void RoundRobinScheduler::add(Process* p) {
    if (!p) return;
    // Enqueue at tail of queue
    Node* new_node = new Node(p);
    new_node->prev = tail_sentinel_->prev;
    new_node->next = tail_sentinel_;
    tail_sentinel_->prev->next = new_node;
    tail_sentinel_->prev = new_node;
    size_++;
}

Process* RoundRobinScheduler::pick_next() {
    if (size_ == 0) {
        return nullptr;
    }

    // Dequeue from head of queue
    Node* target = head_sentinel_->next;
    Process* p = target->p;

    head_sentinel_->next = target->next;
    target->next->prev = head_sentinel_;
    delete target;
    size_--;

    return p;
}

bool RoundRobinScheduler::remove(Pid pid) {
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        if (curr->p && curr->p->pid == pid) {
            curr->prev->next = curr->next;
            curr->next->prev = curr->prev;
            delete curr;
            size_--;
            return true;
        }
        curr = curr->next;
    }
    return false;
}

bool RoundRobinScheduler::empty() const {
    return size_ == 0;
}

size_t RoundRobinScheduler::size() const {
    return size_;
}

std::string RoundRobinScheduler::name() const {
    return "RoundRobinScheduler";
}

std::vector<Pid> RoundRobinScheduler::get_ready_pids() const {
    std::vector<Pid> pids;
    pids.reserve(size_);
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        pids.push_back(curr->p->pid);
        curr = curr->next;
    }
    return pids;
}
