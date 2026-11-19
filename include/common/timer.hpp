#pragma once

#include <chrono>
#include <cstdint>

class Timer {
public:
    Timer() : start_time_(std::chrono::steady_clock::now()) {}

    void reset() {
        start_time_ = std::chrono::steady_clock::now();
    }

    uint64_t elapsed_ns() const {
        auto now = std::chrono::steady_clock::now();
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(now - start_time_).count()
        );
    }

    double elapsed_us() const {
        return static_cast<double>(elapsed_ns()) / 1e3;
    }

    double elapsed_ms() const {
        return static_cast<double>(elapsed_ns()) / 1e6;
    }

    double elapsed_sec() const {
        return static_cast<double>(elapsed_ns()) / 1e9;
    }

private:
    std::chrono::steady_clock::time_point start_time_;
};
