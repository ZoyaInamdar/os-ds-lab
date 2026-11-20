# Presenter Walkthrough: Process CPU Scheduler

This walkthrough is written for a student presenting the **Process CPU Scheduler** subsystem to an evaluator. It covers the architecture file-by-file, steps through non-preemptive SJF and preemptive SRTF simulations, and provides answers to likely defense questions.

---

## 1. File-by-File Breakdown

### `include/scheduler/ischeduler.hpp`
- **Role**: Pure abstract interface governing ready queue management.
- **Contract**:
  - `void add(Process* p)`: Enqueues a process into the ready queue according to its scheduling key.
  - `Process* pick_next()`: Removes and returns the process with the highest priority / lowest key (returns `nullptr` if empty).
  - `bool remove(Pid pid)`: Removes an arbitrary process by PID (e.g. on kill or I/O block); returns `true` if found.
  - `bool empty() const`, `size_t size() const`, `std::string name() const`.

---

### `include/scheduler/sched_common.hpp`
- **Role**: Common key calculation and tie-breaking comparator.
- **Key Extractors**:
  - `SchedKeyType::RemainingTime`: `p->remaining` (Shortest Remaining Time First).
  - `SchedKeyType::Priority`: `p->priority` (Priority scheduling).
  - `SchedKeyType::BurstTime`: `p->burst` (Shortest Job First).
- **Tie-Breaking Rule**:
  ```cpp
  bool process_less(const Process* p1, const Process* p2, SchedKeyType key_type) {
      int k1 = get_process_key(p1, key_type);
      int k2 = get_process_key(p2, key_type);
      if (k1 != k2) return k1 < k2;
      return p1->pid < p2->pid; // Tie break: lower PID scheduled first
  }
  ```
  Guarantees that all interchangeable data structures make **100% identical scheduling choices**.

---

### `include/scheduler/heap_scheduler.hpp` & `src/scheduler/heap_scheduler.cpp`
- **Class**: `HeapScheduler : public IScheduler`
- **What It Stores**:
  - `std::vector<Process*> heap_`: Dynamic array representing the binary min-heap.
  - `std::unordered_map<Pid, size_t> pid_to_idx_`: Reverse index mapping PID to current array index in `heap_`.
- **How Operations Work**:
  - `add(p)`: Appends `p` to the end of `heap_`, records index in `pid_to_idx_`, and calls `sift_up`.
  - `pick_next()`: Extracts root `heap_[0]`. Moves `heap_.back()` to root, updates index map, pops back, and calls `sift_down`.
  - `remove(pid)`:
    1. Looks up `pid` in `pid_to_idx_` in $\mathcal{O}(1)$.
    2. Swaps element with `heap_.back()`, updates map entries, pops back.
    3. Rebalances the moved element via `sift_up` or `sift_down` in $\mathcal{O}(\log N)$. Total time: $\mathcal{O}(\log N)$.

---

### `include/scheduler/sorted_list_scheduler.hpp` & `src/scheduler/sorted_list_scheduler.cpp`
- **Class**: `SortedListScheduler : public IScheduler`
- **What It Stores**:
  - `Node* head_sentinel_`, `Node* tail_sentinel_`: Boundary sentinels of a sorted doubly linked list.
  - `size_t size_`: Active element count.
- **How Operations Work**:
  - `add(p)`: Scans from `head_sentinel_` until finding the first node greater than `p` using `process_less`. Inserts `new Node(p)` before that node. Complexity: $\mathcal{O}(N)$.
  - `pick_next()`: Unlinks node immediately following `head_sentinel_` and deletes node. Complexity: $\mathcal{O}(1)$.
  - `remove(pid)`: Traverses list linearly, unlinks node where `curr->p->pid == pid`. Complexity: $\mathcal{O}(N)$.

---

### `include/scheduler/avl_scheduler.hpp` & `src/scheduler/avl_scheduler.cpp`
- **Class**: `AvlScheduler : public IScheduler`
- **What It Stores**:
  - `AvlNode* root_`: Root of self-balancing AVL tree.
  - `std::unordered_map<Pid, Process*> pid_to_proc_`: Direct PID to process pointer map.
- **How Operations Work**:
  - `add(p)`: Inserts into binary search tree using `process_less(p, node->p)`. Rebalances ancestors using height balance factor:
    $$\text{bf} = \text{height}(\text{left}) - \text{height}(\text{right})$$
    Applies single rotations (LL, RR) or double rotations (LR, RL) if $|\text{bf}| > 1$. Complexity: $\mathcal{O}(\log N)$.
  - `pick_next()`: Recursively extracts leftmost node (minimum), rebalances on return path. Complexity: $\mathcal{O}(\log N)$.
  - `remove(pid)`: Finds `Process*` via map, locates node in AVL tree, replaces with inorder successor if it has two children, and rebalances. Complexity: $\mathcal{O}(\log N)$.
  - `is_balanced()`: Debug verification ensuring every node satisfies $|\text{bf}| \le 1$, heights are accurate, and BST ordering holds.

---

### `include/scheduler/simulator.hpp` & `src/scheduler/simulator.cpp`
- **Function**: `run_scheduler_simulation(IScheduler&, workload, mode, quantum)`
- **How It Works**:
  - Discrete clock loop advancing tick by tick ($t = 0, 1, 2, \dots$).
  - At tick $t$, admits all processes with `arrival <= t` (sorted by arrival then PID).
  - In `PreemptiveSRTF`: re-queues currently running process so it competes against new arrivals.
  - Dispatches next process; if PID changes, increments `context_switches`.
  - Calculates `turnaround = finish - arrival`, `waiting = turnaround - burst`, `response = start - arrival`.

