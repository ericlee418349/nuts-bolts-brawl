#pragma once

#include "core/types.hpp"

namespace nuts_bolts::test {

// Number of global operator new calls on the current thread (all forms).
u64 allocationCount();
// Bytes asked for by the newest of those calls (for failure messages).
u64 lastAllocationSize();

// While true, every throwing operator new on this thread throws std::bad_alloc (the nothrow
// forms are unaffected). Returns the previous setting.
bool setFailAllocations(bool fail);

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

// Counts operator new calls on this thread between construction and count().
class AllocScope {
public:
    AllocScope() : start_(allocationCount()) {}
    u64 count() const { return allocationCount() - start_; }

private:
    u64 start_;
};

} // namespace nuts_bolts::test
