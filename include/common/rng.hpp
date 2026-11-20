#pragma once

#include <algorithm>
#include <cstdint>
#include <random>
#include <type_traits>
#include <vector>
#include <cstddef>

class RNG {
public:
    explicit RNG(uint64_t seed_val = 1337ULL) : engine_(seed_val) {}

    void seed(uint64_t seed_val) {
        engine_.seed(seed_val);
    }

    std::mt19937_64& engine() {
        return engine_;
    }

    uint64_t next_u64() {
        return engine_();
    }

    // Uniform integer in [low, high] inclusive
    template <typename IntType = int>
    IntType uniform_int(IntType low, IntType high) {
        static_assert(std::is_integral<IntType>::value, "IntType must be integral");
        std::uniform_int_distribution<IntType> dist(low, high);
        return dist(engine_);
    }

    // Uniform real in [low, high)
    template <typename RealType = double>
    RealType uniform_real(RealType low, RealType high) {
        static_assert(std::is_floating_point<RealType>::value, "RealType must be floating point");
        std::uniform_real_distribution<RealType> dist(low, high);
        return dist(engine_);
    }

    // Bernoulli distribution with probability p of true
    bool bernoulli(double p = 0.5) {
        std::bernoulli_distribution dist(p);
        return dist(engine_);
    }

    // Exponential distribution with rate lambda
    double exponential(double lambda) {
        std::exponential_distribution<double> dist(lambda);
        return dist(engine_);
    }

    // Normal distribution
    double normal(double mean, double stddev) {
        std::normal_distribution<double> dist(mean, stddev);
        return dist(engine_);
    }

    // Shuffle range
    template <typename RandomIt>
    void shuffle(RandomIt first, RandomIt last) {
        std::shuffle(first, last, engine_);
    }

    // Pick a random element from a vector
    template <typename T>
    const T& choice(const std::vector<T>& vec) {
        size_t idx = uniform_int<size_t>(0, vec.size() - 1);
        return vec[idx];
    }

private:
    std::mt19937_64 engine_;
};
