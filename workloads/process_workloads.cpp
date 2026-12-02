#include "workloads/process_workloads.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/rng.hpp"

namespace workloads {

static Process make_process(Pid pid, int arrival, int burst, int priority) {
    Process p;
    p.pid = pid;
    p.arrival = arrival;
    p.burst = burst;
    p.remaining = burst;
    p.priority = priority;
    p.start_time = -1;
    p.finish_time = -1;
    p.state = ProcState::New;
    return p;
}

std::vector<Process> generate_many_short_jobs(size_t n, uint64_t seed) {
    if (n == 0) return {};
    RNG rng(seed);
    std::vector<Process> procs;
    procs.reserve(n);

    int max_arrival = static_cast<int>(n * 2);
    for (size_t i = 0; i < n; ++i) {
        Pid pid = static_cast<Pid>(i + 1);
        int arrival = rng.uniform_int<int>(0, max_arrival);
        int burst = rng.bernoulli(0.8) ? rng.uniform_int<int>(1, 4) : rng.uniform_int<int>(10, 20);
        int priority = rng.uniform_int<int>(1, 5);
        procs.push_back(make_process(pid, arrival, burst, priority));
    }

    std::sort(procs.begin(), procs.end(), [](const Process& a, const Process& b) {
        if (a.arrival != b.arrival) return a.arrival < b.arrival;
        return a.pid < b.pid;
    });
    return procs;
}

std::vector<Process> generate_few_long_jobs(size_t n, uint64_t seed) {
    if (n == 0) return {};
    RNG rng(seed);
    std::vector<Process> procs;
    procs.reserve(n);

    int max_arrival = static_cast<int>(n * 3);
    for (size_t i = 0; i < n; ++i) {
        Pid pid = static_cast<Pid>(i + 1);
        int arrival = rng.uniform_int<int>(0, max_arrival);
        int burst =
            rng.bernoulli(0.8) ? rng.uniform_int<int>(25, 60) : rng.uniform_int<int>(10, 20);
        int priority = rng.uniform_int<int>(1, 5);
        procs.push_back(make_process(pid, arrival, burst, priority));
    }

    std::sort(procs.begin(), procs.end(), [](const Process& a, const Process& b) {
        if (a.arrival != b.arrival) return a.arrival < b.arrival;
        return a.pid < b.pid;
    });
    return procs;
}

std::vector<Process> generate_mixed_jobs(size_t n, uint64_t seed) {
    if (n == 0) return {};
    RNG rng(seed);
    std::vector<Process> procs;
    procs.reserve(n);

    int max_arrival = static_cast<int>(n * 2);
    for (size_t i = 0; i < n; ++i) {
        Pid pid = static_cast<Pid>(i + 1);
        int arrival = rng.uniform_int<int>(0, max_arrival);
        int burst = rng.bernoulli(0.5) ? rng.uniform_int<int>(1, 6) : rng.uniform_int<int>(20, 50);
        int priority = rng.uniform_int<int>(1, 5);
        procs.push_back(make_process(pid, arrival, burst, priority));
    }

    std::sort(procs.begin(), procs.end(), [](const Process& a, const Process& b) {
        if (a.arrival != b.arrival) return a.arrival < b.arrival;
        return a.pid < b.pid;
    });
    return procs;
}

std::vector<Process> generate_burst_arrivals(size_t n, uint64_t seed) {
    if (n == 0) return {};
    RNG rng(seed);
    std::vector<Process> procs;
    procs.reserve(n);

    // Processes arrive in batches of e.g. 5 at distinct synchronized timestamps
    int current_arrival = 0;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0 && i % 5 == 0) {
            current_arrival += rng.uniform_int<int>(15, 30);
        }
        Pid pid = static_cast<Pid>(i + 1);
        int burst = rng.uniform_int<int>(2, 12);
        int priority = rng.uniform_int<int>(1, 5);
        procs.push_back(make_process(pid, current_arrival, burst, priority));
    }

    return procs;
}

}  // namespace workloads
