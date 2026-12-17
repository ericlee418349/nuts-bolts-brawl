#include "ecs/chunk_allocator.hpp"

#include <algorithm>
#include <new>
#include <utility>

#include "core/assert.hpp"
#include "core/vector_growth.hpp"

namespace nuts_bolts::ecs {

ChunkAllocator::~ChunkAllocator() {
    FreeAll();
}

ChunkAllocator::ChunkAllocator(ChunkAllocator&& other) noexcept
    : _all(std::move(other._all)), _free(std::move(other._free)) {
    other._all.clear();
    other._free.clear();
}

ChunkAllocator& ChunkAllocator::operator=(ChunkAllocator&& other) noexcept {
    if (this != &other) {
        FreeAll();
        _all = std::move(other._all);
        _free = std::move(other._free);
        other._all.clear();
        other._free.clear();
    }
    return *this;
}

void ChunkAllocator::FreeAll() noexcept {
    for (std::byte* chunk : _all) {
        ::operator delete(chunk, std::align_val_t{CHUNK_ALIGN});
    }
    _all.clear();
    _free.clear();
}

std::byte* ChunkAllocator::Acquire() {
    if (!_free.empty()) {
        std::byte* chunk = _free.back();
        _free.pop_back();
        return chunk;
    }
    // Reserve bookkeeping first so a throw cannot leak the new chunk, and so
    // that Release() never has to grow the free list.
    ReserveOneMore(_all);
    _free.reserve(_all.capacity());
    auto* chunk = static_cast<std::byte*>(::operator new(CHUNK_SIZE, std::align_val_t{CHUNK_ALIGN}));
    _all.push_back(chunk);
    return chunk;
}

void ChunkAllocator::Release(std::byte* chunk) {
    NUTS_BOLTS_ASSERT(chunk != nullptr, "ChunkAllocator::release(nullptr)");
    if (chunk == nullptr) {
        return;
    }
    const bool isOwned = std::find(_all.begin(), _all.end(), chunk) != _all.end();
    NUTS_BOLTS_ASSERT(isOwned, "ChunkAllocator::release: chunk not owned by this allocator");
    if (!isOwned) {
        return;
    }
    const bool isAlreadyPooled = std::find(_free.begin(), _free.end(), chunk) != _free.end();
    NUTS_BOLTS_ASSERT(!isAlreadyPooled, "ChunkAllocator::release: double release");
    if (isAlreadyPooled) {
        return;
    }
    _free.push_back(chunk);
}

} // namespace nuts_bolts::ecs
