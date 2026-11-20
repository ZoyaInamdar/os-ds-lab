# Presenter Walkthrough: Deadlock Detection & Avoidance

This walkthrough is written for a student presenting the **Deadlock Detection & Avoidance** subsystem to an evaluator or technical audience. It covers the bipartite Resource Allocation Graph (RAG), 3-color DFS cycle detection, Dijkstra's Banker's Algorithm, worked numerical examples, and crisp answers to likely defense questions.

---

## 1. File-by-File Breakdown

### `include/deadlock/ideadlock_detector.hpp`
- **Role**: Pure abstract interface for graph-based deadlock detection algorithms.
- **Contract**:
  - `void add_process(Pid p)`: Adds process node $P$ to the Resource Allocation Graph (RAG).
  - `void add_resource(int r)`: Adds single-unit resource node $R$ to the RAG.
  - `void add_request_edge(Pid p, int r)`: Adds directed edge $P \to R$ (Process $P$ is blocked waiting for Resource $R$).
  - `void add_assignment_edge(int r, Pid p)`: Adds directed edge $R \to P$ (Resource $R$ is currently held by Process $P$).
  - `void remove_edge_request(Pid p, int r)`: Cancels or satisfies a pending request.
  - `void remove_edge_assignment(int r, Pid p)`: Releases a held resource.
  - `std::vector<Pid> detect()`: Executes cycle detection over the directed graph. Returns the sorted list of PIDs involved in a deadlock cycle, or an empty vector if no cycle exists.
  - `std::string name() const`: Identifier (`"AdjListDetector"`, `"AdjMatrixDetector"`).

---

### `include/deadlock/adj_list_detector.hpp` & `src/deadlock/adj_list_detector.cpp`
- **Class**: `AdjListDetector : public IDeadlockDetector`
- **What It Stores**:
  - `NodeKey`: Bipartite node identifier separating processes from resources:
    ```cpp
    struct NodeKey {
        bool is_process{true}; // true = PID, false = Resource ID
        int id{0};
    };
    ```
  - `std::map<NodeKey, std::set<NodeKey>> adj_`: Adjacency list mapping each node to its set of outgoing directed neighbors.
- **How Cycle Detection Works (`detect()` & `dfs()`)**:
  - Uses Depth-First Search with **Tri-Color Marking**:
    - **0 = White (Unvisited)**: Node has not been encountered yet.
    - **1 = Gray (Visiting / Active on Recursion Stack)**: Ancestor in the current DFS path.
    - **2 = Black (Fully Visited)**: Node and all its downstream subtrees have been completely explored.
  - **Cycle Rule**: If DFS follows an edge $(u, v)$ and finds that $v$ is **Gray**, a directed **back-edge** to an ancestor has been found $\implies$ **A cycle exists!**
  - **Cycle Extraction**: The current recursion path is preserved in `std::vector<NodeKey> path`. When a back-edge to $v$ is hit, nodes from $v$ to the top of `path` are extracted, filtered for `is_process == true`, sorted, and returned.
  - Complexity: Time $\mathcal{O}(V + E)$, Space $\mathcal{O}(V + E)$.

---

### `include/deadlock/adj_matrix_detector.hpp` & `src/deadlock/adj_matrix_detector.cpp`
- **Class**: `AdjMatrixDetector : public IDeadlockDetector`
- **What It Stores**:
  - `std::set<NodeKey> node_set_`: Active set of unique process and resource nodes.
  - `std::set<std::pair<NodeKey, NodeKey>> edge_set_`: Active set of directed edges.
- **How Operations Work**:
  - `detect()`:
    1. Extracts $N = |\text{node\_set\_}|$ nodes into a sorted array.
    2. Builds an $N \times N$ dense adjacency matrix:
       `std::vector<std::vector<bool>> matrix(N, std::vector<bool>(N, false));`
    3. Traverses rows $0 \le u < N$ using the exact same **White/Gray/Black DFS logic**.
    4. Produces **100% bit-for-bit identical deadlock cycle results** to `AdjListDetector`.
  - Complexity: Time $\mathcal{O}(V^2)$, Space $\mathcal{O}(V^2)$.

