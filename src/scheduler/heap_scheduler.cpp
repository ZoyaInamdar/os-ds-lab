#include "scheduler/heap_scheduler.hpp"
#include <utility>
#include <cstddef>
#include <string>
#include <vector>

HeapScheduler::HeapScheduler(SchedKeyType key_type) : key_type_(key_type) {}

void HeapScheduler::swap_nodes(size_t i, size_t j) {
    std::swap(heap_[i], heap_[j]);
    pid_to_idx_[heap_[i]->pid] = i;
    pid_to_idx_[heap_[j]->pid] = j;
}

void HeapScheduler::sift_up(size_t i) {
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (process_less(heap_[i], heap_[parent], key_type_)) {
            swap_nodes(i, parent);
            i = parent;
        } else {
            break;
        }
    }
}

void HeapScheduler::sift_down(size_t i) {
    size_t n = heap_.size();
    while (true) {
        size_t smallest = i;
        size_t left = 2 * i + 1;
        size_t right = 2 * i + 2;

        if (left < n && process_less(heap_[left], heap_[smallest], key_type_)) {
            smallest = left;
        }
        if (right < n && process_less(heap_[right], heap_[smallest], key_type_)) {
            smallest = right;
        }

        if (smallest != i) {
            swap_nodes(i, smallest);
            i = smallest;
        } else {
            break;
        }
    }
}

void HeapScheduler::add(Process* p) {
    if (!p) return;
    heap_.push_back(p);
    size_t idx = heap_.size() - 1;
    pid_to_idx_[p->pid] = idx;
    sift_up(idx);
}

Process* HeapScheduler::pick_next() {
    if (heap_.empty()) {
        return nullptr;
    }

    Process* root = heap_[0];
    pid_to_idx_.erase(root->pid);

    if (heap_.size() == 1) {
        heap_.pop_back();
        return root;
    }

    // Move last element to root and sift down
    heap_[0] = heap_.back();
    pid_to_idx_[heap_[0]->pid] = 0;
    heap_.pop_back();
    sift_down(0);

    return root;
}

bool HeapScheduler::remove(Pid pid) {
    auto it = pid_to_idx_.find(pid);
    if (it == pid_to_idx_.end()) {
        return false;
    }

    size_t idx = it->second;
    pid_to_idx_.erase(it);

    if (idx == heap_.size() - 1) {
        heap_.pop_back();
        return true;
    }

    Process* moved = heap_.back();
    heap_.pop_back();
    heap_[idx] = moved;
    pid_to_idx_[moved->pid] = idx;

    // Element may need to sift up or sift down
    if (idx > 0) {
        size_t parent = (idx - 1) / 2;
        if (process_less(heap_[idx], heap_[parent], key_type_)) {
            sift_up(idx);
            return true;
        }
    }
    sift_down(idx);
    return true;
}

bool HeapScheduler::empty() const {
    return heap_.empty();
}

size_t HeapScheduler::size() const {
    return heap_.size();
}

std::string HeapScheduler::name() const {
    return "HeapScheduler";
}

std::vector<Pid> HeapScheduler::get_ready_pids() const {
    std::vector<Pid> pids;
    pids.reserve(heap_.size());
    for (const auto* p : heap_) {
        pids.push_back(p->pid);
    }
    return pids;
}
