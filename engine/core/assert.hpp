#pragma once

namespace nuts_bolts {

using AssertHandler = void (*)(const char* file, int line, const char* expr, const char* msg);

// Installs a new handler (nullptr restores the default) and returns the previous one.
// The default handler prints to stderr and calls std::abort().
AssertHandler SetAssertHandler(AssertHandler handler);

namespace detail {
[[noreturn]] void AssertFail(const char* file, int line, const char* expr, const char* msg);
}

} // namespace nuts_bolts

#if !defined(NDEBUG) || defined(NUTS_BOLTS_ENABLE_ASSERTS)
#define NUTS_BOLTS_ASSERT(cond, msg)                                                                         \
    do {                                                                                                     \
        const bool isConditionMet_ = static_cast<bool>(cond);                                                \
        if (!isConditionMet_) {                                                                              \
            ::nuts_bolts::detail::AssertFail(__FILE__, __LINE__, #cond, msg);                                \
        }                                                                                                    \
    } while (false)
#else
// Disabled: cond and msg are still named (inside unevaluated sizeof) so they keep compiling
// and variables used only in asserts do not trigger unused warnings, but nothing is evaluated.
#define NUTS_BOLTS_ASSERT(cond, msg)                                                                         \
    do {                                                                                                     \
        (void)sizeof(!(cond));                                                                               \
        (void)sizeof(msg);                                                                                   \
    } while (false)
#endif
