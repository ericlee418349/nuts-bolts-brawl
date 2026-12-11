#pragma once

namespace po {

using AssertHandler = void (*)(const char* file, int line, const char* expr, const char* msg);

// Installs a new handler (nullptr restores the default) and returns the previous one.
// The default handler prints to stderr and calls std::abort().
AssertHandler setAssertHandler(AssertHandler handler);

namespace detail {
[[noreturn]] void assertFail(const char* file, int line, const char* expr, const char* msg);
}

} // namespace po

#if !defined(NDEBUG) || defined(PO_ENABLE_ASSERTS)
#define PO_ASSERT(cond, msg)                                                                                 \
    do {                                                                                                     \
        const bool poOk_ = static_cast<bool>(cond);                                                          \
        if (!poOk_) {                                                                                        \
            ::po::detail::assertFail(__FILE__, __LINE__, #cond, msg);                                        \
        }                                                                                                    \
    } while (false)
#else
// Disabled: cond and msg are still named (inside unevaluated sizeof) so they keep compiling
// and variables used only in asserts do not trigger unused warnings, but nothing is evaluated.
#define PO_ASSERT(cond, msg)                                                                                 \
    do {                                                                                                     \
        (void)sizeof(!(cond));                                                                               \
        (void)sizeof(msg);                                                                                   \
    } while (false)
#endif
