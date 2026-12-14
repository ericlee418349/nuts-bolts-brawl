#pragma once

#include <cstddef>
#include <vector>

namespace nuts_bolts::ecs {

// Pool of fixed-size, cache-line-aligned chunks. Chunks are recycled through a
// free list and only returned to the OS when the allocator is destroyed.
class ChunkAllocator {
public:
    static constexpr std::size_t kChunkSize = 16 * 1024;
    static constexpr std::size_t kChunkAlign = 64;

    ChunkAllocator() = default;
    ~ChunkAllocator();

    ChunkAllocator(const ChunkAllocator&) = delete;
    ChunkAllocator& operator=(const ChunkAllocator&) = delete;
    ChunkAllocator(ChunkAllocator&& other) noexcept;
    ChunkAllocator& operator=(ChunkAllocator&& other) noexcept;

    // Reuses a pooled chunk if one exists (no heap allocation), otherwise allocates a new one.
    std::byte* acquire();
    // Returns a chunk to the pool. The pointer must come from this allocator's acquire().
    void release(std::byte* chunk);

    std::size_t liveChunks() const { return all_.size() - free_.size(); }
    std::size_t pooledChunks() const { return free_.size(); }

private:
    void freeAll() noexcept;

    std::vector<std::byte*> all_;  // every chunk ever allocated (owned)
    std::vector<std::byte*> free_; // subset of all_ currently pooled
};

} // namespace nuts_bolts::ecs
