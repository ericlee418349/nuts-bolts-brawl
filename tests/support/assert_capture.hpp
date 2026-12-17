#pragma once

#include <string>

#include "core/assert.hpp"

namespace nuts_bolts::test {

struct AssertFailure {
    std::string expr;
    std::string msg;
};

// RAII: while alive, a failing NUTS_BOLTS_ASSERT throws AssertFailure instead of aborting.
class ScopedThrowingAsserts {
public:
    ScopedThrowingAsserts() : previous_(setAssertHandler(&handleFailure)) {}
    ~ScopedThrowingAsserts() { setAssertHandler(previous_); }
    ScopedThrowingAsserts(const ScopedThrowingAsserts&) = delete;
    ScopedThrowingAsserts& operator=(const ScopedThrowingAsserts&) = delete;

private:
    static void handleFailure(const char*, int, const char* expr, const char* msg) {
        throw AssertFailure{expr ? expr : "", msg ? msg : ""};
    }
    AssertHandler previous_;
};

} // namespace nuts_bolts::test
