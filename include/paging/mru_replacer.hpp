#pragma once

#include "paging/ipage_replacer.hpp"
#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

/**
 * MruReplacer implements Most-Recently-Used page replacement.
 *
 * POLICY CONTRACT:
 * - On cache hit: promote accessed page to MRU position (head of list) in O(1).
 * - On cache fault when at capacity: evict the MOST recently used page (head of list).
 * - On cache fault with free frames: allocate and insert at head of list.
 *
 * ADVANTAGE ON CYCLIC LOOPS:
 * For sequential loops of length K > F (frame capacity), FIFO, LRU, and Clock experience
 * 100% miss rates (complete cyclic thrashing). MRU evicts the page just used, allowing
 * F - 1 pages to remain resident and hit on every subsequent loop iteration, achieving
 * a hit ratio of approximately (F - 1) / K > 0.
 */
class MruReplacer : public IPageReplacer {
public:
    explicit MruReplacer(size_t capacity);
    ~MruReplacer() override;

    MruReplacer(const MruReplacer&) = delete;
    MruReplacer& operator=(const MruReplacer&) = delete;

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

    size_t capacity_{0};
    int last_evicted_{-1};
    Node* head_sentinel_{nullptr};
    Node* tail_sentinel_{nullptr};
    std::unordered_map<int, Node*> node_map_;
};
