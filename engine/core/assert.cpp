#include "core/assert.hpp"

#include <cstdio>
#include <cstdlib>

namespace nuts_bolts {
namespace {

void handleAssertFailure(const char* file, int line, const char* expr, const char* msg) {
    std::fprintf(stderr, "NUTS_BOLTS_ASSERT failed: %s (%s) at %s:%d\n", expr, msg, file, line);
    std::abort();
}

AssertHandler currentHandler = &handleAssertFailure;

} // namespace

AssertHandler setAssertHandler(AssertHandler handler) {
    AssertHandler old = currentHandler;
    currentHandler = handler ? handler : &handleAssertFailure;
    return old;
}

namespace detail {
void assertFail(const char* file, int line, const char* expr, const char* msg) {
    currentHandler(file, line, expr, msg);
    // A handler that returns would continue past a failed invariant; never allow that.
    std::abort();
}
} // namespace detail

} // namespace nuts_bolts
