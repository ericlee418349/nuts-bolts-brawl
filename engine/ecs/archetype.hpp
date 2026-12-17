#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "core/assert.hpp"
#include "core/fixed_vector.hpp"
#include "core/types.hpp"
#include "ecs/chunk_allocator.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {

inline constexpr u32 kNoArchetype = 0xFFFFFFFF;

// Location of one entity's row: chunk index within the archetype, row within the chunk.
struct RowSlot {
    u32 chunk;
    u32 row;
};

// Stores every entity that has exactly one set of Table components. Rows live in
// fixed-size chunks with a structure-of-arrays layout:
//
//   [Entity x capacity][pad][Column0 x capacity][pad][Column1 x capacity]...
//
// Each column starts at an offset aligned to its component's alignment. All chunks
// except the last are always full; removal fills holes from the very last row.
class Archetype {
public:
    // sortedTableIds must be strictly ascending and name only Table components.
    Archetype(u32 id, std::span<const ComponentId> sortedTableIds, const ComponentTypes& types,
              ChunkAllocator& allocator);
    // Destroys all remaining rows' components and returns every chunk to the allocator.
    ~Archetype();

    Archetype(const Archetype&) = delete;
    Archetype& operator=(const Archetype&) = delete;
    Archetype(Archetype&&) = delete;
    Archetype& operator=(Archetype&&) = delete;

    u32 id() const { return id_; }
    ComponentMask mask() const { return mask_; }
    std::span<const ComponentId> componentIds() const { return {ids_.begin(), ids_.end()}; }

    u32 capacityPerChunk() const { return capacity_; }
    u32 chunkCount() const { return static_cast<u32>(chunks_.size()); }
    u32 getRowsInChunk(u32 chunk) const {
        NUTS_BOLTS_ASSERT(chunk < chunks_.size(), "Archetype chunk index out of range");
        return chunkRows_[chunk];
    }
    u32 size() const { return size_; }

    // Appends a row for e. Component memory of the new row is left uninitialized;
    // the caller must construct every column's value in place.
    RowSlot allocateRow(Entity e);

    // Fills slot with the last row of the last chunk, keeping all chunks dense.
    // Returns the Entity that was moved into slot, or a null Entity if slot was the last row.
    // shouldDestroyComponents=false means the slot's components were already moved out
    // (archetype-to-archetype migration) and must not be destroyed here.
    Entity removeRow(RowSlot slot, bool shouldDestroyComponents);

    Entity* getEntities(u32 chunk);
    // Returns nullptr if this archetype has no column for id.
    void* getColumn(u32 chunk, ComponentId id);

    template <class T>
    std::span<T> getColumnSpan(u32 chunk, ComponentId id) {
        void* p = getColumn(chunk, id);
        if (p == nullptr) {
            return {};
        }
        NUTS_BOLTS_ASSERT(sizeof(T) == infos_[static_cast<u32>(findColumnIndex(id))].size,
                          "Archetype::span type size mismatch");
        return {static_cast<T*>(p), chunkRows_[chunk]};
    }

    // Index of id within componentIds(), or -1 if absent.
    int findColumnIndex(ComponentId id) const;

    u32 getAddEdge(ComponentId id) const;
    void setAddEdge(ComponentId id, u32 archetype);
    u32 getRemoveEdge(ComponentId id) const;
    void setRemoveEdge(ComponentId id, u32 archetype);

private:
    std::byte* getColumnAt(u32 chunk, u32 column, u32 row) const;
    void destroyRow(u32 chunk, u32 row);

    u32 id_;
    ComponentMask mask_;
    ChunkAllocator* allocator_;
    u32 capacity_ = 0;
    u32 size_ = 0;

    FixedVector<ComponentId, kMaxComponents> ids_;
    FixedVector<ComponentInfo, kMaxComponents> infos_;
    FixedVector<u32, kMaxComponents> offsets_;  // byte offset of each column within a chunk
    std::array<i8, kMaxComponents> columnOf_{}; // ComponentId -> column index, -1 if absent

    std::vector<std::byte*> chunks_;
    std::vector<u32> chunkRows_;

    std::array<u32, kMaxComponents> addEdges_{};
    std::array<u32, kMaxComponents> removeEdges_{};
};

} // namespace nuts_bolts::ecs
