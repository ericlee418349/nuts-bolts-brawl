#pragma once

#include <string>

#include "core/assert.hpp"

namespace po::test {

struct AssertFailure {
    std::string expr;
    std::string msg;
};

// RAII: while alive, a failing PO_ASSERT throws AssertFailure instead of aborting.
class ScopedThrowingAsserts {
public:
    ScopedThrowingAsserts() : previous_(setAssertHandler(&handler)) {}
    ~ScopedThrowingAsserts() { setAssertHandler(previous_); }
    ScopedThrowingAsserts(const ScopedThrowingAsserts&) = delete;
    ScopedThrowingAsserts& operator=(const ScopedThrowingAsserts&) = delete;

private:
    static void handler(const char*, int, const char* expr, const char* msg) {
        throw AssertFailure{expr ? expr : "", msg ? msg : ""};
    }
    AssertHandler previous_;
};

} // namespace po::test
