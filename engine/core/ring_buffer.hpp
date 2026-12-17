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
    void push(const T& v) {
        data_[(head_ + size_) & (N - 1)] = v;
        if (size_ == N) {
            head_ = (head_ + 1) & (N - 1);
        } else {
            ++size_;
        }
    }

    u32 size() const { return size_; }
    bool isFull() const { return size_ == N; }
    void clear() {
        head_ = 0;
        size_ = 0;
    }

    // i == 0 is the oldest element.
    T& operator[](u32 i) {
        NUTS_BOLTS_ASSERT(i < size_, "RingBuffer index out of range");
        return data_[(head_ + i) & (N - 1)];
    }
    const T& operator[](u32 i) const {
        NUTS_BOLTS_ASSERT(i < size_, "RingBuffer index out of range");
        return data_[(head_ + i) & (N - 1)];
    }

    // Newest element.
    T& back() {
        NUTS_BOLTS_ASSERT(size_ > 0, "RingBuffer back on empty");
        return data_[(head_ + size_ - 1) & (N - 1)];
    }
    const T& back() const {
        NUTS_BOLTS_ASSERT(size_ > 0, "RingBuffer back on empty");
        return data_[(head_ + size_ - 1) & (N - 1)];
    }

private:
    T data_[N]{};
    u32 head_ = 0;
    u32 size_ = 0;
};

} // namespace nuts_bolts
