#pragma once

#include <cstddef>
#include <string>
#include <vector>

class IPageReplacer {
   public:
    virtual bool access(int page) = 0; /*true=hit, false=fault*/
    virtual size_t frames_used() const = 0;
    virtual size_t capacity() const = 0;
    virtual std::string name() const = 0;
    virtual std::vector<int> get_frames() const { return {}; }
    virtual int last_evicted() const { return -1; }
    virtual ~IPageReplacer() = default;
};
