#pragma once

#include "common/types.hpp"
#include <string>
#include <vector>

class IDeadlockDetector {
public:
    virtual void add_process(Pid p) = 0;
    virtual void add_resource(int r) = 0;
    virtual void add_request_edge(Pid p, int r) = 0; /*p waits for r*/
    virtual void add_assignment_edge(int r, Pid p) = 0; /*r held by p*/
    virtual void remove_edge_request(Pid p, int r) = 0;
    virtual void remove_edge_assignment(int r, Pid p) = 0;
    virtual std::vector<Pid> detect() = 0; /*pids in a cycle, empty if none*/
    virtual std::string name() const = 0;
    virtual ~IDeadlockDetector() = default;
};
