#include "scheduler/avl_scheduler.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

#include "common/opcount.hpp"

AvlScheduler::AvlScheduler(SchedKeyType key_type) : key_type_(key_type) {}

AvlScheduler::~AvlScheduler() { destroy_tree(root_); }

void AvlScheduler::destroy_tree(AvlNode* node) {
    if (node) {
        destroy_tree(node->left);
        destroy_tree(node->right);
        delete node;
    }
}

int AvlScheduler::height(AvlNode* n) { 
    return n ? n->height : 0; 
}

//root balance factor, must have factor of -1,0 or +1
int AvlScheduler::balance_factor(AvlNode* n) { 
    return n ? height(n->left) - height(n->right) : 0; 
}

void AvlScheduler::update_height(AvlNode* n) {
    if (n) {
        n->height = 
        1 + std::max(
            height(n->left), 
            height(n->right)
        );
    }
}

//left child moves up and og root moves down to right
AvlScheduler::AvlNode* AvlScheduler::rotate_right(AvlNode* y) {
    OS_COUNT_ROT_SWAP(1);
    OS_COUNT_PTR(4);
    AvlNode* x = y->left;
    AvlNode* t2 = x->right;

    x->right = y;
    y->left = t2;

    update_height(y);
    update_height(x);

    return x;
}

//right child mpves up and og root moves down to left
AvlScheduler::AvlNode* AvlScheduler::rotate_left(AvlNode* x) {
    OS_COUNT_ROT_SWAP(1);
    OS_COUNT_PTR(4);
    AvlNode* y = x->right;
    AvlNode* t2 = y->left;

    y->left = x;
    x->right = t2;

    update_height(x);
    update_height(y);

    return y;
}

AvlScheduler::AvlNode* AvlScheduler::rebalance(AvlNode* node) {
    if (!node) return nullptr;

    update_height(node);
    int bf = balance_factor(node);

    // Left heavy
    if (bf > 1) {
        if (balance_factor(node->left) < 0) {
            node->left = rotate_left(node->left);  // Left-Right case
        }
        return rotate_right(node);  // Left-Left case
    }

    // Right heavy
    if (bf < -1) {
        if (balance_factor(node->right) > 0) {
            node->right = rotate_right(node->right);  // Right-Left case
        }
        return rotate_left(node);  // Right-Right case
    }

    return node;
}

AvlScheduler::AvlNode* AvlScheduler::find_min(AvlNode* node) {
    AvlNode* curr = node;
    while (curr && curr->left != nullptr) {
        OS_COUNT_PTR(1);
        curr = curr->left;
    }
    return curr;
}

AvlScheduler::AvlNode* AvlScheduler::insert_node(AvlNode* node, Process* p) {
    if (!node) {
        return new AvlNode(p);
    }

    OS_COUNT_PTR(1);
    OS_COUNT_CMP(1);
    if (process_less(p, node->p, key_type_)) {
        node->left = insert_node(node->left, p);
    } else {
        node->right = insert_node(node->right, p);
    }

    return rebalance(node);
}

void AvlScheduler::add(Process* p) {
    if (!p) return;
    root_ = insert_node(root_, p);
    OS_COUNT_HASH(1);
    pid_to_proc_[p->pid] = p;
    size_++;
    OS_COUNT_MEM_SET(size_ * sizeof(AvlNode) + pid_to_proc_.size() * 32);
}

AvlScheduler::AvlNode* AvlScheduler::extract_min(AvlNode* node, Process*& out_proc) {
    if (!node) {
        out_proc = nullptr;
        return nullptr;
    }

    OS_COUNT_PTR(1);
    if (node->left == nullptr) {
        out_proc = node->p;
        AvlNode* right_child = node->right;
        delete node;
        return right_child;
    }

    node->left = extract_min(node->left, out_proc);
    return rebalance(node);
}

Process* AvlScheduler::pick_next() {
    if (!root_) {
        return nullptr;
    }

    Process* p = nullptr;
    root_ = extract_min(root_, p);
    if (p) {
        OS_COUNT_HASH(1);
        pid_to_proc_.erase(p->pid);
        size_--;
        OS_COUNT_MEM_SET(size_ * sizeof(AvlNode) + pid_to_proc_.size() * 32);
    }
    return p;
}

AvlScheduler::AvlNode* AvlScheduler::remove_node(AvlNode* node, Process* p, bool& removed) {
    if (!node) {
        return nullptr;
    }

    OS_COUNT_PTR(1);
    OS_COUNT_CMP(1);
    if (process_less(p, node->p, key_type_)) {
        node->left = remove_node(node->left, p, removed);
    } else {
        OS_COUNT_CMP(1);
        if (process_less(node->p, p, key_type_)) {
            node->right = remove_node(node->right, p, removed);
        } else {
            // Node found
            removed = true;
            if (!node->left || !node->right) {
                AvlNode* child = node->left ? node->left : node->right;
                delete node;
                return child;
            } else {
                // Node with two children: replace with inorder successor
                AvlNode* succ = find_min(node->right);
                node->p = succ->p;
                bool dummy = false;
                node->right = remove_node(node->right, succ->p, dummy);
            }
        }
    }

    return rebalance(node);
}

bool AvlScheduler::remove(Pid pid) {
    OS_COUNT_HASH(1);
    auto it = pid_to_proc_.find(pid);
    if (it == pid_to_proc_.end()) {
        return false;
    }

    Process* p = it->second;
    pid_to_proc_.erase(it);

    bool removed = false;
    root_ = remove_node(root_, p, removed);
    if (removed) {
        size_--;
        OS_COUNT_MEM_SET(size_ * sizeof(AvlNode) + pid_to_proc_.size() * 32);
    }
    return removed;
}

bool AvlScheduler::empty() const { return size_ == 0; }

size_t AvlScheduler::size() const { return size_; }

std::string AvlScheduler::name() const { return "AvlScheduler"; }

void AvlScheduler::collect_inorder(AvlNode* node, std::vector<Pid>& pids) const {
    if (!node) return;
    collect_inorder(node->left, pids);
    pids.push_back(node->p->pid);
    collect_inorder(node->right, pids);
}

std::vector<Pid> AvlScheduler::get_ready_pids() const {
    std::vector<Pid> pids;
    pids.reserve(pid_to_proc_.size());
    collect_inorder(root_, pids);
    return pids;
}

int AvlScheduler::tree_height() const { return height(root_); }

bool AvlScheduler::check_node(AvlNode* node, std::string* error_msg) const {
    if (!node) return true;

    int lh = height(node->left);
    int rh = height(node->right);
    int expected_h = 1 + std::max(lh, rh);
    if (node->height != expected_h) {
        if (error_msg) {
            std::ostringstream oss;
            oss << "Node height mismatch: got " << node->height << ", expected " << expected_h;
            *error_msg = oss.str();
        }
        return false;
    }

    int bf = lh - rh;
    if (std::abs(bf) > 1) {
        if (error_msg) {
            std::ostringstream oss;
            oss << "Node balance factor out of range: " << bf;
            *error_msg = oss.str();
        }
        return false;
    }

    if (node->left && !process_less(node->left->p, node->p, key_type_)) {
        if (error_msg) *error_msg = "BST invariant violated on left child";
        return false;
    }

    if (node->right && !process_less(node->p, node->right->p, key_type_)) {
        if (error_msg) *error_msg = "BST invariant violated on right child";
        return false;
    }

    return check_node(node->left, error_msg) && check_node(node->right, error_msg);
}

bool AvlScheduler::is_balanced(std::string* error_msg) const {
    return check_node(root_, error_msg);
}


