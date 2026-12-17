#pragma once

#include <algorithm>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include "core/assert.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {

// Type-erased view of a sparse component storage, so World can remove an entity from
// every sparse storage without knowing the component types.
class ISparseStorage {
public:
    virtual ~ISparseStorage() = default;
    virtual void remove(Entity e) = 0;
    virtual bool contains(Entity e) const = 0;
    // Move-constructs a value for e from *src (overwriting an existing one), then destroys *src.
    virtual void emplaceFrom(Entity e, void* src) = 0;
};

// Sparse-set storage for components that are added and removed often.
//
//   sparse: entity index -> dense index, allocated lazily in pages of kPageSize slots
//   dense:  entities_[i] and values_[i] describe the same component, packed contiguously
//
// Removal is swap-and-pop, so dense order changes on removal.
template <class T>
class SparseSet final : public ISparseStorage {
public:
    static constexpr u32 kPageSize = 4096;

    // Inserts value for e, or overwrites the existing value if e already has one.
    T& emplace(Entity e, T value) {
        NUTS_BOLTS_ASSERT(!e.isNull(), "SparseSet::emplace: null entity");
        u32& slot = getSlot(e.index());
        if (slot != kNone) {
            NUTS_BOLTS_ASSERT(entities_[slot] == e,
                              "SparseSet::emplace: index is held by another generation");
            values_[slot] = std::move(value);
            return values_[slot];
        }
        values_.push_back(std::move(value));
        try {
            entities_.push_back(e);
        } catch (...) {
            values_.pop_back();
            throw;
        }
        slot = static_cast<u32>(values_.size() - 1);
        return values_.back();
    }

    void emplaceFrom(Entity e, void* src) override {
        T* value = static_cast<T*>(src);
        emplace(e, std::move(*value));
        value->~T();
    }

    T* get(Entity e) {
        const u32 d = findDenseIndex(e);
        return d == kNone ? nullptr : &values_[d];
    }

    bool contains(Entity e) const override { return findDenseIndex(e) != kNone; }

    // Does nothing if e has no value here.
    void remove(Entity e) override {
        const u32 d = findDenseIndex(e);
        if (d == kNone) {
            return;
        }
        const u32 last = size() - 1;
        if (d != last) {
            values_[d] = std::move(values_[last]);
            entities_[d] = entities_[last];
            getSlot(entities_[d].index()) = d;
        }
        values_.pop_back();
        entities_.pop_back();
        getSlot(e.index()) = kNone;
    }

    std::span<const Entity> entities() const { return entities_; }
    std::span<T> values() { return values_; }
    u32 size() const { return static_cast<u32>(values_.size()); }

private:
    static constexpr u32 kNone = 0xFFFFFFFF;

    // Dense index of e, or kNone if e (with this exact generation) is not stored.
    u32 findDenseIndex(Entity e) const {
        const u32 page = e.index() / kPageSize;
        if (page >= pages_.size() || pages_[page] == nullptr) {
            return kNone;
        }
        const u32 d = pages_[page][e.index() % kPageSize];
        return (d != kNone && entities_[d] == e) ? d : kNone;
    }

    // Sparse slot for an entity index, allocating its page on first use.
    u32& getSlot(u32 index) {
        const u32 page = index / kPageSize;
        if (page >= pages_.size()) {
            pages_.resize(page + 1);
        }
        if (pages_[page] == nullptr) {
            pages_[page] = std::make_unique<u32[]>(kPageSize);
            std::fill_n(pages_[page].get(), kPageSize, kNone);
        }
        return pages_[page][index % kPageSize];
    }

    std::vector<std::unique_ptr<u32[]>> pages_;
    std::vector<Entity> entities_;
    std::vector<T> values_;
};

} // namespace nuts_bolts::ecs
