#pragma once

#include <type_traits>

#include "core/assert.hpp"
#include "core/types.hpp"

namespace nuts_bolts {

// Fixed-capacity circular buffer; push overwrites the oldest element when full.
template <class T, u32 N>
class RingBuffer {
    static_assert(N > 0 && (N & (N - 1)) == 0, "RingBuffer capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "RingBuffer requires trivially copyable T");

public:
    void Push(const T& v) {
        _data[(_head + _size) & (N - 1)] = v;
        if (_size == N) {
            _head = (_head + 1) & (N - 1);
        } else {
            ++_size;
        }
    }

    u32 size() const { return _size; }
    bool IsFull() const { return _size == N; }
    void Clear() {
        _head = 0;
        _size = 0;
    }

    // i == 0 is the oldest element.
    T& operator[](u32 i) {
        NUTS_BOLTS_ASSERT(i < _size, "RingBuffer index out of range");
        return _data[(_head + i) & (N - 1)];
    }
    const T& operator[](u32 i) const {
        NUTS_BOLTS_ASSERT(i < _size, "RingBuffer index out of range");
        return _data[(_head + i) & (N - 1)];
    }

    // Newest element.
    T& back() {
        NUTS_BOLTS_ASSERT(_size > 0, "RingBuffer back on empty");
        return _data[(_head + _size - 1) & (N - 1)];
    }
    const T& back() const {
        NUTS_BOLTS_ASSERT(_size > 0, "RingBuffer back on empty");
        return _data[(_head + _size - 1) & (N - 1)];
    }

private:
    T _data[N]{};
    u32 _head = 0;
    u32 _size = 0;
};

} // namespace nuts_bolts
