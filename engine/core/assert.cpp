#include "core/assert.hpp"

#include <cstdio>
#include <cstdlib>

namespace nuts_bolts {
namespace {

void HandleAssertFailure(const char* file, int line, const char* expr, const char* msg) {
    std::fprintf(stderr, "NUTS_BOLTS_ASSERT failed: %s (%s) at %s:%d\n", expr, msg, file, line);
    std::abort();
}

AssertHandler gAssertHandler = &HandleAssertFailure;

} // namespace

AssertHandler SetAssertHandler(AssertHandler handler) {
    AssertHandler old = gAssertHandler;
    gAssertHandler = handler ? handler : &HandleAssertFailure;
    return old;
}

namespace detail {
void AssertFail(const char* file, int line, const char* expr, const char* msg) {
    gAssertHandler(file, line, expr, msg);
    // A handler that returns would continue past a failed invariant; never allow that.
    std::abort();
}
} // namespace detail

} // namespace nuts_bolts
