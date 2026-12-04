//common interface for all schedular implemetations
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "common/types.hpp"

class IScheduler {
   public:
    virtual void add(Process* p) = 0; //inserts a process into a scheduler
    virtual Process* pick_next() = 0; /*removes and returns, nullptr if empty, selects and removes next process*/
    virtual bool remove(Pid pid) = 0; //removes particular process using PID
    virtual bool empty() const = 0;//checking if scheduler has any processes
    virtual size_t size() const = 0;//return number of waiting processes
    virtual std::string name() const = 0;//return implementation name
    virtual std::vector<Pid> get_ready_pids() const { return {}; }//return pids currently waiting
    virtual ~IScheduler() = default;
};
