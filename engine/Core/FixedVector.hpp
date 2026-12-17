#pragma once

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

#include "Core/Assert.hpp"
#include "Core/Types.hpp"

namespace nuts_bolts {

// Fixed-capacity vector with inline storage. Overflow triggers NUTS_BOLTS_ASSERT (checked before mutation).
template <class T, u32 N>
class FixedVector {
public:
    FixedVector() = default;
    FixedVector(const FixedVector& o) {
        // A throwing copy must not leak the elements already copied: the destructor does
        // not run for a constructor that throws.
        try {
            for (u32 i = 0; i < o._size; ++i) {
                ::new (GetSlot(i)) T(o[i]);
                ++_size;
            }
        } catch (...) {
            Clear();
            throw;
        }
    }
    FixedVector(FixedVector&& o) noexcept(std::is_nothrow_move_constructible_v<T>) {
        for (u32 i = 0; i < o._size; ++i) {
            ::new (GetSlot(i)) T(std::move(o[i]));
            ++_size;
        }
    }
    // Basic guarantee: if a copy throws, the elements copied so far remain.
    FixedVector& operator=(const FixedVector& o) {
        if (this != &o) {
            Clear();
            for (u32 i = 0; i < o._size; ++i) {
                ::new (GetSlot(i)) T(o[i]);
                ++_size;
            }
        }
        return *this;
    }
    FixedVector& operator=(FixedVector&& o) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                                     std::is_nothrow_destructible_v<T>) {
        if (this != &o) {
            Clear();
            for (u32 i = 0; i < o._size; ++i) {
                ::new (GetSlot(i)) T(std::move(o[i]));
                ++_size;
            }
        }
        return *this;
    }
    ~FixedVector() { Clear(); }

    void push_back(const T& v) { emplace_back(v); }
    void push_back(T&& v) { emplace_back(std::move(v)); }

    template <class... Args>
    T& emplace_back(Args&&... args) {
        NUTS_BOLTS_ASSERT(_size < N, "FixedVector overflow");
        T* p = ::new (GetSlot(_size)) T(std::forward<Args>(args)...);
        ++_size;
        return *p;
    }

    void pop_back() {
        NUTS_BOLTS_ASSERT(_size > 0, "FixedVector pop_back on empty");
        --_size;
        GetPointer(_size)->~T();
    }

    T& operator[](u32 i) {
        NUTS_BOLTS_ASSERT(i < _size, "FixedVector index out of range");
        return *GetPointer(i);
    }
    const T& operator[](u32 i) const {
        NUTS_BOLTS_ASSERT(i < _size, "FixedVector index out of range");
        return *GetPointer(i);
    }

    u32 size() const { return _size; }
    static constexpr u32 Capacity() { return N; }
    bool empty() const { return _size == 0; }
    bool IsFull() const { return _size == N; }

    void Clear() {
        while (_size > 0) {
            --_size;
            GetPointer(_size)->~T();
        }
    }

    T* begin() { return GetPointer(0); }
    T* end() { return GetPointer(0) + _size; }
    const T* begin() const { return GetPointer(0); }
    const T* end() const { return GetPointer(0) + _size; }

    // O(1) removal: moves the last element into slot i. Does not preserve order.
    void EraseSwap(u32 i) {
        NUTS_BOLTS_ASSERT(i < _size, "FixedVector EraseSwap out of range");
        if (i != _size - 1) {
            *GetPointer(i) = std::move(*GetPointer(_size - 1));
        }
        pop_back();
    }

    // O(n) removal preserving order.
    void Erase(u32 i) {
        NUTS_BOLTS_ASSERT(i < _size, "FixedVector erase out of range");
        for (u32 j = i; j + 1 < _size; ++j) {
            *GetPointer(j) = std::move(*GetPointer(j + 1));
        }
        pop_back();
    }

private:
    void* GetSlot(u32 i) { return _storage + sizeof(T) * i; }
    T* GetPointer(u32 i) { return std::launder(reinterpret_cast<T*>(_storage + sizeof(T) * i)); }
    const T* GetPointer(u32 i) const {
        return std::launder(reinterpret_cast<const T*>(_storage + sizeof(T) * i));
    }

    alignas(T) std::byte _storage[sizeof(T) * N];
    u32 _size = 0;
};

} // namespace nuts_bolts
