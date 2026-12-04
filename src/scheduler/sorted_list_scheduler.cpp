#include "scheduler/sorted_list_scheduler.hpp"

#include <cstddef>
#include <string>
#include <vector>

#include "common/opcount.hpp"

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
    while (curr != tail_sentinel_) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (process_less(p, curr->p, key_type_)) {
            break;
        }
        curr = curr->next;
    }

    // Insert new_node right before curr
    OS_COUNT_PTR(4);
    new_node->next = curr;
    new_node->prev = curr->prev;
    curr->prev->next = new_node;
    curr->prev = new_node;

    size_++;
    OS_COUNT_MEM_SET(size_ * sizeof(Node));
}

//already sorted so first node deleted thats wyhy O(1)
Process* SortedListScheduler::pick_next() {
    if (size_ == 0) {
        return nullptr;
    }

    Node* target = head_sentinel_->next;
    Process* p = target->p;

    // Unlink in O(1)
    OS_COUNT_PTR(2);
    head_sentinel_->next = target->next;
    target->next->prev = head_sentinel_;
    delete target;
    size_--;
    OS_COUNT_MEM_SET(size_ * sizeof(Node));

    return p;
}

//removes process using pid
bool SortedListScheduler::remove(Pid pid) {
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        OS_COUNT_PTR(1);
        OS_COUNT_CMP(1);
        if (curr->p && curr->p->pid == pid) {
            OS_COUNT_PTR(2);
            curr->prev->next = curr->next;
            curr->next->prev = curr->prev;
            delete curr;
            size_--;
            OS_COUNT_MEM_SET(size_ * sizeof(Node));
            return true;
        }
        curr = curr->next;
    }
    return false;
}

bool SortedListScheduler::empty() const { return size_ == 0; }

size_t SortedListScheduler::size() const { return size_; }

std::string SortedListScheduler::name() const { return "SortedListScheduler"; }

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
