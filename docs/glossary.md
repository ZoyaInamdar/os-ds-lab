# Glossary of Terms

Plain-English definitions of operating system concepts and data structures used throughout **os-ds-lab**.

---

## 1. Virtual Memory & Paging

- **Page**: A fixed-length contiguous block of virtual memory addressed by an application process.
- **Frame (Page Frame)**: A fixed-length physical memory slot in RAM capable of holding exactly one virtual page.
- **Page Fault**: An event triggered when a process attempts to access a virtual page that is not currently resident in physical memory frames, requiring an eviction policy to load it.
- **Hit Ratio**: The percentage of memory accesses that find the requested page already resident in physical memory: $\frac{\text{hits}}{\text{total accesses}}$.
- **Working Set**: The set of distinct virtual pages actively referenced by a process during a given execution time window.
- **Bélády's Anomaly**: A counter-intuitive phenomenon observed in FIFO page replacement where increasing the physical frame capacity can paradoxically increase the number of page faults. Stack algorithms (like LRU) are provably immune.
- **Reference Bit**: A single-bit flag attached to a frame indicating whether the page has been accessed since the bit was last cleared. Used by the Clock (second-chance) algorithm.
- **Clock (Second-Chance) Algorithm**: An approximation of LRU that arranges frames in a circular buffer with a sweeping clock hand, clearing reference bits to give pages a "second chance" before selecting a victim.
- **Optimal (Bélády's MIN) Algorithm**: The theoretical offline upper bound for page replacement that evicts the page whose next reference occurs farthest in the future.

---

## 2. CPU Scheduling

- **Preemption**: The ability of the operating system to interrupt a currently running process before its CPU burst has completed in order to reassign the processor to a higher-priority or shorter job.
- **Shortest Job First (SJF)**: A non-preemptive scheduling policy that chooses the ready process with the smallest total CPU burst time.
- **Shortest Remaining Time First (SRTF)**: The preemptive counterpart of SJF; if a newly arriving process has a remaining burst shorter than the currently running process, the current process is preempted.
- **Round Robin (RR)**: A preemptive scheduling algorithm that assigns each ready process a fixed time slice (time quantum) in cyclic FIFO order.
- **Time Quantum (Time Slice)**: The maximum continuous duration a process is permitted to execute before being preempted and placed at the tail of the ready queue.
- **Context Switch**: The computational procedure of stopping one process, saving its state, and restoring the state of another process to resume execution on the CPU.
- **Turnaround Time**: The total elapsed duration from when a process arrives to when it completes execution: $\text{Finish Time} - \text{Arrival Time}$.
- **Waiting Time**: The cumulative time a process spends waiting in the ready queue: $\text{Turnaround Time} - \text{Burst Time}$.
- **Response Time**: The elapsed time from process arrival to the moment it is first dispatched onto the CPU: $\text{Start Time} - \text{Arrival Time}$.
- **Makespan**: The total simulated clock time required to execute an entire workload of processes to completion.

---

## 3. Dynamic Memory Allocation

- **Free List**: A linked data structure tracking the offsets and sizes of unallocated, available memory regions within simulated RAM.
- **Coalescing**: The process of merging two or more physically adjacent free memory blocks into a single contiguous larger block to mitigate external fragmentation.
- **Internal Fragmentation (Internal Waste)**: Memory that is reserved for a process but left unused because of allocator alignment, unit quantization, or block rounding constraints (e.g. power-of-two rounding).
- **External Fragmentation**: A condition where total free memory is sufficient to satisfy an allocation request, but no single contiguous free block is large enough: $1 - \frac{\text{largest free block}}{\text{total free memory}}$.
- **First-Fit**: A placement strategy that allocates the first free block from the start of memory that is large enough.
- **Best-Fit**: A placement strategy that searches the entire free list to allocate the smallest block that satisfies the requested size, minimizing leftover waste.
- **Worst-Fit**: A placement strategy that allocates the largest available free block, creating medium-sized leftover fragments.
- **Buddy System**: An allocation technique that subdivides memory into power-of-two block sizes. When a block is freed, its unique "buddy" block is computed using a bitwise XOR and merged if also free.
- **Bitmap Allocation**: An allocation strategy that divides memory into fixed uniform units (e.g. 64 bytes), with a bit array tracking whether each unit is free (0) or allocated (1).

---

## 4. Deadlock Detection & Avoidance

- **Deadlock**: A state in which two or more processes are permanently blocked because each holds a resource that the other process requires, and neither can proceed.
- **Circular Wait**: One of Coffman's four necessary conditions for deadlock, wherein a closed chain of processes exists such that each process holds at least one resource needed by the next.
- **Resource Allocation Graph (RAG)**: A directed bipartite graph whose vertices represent processes and resources, with edges indicating pending requests ($P \to R$) and current allocations ($R \to P$).
- **Request Edge**: A directed edge from a process to a resource ($P \to R$) indicating the process is currently blocked waiting for that resource.
- **Assignment Edge**: A directed edge from a resource to a process ($R \to P$) indicating the resource is currently held by that process.
- **Safe State**: In deadlock avoidance, a system state in which there exists at least one order (a safe sequence) in which all processes can finish without encountering deadlock.
- **Banker's Algorithm**: Dijkstra's classic deadlock avoidance algorithm that dynamically evaluates resource requests against declared maximum resource demands, granting requests only if the resulting system state is guaranteed to remain safe.
- **Victim Preemption**: A deadlock recovery mechanism wherein the OS terminates a selected process involved in a cycle and reclaims its resources to break the circular wait.

---

## 5. Fundamental Data Structures

- **Binary Min-Heap**: A complete binary tree stored compactly in an array where every parent node has a key less than or equal to its children, allowing $\mathcal{O}(1)$ min inspection and $\mathcal{O}(\log N)$ insertion and deletion.
- **AVL Tree**: A self-balancing binary search tree in which the heights of the two child subtrees of any node differ by at most one, guaranteeing strict $\mathcal{O}(\log N)$ worst-case search, insertion, and deletion.
- **Balance Factor**: In an AVL tree node, the difference between the height of the left subtree and the right subtree: $\text{height}(\text{left}) - \text{height}(\text{right}) \in \{-1, 0, 1\}$.
- **Sentinel Node**: A dummy node placed at the boundaries (head or tail) of a linked list to eliminate edge-case `nullptr` checks and simplify insertion and deletion logic.
- **Adjacency List**: A graph representation storing for each vertex a collection of its adjacent incident neighbors; space complexity is proportional to $\mathcal{O}(V + E)$.
- **Adjacency Matrix**: A 2D array representation where cell $(u, v)$ indicates the presence of a directed edge from $u$ to $v$; space complexity is $\mathcal{O}(V^2)$.
