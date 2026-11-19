#pragma once

#include <cstddef>

using Pid = int;

enum class ProcState {
    New,
    Ready,
    Running,
    Waiting,
    Terminated
};

struct Process {
    Pid pid{0};
    int arrival{0};
    int burst{0};
    int remaining{0};
    int priority{0};
    int start_time{-1};
    int finish_time{-1};
    ProcState state{ProcState::New};
};
