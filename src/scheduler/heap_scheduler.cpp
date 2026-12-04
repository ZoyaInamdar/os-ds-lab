#include "scheduler/heap_scheduler.hpp"
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "common/opcount.hpp"

//initialises key type, default is remaining time
HeapScheduler::HeapScheduler(SchedKeyType key_type) : key_type_(key_type) {}

//swaos the two process pointers in the heap and updates their position in hash map
void HeapScheduler::swap_nodes(size_t i, size_t j) {
    OS_COUNT_ROT_SWAP(1); //records one swap operation 
    OS_COUNT_PTR(2);//records 2 ptr access associated with the two heap entries being swapped
    std::swap(heap_[i], heap_[j]);
    OS_COUNT_HASH(2);//records the 2 hash-map lookup or update operations
    pid_to_idx_[heap_[i]->pid] = i;
    pid_to_idx_[heap_[j]->pid] = j;
    //after swapping the map must be updated
}

//restores the min heap property
void HeapScheduler::sift_up(size_t i) {
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        OS_COUNT_PTR(2);
        OS_COUNT_CMP(1);
        if (process_less(heap_[i], heap_[parent], key_type_)) {
            swap_nodes(i, parent);
            i = parent;
        } else {
            break;
        }
    }
}

//max heap
void HeapScheduler::sift_down(size_t i) {
    size_t n = heap_.size();
    while (true) {
        size_t smallest = i;
        size_t left = 2 * i + 1;
        size_t right = 2 * i + 2;

        if (left < n) {
            OS_COUNT_PTR(2);
            OS_COUNT_CMP(1);
            if (process_less(heap_[left], heap_[smallest], key_type_)) {
                smallest = left;
            }
        }
        if (right < n) {
            OS_COUNT_PTR(2);
            OS_COUNT_CMP(1);
            if (process_less(heap_[right], heap_[smallest], key_type_)) {
                smallest = right;
            }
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
    if (!p) return; //check whether ptr is valid
    OS_COUNT_PTR(1);
    heap_.push_back(p); //add process to end of vector
    
    //record its pid and index in map
    size_t idx = heap_.size() - 1;
    OS_COUNT_HASH(1);
    pid_to_idx_[p->pid] = idx;

    //call sift up to restor map 
    sift_up(idx);
    OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
}

//removes root bcs root has smallest scheduling key
Process* HeapScheduler::pick_next() {
    if (heap_.empty()) {
        return nullptr;
    }

    OS_COUNT_PTR(1);
    //storing root process bcs we need to return it
    Process* root = heap_[0];
    OS_COUNT_HASH(1);
    //removing root pid from map
    pid_to_idx_.erase(root->pid);

    if (heap_.size() == 1) {
        heap_.pop_back();
        OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
        return root;
    }

    // Move last element to root and sift down
    OS_COUNT_PTR(2);
    heap_[0] = heap_.back();
    OS_COUNT_HASH(1);
    pid_to_idx_[heap_[0]->pid] = 0;
    heap_.pop_back();
    sift_down(0);

    OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
    return root;
}

//can remove any process
bool HeapScheduler::remove(Pid pid) {
    OS_COUNT_HASH(1);
    auto it = pid_to_idx_.find(pid);
    if (it == pid_to_idx_.end()) {
        return false;
    }

    size_t idx = it->second;
    pid_to_idx_.erase(it);

    if (idx == heap_.size() - 1) {
        heap_.pop_back();
        OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
        return true;
    }

    OS_COUNT_PTR(2);
    Process* moved = heap_.back();
    heap_.pop_back();
    heap_[idx] = moved;
    OS_COUNT_HASH(1);
    pid_to_idx_[moved->pid] = idx;

    // Element may need to sift up or sift down
    if (idx > 0) {
        size_t parent = (idx - 1) / 2;
        OS_COUNT_PTR(2);
        OS_COUNT_CMP(1);
        if (process_less(heap_[idx], heap_[parent], key_type_)) {
            sift_up(idx);
            OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
            return true;
        }
    }
    sift_down(idx);
    OS_COUNT_MEM_SET(heap_.capacity() * sizeof(Process*) + pid_to_idx_.size() * 32);
    return true;
}

bool HeapScheduler::empty() const { return heap_.empty(); }

size_t HeapScheduler::size() const { return heap_.size(); }

std::string HeapScheduler::name() const { return "HeapScheduler"; }

std::vector<Pid> HeapScheduler::get_ready_pids() const {
    std::vector<Pid> pids;
    pids.reserve(heap_.size());
    for (const auto* p : heap_) {
        pids.push_back(p->pid);
    }
    return pids;
}
