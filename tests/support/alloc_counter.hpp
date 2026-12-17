#pragma once

#include "core/types.hpp"

namespace nuts_bolts::test {

// Number of global operator new calls on the current thread (all forms).
u64 getAllocationCount();
// Bytes asked for by the newest of those calls (for failure messages).
u64 getLastAllocationSize();

// While true, every throwing operator new on this thread throws std::bad_alloc (the nothrow
// forms are unaffected). Returns the previous setting.
bool setFailAllocations(bool shouldFail);

// Makes throwing operator new fail on this thread for the scope's lifetime.
class FailAllocationsScope {
public:
    FailAllocationsScope() : previous_(setFailAllocations(true)) {}
    ~FailAllocationsScope() { setFailAllocations(previous_); }
    FailAllocationsScope(const FailAllocationsScope&) = delete;
    FailAllocationsScope& operator=(const FailAllocationsScope&) = delete;

private:
    bool previous_;
};

// Counts operator new calls on this thread between construction and countSinceStart().
class AllocScope {
public:
    AllocScope() : start_(getAllocationCount()) {}
    u64 countSinceStart() const { return getAllocationCount() - start_; }

private:
    u64 start_;
};

} // namespace nuts_bolts::test
