// test_support.h
// Tiny helpers shared by all test programs.
//
// We do NOT use assert() because Release builds remove assert(). CHECK always runs.

#pragma once

#include <iostream>

inline int& failureCount() {
    static int count = 0;
    return count;
}

#define CHECK(condition)                                                                  \
    do {                                                                                  \
        if (!(condition)) {                                                               \
            std::cout << "FAILED line " << __LINE__ << ": " #condition << "\n";           \
            ++failureCount();                                                             \
        }                                                                                 \
    } while (false)

// Call this at the end of main: it prints the result and gives the exit code.
inline int finishTests() {
    if (failureCount() == 0) {
        std::cout << "All tests passed\n";
        return 0;
    }
    std::cout << failureCount() << " check(s) failed\n";
    return 1;
}
