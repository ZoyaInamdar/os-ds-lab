#include "paging/lru_replacer.hpp"
#include "common/opcount.hpp"
#include <stdexcept>
#include <cstddef>
#include <string>
#include <vector>

LruReplacer::LruReplacer(size_t capacity) : capacity_(capacity) {
    if (capacity == 0) {
        throw std::invalid_argument("Capacity must be at least 1");
    }
    // Initialize sentinel nodes to avoid boundary null checks
    head_sentinel_ = new Node(-1);
    tail_sentinel_ = new Node(-1);
    head_sentinel_->next = tail_sentinel_;
    tail_sentinel_->prev = head_sentinel_;
}

LruReplacer::~LruReplacer() {
    // Delete all nodes in the list including sentinels
    Node* curr = head_sentinel_;
    while (curr != nullptr) {
        Node* next = curr->next;
        delete curr;
        curr = next;
    }
}

void LruReplacer::detach(Node* node) {
    // Unlink node from its current position in O(1)
    OS_COUNT_PTR(2);
    node->prev->next = node->next;
    node->next->prev = node->prev;
}

void LruReplacer::push_front(Node* node) {
    // Insert node right after head sentinel (most recent position) in O(1)
    OS_COUNT_PTR(4);
    node->next = head_sentinel_->next;
    node->prev = head_sentinel_;
    head_sentinel_->next->prev = node;
    head_sentinel_->next = node;
}

bool LruReplacer::access(int page) {
    last_evicted_ = -1;
    OS_COUNT_HASH(1);
    auto it = node_map_.find(page);
    if (it != node_map_.end()) {
        // Cache Hit: direct pointer lookup via node_map_ allows O(1) promotion
        OS_COUNT_ROT_SWAP(1);
        Node* node = it->second;
        detach(node);
        push_front(node);
        return true;
    }

    // Cache Fault: check capacity limit
    if (node_map_.size() == capacity_) {
        // Evict LRU page at tail (node preceding tail_sentinel_) in O(1)
        OS_COUNT_PTR(1);
        Node* victim = tail_sentinel_->prev;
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

std::vector<int> LruReplacer::get_frames() const {
    std::vector<int> frames;
    Node* curr = head_sentinel_->next;
    while (curr != tail_sentinel_) {
        frames.push_back(curr->page);
        curr = curr->next;
    }
    return frames;
}

size_t LruReplacer::frames_used() const {
    return node_map_.size();
}

size_t LruReplacer::capacity() const {
    return capacity_;
}

std::string LruReplacer::name() const {
    return "LRU";
}
