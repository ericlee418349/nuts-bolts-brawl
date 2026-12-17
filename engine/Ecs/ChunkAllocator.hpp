#pragma once

#include <cstddef>
#include <vector>

namespace nuts_bolts::ecs {

// Pool of fixed-size, cache-line-aligned chunks. Chunks are recycled through a
// free list and only returned to the OS when the allocator is destroyed.
class ChunkAllocator {
public:
    static constexpr std::size_t CHUNK_SIZE = 16 * 1024;
    static constexpr std::size_t CHUNK_ALIGN = 64;

    ChunkAllocator() = default;
    ~ChunkAllocator();

    ChunkAllocator(const ChunkAllocator&) = delete;
    ChunkAllocator& operator=(const ChunkAllocator&) = delete;
    ChunkAllocator(ChunkAllocator&& other) noexcept;
    ChunkAllocator& operator=(ChunkAllocator&& other) noexcept;

    // Reuses a pooled chunk if one exists (no heap allocation), otherwise allocates a new one.
    std::byte* Acquire();
    // Returns a chunk to the pool. The pointer must come from this allocator's Acquire().
    void Release(std::byte* chunk);

    std::size_t LiveChunks() const { return _all.size() - _free.size(); }
    std::size_t PooledChunks() const { return _free.size(); }

private:
    void FreeAll() noexcept;

    std::vector<std::byte*> _all;  // every chunk ever allocated (owned)
    std::vector<std::byte*> _free; // subset of _all currently pooled
};

} // namespace nuts_bolts::ecs