---

### `include/deadlock/bankers_algorithm.hpp` & `src/deadlock/bankers_algorithm.cpp`
- **Class**: `BankersAlgorithm` (Deadlock Avoidance)
- **Role**: Implements Dijkstra's Banker's Algorithm for multi-instance resource systems. Operates proactively to ensure the system never enters an unsafe state.
- **What It Stores**:
  - `std::vector<Pid> pids_`: Active processes ($P$).
  - `std::vector<int> available_`: Available instances vector of size $R$ (resource types).
  - `std::vector<std::vector<int>> max_`: Maximum demand matrix ($P \times R$).
  - `std::vector<std::vector<int>> allocation_`: Currently allocated resources ($P \times R$).
  - `std::vector<std::vector<int>> need_`: Remaining need matrix ($P \times R$), where:
    $$\text{need}[i][j] = \text{max}[i][j] - \text{allocation}[i][j]$$
- **How Operations Work**:
  - `bool is_safe(std::vector<Pid>* safe_sequence) const`:
    1. Initializes `work = available_` and `finish[0...P-1] = false`.
    2. Outer loop repeats while `completed < P`:
       - Scans uncompleted processes $i \in [0, P-1]$:
       - Checks if $\text{need}[i][j] \le \text{work}[j]$ for all resource types $j \in [0, R-1]$.
       - If yes: simulates process $i$ completing and releasing its resources:
         $$\text{work}[j] \mathrel{+}= \text{allocation}[i][j]$$
         Marks `finish[i] = true`, appends $P_i$ to `safe_sequence`, and restarts search.
       - If a full pass over all remaining processes yields no runnable process:
         **System is UNSAFE $\implies$ Deadlock is possible! Returns `false`**.
    3. Worst-case time complexity: $\mathcal{O}(P^2 \times R)$.
  - `bool request(Pid pid, const std::vector<int>& req)`:
    1. **Check 1 (Exceeds Max)**: If $\text{req}[j] > \text{need}[i][j]$, rejects (process exceeded declared maximum claim).
    2. **Check 2 (Exceeds Available)**: If $\text{req}[j] > \text{available}[j]$, rejects (insufficient resources currently free; process must wait).
    3. **Speculative Allocation**:
       $$\text{available} \mathrel{-}= \text{req}, \quad \text{allocation}[i] \mathrel{+}= \text{req}, \quad \text{need}[i] \mathrel{-}= \text{req}$$
    4. **Safety Check**: Calls `is_safe()`.
       - If safe: grants request permanently and returns `true`.
       - If unsafe: **rolls back** speculative changes and returns `false`.

---

## 2. Worked Numerical Examples

### Example 1: Bipartite RAG Cycle Detection (Dining Philosophers, 3 Nodes)
Processes: $P_1, P_2, P_3$. Resources: $R_1, R_2, R_3$.

**State**:
- $P_1$ holds $R_1$, requests $R_2$: Edges $R_1 \to P_1$, $P_1 \to R_2$
- $P_2$ holds $R_2$, requests $R_3$: Edges $R_2 \to P_2$, $P_2 \to R_3$
- $P_3$ holds $R_3$, requests $R_1$: Edges $R_3 \to P_3$, $P_3 \to R_1$

```mermaid
flowchart LR
    P1["P1"] --> R2["R2"]
    R2 --> P2["P2"]
    P2 --> R3["R3"]
    R3 --> P3["P3"]
    P3 --> R1["R1"]
    R1 --> P1
```

**DFS Trace from $P_1$**:
1. Visit $P_1$: Set `color[P1] = Gray (1)`, `path = [P1]`
2. Follow $P_1 \to R_2$: Set `color[R2] = Gray (1)`, `path = [P1, R2]`
3. Follow $R_2 \to P_2$: Set `color[P2] = Gray (1)`, `path = [P1, R2, P2]`
4. Follow $P_2 \to R_3$: Set `color[R3] = Gray (1)`, `path = [P1, R2, P2, R3]`
5. Follow $R_3 \to P_3$: Set `color[P3] = Gray (1)`, `path = [P1, R2, P2, R3, P3]`
6. Follow $P_3 \to R_1$: Set `color[R1] = Gray (1)`, `path = [P1, R2, P2, R3, P3, R1]`
7. Follow $R_1 \to P_1$:
   - `color[P1] == Gray (1)` $\implies$ **Back-edge found!**
