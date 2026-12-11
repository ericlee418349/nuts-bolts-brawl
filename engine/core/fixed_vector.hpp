#pragma once

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

#include "core/assert.hpp"
#include "core/types.hpp"

namespace prosthetic {

// Fixed-capacity vector with inline storage. Overflow triggers PROSTHETIC_ASSERT (checked before mutation).
template <class T, u32 N>
class FixedVector {
public:
    FixedVector() = default;
    FixedVector(const FixedVector& o) {
        // A throwing copy must not leak the elements already copied: the destructor does
        // not run for a constructor that throws.
        try {
            for (u32 i = 0; i < o.size_; ++i) {
                ::new (slot(i)) T(o[i]);
                ++size_;
            }
        } catch (...) {
            clear();
            throw;
        }
    }
    FixedVector(FixedVector&& o) noexcept(std::is_nothrow_move_constructible_v<T>) {
        for (u32 i = 0; i < o.size_; ++i) {
            ::new (slot(i)) T(std::move(o[i]));
            ++size_;
        }
    }
    // Basic guarantee: if a copy throws, the elements copied so far remain.
    FixedVector& operator=(const FixedVector& o) {
        if (this != &o) {
            clear();
            for (u32 i = 0; i < o.size_; ++i) {
                ::new (slot(i)) T(o[i]);
                ++size_;
            }
        }
        return *this;
    }
    FixedVector& operator=(FixedVector&& o) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                                     std::is_nothrow_destructible_v<T>) {
        if (this != &o) {
            clear();
            for (u32 i = 0; i < o.size_; ++i) {
                ::new (slot(i)) T(std::move(o[i]));
                ++size_;
            }
        }
        return *this;
    }
    ~FixedVector() { clear(); }

    void push_back(const T& v) { emplace_back(v); }
    void push_back(T&& v) { emplace_back(std::move(v)); }

    template <class... Args>
    T& emplace_back(Args&&... args) {
        PROSTHETIC_ASSERT(size_ < N, "FixedVector overflow");
        T* p = ::new (slot(size_)) T(std::forward<Args>(args)...);
        ++size_;
        return *p;
    }

    void pop_back() {
        PROSTHETIC_ASSERT(size_ > 0, "FixedVector pop_back on empty");
        --size_;
        ptr(size_)->~T();
    }

    T& operator[](u32 i) {
        PROSTHETIC_ASSERT(i < size_, "FixedVector index out of range");
        return *ptr(i);
    }
    const T& operator[](u32 i) const {
        PROSTHETIC_ASSERT(i < size_, "FixedVector index out of range");
        return *ptr(i);
    }

    u32 size() const { return size_; }
    static constexpr u32 capacity() { return N; }
    bool empty() const { return size_ == 0; }
    bool full() const { return size_ == N; }

    void clear() {
        while (size_ > 0) {
            --size_;
            ptr(size_)->~T();
        }
    }

    T* begin() { return ptr(0); }
    T* end() { return ptr(0) + size_; }
    const T* begin() const { return ptr(0); }
    const T* end() const { return ptr(0) + size_; }

    // O(1) removal: moves the last element into slot i. Does not preserve order.
    void eraseSwap(u32 i) {
        PROSTHETIC_ASSERT(i < size_, "FixedVector eraseSwap out of range");
        if (i != size_ - 1) {
            *ptr(i) = std::move(*ptr(size_ - 1));
        }
        pop_back();
    }

    // O(n) removal preserving order.
    void erase(u32 i) {
        PROSTHETIC_ASSERT(i < size_, "FixedVector erase out of range");
        for (u32 j = i; j + 1 < size_; ++j) {
            *ptr(j) = std::move(*ptr(j + 1));
        }
        pop_back();
    }

private:
    void* slot(u32 i) { return storage_ + sizeof(T) * i; }
    T* ptr(u32 i) { return std::launder(reinterpret_cast<T*>(storage_ + sizeof(T) * i)); }
    const T* ptr(u32 i) const { return std::launder(reinterpret_cast<const T*>(storage_ + sizeof(T) * i)); }

    alignas(T) std::byte storage_[sizeof(T) * N];
    u32 size_ = 0;
};

} // namespace prosthetic
