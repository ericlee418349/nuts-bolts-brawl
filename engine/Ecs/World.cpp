#include "Ecs/World.hpp"

#include <bit>
#include <cstring>
#include <span>

#include "Core/FixedVector.hpp"

namespace nuts_bolts::ecs {

World::World() {
    [[maybe_unused]] const u32 empty = FindOrCreateArchetype(ComponentMask{});
    NUTS_BOLTS_ASSERT(empty == EMPTY_ARCHETYPE, "World: the empty archetype must have id 0");
}

World::~World() {
    // Destroy remaining Table components and return chunks while _chunks is still alive.
    _archetypes.clear();
}

Entity World::Spawn() {
    AssertNotIterating();
    return SpawnEmpty();
}

Entity World::SpawnDeferred() {
    return SpawnEmpty();
}

Entity World::SpawnEmpty() {
    const Entity e = AllocateEntity();
    try {
        Place(e, EMPTY_ARCHETYPE);
    } catch (...) {
        FreeIndex(e.Index());
        throw;
    }
    return e;
}

void World::AddErased(Entity e, ComponentId id, void* src) {
    AssertNotIterating();
    NUTS_BOLTS_ASSERT(IsAlive(e), "World::AddErased: entity is not alive");
    const ComponentInfo& info = _types.GetInfo(id);
    if (info.storage == Storage::Sparse) {
        NUTS_BOLTS_ASSERT(_sparse[id] != nullptr, "World: sparse storage missing for component");
        _sparse[id]->EmplaceFrom(e, src);
        return;
    }
    const EntityRecord& rec = _records[e.Index()];
    if (_archetypes[rec.archetype]->FindColumnIndex(id) >= 0) {
        void* existing = GetComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id);
        if (!info.isTrivial) {
            info.destroy(existing);
        }
        info.moveConstruct(existing, src);
        return;
    }
    const u32 dst = FindNeighbour(rec.archetype, id, true);
    const RowSlot slot = Migrate(e, dst);
    info.moveConstruct(GetComponentAt(dst, slot, id), src);
}

void World::RemoveErased(Entity e, ComponentId id) {
    AssertNotIterating();
    NUTS_BOLTS_ASSERT(IsAlive(e), "World::RemoveErased: entity is not alive");
    if (_types.GetInfo(id).storage == Storage::Sparse) {
        NUTS_BOLTS_ASSERT(_sparse[id] != nullptr, "World: sparse storage missing for component");
        _sparse[id]->Remove(e);
        return;
    }
    const u32 src = _records[e.Index()].archetype;
    if (_archetypes[src]->FindColumnIndex(id) < 0) {
        return;
    }
    Migrate(e, FindNeighbour(src, id, false));
}

void World::Destroy(Entity e) {
    AssertNotIterating();
    NUTS_BOLTS_ASSERT(IsAlive(e), "World::Destroy: entity is not alive");
    if (!IsAlive(e)) {
        return;
    }
    EntityRecord& rec = _records[e.Index()];
    const RowSlot slot{rec.chunk, rec.row};
    const Entity moved = _archetypes[rec.archetype]->RemoveRow(slot, true);
    if (!moved.IsNull()) {
        _records[moved.Index()].chunk = slot.chunk;
        _records[moved.Index()].row = slot.row;
    }
    for (const std::unique_ptr<ISparseStorage>& storage : _sparse) {
        if (storage != nullptr) {
            storage->Remove(e);
        }
    }
    FreeIndex(e.Index());
    --_aliveCount;
}

bool World::IsAlive(Entity e) const {
    const u32 index = e.Index();
    return !e.IsNull() && index < _records.size() && _records[index].generation == e.Generation() &&
           _records[index].archetype != NO_ARCHETYPE;
}

const Archetype& World::GetArchetype(u32 id) const {
    NUTS_BOLTS_ASSERT(id < _archetypes.size(), "World::GetArchetype: id out of range");
    return *_archetypes[id];
}

u32 World::GetArchetypeId(Entity e) const {
    return IsAlive(e) ? _records[e.Index()].archetype : NO_ARCHETYPE;
}

u32 World::FindOrCreateArchetype(ComponentMask tableMask) {
    const auto it = _archetypeIndex.find(tableMask.bits);
    if (it != _archetypeIndex.end()) {
        return it->second;
    }
    // Set bits in ascending order give the strictly ascending id list Archetype expects.
    FixedVector<ComponentId, MAX_COMPONENTS> ids;
    for (u64 bits = tableMask.bits; bits != 0; bits &= bits - 1) {
        ids.push_back(static_cast<ComponentId>(std::countr_zero(bits)));
    }
    const u32 id = static_cast<u32>(_archetypes.size());
    // Allocate everything first so the final push_back cannot throw and leave the index and
    // the archetype list out of sync.
    if (_archetypes.size() == _archetypes.capacity()) {
        _archetypes.reserve(_archetypes.empty() ? 8 : _archetypes.size() * 2);
    }
    auto created = std::make_unique<Archetype>(id, std::span<const ComponentId>(ids.begin(), ids.end()),
                                               _types, _chunks);
    _archetypeIndex.emplace(tableMask.bits, id);
    _archetypes.push_back(std::move(created));
    return id;
}