8. Cycle extraction:
   - Slices `path` from $P_1$ onwards.
   - Filters for processes only: `[P1, P2, P3]`.
   - Returns cycle: `{1, 2, 3}`.

---

### Example 2: Classic Textbook Banker's Example (5 Processes, 3 Resources)
Resources: $A, B, C$. Available = `[3, 3, 2]`.

| Process | Allocation | Max | Need (Max - Alloc) |
| :---: | :---: | :---: | :---: |
| **P0** | 0 1 0 | 7 5 3 | 7 4 3 |
| **P1** | 2 0 0 | 3 2 2 | **1 2 2** |
| **P2** | 3 0 2 | 9 0 2 | 6 0 0 |
| **P3** | 2 1 1 | 2 2 2 | **0 1 1** |
| **P4** | 0 0 2 | 4 3 3 | 4 3 1 |

#### Safety Algorithm Execution:
- **Initial**: `work = [3, 3, 2]`, `finish = [F, F, F, F, F]`.
- **Pass 1**:
  - $P_0$: Need `[7, 4, 3]` > Work `[3, 3, 2]` $\implies$ Cannot run.
  - $P_1$: Need `[1, 2, 2]` $\le$ Work `[3, 3, 2]` $\implies$ **Can run!**
    - `work = [3, 3, 2] + [2, 0, 0] = [5, 3, 2]`. `finish[1] = true`. Sequence: $\langle P_1 \rangle$.
- **Pass 2**:
  - $P_3$: Need `[0, 1, 1]` $\le$ Work `[5, 3, 2]` $\implies$ **Can run!**
    - `work = [5, 3, 2] + [2, 1, 1] = [7, 4, 3]`. `finish[3] = true`. Sequence: $\langle P_1, P_3 \rangle$.
- **Pass 3**:
  - $P_4$: Need `[4, 3, 1]` $\le$ Work `[7, 4, 3]` $\implies$ **Can run!**
    - `work = [7, 4, 3] + [0, 0, 2] = [7, 4, 5]`. `finish[4] = true`. Sequence: $\langle P_1, P_3, P_4 \rangle$.
- **Pass 4**:
  - $P_0$: Need `[7, 4, 3]` $\le$ Work `[7, 4, 5]` $\implies$ **Can run!**
    - `work = [7, 4, 5] + [0, 1, 0] = [7, 5, 5]`. `finish[0] = true`. Sequence: $\langle P_1, P_3, P_4, P_0 \rangle$.
- **Pass 5**:
  - $P_2$: Need `[6, 0, 0]` $\le$ Work `[7, 5, 5]` $\implies$ **Can run!**
    - `work = [7, 5, 5] + [3, 0, 2] = [10, 5, 7]`. `finish[2] = true`. Sequence: $\langle P_1, P_3, P_4, P_0, P_2 \rangle$.
- **Result**: All processes finished $\implies$ **State is SAFE!**

#### Speculative Request Evaluation:
1. **Safe Request**: $P_1$ requests `[1, 0, 2]`.
   - $\text{req} \le \text{need}[1]$ (`[1, 0, 2] <= [1, 2, 2]`) $\checkmark$
   - $\text{req} \le \text{available}$ (`[1, 0, 2] <= [3, 3, 2]`) $\checkmark$
   - Speculative state: `available = [2, 3, 0]`, `alloc[1] = [3, 0, 2]`, `need[1] = [0, 2, 0]`.
   - Safety check finds safe sequence $\langle P_1, P_3, P_4, P_0, P_2 \rangle \implies$ **Request GRANTED**.
