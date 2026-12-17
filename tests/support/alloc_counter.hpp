#pragma once

#include "core/types.hpp"

namespace nuts_bolts::test {

// Number of global operator new calls on the current thread (all forms).
u64 GetAllocationCount();
// Bytes asked for by the newest of those calls (for failure messages).
u64 GetLastAllocationSize();

// While true, every throwing operator new on this thread throws std::bad_alloc (the nothrow
// forms are unaffected). Returns the previous setting.
bool SetFailAllocations(bool shouldFail);

// Makes throwing operator new fail on this thread for the scope's lifetime.
class FailAllocationsScope {
public:
    FailAllocationsScope() : _previous(SetFailAllocations(true)) {}
    ~FailAllocationsScope() { SetFailAllocations(_previous); }
    FailAllocationsScope(const FailAllocationsScope&) = delete;
    FailAllocationsScope& operator=(const FailAllocationsScope&) = delete;

private:
    bool _previous;
};

// Counts operator new calls on this thread between construction and CountSinceStart().
class AllocScope {
public:
    AllocScope() : _start(GetAllocationCount()) {}
    u64 CountSinceStart() const { return GetAllocationCount() - _start; }

private:
    u64 _start;
};

} // namespace nuts_bolts::test
