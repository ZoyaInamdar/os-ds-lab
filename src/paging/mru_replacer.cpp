#include "paging/mru_replacer.hpp"
#include "common/opcount.hpp"
#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

MruReplacer::MruReplacer(size_t capacity) : capacity_(capacity) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }
    head_sentinel_ = new Node(-1);
    tail_sentinel_ = new Node(-1);
    head_sentinel_->next = tail_sentinel_;
    tail_sentinel_->prev = head_sentinel_;
}

MruReplacer::~MruReplacer() {
    Node* curr = head_sentinel_;
    while (curr != nullptr) {
        Node* next = curr->next;
        delete curr;
        curr = next;
    }
}

void MruReplacer::detach(Node* node) {
    OS_COUNT_PTR(2);
    node->prev->next = node->next;
    node->next->prev = node->prev;
}

void MruReplacer::push_front(Node* node) {
    OS_COUNT_PTR(4);
    node->next = head_sentinel_->next;
    node->prev = head_sentinel_;
    head_sentinel_->next->prev = node;
    head_sentinel_->next = node;
}

bool MruReplacer::access(int page) {
    last_evicted_ = -1;
    OS_COUNT_HASH(1);
    auto it = node_map_.find(page);
    if (it != node_map_.end()) {
        // Cache Hit: promote to head (MRU)
        OS_COUNT_ROT_SWAP(1);
        Node* node = it->second;
        detach(node);
        push_front(node);
        return true;
    }

    // Cache Fault: check capacity limit
    if (node_map_.size() == capacity_) {
        // Evict MRU page at head (node right after head_sentinel_)
        OS_COUNT_PTR(1);
        Node* victim = head_sentinel_->next;
        last_evicted_ = victim->page;
        detach(victim);
        OS_COUNT_HASH(1);
        node_map_.erase(victim->page);
        delete victim;
    }

    // Allocate new node and insert at head (most recent)
    Node* new_node = new Node(page);
    push_front(new_node);
    OS_COUNT_HASH(1);
    node_map_[page] = new_node;
    OS_COUNT_MEM_SET(node_map_.size() * (sizeof(Node) + 32));

    return false;
}

std::vector<int> MruReplacer::get_frames() const {
    std::vector<int> frames;
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        frames.push_back(curr->page);
        curr = curr->next;
    }
    return frames;
}

size_t MruReplacer::frames_used() const {
    return node_map_.size();
}

size_t MruReplacer::capacity() const {
    return capacity_;
}

std::string MruReplacer::name() const {
    return "MRU";
}
