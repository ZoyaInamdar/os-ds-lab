//will decide whcih scheduler will come first
#pragma once
#include "common/types.hpp"

enum class SchedKeyType {
    RemainingTime,  // Shortest Remaining execution Time First (SJF/SRTF)
    Priority,       // Priority Scheduling (lower number = higher priority)
    BurstTime       // Shortest Job First based on total burst
};

inline int get_process_key(const Process* p, SchedKeyType key_type) {
    switch (key_type) {
        case SchedKeyType::RemainingTime:
            return p->remaining;
        case SchedKeyType::Priority:
            return p->priority;
        case SchedKeyType::BurstTime:
            return p->burst;
    }
    return p->remaining;
}

// Strict weak ordering: returns true if p1 should be scheduled before p2.
// Primary key: process key. Secondary tie-breaker: lower PID.
inline bool process_less(const Process* p1, const Process* p2, SchedKeyType key_type) {
    int k1 = get_process_key(p1, key_type);
    int k2 = get_process_key(p2, key_type);
    if (k1 != k2) {
        return k1 < k2;
    }
    return p1->pid < p2->pid;
}
