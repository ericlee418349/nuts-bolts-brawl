#include "core/frame_arena.hpp"

#include <cstdint>
#include <utility>

namespace nuts_bolts {

FrameArena::FrameArena(std::size_t capacityBytes)
    : _buffer(std::make_unique<std::byte[]>(capacityBytes)), _capacity(capacityBytes) {}

FrameArena::FrameArena(FrameArena&& other) noexcept
    : _buffer(std::move(other._buffer)), _capacity(std::exchange(other._capacity, 0)),
      _used(std::exchange(other._used, 0)), _highWater(std::exchange(other._highWater, 0)) {}

FrameArena& FrameArena::operator=(FrameArena&& other) noexcept {
    if (this != &other) {
        _buffer = std::move(other._buffer);
        _capacity = std::exchange(other._capacity, 0);
        _used = std::exchange(other._used, 0);
        _highWater = std::exchange(other._highWater, 0);
    }
    return *this;
}

void* FrameArena::Allocate(std::size_t size, std::size_t align) {
    // All checks happen before any state is mutated, so a throwing assert handler leaves the arena intact.
    if (align == 0 || (align & (align - 1)) != 0) {
        NUTS_BOLTS_ASSERT(false, "FrameArena alignment must be a power of two");
        return nullptr;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(_buffer.get());
    const std::size_t misalign = static_cast<std::size_t>((base + _used) & (align - 1));
    const std::size_t padding = misalign == 0 ? 0 : align - misalign;
    const std::size_t remaining = _capacity - _used;
    if (padding > remaining || size > remaining - padding) {
        NUTS_BOLTS_ASSERT(false, "FrameArena out of memory");
        return nullptr;
    }
    void* p = _buffer.get() + _used + padding;
    _used += padding + size;
    if (_used > _highWater) _highWater = _used;
    return p;
}

void FrameArena::Reset() {
    _used = 0;
}

} // namespace nuts_bolts
