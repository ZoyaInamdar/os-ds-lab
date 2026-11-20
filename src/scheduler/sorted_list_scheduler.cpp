#include "scheduler/sorted_list_scheduler.hpp"
#include <cstddef>
#include <string>
#include <vector>

SortedListScheduler::SortedListScheduler(SchedKeyType key_type) : key_type_(key_type) {
    head_sentinel_ = new Node(nullptr);
    tail_sentinel_ = new Node(nullptr);
    head_sentinel_->next = tail_sentinel_;
    tail_sentinel_->prev = head_sentinel_;
}

SortedListScheduler::~SortedListScheduler() {
    Node* curr = head_sentinel_;
    while (curr != nullptr) {
        Node* next = curr->next;
        delete curr;
        curr = next;
    }
}

void SortedListScheduler::add(Process* p) {
    if (!p) return;

    Node* new_node = new Node(p);
    // Scan from head to tail to locate the first node that is greater than new_node
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_ && !process_less(p, curr->p, key_type_)) {
        curr = curr->next;
    }

    // Insert new_node right before curr
    new_node->next = curr;
    new_node->prev = curr->prev;
    curr->prev->next = new_node;
    curr->prev = new_node;

    size_++;
}

Process* SortedListScheduler::pick_next() {
    if (size_ == 0) {
        return nullptr;
    }

    Node* target = head_sentinel_->next;
    Process* p = target->p;

    // Unlink in O(1)
    head_sentinel_->next = target->next;
    target->next->prev = head_sentinel_;
    delete target;
    size_--;

    return p;
}

bool SortedListScheduler::remove(Pid pid) {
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

bool SortedListScheduler::empty() const {
    return size_ == 0;
}

size_t SortedListScheduler::size() const {
    return size_;
}

std::string SortedListScheduler::name() const {
    return "SortedListScheduler";
}

std::vector<Pid> SortedListScheduler::get_ready_pids() const {
    std::vector<Pid> pids;
    pids.reserve(size_);
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        pids.push_back(curr->p->pid);
        curr = curr->next;
    }
    return pids;
}
