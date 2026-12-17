#pragma once

#include <stdexcept>

namespace nuts_bolts::test {

// Counts constructions, copies, moves and destructions via static counters.
struct LifetimeTracker {
    static inline int constructed_ = 0;
    static inline int copied_ = 0;
    static inline int moved_ = 0;
    static inline int destroyed_ = 0;

    static void reset() { constructed_ = copied_ = moved_ = destroyed_ = 0; }
    static int isAlive() { return constructed_ + copied_ + moved_ - destroyed_; }
    static int constructCount() { return constructed_; }
    static int copyCount() { return copied_; }
    static int moveCount() { return moved_; }
    static int destroyCount() { return destroyed_; }

    LifetimeTracker() { ++constructed_; }
    LifetimeTracker(const LifetimeTracker&) { ++copied_; }
    LifetimeTracker(LifetimeTracker&&) noexcept { ++moved_; }
    LifetimeTracker& operator=(const LifetimeTracker&) { return *this; }
    LifetimeTracker& operator=(LifetimeTracker&&) noexcept { return *this; }
    ~LifetimeTracker() { ++destroyed_; }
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
