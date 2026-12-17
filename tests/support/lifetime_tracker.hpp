#pragma once

#include <stdexcept>

namespace nuts_bolts::test {

// Counts constructions, copies, moves and destructions via static counters.
struct LifetimeTracker {
    static inline int _constructed = 0;
    static inline int _copied = 0;
    static inline int _moved = 0;
    static inline int _destroyed = 0;

    static void Reset() { _constructed = _copied = _moved = _destroyed = 0; }
    static int IsAlive() { return _constructed + _copied + _moved - _destroyed; }
    static int ConstructCount() { return _constructed; }
    static int CopyCount() { return _copied; }
    static int MoveCount() { return _moved; }
    static int DestroyCount() { return _destroyed; }

    LifetimeTracker() { ++_constructed; }
    LifetimeTracker(const LifetimeTracker&) { ++_copied; }
    LifetimeTracker(LifetimeTracker&&) noexcept { ++_moved; }
    LifetimeTracker& operator=(const LifetimeTracker&) { return *this; }
    LifetimeTracker& operator=(LifetimeTracker&&) noexcept { return *this; }
    ~LifetimeTracker() { ++_destroyed; }
};

// Tracked value whose copy constructor throws std::runtime_error once copiesBeforeThrow
// successful copies have been made (a negative value never throws). Moves never throw.
struct ThrowOnCopy {
    static inline int copiesBeforeThrow = -1;

    LifetimeTracker tracker;
    int value = 0;

    ThrowOnCopy() = default;
    explicit ThrowOnCopy(int v) : value(v) {}
    ThrowOnCopy(const ThrowOnCopy& o) : tracker(o.tracker), value(o.value) {
        if (copiesBeforeThrow == 0) {
            throw std::runtime_error("ThrowOnCopy");
        }
        if (copiesBeforeThrow > 0) {
            --copiesBeforeThrow;
        }
    }
    ThrowOnCopy(ThrowOnCopy&&) noexcept = default;
    ThrowOnCopy& operator=(const ThrowOnCopy&) = default;
    ThrowOnCopy& operator=(ThrowOnCopy&&) noexcept = default;
    ~ThrowOnCopy() = default;
};

} // namespace nuts_bolts::test
