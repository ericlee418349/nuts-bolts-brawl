#include "Ecs/Archetype.hpp"

#include <cstring>
#include <new>

#include "Core/VectorGrowth.hpp"

namespace nuts_bolts::ecs {

namespace {

std::size_t AlignUp(std::size_t v, std::size_t align) {
    return (v + align - 1) & ~(align - 1);
}

} // namespace

Archetype::Archetype(u32 id, std::span<const ComponentId> sortedTableIds, const ComponentTypes& types,
                     ChunkAllocator& allocator)
    : _id(id), _allocator(&allocator) {
    _columnOf.fill(-1);
    _addEdges.fill(NO_ARCHETYPE);
    _removeEdges.fill(NO_ARCHETYPE);

    std::size_t rowBytes = sizeof(Entity);
    for (std::size_t i = 0; i < sortedTableIds.size(); ++i) {
        const ComponentId cid = sortedTableIds[i];
        NUTS_BOLTS_ASSERT(cid < types.Count(), "Archetype: unregistered component id");
        NUTS_BOLTS_ASSERT(i == 0 || sortedTableIds[i - 1] < cid,
                          "Archetype: component ids must be strictly ascending");
        const ComponentInfo& info = types.GetInfo(cid);
        NUTS_BOLTS_ASSERT(info.storage == Storage::Table,
                          "Archetype: sparse components are not stored in archetypes");
        NUTS_BOLTS_ASSERT(info.align != 0 && (info.align & (info.align - 1)) == 0,
                          "Archetype: alignment must be a power of two");
        NUTS_BOLTS_ASSERT(info.align <= ChunkAllocator::CHUNK_ALIGN,
                          "Archetype: alignment exceeds chunk alignment");

        _columnOf[cid] = static_cast<i8>(_ids.size());
        _ids.push_back(cid);
        _infos.push_back(info);
        _mask.Set(cid);
        rowBytes += info.size;
    }

    // Total bytes for n rows, including alignment padding before each column.
    // Also records each column's offset in offsetsOut when given.
    const auto layoutSize = [this](std::size_t n, FixedVector<u32, MAX_COMPONENTS>* offsetsOut) {
        std::size_t offset = n * sizeof(Entity);
        for (const ComponentInfo& info : _infos) {
            offset = AlignUp(offset, info.align);
            if (offsetsOut != nullptr) {
                offsetsOut->push_back(static_cast<u32>(offset));
            }
            offset += n * info.size;
        }
        return offset;
    };

    std::size_t n = ChunkAllocator::CHUNK_SIZE / rowBytes;
    while (n > 0 && layoutSize(n, nullptr) > ChunkAllocator::CHUNK_SIZE) {
        --n;
    }
    NUTS_BOLTS_ASSERT(n >= 1, "Archetype: a single row does not fit in one chunk");
    _capacity = static_cast<u32>(n);
    layoutSize(n, &_offsets);
}

Archetype::~Archetype() {
    for (u32 c = 0; c < _chunks.size(); ++c) {
        for (u32 r = 0; r < _chunkRows[c]; ++r) {
            DestroyRow(c, r);
        }
        _allocator->Release(_chunks[c]);
    }
}

RowSlot Archetype::AllocateRow(Entity e) {
    if (_chunks.empty() || _chunkRows.back() == _capacity) {
        // Reserve bookkeeping first so a throwing push_back cannot leak the chunk.
        ReserveOneMore(_chunks);
        ReserveOneMore(_chunkRows);
        _chunks.push_back(_allocator->Acquire());
        _chunkRows.push_back(0);
    }
    const u32 chunk = ChunkCount() - 1;
    const u32 row = _chunkRows[chunk]++;
    GetEntities(chunk)[row] = e;
    ++_size;
    return RowSlot{chunk, row};
}

Entity Archetype::RemoveRow(RowSlot slot, bool shouldDestroyComponents) {
    NUTS_BOLTS_ASSERT(slot.chunk < _chunks.size(), "Archetype::RemoveRow: chunk out of range");
    NUTS_BOLTS_ASSERT(slot.row < _chunkRows[slot.chunk], "Archetype::RemoveRow: row out of range");

    if (shouldDestroyComponents) {
        DestroyRow(slot.chunk, slot.row);
    }

    const u32 lastChunk = ChunkCount() - 1;
    const u32 lastRow = _chunkRows[lastChunk] - 1;
    Entity moved{};
    if (slot.chunk != lastChunk || slot.row != lastRow) {
        for (u32 c = 0; c < _infos.size(); ++c) {
            std::byte* dst = GetColumnAt(slot.chunk, c, slot.row);
            std::byte* src = GetColumnAt(lastChunk, c, lastRow);
            if (_infos[c].isTrivial) {
                std::memcpy(dst, src, _infos[c].size);
            } else {
                _infos[c].moveConstruct(dst, src);
            }
        }
        moved = GetEntities(lastChunk)[lastRow];
        GetEntities(slot.chunk)[slot.row] = moved;
    }

    --_chunkRows[lastChunk];
    --_size;
    if (_chunkRows[lastChunk] == 0) {
        _allocator->Release(_chunks[lastChunk]);
        _chunks.pop_back();
        _chunkRows.pop_back();
    }
    return moved;
}

Entity* Archetype::GetEntities(u32 chunk) {
    NUTS_BOLTS_ASSERT(chunk < _chunks.size(), "Archetype::GetEntities: chunk out of range");
    // Entity array sits at offset 0; the chunk is 64-byte aligned.
    return std::launder(reinterpret_cast<Entity*>(_chunks[chunk]));
}

void* Archetype::GetColumn(u32 chunk, ComponentId id) {
    NUTS_BOLTS_ASSERT(chunk < _chunks.size(), "Archetype::GetColumn: chunk out of range");
    const int c = FindColumnIndex(id);
    if (c < 0) {
        return nullptr;
    }
    return _chunks[chunk] + _offsets[static_cast<u32>(c)];
}

int Archetype::FindColumnIndex(ComponentId id) const {
    if (id >= MAX_COMPONENTS) {
        return -1;
    }
    return _columnOf[id];
}

u32 Archetype::GetAddEdge(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
    return _addEdges[id];
}

void Archetype::SetAddEdge(ComponentId id, u32 archetype) {
    NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
    _addEdges[id] = archetype;
}

u32 Archetype::GetRemoveEdge(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
    return _removeEdges[id];
}

void Archetype::SetRemoveEdge(ComponentId id, u32 archetype) {
    NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
    _removeEdges[id] = archetype;
}

std::byte* Archetype::GetColumnAt(u32 chunk, u32 column, u32 row) const {
    return _chunks[chunk] + _offsets[column] + static_cast<std::size_t>(row) * _infos[column].size;
}

void Archetype::DestroyRow(u32 chunk, u32 row) {
    for (u32 c = 0; c < _infos.size(); ++c) {
        if (!_infos[c].isTrivial) {
            _infos[c].destroy(GetColumnAt(chunk, c, row));
        }
    }
}

} // namespace nuts_bolts::ecs
