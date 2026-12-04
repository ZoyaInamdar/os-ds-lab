#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

#include "scheduler/ischeduler.hpp"
#include "scheduler/sched_common.hpp"

/**
 * AvlScheduler implements IScheduler using a self-balancing AVL tree.
 * - Keyed by (key, pid) so ties in key are strictly ordered by PID without duplicate keys.
 * - Guarantees O(log n) worst-case time for add, pick_next, and remove.
 * - Provides debug height-check and balance verification (is_balanced).
 */
class AvlScheduler : public IScheduler {
   public:
    explicit AvlScheduler(SchedKeyType key_type = SchedKeyType::RemainingTime);
    ~AvlScheduler() override;

    // Non-copyable
    AvlScheduler(const AvlScheduler&) = delete;
    AvlScheduler& operator=(const AvlScheduler&) = delete;

    void add(Process* p) override;
    Process* pick_next() override;
    bool remove(Pid pid) override;
    bool empty() const override;
    size_t size() const override;
    std::string name() const override;
    std::vector<Pid> get_ready_pids() const override;

    // Debug verification: asserts AVL balance factor in {-1, 0, 1}, accurate heights, and BST order
    bool is_balanced(std::string* error_msg = nullptr) const;
    int tree_height() const;

   private:
    struct AvlNode {
        Process* p{nullptr};
        int height{1};
        AvlNode* left{nullptr};
        AvlNode* right{nullptr};
        explicit AvlNode(Process* proc) : p(proc), height(1) {}
    };

    void collect_inorder(AvlNode* node, std::vector<Pid>& pids) const;

    static int height(AvlNode* n);
    static int balance_factor(AvlNode* n);
    static void update_height(AvlNode* n);
    static AvlNode* rotate_right(AvlNode* y);
    static AvlNode* rotate_left(AvlNode* x);
    static AvlNode* rebalance(AvlNode* node);
    static AvlNode* find_min(AvlNode* node);

    AvlNode* insert_node(AvlNode* node, Process* p);
    AvlNode* remove_node(AvlNode* node, Process* p, bool& removed);
    AvlNode* extract_min(AvlNode* node, Process*& out_proc);
    void destroy_tree(AvlNode* node);
    bool check_node(AvlNode* node, std::string* error_msg) const;

    SchedKeyType key_type_;//determines how nodes are ordered
    AvlNode* root_{nullptr};
    size_t size_{0};
    std::unordered_map<Pid, Process*> pid_to_proc_;//maps pid to its process pointer
};