u32 World::FindNeighbour(u32 src, ComponentId id, bool isAdding) {
    Archetype& from = *_archetypes[src];
    const u32 cached = isAdding ? from.GetAddEdge(id) : from.GetRemoveEdge(id);
    if (cached != NO_ARCHETYPE) {
        return cached;
    }

    ComponentMask mask = from.Mask();
    if (isAdding) {
        mask.Set(id);
    } else {
        mask.Reset(id);
    }
    // Archetypes are owned through unique_ptr, so `from` stays valid if this creates one.
    const u32 dst = FindOrCreateArchetype(mask);

    // Cache both directions: the reverse edge of "src + id -> dst" is "dst - id -> src".
    if (isAdding) {
        from.SetAddEdge(id, dst);
        _archetypes[dst]->SetRemoveEdge(id, src);
    } else {
        from.SetRemoveEdge(id, dst);
        _archetypes[dst]->SetAddEdge(id, src);
    }
    return dst;
}

u32 World::FindOrAddQueryCacheEntry(ComponentMask includeTable, ComponentMask excludeTable) {
    ++_queryStats.lookups;
    u32 index = 0;
    while (index < _queryCache.size() &&
           !(_queryCache[index].include == includeTable && _queryCache[index].exclude == excludeTable)) {
        ++index;
    }
    if (index == _queryCache.size()) {
        _queryCache.push_back(detail::QueryCacheEntry{includeTable, excludeTable, {}, 0});
    }

    detail::QueryCacheEntry& entry = _queryCache[index];
    const u32 total = static_cast<u32>(_archetypes.size());
    for (u32 id = entry.scannedUpTo; id < total; ++id) {
        const ComponentMask mask = _archetypes[id]->Mask();
        if (mask.ContainsAll(includeTable) && !mask.Intersects(excludeTable)) {
            entry.archetypes.push_back(id);
        }
    }
    _queryStats.archetypesScanned += total - entry.scannedUpTo;
    entry.scannedUpTo = total;
    return index;
}

RowSlot World::Migrate(Entity e, u32 dst) {
    EntityRecord& rec = _records[e.Index()];
    const u32 srcId = rec.archetype;
    NUTS_BOLTS_ASSERT(srcId != dst, "World::Migrate: source and destination are the same archetype");
    Archetype& src = *_archetypes[srcId];
    const RowSlot from{rec.chunk, rec.row};
    const RowSlot to = _archetypes[dst]->AllocateRow(e);

    for (const ComponentId id : src.ComponentIds()) {
        const ComponentInfo& info = _types.GetInfo(id);
        void* source = GetComponentAt(srcId, from, id);
        if (_archetypes[dst]->FindColumnIndex(id) >= 0) {
            void* target = GetComponentAt(dst, to, id);
            if (info.isTrivial) {
                std::memcpy(target, source, info.size);
            } else {
                info.moveConstruct(target, source);
            }
        } else if (!info.isTrivial) {
            info.destroy(source);
        }
    }

    // Components were moved out (or destroyed) above, so RemoveRow must not destroy them.
    const Entity moved = src.RemoveRow(from, false);
    if (!moved.IsNull()) {
        _records[moved.Index()].chunk = from.chunk;
        _records[moved.Index()].row = from.row;
    }
    rec.archetype = dst;
    rec.chunk = to.chunk;
    rec.row = to.row;
    return to;
}

Entity World::AllocateEntity() {
    u32 index;
    if (_freeHead != NO_FREE_INDEX) {
        index = _freeHead;
        _freeHead = _records[index].chunk;
        if (_freeHead == NO_FREE_INDEX) {
            _freeTail = NO_FREE_INDEX;
        }
    } else {
        index = static_cast<u32>(_records.size());
        NUTS_BOLTS_ASSERT(index <= Entity::MAX_INDEX, "World: entity index space exhausted");
        _records.push_back(EntityRecord{NO_ARCHETYPE, NO_FREE_INDEX, 0, 1});
    }
    return Entity::Make(index, _records[index].generation);
}

void World::FreeIndex(u32 index) {
    EntityRecord& rec = _records[index];
    rec.generation = GetNextGeneration(rec.generation);
    rec.archetype = NO_ARCHETYPE;
    rec.chunk = NO_FREE_INDEX;
    if (_freeTail == NO_FREE_INDEX) {
        _freeHead = index;
    } else {
        _records[_freeTail].chunk = index;
    }
    _freeTail = index;
}

RowSlot World::Place(Entity e, u32 arch) {
    const RowSlot slot = _archetypes[arch]->AllocateRow(e);
    EntityRecord& rec = _records[e.Index()];
    rec.archetype = arch;
    rec.chunk = slot.chunk;
    rec.row = slot.row;
    ++_aliveCount;
    return slot;
}

void* World::GetComponentAt(u32 arch, RowSlot slot, ComponentId id) {
    void* column = _archetypes[arch]->GetColumn(slot.chunk, id);
    NUTS_BOLTS_ASSERT(column != nullptr, "World: archetype has no column for component");
    return static_cast<std::byte*>(column) + static_cast<std::size_t>(slot.row) * _types.GetInfo(id).size;
}

} // namespace nuts_bolts::ecs
