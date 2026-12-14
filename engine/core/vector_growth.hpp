#pragma once

#include <cstddef>

namespace nuts_bolts {

// Makes room for one more element with geometric growth, so the push_back that follows cannot
// throw. reserve(size() + 1) would allocate exactly that much (libstdc++ and MSVC both do),
// turning n appends into n reallocations and copies.
template <class Vector>
void reserveOneMore(Vector& v) {
    if (v.size() == v.capacity()) {
        constexpr std::size_t kFirst = 4;
        v.reserve(v.capacity() < kFirst ? kFirst : v.capacity() * 2);
    }
}

} // namespace nuts_bolts