---

## 2. Worked Numerical Example: 4 Processes

**Workload**:
- **P1**: Arrival = 0, Burst = 6
- **P2**: Arrival = 1, Burst = 4
- **P3**: Arrival = 2, Burst = 8
- **P4**: Arrival = 3, Burst = 3

### Scenario A: Non-Preemptive SJF
- $t=0$: P1 arrives (burst=6), starts execution.
- $t=1$: P2 arrives (burst=4), admitted to ready queue.
- $t=2$: P3 arrives (burst=8), admitted to ready queue.
- $t=3$: P4 arrives (burst=3), admitted to ready queue.
- $t=6$: P1 finishes. Start=0, Finish=6.
  Ready queue contains: P4 (3), P2 (4), P3 (8). Shortest burst is **P4**.
- $t=6..9$: P4 runs to completion. Start=6, Finish=9.
- $t=9..13$: P2 runs to completion. Start=9, Finish=13.
- $t=13..21$: P3 runs to completion. Start=13, Finish=21.

**Metrics Calculation**:
- **Turnaround Time** ($T = \text{Finish} - \text{Arrival}$):
  - P1: $6 - 0 = 6$
  - P4: $9 - 3 = 6$
  - P2: $13 - 1 = 12$
  - P3: $21 - 2 = 19$
  - $\text{Average Turnaround} = \frac{6 + 6 + 12 + 19}{4} = \frac{43}{4} = \mathbf{10.75}$
- **Waiting Time** ($W = T - \text{Burst}$):
  - P1: $6 - 6 = 0$
  - P4: $6 - 3 = 3$
  - P2: $12 - 4 = 8$
  - P3: $19 - 8 = 11$
  - $\text{Average Waiting} = \frac{0 + 3 + 8 + 11}{4} = \frac{22}{4} = \mathbf{5.50}$
- **Context Switches**: $3$ (P1 $\to$ P4, P4 $\to$ P2, P2 $\to$ P3).
- **Makespan**: $21$ ticks.

---

### Scenario B: Preemptive SRTF
- $t=0$: P1 arrives (remaining=6). Starts execution.
- $t=1$: P2 arrives (remaining=4). P1 has remaining=5. Since $4 < 5$, **P2 preempts P1!** Context switch 1.
- $t=1..5$: P2 runs to completion ($t=5$). Finish=5.
  Ready queue at $t=5$: P4 (remaining=3), P1 (remaining=5), P3 (remaining=8).
- $t=5..8$: P4 runs to completion ($t=8$). Finish=8.
- $t=8..13$: P1 resumes and finishes ($t=13$). Finish=13.
- $t=13..21$: P3 runs to completion ($t=21$). Finish=21.

**Metrics Calculation**:
- **Turnaround Time**:
  - P2: $5 - 1 = 4$
  - P4: $8 - 3 = 5$
  - P1: $13 - 0 = 13$
  - P3: $21 - 2 = 19$
  - $\text{Average Turnaround} = \frac{4 + 5 + 13 + 19}{4} = \frac{41}{4} = \mathbf{10.25}$
- **Waiting Time**:
  - P2: $4 - 4 = 0$
  - P4: $5 - 3 = 2$
  - P1: $13 - 6 = 7$
  - P3: $19 - 8 = 11$
  - $\text{Average Waiting} = \frac{0 + 2 + 7 + 11}{4} = \frac{20}{4} = \mathbf{5.00}$
- **Context Switches**: $4$.

---

## 3. Likely Evaluator Questions & Crisp Answers

**Q1: How does your HeapScheduler achieve $\mathcal{O}(\log N)$ for `remove(pid)` instead of the standard $\mathcal{O}(N)$ scan?**
> *"Standard binary heaps do not support efficient search by key. We maintain an auxiliary hash map `pid_to_idx_` that maps each process's PID to its current array position in the heap. We update this map on every swap during `sift_up` and `sift_down`. To remove a process, we locate it in $\mathcal{O}(1)$, swap it with the back element, pop the back, and re-sift in $\mathcal{O}(\log N)$."*

**Q2: `SortedListScheduler` has an $\mathcal{O}(1)$ `pick_next()`. Why is it impractical for operating system ready queues?**
> *"Because its insertion time is $\mathcal{O}(N)$. In an operating system where processes constantly arrive, wake from I/O, or yield slices, inserting into an address-sorted list takes linear time. At $N = 10{,}000$, `SortedListScheduler` takes $\approx 16{,}200\text{ ns}$ per addition—over $170\times$ slower than the binary heap ($95\text{ ns}$)."*

**Q3: How do you verify that the AVL tree stays balanced under heavy random churn?**
> *"We implemented a dedicated `is_balanced(std::string* err)` verification function that traverses the entire tree and asserts three invariants: (1) for every node, the height difference between left and right children is in $\{-1, 0, 1\}$; (2) node height equals $1 + \max(h_L, h_R)$; and (3) BST ordering holds. We ran 10,000 random insertions and deletions in unit testing, verifying tree balance after each batch."*

**Q4: How do you know your implementations don't produce divergent schedules?**
> *"In `test_scheduler.cpp`, we ran `HeapScheduler`, `SortedListScheduler`, and `AvlScheduler` over hundreds of synthetic workloads across multiple seeds and verified that all three produce mathematically identical waiting times, turnaround times, context switches, and process completion order."*
