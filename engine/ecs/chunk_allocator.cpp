#include "ecs/chunk_allocator.hpp"

#include <algorithm>
#include <new>
#include <utility>

#include "core/assert.hpp"
#include "core/vector_growth.hpp"

namespace nuts_bolts::ecs {

ChunkAllocator::~ChunkAllocator() {
    freeAll();
}

ChunkAllocator::ChunkAllocator(ChunkAllocator&& other) noexcept
    : all_(std::move(other.all_)), free_(std::move(other.free_)) {
    other.all_.clear();
    other.free_.clear();
}

ChunkAllocator& ChunkAllocator::operator=(ChunkAllocator&& other) noexcept {
    if (this != &other) {
        freeAll();
        all_ = std::move(other.all_);
        free_ = std::move(other.free_);
        other.all_.clear();
        other.free_.clear();
    }
    return *this;
}

void ChunkAllocator::freeAll() noexcept {
    for (std::byte* chunk : all_) {
        ::operator delete(chunk, std::align_val_t{kChunkAlign});
    }
    all_.clear();
    free_.clear();
}

std::byte* ChunkAllocator::acquire() {
    if (!free_.empty()) {
        std::byte* chunk = free_.back();
        free_.pop_back();
        return chunk;
    }
    // Reserve bookkeeping first so a throw cannot leak the new chunk, and so
    // that release() never has to grow the free list.
    reserveOneMore(all_);
    free_.reserve(all_.capacity());
    auto* chunk = static_cast<std::byte*>(::operator new(kChunkSize, std::align_val_t{kChunkAlign}));
    all_.push_back(chunk);
    return chunk;
}

void ChunkAllocator::release(std::byte* chunk) {
    NUTS_BOLTS_ASSERT(chunk != nullptr, "ChunkAllocator::release(nullptr)");
    if (chunk == nullptr) {
        return;
    }
    const bool isOwned = std::find(all_.begin(), all_.end(), chunk) != all_.end();
    NUTS_BOLTS_ASSERT(isOwned, "ChunkAllocator::release: chunk not owned by this allocator");
    if (!isOwned) {
        return;
    }
    const bool isAlreadyPooled = std::find(free_.begin(), free_.end(), chunk) != free_.end();
    NUTS_BOLTS_ASSERT(!isAlreadyPooled, "ChunkAllocator::release: double release");
    if (isAlreadyPooled) {
        return;
    }
    free_.push_back(chunk);
}

} // namespace nuts_bolts::ecs
