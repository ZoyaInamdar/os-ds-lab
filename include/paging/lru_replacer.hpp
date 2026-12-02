#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "paging/ipage_replacer.hpp"

/**
 * LruReplacer implements Least-Recently-Used page replacement using:
 * 1. A hand-written doubly linked list (most recently accessed page at head,
 *    least recently accessed page at tail).
 * 2. An unordered_map mapping page number to its corresponding Node* in the list.
 *
 * WHY THE MAP MUST STORE NODE POINTERS (Node*), NOT BOOLEANS:
 * When a cache hit occurs, we know the page is already resident, but we must
 * also promote it to the most-recent position (the head of the list) in O(1) time.
 * If the map only stored booleans (or if we only had a membership set), locating
 * where the page resides in the doubly linked list would require an O(N) linear
 * traversal from head to tail to find the node, degrading hit latency to O(N).
 * By storing a direct pointer to the Node in the hash map, we achieve O(1)
 * random-access to the exact node, allowing us to detach it from its current
 * position and splice it directly behind the head sentinel in O(1) pointer updates.
 */
class LruReplacer : public IPageReplacer {
   public:
    explicit LruReplacer(size_t capacity);
    ~LruReplacer() override;

    // Non-copyable to prevent pointer aliasing bugs
    LruReplacer(const LruReplacer&) = delete;
    LruReplacer& operator=(const LruReplacer&) = delete;

    bool access(int page) override;
    size_t frames_used() const override;
    size_t capacity() const override;
    std::string name() const override;
    std::vector<int> get_frames() const override;
    int last_evicted() const override { return last_evicted_; }

   private:
    struct Node {
        int page{0};
        Node* prev{nullptr};
        Node* next{nullptr};
        explicit Node(int p = 0) : page(p) {}
    };

    void detach(Node* node);
    void push_front(Node* node);

    size_t capacity_;
    int last_evicted_{-1};
    Node* head_sentinel_{nullptr};
    Node* tail_sentinel_{nullptr};
    std::unordered_map<int, Node*> node_map_;
};
