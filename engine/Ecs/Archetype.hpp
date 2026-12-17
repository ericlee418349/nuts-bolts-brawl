#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "Core/Assert.hpp"
#include "Core/FixedVector.hpp"
#include "Core/Types.hpp"
#include "Ecs/ChunkAllocator.hpp"
#include "Ecs/Component.hpp"
#include "Ecs/Entity.hpp"

namespace nuts_bolts::ecs {

inline constexpr u32 NO_ARCHETYPE = 0xFFFFFFFF;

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

    u32 Id() const { return _id; }
    ComponentMask Mask() const { return _mask; }
    std::span<const ComponentId> ComponentIds() const { return {_ids.begin(), _ids.end()}; }

    u32 CapacityPerChunk() const { return _capacity; }
    u32 ChunkCount() const { return static_cast<u32>(_chunks.size()); }
    u32 GetRowsInChunk(u32 chunk) const {
        NUTS_BOLTS_ASSERT(chunk < _chunks.size(), "Archetype chunk index out of range");
        return _chunkRows[chunk];
    }
    u32 size() const { return _size; }

    // Appends a row for e. Component memory of the new row is left uninitialized;
    // the caller must construct every column's value in place.
    RowSlot AllocateRow(Entity e);

    // Fills slot with the last row of the last chunk, keeping all chunks dense.
    // Returns the Entity that was moved into slot, or a null Entity if slot was the last row.
    // shouldDestroyComponents=false means the slot's components were already moved out
    // (archetype-to-archetype migration) and must not be destroyed here.
    Entity RemoveRow(RowSlot slot, bool shouldDestroyComponents);

    Entity* GetEntities(u32 chunk);
    // Returns nullptr if this archetype has no column for id.
    void* GetColumn(u32 chunk, ComponentId id);

    template <class T>
    std::span<T> GetColumnSpan(u32 chunk, ComponentId id) {
        void* p = GetColumn(chunk, id);
        if (p == nullptr) {
            return {};
        }
        NUTS_BOLTS_ASSERT(sizeof(T) == _infos[static_cast<u32>(FindColumnIndex(id))].size,
                          "Archetype::GetColumnSpan type size mismatch");
        return {static_cast<T*>(p), _chunkRows[chunk]};
    }

    // Index of id within ComponentIds(), or -1 if absent.
    int FindColumnIndex(ComponentId id) const;

    u32 GetAddEdge(ComponentId id) const;
    void SetAddEdge(ComponentId id, u32 archetype);
    u32 GetRemoveEdge(ComponentId id) const;
    void SetRemoveEdge(ComponentId id, u32 archetype);

private:
    std::byte* GetColumnAt(u32 chunk, u32 column, u32 row) const;
    void DestroyRow(u32 chunk, u32 row);

    u32 _id;
    ComponentMask _mask;
    ChunkAllocator* _allocator;
    u32 _capacity = 0;
    u32 _size = 0;

    FixedVector<ComponentId, MAX_COMPONENTS> _ids;
    FixedVector<ComponentInfo, MAX_COMPONENTS> _infos;
    FixedVector<u32, MAX_COMPONENTS> _offsets;  // byte offset of each column within a chunk
    std::array<i8, MAX_COMPONENTS> _columnOf{}; // ComponentId -> column index, -1 if absent

    std::vector<std::byte*> _chunks;
    std::vector<u32> _chunkRows;

    std::array<u32, MAX_COMPONENTS> _addEdges{};
    std::array<u32, MAX_COMPONENTS> _removeEdges{};
};

} // namespace nuts_bolts::ecs
