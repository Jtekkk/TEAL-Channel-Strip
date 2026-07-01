/*
    ==============================================================================
    TEAL Channel Strip — minimal unit-test harness (header-only, no deps).

    Just enough to register named test cases and make float/bool assertions with
    readable diagnostics. Keeps the DSP test suite buildable with a bare compiler
    so correctness can be verified without JUCE or a host.
    ==============================================================================
*/

#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace tealtest
{

struct TestCase
{
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry()
{
    static std::vector<TestCase> r;
    return r;
}

struct Registrar
{
    Registrar (const std::string& name, std::function<void()> fn)
    {
        registry().push_back ({ name, std::move (fn) });
    }
};

// Failure accounting for the currently running test.
inline int& currentFailures()
{
    static int f = 0;
    return f;
}

inline void reportFailure (const char* file, int line, const std::string& msg)
{
    ++currentFailures();
    std::printf ("    [FAIL] %s:%d  %s\n", file, line, msg.c_str());
}

inline bool approxEqual (double a, double b, double tol)
{
    return std::abs (a - b) <= tol + tol * std::abs (b);
}

inline int runAll()
{
    int failedTests = 0;
    int totalTests  = 0;
    for (auto& tc : registry())
    {
        ++totalTests;
        currentFailures() = 0;
        std::printf ("[ RUN ] %s\n", tc.name.c_str());
        try
        {
            tc.fn();
        }
        catch (const std::exception& e)
        {
            reportFailure (__FILE__, __LINE__, std::string ("exception: ") + e.what());
        }
        catch (...)
        {
            reportFailure (__FILE__, __LINE__, "unknown exception");
        }

        if (currentFailures() == 0)
            std::printf ("[ OK  ] %s\n", tc.name.c_str());
        else
        {
            std::printf ("[FAILED] %s (%d assertions failed)\n", tc.name.c_str(), currentFailures());
            ++failedTests;
        }
    }
    std::printf ("\n==== %d/%d test cases passed ====\n", totalTests - failedTests, totalTests);
    return failedTests == 0 ? 0 : 1;
}

} // namespace tealtest

//==============================================================================
// Macros
//==============================================================================

#define TEAL_TEST(name)                                                        \
    static void name();                                                        \
    static ::tealtest::Registrar registrar_##name (#name, name);               \
    static void name()

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (! (cond))                                                          \
            ::tealtest::reportFailure (__FILE__, __LINE__, "CHECK failed: " #cond); \
    } while (0)

#define CHECK_MSG(cond, msg)                                                   \
    do {                                                                       \
        if (! (cond))                                                          \
            ::tealtest::reportFailure (__FILE__, __LINE__,                     \
                std::string ("CHECK failed: " #cond " — ") + (msg));           \
    } while (0)

#define CHECK_CLOSE(a, b, tol)                                                 \
    do {                                                                       \
        const double _a = (a), _b = (b), _t = (tol);                          \
        if (std::abs (_a - _b) > _t)                                          \
        {                                                                      \
            char _buf[256];                                                    \
            std::snprintf (_buf, sizeof (_buf),                               \
                "CHECK_CLOSE failed: %s=%.9g vs %s=%.9g (tol %.3g)",          \
                #a, _a, #b, _b, _t);                                          \
            ::tealtest::reportFailure (__FILE__, __LINE__, _buf);             \
        }                                                                      \
    } while (0)
