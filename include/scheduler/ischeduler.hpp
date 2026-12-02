#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "common/types.hpp"

class IScheduler {
   public:
    virtual void add(Process* p) = 0;
    virtual Process* pick_next() = 0; /*removes and returns, nullptr if empty*/
    virtual bool remove(Pid pid) = 0;
    virtual bool empty() const = 0;
    virtual size_t size() const = 0;
    virtual std::string name() const = 0;
    virtual std::vector<Pid> get_ready_pids() const { return {}; }
    virtual ~IScheduler() = default;
};
