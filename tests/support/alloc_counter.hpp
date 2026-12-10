#pragma once

#include "core/types.hpp"

namespace po::test {

// Number of global operator new calls on the current thread (all forms).
u64 allocationCount();

// Counts operator new calls on this thread between construction and count().
class AllocScope {
public:
    AllocScope() : start_(allocationCount()) {}
    u64 count() const { return allocationCount() - start_; }

private:
    u64 start_;
};

}  // namespace po::test
