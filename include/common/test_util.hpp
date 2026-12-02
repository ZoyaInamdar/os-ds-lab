#pragma once

#include <cmath>
#include <exception>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace test {

class TestRunner {
   public:
    using TestFn = std::function<void()>;

    struct TestCase {
        std::string name;
        TestFn fn;
    };

    static TestRunner& instance() {
        static TestRunner runner;
        return runner;
    }

    void register_test(const std::string& name, TestFn fn) {
        tests_.push_back({name, std::move(fn)});
    }

    void record_failure(const std::string& file, int line, const std::string& message) {
        current_test_failed_ = true;
        std::cerr << "  FAILED: " << file << ":" << line << " - " << message << "\n";
    }

    int run_all() {
        int passed = 0;
        int failed = 0;

        std::cout << "====================================================\n";
        std::cout << "Running " << tests_.size() << " test cases...\n";
        std::cout << "====================================================\n";

        for (const auto& test : tests_) {
            current_test_failed_ = false;
            std::cout << "[ RUN      ] " << test.name << std::endl;
            try {
                test.fn();
            } catch (const std::exception& e) {
                record_failure(__FILE__, __LINE__,
                               std::string("Unexpected exception: ") + e.what());
            } catch (...) {
                record_failure(__FILE__, __LINE__, "Unknown exception thrown");
            }

            if (current_test_failed_) {
                std::cout << "[  FAILED  ] " << test.name << std::endl;
                ++failed;
            } else {
                std::cout << "[       OK ] " << test.name << std::endl;
                ++passed;
            }
        }

        std::cout << "====================================================\n";
        std::cout << "Summary: " << passed << " passed, " << failed
                  << " failed (Total: " << tests_.size() << ")\n";
        std::cout << "====================================================\n";

        return failed == 0 ? 0 : 1;
    }

   private:
    TestRunner() = default;
    std::vector<TestCase> tests_;
    bool current_test_failed_{false};
};

struct TestRegistrar {
    TestRegistrar(const std::string& name, TestRunner::TestFn fn) {
        TestRunner::instance().register_test(name, std::move(fn));
    }
};

template <typename T, typename = void>
struct is_streamable : std::false_type {};

template <typename T>
struct is_streamable<T, std::void_t<decltype(std::declval<std::ostream&>() << std::declval<T>())>>
    : std::true_type {};

template <typename T>
std::string to_string_repr(const T& val) {
    if constexpr (is_streamable<T>::value) {
        std::ostringstream oss;
        oss << val;
        return oss.str();
    } else {
        return "<object>";
    }
}

inline void check_impl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        TestRunner::instance().record_failure(file, line, std::string("Condition failed: ") + expr);
    }
}

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wsign-compare"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif

template <typename T1, typename T2>
void check_eq_impl(const T1& a, const T2& b, const char* a_str, const char* b_str, const char* file,
                   int line) {
    if (!(a == b)) {
        std::ostringstream oss;
        oss << "Equality check failed: (" << a_str << " == " << b_str << ") -> ["
            << to_string_repr(a) << " != " << to_string_repr(b) << "]";
        TestRunner::instance().record_failure(file, line, oss.str());
    }
}

template <typename T1, typename T2>
void check_ne_impl(const T1& a, const T2& b, const char* a_str, const char* b_str, const char* file,
                   int line) {
    if (a == b) {
        std::ostringstream oss;
        oss << "Inequality check failed: (" << a_str << " != " << b_str << ") -> both are ["
            << to_string_repr(a) << "]";
        TestRunner::instance().record_failure(file, line, oss.str());
    }
}

#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

inline void check_double_close_impl(double a, double b, double eps, const char* a_str,
                                    const char* b_str, const char* file, int line) {
    if (std::abs(a - b) > eps) {
        std::ostringstream oss;
        oss << "Close check failed: |" << a_str << " - " << b_str << "| = " << std::abs(a - b)
            << " > eps (" << eps << ") [" << a << " vs " << b << "]";
        TestRunner::instance().record_failure(file, line, oss.str());
    }
}

}  // namespace test

#define CHECK(expr) ::test::check_impl(static_cast<bool>(expr), #expr, __FILE__, __LINE__)

#define CHECK_EQ(a, b) ::test::check_eq_impl((a), (b), #a, #b, __FILE__, __LINE__)

#define CHECK_NE(a, b) ::test::check_ne_impl((a), (b), #a, #b, __FILE__, __LINE__)

#define CHECK_DOUBLE_CLOSE(a, b, eps) \
    ::test::check_double_close_impl((a), (b), (eps), #a, #b, __FILE__, __LINE__)

#define TEST_CASE_CONCAT_INNER(a, b) a##b
#define TEST_CASE_CONCAT(a, b) TEST_CASE_CONCAT_INNER(a, b)

#define TEST_CASE(name)                                                  \
    static void TEST_CASE_CONCAT(test_func_, __LINE__)();                \
    static ::test::TestRegistrar TEST_CASE_CONCAT(registrar_, __LINE__)( \
        name, TEST_CASE_CONCAT(test_func_, __LINE__));                   \
    static void TEST_CASE_CONCAT(test_func_, __LINE__)()
