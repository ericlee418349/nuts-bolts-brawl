#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <utility>

#include "core/assert.hpp"

namespace prosthetic {

// Linear (bump) allocator with one up-front allocation; reset() reclaims everything.
// Only trivially destructible objects may live in it, since destructors never run.
class FrameArena {
public:
    explicit FrameArena(std::size_t capacityBytes);

    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;
    // A moved-from arena is empty (capacity 0): every non-empty allocation fails.
    FrameArena(FrameArena&& other) noexcept;
    FrameArena& operator=(FrameArena&& other) noexcept;

    // Returns nullptr (after PROSTHETIC_ASSERT) if the request does not fit. State is untouched on failure.
    [[nodiscard]] void* allocate(std::size_t size, std::size_t align);

    template <class T, class... A>
    [[nodiscard]] T* make(A&&... args) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "FrameArena only holds trivially destructible types");
        void* p = allocate(sizeof(T), alignof(T));
        return p ? ::new (p) T(std::forward<A>(args)...) : nullptr;
    }

    // Elements are value-initialized.
    template <class T>
    [[nodiscard]] std::span<T> makeArray(std::size_t n) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "FrameArena only holds trivially destructible types");
        if (n > capacity_ / sizeof(T)) {
            PROSTHETIC_ASSERT(false, "FrameArena array size overflow");
            return {};
        }
        void* p = allocate(sizeof(T) * n, alignof(T));
        if (!p) return {};
        T* first = static_cast<T*>(p);
        for (std::size_t i = 0; i < n; ++i) ::new (static_cast<void*>(first + i)) T();
        return {first, n};
    }

    void reset();

    std::size_t used() const { return used_; }
    std::size_t capacity() const { return capacity_; }
    std::size_t highWater() const { return highWater_; }

private:
    std::unique_ptr<std::byte[]> buffer_;
    std::size_t capacity_ = 0;
    std::size_t used_ = 0;
    std::size_t highWater_ = 0;
};

} // namespace prosthetic
