#pragma once

// A minimal test runner (as SDRPlayer's): TEST(name) { CHECK(...); } registers
// itself; main() in tests.cpp runs them all, or those whose names contain
// argv[1].

#include <math.h>
#include <stdio.h>

#include <string>
#include <vector>

namespace check {

struct Test {
    const char* name;
    void (*fn)();
};

inline std::vector<Test>& registry(){
    static std::vector<Test> r;
    return r;
}

struct Register {
    Register(const char* n, void (*f)()){ registry().push_back({n, f}); }
};

inline int& failures(){
    static int f = 0;
    return f;
}

inline int& checks(){
    static int c = 0;
    return c;
}

// The repository root (for testdata/ and templates/): EPTAG_ROOT from the
// build, else the environment, else the working directory
inline std::string root(){
#ifdef EPTAG_ROOT
    return EPTAG_ROOT;
#else
    return ".";
#endif
}

}  // namespace check

#define TEST(name)                                                   \
    static void test_##name();                                       \
    static check::Register reg_##name(#name, test_##name);           \
    static void test_##name()

#define CHECK(cond)                                                                    \
    do {                                                                               \
        check::checks()++;                                                             \
        if (!(cond)){                                                                  \
            check::failures()++;                                                       \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                   \
        }                                                                              \
    } while (0)

#define CHECK_EQ_INT(a, b)                                                             \
    do {                                                                               \
        check::checks()++;                                                             \
        const long va_ = static_cast<long>(a), vb_ = static_cast<long>(b);             \
        if (va_ != vb_){                                                               \
            check::failures()++;                                                       \
            printf("  FAIL %s:%d: %s = %ld, expected %ld\n", __FILE__, __LINE__, #a, va_, vb_); \
        }                                                                              \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                                          \
    do {                                                                               \
        check::checks()++;                                                             \
        const double va_ = (a), vb_ = (b);                                             \
        if (!(fabs(va_ - vb_) <= (tol))){                                              \
            check::failures()++;                                                       \
            printf("  FAIL %s:%d: %s = %.6g, expected %.6g +- %.3g\n", __FILE__, __LINE__, \
                   #a, va_, vb_, static_cast<double>(tol));                            \
        }                                                                              \
    } while (0)
