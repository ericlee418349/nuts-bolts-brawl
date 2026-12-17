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
    virtual void Remove(Entity e) = 0;
    virtual bool Contains(Entity e) const = 0;
    // Move-constructs a value for e from *src (overwriting an existing one), then destroys *src.
    virtual void EmplaceFrom(Entity e, void* src) = 0;
};

// Sparse-set storage for components that are added and removed often.
//
//   sparse: entity index -> dense index, allocated lazily in pages of ENTITIES_PER_PAGE slots
//   dense:  _entities[i] and _values[i] describe the same component, packed contiguously
//
// Removal is swap-and-pop, so dense order changes on removal.
template <class T>
class SparseSet final : public ISparseStorage {
public:
    static constexpr u32 ENTITIES_PER_PAGE = 4096;

    // Inserts value for e, or overwrites the existing value if e already has one.
    T& Emplace(Entity e, T value) {
        NUTS_BOLTS_ASSERT(!e.IsNull(), "SparseSet::emplace: null entity");
        u32& slot = GetSlot(e.Index());
        if (slot != NONE) {
            NUTS_BOLTS_ASSERT(_entities[slot] == e,
                              "SparseSet::emplace: index is held by another generation");
            _values[slot] = std::move(value);
            return _values[slot];
        }
        _values.push_back(std::move(value));
        try {
            _entities.push_back(e);
        } catch (...) {
            _values.pop_back();
            throw;
        }
        slot = static_cast<u32>(_values.size() - 1);
        return _values.back();
    }

    void EmplaceFrom(Entity e, void* src) override {
        T* value = static_cast<T*>(src);
        Emplace(e, std::move(*value));
        value->~T();
    }

    T* Get(Entity e) {
        const u32 d = FindDenseIndex(e);
        return d == NONE ? nullptr : &_values[d];
    }

    bool Contains(Entity e) const override { return FindDenseIndex(e) != NONE; }

    // Does nothing if e has no value here.
    void Remove(Entity e) override {
        const u32 d = FindDenseIndex(e);
        if (d == NONE) {
            return;
        }
        const u32 last = size() - 1;
        if (d != last) {
            _values[d] = std::move(_values[last]);
            _entities[d] = _entities[last];
            GetSlot(_entities[d].Index()) = d;
        }
        _values.pop_back();
        _entities.pop_back();
        GetSlot(e.Index()) = NONE;
    }

    std::span<const Entity> Entities() const { return _entities; }
    std::span<T> Values() { return _values; }
    u32 size() const { return static_cast<u32>(_values.size()); }

private:
    static constexpr u32 NONE = 0xFFFFFFFF;

    // Dense index of e, or NONE if e (with this exact generation) is not stored.
    u32 FindDenseIndex(Entity e) const {
        const u32 page = e.Index() / ENTITIES_PER_PAGE;
        if (page >= _pages.size() || _pages[page] == nullptr) {
            return NONE;
        }
        const u32 d = _pages[page][e.Index() % ENTITIES_PER_PAGE];
        return (d != NONE && _entities[d] == e) ? d : NONE;
    }

    // Sparse slot for an entity index, allocating its page on first use.
    u32& GetSlot(u32 index) {
        const u32 page = index / ENTITIES_PER_PAGE;
        if (page >= _pages.size()) {
            _pages.resize(page + 1);
        }
        if (_pages[page] == nullptr) {
            _pages[page] = std::make_unique<u32[]>(ENTITIES_PER_PAGE);
            std::fill_n(_pages[page].get(), ENTITIES_PER_PAGE, NONE);
        }
        return _pages[page][index % ENTITIES_PER_PAGE];
    }

    std::vector<std::unique_ptr<u32[]>> _pages;
    std::vector<Entity> _entities;
    std::vector<T> _values;
};

} // namespace nuts_bolts::ecs