2. **Unsafe Request**: $P_0$ requests `[0, 2, 0]`.
   - While `[0, 2, 0] <= available [2, 3, 0]`, speculative `available` drops to `[2, 1, 0]`.
   - In this state, neither $P_0$, $P_1$, $P_2$, $P_3$, nor $P_4$ can be satisfied $\implies$ **UNSAFE! Rolled back & REJECTED**.

---

## 3. Evaluator Q&A

### Q1: Why use 3 colors (White/Gray/Black) instead of a simple boolean `visited` array for directed cycle detection?
> **Answer**:
> In an undirected graph, encountering any visited node (other than the immediate parent) indicates a cycle. However, in a **directed** graph, reaching an already-visited node does *not* necessarily mean a cycle exists (it could simply be a cross-edge or forward-edge to an already finished subtree).
> - **Gray** represents nodes currently on the active recursion stack (ancestors).
> - **Black** represents nodes whose entire reachable subgraph has been fully explored and is cycle-free.
> A cycle exists if and only if an edge points to a **Gray** node (a back-edge to an ancestor). If an edge points to a Black node, it is safe and can be skipped without false alarms.

### Q2: Why is Dijkstra's Banker's Safety Algorithm $\mathcal{O}(P^2 \times R)$ and not $\mathcal{O}(P \times R)$?
> **Answer**:
> In the worst case, each iteration of the outer loop satisfies and marks exactly one process as finished ($P$ total iterations). In each iteration, we must search across the remaining uncompleted candidates (up to $P$ candidates) to find one whose remaining need vector can be satisfied by the current work vector. Comparing two vectors of length $R$ takes $\mathcal{O}(R)$ operations.
> Multiplying these dimensions:
> $$P \text{ iterations} \times P \text{ candidate scans} \times R \text{ resource comparisons} = \mathcal{O}(P^2 \times R)$$

### Q3: Compare the tradeoff between `AdjListDetector` and `AdjMatrixDetector`. When should each be chosen?
> **Answer**:
> - **`AdjListDetector`**:
>   - Space: $\mathcal{O}(V + E)$.
>   - Time: $\mathcal{O}(V + E)$.
>   - Best for **sparse graphs** ($E \ll V^2$, e.g. low resource contention). In our benchmarks at density 0.01, AdjList takes $< 15$ microseconds vs $> 2000$ microseconds for AdjMatrix on 1000 nodes.
> - **`AdjMatrixDetector`**:
>   - Space: $\mathcal{O}(V^2)$ (dense boolean bitmask).
>   - Time: $\mathcal{O}(V^2)$ (always scans all $V$ potential outgoing edges per node).
>   - Best for **dense graphs** where edge lookups and edge updates (`matrix[u][v] = true/false`) must run in strictly cache-friendly contiguous memory in $\mathcal{O}(1)$.

### Q4: What is the fundamental difference between Deadlock *Detection* and Deadlock *Avoidance*?
> **Answer**:
> - **Deadlock Detection** (e.g. `IDeadlockDetector` RAG):
>   - **Passive / Reactive**: Allows threads to request and acquire resources freely without restriction.
>   - Periodically inspects the actual resource allocation graph for cycles. If a cycle is detected, the OS intervenes by killing a victim process or preempting resources.
> - **Deadlock Avoidance** (e.g. `BankersAlgorithm`):
>   - **Proactive / Conservative**: Requires every process to declare its *maximum claim* upfront.
>   - Intercepts every single resource request and speculatively evaluates whether granting it leaves the system in a guaranteed safe state. If not, the process is made to wait even if resources are currently idle.

### Q5: In your integrated engine (`src/integration/simulation_engine.cpp`), how is a detected deadlock resolved?
> **Answer**:
> When `detector->detect()` returns a non-empty vector of PIDs:
> 1. The engine inspects all processes participating in the cycle.
> 2. It selects the process with the **lowest priority** as the victim (using higher `p->priority` numerical value or lower PID as tie-breaker).
> 3. The victim is forcefully terminated.
> 4. All memory blocks held by the victim in `IAllocator` are freed, and all assignment edges held by the victim in `IDeadlockDetector` are removed, breaking the circular wait and allowing remaining processes to proceed.
