#include "ecs/archetype.hpp"

#include <cstring>
#include <new>

#include "core/vector_growth.hpp"

namespace nuts_bolts::ecs {

namespace {

std::size_t alignUp(std::size_t v, std::size_t align) {
    return (v + align - 1) & ~(align - 1);
}

} // namespace

Archetype::Archetype(u32 id, std::span<const ComponentId> sortedTableIds, const ComponentTypes& types,
                     ChunkAllocator& allocator)
    : id_(id), allocator_(&allocator) {
    columnOf_.fill(-1);
    addEdges_.fill(kNoArchetype);
    removeEdges_.fill(kNoArchetype);

    std::size_t rowBytes = sizeof(Entity);
    for (std::size_t i = 0; i < sortedTableIds.size(); ++i) {
        const ComponentId cid = sortedTableIds[i];
        NUTS_BOLTS_ASSERT(cid < types.count(), "Archetype: unregistered component id");
        NUTS_BOLTS_ASSERT(i == 0 || sortedTableIds[i - 1] < cid,
                          "Archetype: component ids must be strictly ascending");
        const ComponentInfo& info = types.getInfo(cid);
        NUTS_BOLTS_ASSERT(info.storage == Storage::Table,
                          "Archetype: sparse components are not stored in archetypes");
        NUTS_BOLTS_ASSERT(info.align != 0 && (info.align & (info.align - 1)) == 0,
                          "Archetype: alignment must be a power of two");
        NUTS_BOLTS_ASSERT(info.align <= ChunkAllocator::kChunkAlign,
                          "Archetype: alignment exceeds chunk alignment");

        columnOf_[cid] = static_cast<i8>(ids_.size());
        ids_.push_back(cid);
        infos_.push_back(info);
        mask_.set(cid);
        rowBytes += info.size;
    }

    // Total bytes for n rows, including alignment padding before each column.
    // Also records each column's offset in offsetsOut when given.
    const auto layoutSize = [this](std::size_t n, FixedVector<u32, kMaxComponents>* offsetsOut) {
        std::size_t offset = n * sizeof(Entity);
        for (const ComponentInfo& info : infos_) {
            offset = alignUp(offset, info.align);
            if (offsetsOut != nullptr) {
                offsetsOut->push_back(static_cast<u32>(offset));
            }
            offset += n * info.size;
        }
        return offset;
    };

    std::size_t n = ChunkAllocator::kChunkSize / rowBytes;
    while (n > 0 && layoutSize(n, nullptr) > ChunkAllocator::kChunkSize) {
        --n;
    }
    NUTS_BOLTS_ASSERT(n >= 1, "Archetype: a single row does not fit in one chunk");
    capacity_ = static_cast<u32>(n);
    layoutSize(n, &offsets_);
}

Archetype::~Archetype() {
    for (u32 c = 0; c < chunks_.size(); ++c) {
        for (u32 r = 0; r < chunkRows_[c]; ++r) {
            destroyRow(c, r);
        }
        allocator_->release(chunks_[c]);
    }
}

RowSlot Archetype::allocateRow(Entity e) {
    if (chunks_.empty() || chunkRows_.back() == capacity_) {
        // Reserve bookkeeping first so a throwing push_back cannot leak the chunk.
        reserveOneMore(chunks_);
        reserveOneMore(chunkRows_);
        chunks_.push_back(allocator_->acquire());
        chunkRows_.push_back(0);
    }
    const u32 chunk = chunkCount() - 1;
    const u32 row = chunkRows_[chunk]++;
    getEntities(chunk)[row] = e;
    ++size_;
    return RowSlot{chunk, row};
}

Entity Archetype::removeRow(RowSlot slot, bool shouldDestroyComponents) {
    NUTS_BOLTS_ASSERT(slot.chunk < chunks_.size(), "Archetype::removeRow: chunk out of range");
    NUTS_BOLTS_ASSERT(slot.row < chunkRows_[slot.chunk], "Archetype::removeRow: row out of range");

    if (shouldDestroyComponents) {
        destroyRow(slot.chunk, slot.row);
    }

    const u32 lastChunk = chunkCount() - 1;
    const u32 lastRow = chunkRows_[lastChunk] - 1;
    Entity moved{};
    if (slot.chunk != lastChunk || slot.row != lastRow) {
        for (u32 c = 0; c < infos_.size(); ++c) {
            std::byte* dst = getColumnAt(slot.chunk, c, slot.row);
            std::byte* src = getColumnAt(lastChunk, c, lastRow);
            if (infos_[c].isTrivial) {
                std::memcpy(dst, src, infos_[c].size);
            } else {
                infos_[c].moveConstruct(dst, src);
            }
        }
        moved = getEntities(lastChunk)[lastRow];
        getEntities(slot.chunk)[slot.row] = moved;
    }

    --chunkRows_[lastChunk];
    --size_;
    if (chunkRows_[lastChunk] == 0) {
        allocator_->release(chunks_[lastChunk]);
        chunks_.pop_back();
        chunkRows_.pop_back();
    }
    return moved;
}

Entity* Archetype::getEntities(u32 chunk) {
    NUTS_BOLTS_ASSERT(chunk < chunks_.size(), "Archetype::entities: chunk out of range");
    // Entity array sits at offset 0; the chunk is 64-byte aligned.
    return std::launder(reinterpret_cast<Entity*>(chunks_[chunk]));
}

void* Archetype::getColumn(u32 chunk, ComponentId id) {
    NUTS_BOLTS_ASSERT(chunk < chunks_.size(), "Archetype::column: chunk out of range");
    const int c = findColumnIndex(id);
    if (c < 0) {
        return nullptr;
    }
    return chunks_[chunk] + offsets_[static_cast<u32>(c)];
}

int Archetype::findColumnIndex(ComponentId id) const {
    if (id >= kMaxComponents) {
        return -1;
    }
    return columnOf_[id];
}

u32 Archetype::getAddEdge(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
    return addEdges_[id];
}

void Archetype::setAddEdge(ComponentId id, u32 archetype) {
    NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
    addEdges_[id] = archetype;
}

u32 Archetype::getRemoveEdge(ComponentId id) const {
    NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
    return removeEdges_[id];
}

void Archetype::setRemoveEdge(ComponentId id, u32 archetype) {
    NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
    removeEdges_[id] = archetype;
}

std::byte* Archetype::getColumnAt(u32 chunk, u32 column, u32 row) const {
    return chunks_[chunk] + offsets_[column] + static_cast<std::size_t>(row) * infos_[column].size;
}

void Archetype::destroyRow(u32 chunk, u32 row) {
    for (u32 c = 0; c < infos_.size(); ++c) {
        if (!infos_[c].isTrivial) {
            infos_[c].destroy(getColumnAt(chunk, c, row));
        }
    }
}

} // namespace nuts_bolts::ecs
