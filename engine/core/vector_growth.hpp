#pragma once

#include <cstddef>

namespace nuts_bolts {

// Makes room for one more element with geometric growth, so the push_back that follows cannot
// throw. reserve(size() + 1) would allocate exactly that much (libstdc++ and MSVC both do),
// turning n appends into n reallocations and copies.
template <class Vector>
void ReserveOneMore(Vector& v) {
    if (v.size() == v.capacity()) {
        constexpr std::size_t FIRST = 4;
        v.reserve(v.capacity() < FIRST ? FIRST : v.capacity() * 2);
    }
}

} // namespace nuts_bolts
