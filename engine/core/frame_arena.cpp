#include "core/frame_arena.hpp"

#include <cstdint>
#include <utility>

namespace nuts_bolts {

FrameArena::FrameArena(std::size_t capacityBytes)
    : buffer_(std::make_unique<std::byte[]>(capacityBytes)), capacity_(capacityBytes) {}

FrameArena::FrameArena(FrameArena&& other) noexcept
    : buffer_(std::move(other.buffer_)), capacity_(std::exchange(other.capacity_, 0)),
      used_(std::exchange(other.used_, 0)), highWater_(std::exchange(other.highWater_, 0)) {}

FrameArena& FrameArena::operator=(FrameArena&& other) noexcept {
    if (this != &other) {
        buffer_ = std::move(other.buffer_);
        capacity_ = std::exchange(other.capacity_, 0);
        used_ = std::exchange(other.used_, 0);
        highWater_ = std::exchange(other.highWater_, 0);
    }
    return *this;
}

void* FrameArena::allocate(std::size_t size, std::size_t align) {
    // All checks happen before any state is mutated, so a throwing assert handler leaves the arena intact.
    if (align == 0 || (align & (align - 1)) != 0) {
        NUTS_BOLTS_ASSERT(false, "FrameArena alignment must be a power of two");
        return nullptr;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(buffer_.get());
    const std::size_t misalign = static_cast<std::size_t>((base + used_) & (align - 1));
    const std::size_t padding = misalign == 0 ? 0 : align - misalign;
    const std::size_t remaining = capacity_ - used_;
    if (padding > remaining || size > remaining - padding) {
        NUTS_BOLTS_ASSERT(false, "FrameArena out of memory");
        return nullptr;
    }
    void* p = buffer_.get() + used_ + padding;
    used_ += padding + size;
    if (used_ > highWater_) highWater_ = used_;
    return p;
}

void FrameArena::reset() {
    used_ = 0;
}

} // namespace nuts_bolts
