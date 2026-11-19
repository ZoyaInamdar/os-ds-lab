#pragma once

#include <cstddef>
#include <string>

class IPageReplacer {
public:
    virtual bool access(int page) = 0; /*true=hit, false=fault*/
    virtual size_t frames_used() const = 0;
    virtual size_t capacity() const = 0;
    virtual std::string name() const = 0;
    virtual ~IPageReplacer() = default;
};
