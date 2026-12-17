#include "ecs/world.hpp"

#include <bit>
#include <cstring>
#include <span>

#include "core/fixed_vector.hpp"

namespace nuts_bolts::ecs {

World::World() {
    [[maybe_unused]] const u32 empty = findOrCreateArchetype(ComponentMask{});
    NUTS_BOLTS_ASSERT(empty == kEmptyArchetype, "World: the empty archetype must have id 0");
}

World::~World() {
    // Destroy remaining Table components and return chunks while chunks_ is still alive.
    archetypes_.clear();
}

Entity World::spawn() {
    assertNotIterating();
    return spawnEmpty();
}

Entity World::spawnDeferred() {
    return spawnEmpty();
}

Entity World::spawnEmpty() {
    const Entity e = allocateEntity();
    try {
        place(e, kEmptyArchetype);
    } catch (...) {
        freeIndex(e.index());
        throw;
    }
    return e;
}

void World::addErased(Entity e, ComponentId id, void* src) {
    assertNotIterating();
    NUTS_BOLTS_ASSERT(isAlive(e), "World::addErased: entity is not alive");
    const ComponentInfo& info = types_.getInfo(id);
    if (info.storage == Storage::Sparse) {
        NUTS_BOLTS_ASSERT(sparse_[id] != nullptr, "World: sparse storage missing for component");
        sparse_[id]->emplaceFrom(e, src);
        return;
    }
    const EntityRecord& rec = records_[e.index()];
    if (archetypes_[rec.archetype]->findColumnIndex(id) >= 0) {
        void* existing = getComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id);
        if (!info.isTrivial) {
            info.destroy(existing);
        }
        info.moveConstruct(existing, src);
        return;
    }
    const u32 dst = findNeighbour(rec.archetype, id, true);
    const RowSlot slot = migrate(e, dst);
    info.moveConstruct(getComponentAt(dst, slot, id), src);
}

void World::removeErased(Entity e, ComponentId id) {
    assertNotIterating();
    NUTS_BOLTS_ASSERT(isAlive(e), "World::removeErased: entity is not alive");
    if (types_.getInfo(id).storage == Storage::Sparse) {
        NUTS_BOLTS_ASSERT(sparse_[id] != nullptr, "World: sparse storage missing for component");
        sparse_[id]->remove(e);
        return;
    }
    const u32 src = records_[e.index()].archetype;
    if (archetypes_[src]->findColumnIndex(id) < 0) {
        return;
    }
    migrate(e, findNeighbour(src, id, false));
}

void World::destroy(Entity e) {
    assertNotIterating();
    NUTS_BOLTS_ASSERT(isAlive(e), "World::destroy: entity is not alive");
    if (!isAlive(e)) {
        return;
    }
    EntityRecord& rec = records_[e.index()];
    const RowSlot slot{rec.chunk, rec.row};
    const Entity moved = archetypes_[rec.archetype]->removeRow(slot, true);
    if (!moved.isNull()) {
        records_[moved.index()].chunk = slot.chunk;
        records_[moved.index()].row = slot.row;
    }
    for (const std::unique_ptr<ISparseStorage>& storage : sparse_) {
        if (storage != nullptr) {
            storage->remove(e);
        }
    }
    freeIndex(e.index());
    --aliveCount_;
}

bool World::isAlive(Entity e) const {
    const u32 index = e.index();
    return !e.isNull() && index < records_.size() && records_[index].generation == e.generation() &&
           records_[index].archetype != kNoArchetype;
}

const Archetype& World::getArchetype(u32 id) const {
    NUTS_BOLTS_ASSERT(id < archetypes_.size(), "World::archetype: id out of range");
    return *archetypes_[id];
}

u32 World::getArchetypeId(Entity e) const {
    return isAlive(e) ? records_[e.index()].archetype : kNoArchetype;
}

u32 World::findOrCreateArchetype(ComponentMask tableMask) {
    const auto it = archetypeIndex_.find(tableMask.bits);
    if (it != archetypeIndex_.end()) {
        return it->second;
    }
    // Set bits in ascending order give the strictly ascending id list Archetype expects.
    FixedVector<ComponentId, kMaxComponents> ids;
    for (u64 bits = tableMask.bits; bits != 0; bits &= bits - 1) {
        ids.push_back(static_cast<ComponentId>(std::countr_zero(bits)));
    }
    const u32 id = static_cast<u32>(archetypes_.size());
    // Allocate everything first so the final push_back cannot throw and leave the index and
    // the archetype list out of sync.
    if (archetypes_.size() == archetypes_.capacity()) {
        archetypes_.reserve(archetypes_.empty() ? 8 : archetypes_.size() * 2);
    }
    auto created = std::make_unique<Archetype>(id, std::span<const ComponentId>(ids.begin(), ids.end()),
                                               types_, chunks_);
    archetypeIndex_.emplace(tableMask.bits, id);
    archetypes_.push_back(std::move(created));
    return id;
}

