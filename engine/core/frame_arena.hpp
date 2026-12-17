#pragma once

#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <type_traits>
#include <utility>

#include "core/assert.hpp"

namespace nuts_bolts {

// Linear (bump) allocator with one up-front allocation; Reset() reclaims everything.
// Only trivially destructible objects may live in it, since destructors never run.
class FrameArena {
public:
    explicit FrameArena(std::size_t capacityBytes);

    FrameArena(const FrameArena&) = delete;
    FrameArena& operator=(const FrameArena&) = delete;
    // A moved-from arena is empty (capacity 0): every non-empty allocation fails.
    FrameArena(FrameArena&& other) noexcept;
    FrameArena& operator=(FrameArena&& other) noexcept;

    // Returns nullptr (after NUTS_BOLTS_ASSERT) if the request does not fit. State is untouched on failure.
    [[nodiscard]] void* Allocate(std::size_t size, std::size_t align);

    template <class T, class... A>
    [[nodiscard]] T* Make(A&&... args) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "FrameArena only holds trivially destructible types");
        void* p = Allocate(sizeof(T), alignof(T));
        return p ? ::new (p) T(std::forward<A>(args)...) : nullptr;
    }

    // Elements are value-initialized.
    template <class T>
    [[nodiscard]] std::span<T> MakeArray(std::size_t n) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "FrameArena only holds trivially destructible types");
        if (n > _capacity / sizeof(T)) {
            NUTS_BOLTS_ASSERT(false, "FrameArena array size overflow");
            return {};
        }
        void* p = Allocate(sizeof(T) * n, alignof(T));
        if (!p) return {};
        T* first = static_cast<T*>(p);
        for (std::size_t i = 0; i < n; ++i) ::new (static_cast<void*>(first + i)) T();
        return {first, n};
    }

    void Reset();

    std::size_t Used() const { return _used; }
    std::size_t Capacity() const { return _capacity; }
    std::size_t HighWater() const { return _highWater; }

private:
    std::unique_ptr<std::byte[]> _buffer;
    std::size_t _capacity = 0;
    std::size_t _used = 0;
    std::size_t _highWater = 0;
};

} // namespace nuts_bolts