u32 World::findNeighbour(u32 src, ComponentId id, bool isAdding) {
    Archetype& from = *archetypes_[src];
    const u32 cached = isAdding ? from.getAddEdge(id) : from.getRemoveEdge(id);
    if (cached != kNoArchetype) {
        return cached;
    }

    ComponentMask mask = from.mask();
    if (isAdding) {
        mask.set(id);
    } else {
        mask.reset(id);
    }
    // Archetypes are owned through unique_ptr, so `from` stays valid if this creates one.
    const u32 dst = findOrCreateArchetype(mask);

    // Cache both directions: the reverse edge of "src + id -> dst" is "dst - id -> src".
    if (isAdding) {
        from.setAddEdge(id, dst);
        archetypes_[dst]->setRemoveEdge(id, src);
    } else {
        from.setRemoveEdge(id, dst);
        archetypes_[dst]->setAddEdge(id, src);
    }
    return dst;
}

u32 World::findOrAddQueryCacheEntry(ComponentMask includeTable, ComponentMask excludeTable) {
    ++queryStats_.lookups;
    u32 index = 0;
    while (index < queryCache_.size() &&
           !(queryCache_[index].include == includeTable && queryCache_[index].exclude == excludeTable)) {
        ++index;
    }
    if (index == queryCache_.size()) {
        queryCache_.push_back(detail::QueryCacheEntry{includeTable, excludeTable, {}, 0});
    }

    detail::QueryCacheEntry& entry = queryCache_[index];
    const u32 total = static_cast<u32>(archetypes_.size());
    for (u32 id = entry.scannedUpTo; id < total; ++id) {
        const ComponentMask mask = archetypes_[id]->mask();
        if (mask.containsAll(includeTable) && !mask.intersects(excludeTable)) {
            entry.archetypes.push_back(id);
        }
    }
    queryStats_.archetypesScanned += total - entry.scannedUpTo;
    entry.scannedUpTo = total;
    return index;
}

RowSlot World::migrate(Entity e, u32 dst) {
    EntityRecord& rec = records_[e.index()];
    const u32 srcId = rec.archetype;
    NUTS_BOLTS_ASSERT(srcId != dst, "World::migrate: source and destination are the same archetype");
    Archetype& src = *archetypes_[srcId];
    const RowSlot from{rec.chunk, rec.row};
    const RowSlot to = archetypes_[dst]->allocateRow(e);

    for (const ComponentId id : src.componentIds()) {
        const ComponentInfo& info = types_.getInfo(id);
        void* source = getComponentAt(srcId, from, id);
        if (archetypes_[dst]->findColumnIndex(id) >= 0) {
            void* target = getComponentAt(dst, to, id);
            if (info.isTrivial) {
                std::memcpy(target, source, info.size);
            } else {
                info.moveConstruct(target, source);
            }
        } else if (!info.isTrivial) {
            info.destroy(source);
        }
    }

    // Components were moved out (or destroyed) above, so removeRow must not destroy them.
    const Entity moved = src.removeRow(from, false);
    if (!moved.isNull()) {
        records_[moved.index()].chunk = from.chunk;
        records_[moved.index()].row = from.row;
    }
    rec.archetype = dst;
    rec.chunk = to.chunk;
    rec.row = to.row;
    return to;
}

Entity World::allocateEntity() {
    u32 index;
    if (freeHead_ != kNoFreeIndex) {
        index = freeHead_;
        freeHead_ = records_[index].chunk;
        if (freeHead_ == kNoFreeIndex) {
            freeTail_ = kNoFreeIndex;
        }
    } else {
        index = static_cast<u32>(records_.size());
        NUTS_BOLTS_ASSERT(index <= Entity::kMaxIndex, "World: entity index space exhausted");
        records_.push_back(EntityRecord{kNoArchetype, kNoFreeIndex, 0, 1});
    }
    return Entity::make(index, records_[index].generation);
}

void World::freeIndex(u32 index) {
    EntityRecord& rec = records_[index];
    rec.generation = getNextGeneration(rec.generation);
    rec.archetype = kNoArchetype;
    rec.chunk = kNoFreeIndex;
    if (freeTail_ == kNoFreeIndex) {
        freeHead_ = index;
    } else {
        records_[freeTail_].chunk = index;
    }
    freeTail_ = index;
}

RowSlot World::place(Entity e, u32 arch) {
    const RowSlot slot = archetypes_[arch]->allocateRow(e);
    EntityRecord& rec = records_[e.index()];
    rec.archetype = arch;
    rec.chunk = slot.chunk;
    rec.row = slot.row;
    ++aliveCount_;
    return slot;
}

void* World::getComponentAt(u32 arch, RowSlot slot, ComponentId id) {
    void* column = archetypes_[arch]->getColumn(slot.chunk, id);
    NUTS_BOLTS_ASSERT(column != nullptr, "World: archetype has no column for component");
    return static_cast<std::byte*>(column) + static_cast<std::size_t>(slot.row) * types_.getInfo(id).size;
}

} // namespace nuts_bolts::ecs
