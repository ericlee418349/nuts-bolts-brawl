#pragma once

#include "Core/Assert.hpp"
#include "Core/Handle.hpp"
#include "Core/Types.hpp"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace nuts_bolts {

// Dense-storage generational map. Values are packed contiguously (swap-and-pop on remove);
// handles stay valid across moves and become stale once their slot is reused.
template <class T, class Tag = T>
class SlotMap {
public:
    using HandleType = Handle<Tag>;

    // Strong guarantee: every allocation, and the move of value into storage, happens before
    // any bookkeeping changes, so a throw leaves the map unchanged.
    [[nodiscard]] HandleType Insert(T value) {
        const bool isFresh = _freeHead == NO_SLOT;
        if (isFresh) {
            NUTS_BOLTS_ASSERT(_slots.size() <= HandleType::MAX_INDEX, "SlotMap index overflow");
            ReserveOneMore(_slots);
        }
        ReserveOneMore(_values);
        ReserveOneMore(_denseToSlot);
        _values.push_back(std::move(value));

        // Nothing below can throw: capacity is reserved.
        u32 slot;
        if (!isFresh) {
            slot = _freeHead;
            _freeHead = _slots[slot].denseOrNextFree;
        } else {
            slot = static_cast<u32>(_slots.size());
            _slots.push_back(Slot{0, 1});
        }
        _slots[slot].denseOrNextFree = static_cast<u32>(_values.size() - 1);
        _denseToSlot.push_back(slot);
        return HandleType::Make(slot, _slots[slot].generation);
    }

    bool Remove(HandleType h) {
        if (!Contains(h)) {
            return false;
        }
        const u32 slot = h.Index();
        const u32 dense = _slots[slot].denseOrNextFree;
        const u32 last = static_cast<u32>(_values.size()) - 1;
        if (dense != last) {
            _values[dense] = std::move(_values[last]);
            const u32 movedSlot = _denseToSlot[last];
            _denseToSlot[dense] = movedSlot;
            _slots[movedSlot].denseOrNextFree = dense;
        }
        _values.pop_back();
        _denseToSlot.pop_back();
        _slots[slot].generation = GetNextGeneration(_slots[slot].generation);
        _slots[slot].denseOrNextFree = _freeHead;
        _freeHead = slot;
        return true;
    }

    T* Get(HandleType h) { return Contains(h) ? &_values[_slots[h.Index()].denseOrNextFree] : nullptr; }
    const T* Get(HandleType h) const {
        return Contains(h) ? &_values[_slots[h.index()].denseOrNextFree] : nullptr;
    }

    bool Contains(HandleType h) const {
        if (h.IsNull() || h.Index() >= _slots.size()) {
            return false;
        }
        const Slot& s = _slots[h.Index()];
        // A free slot's generation was already advanced, so no live handle can match it;
        // the dense back-pointer check guards against hand-forged handles.
        return s.generation == h.Generation() && s.denseOrNextFree < _values.size() &&
               _denseToSlot[s.denseOrNextFree] == h.Index();
    }

    u32 size() const { return static_cast<u32>(_values.size()); }
    std::span<T> Values() { return _values; }
    std::span<const T> Values() const { return _values; }

    HandleType GetHandleAt(u32 denseIndex) const {
        NUTS_BOLTS_ASSERT(denseIndex < _values.size(), "SlotMap::GetHandleAt out of range");
        const u32 slot = _denseToSlot[denseIndex];
        return HandleType::Make(slot, _slots[slot].generation);
    }

private:
    static constexpr u32 NO_SLOT = 0xFFFFFFFFu;

    // Ensures one more push_back cannot reallocate (geometric growth).
    template <class V>
    static void ReserveOneMore(V& v) {
        if (v.size() == v.capacity()) {
            v.reserve(v.empty() ? 8 : v.size() * 2);
        }
    }

    struct Slot {
        u32 denseOrNextFree;
        u32 generation;
    };

    std::vector<T> _values;
    std::vector<u32> _denseToSlot;
    std::vector<Slot> _slots;
    u32 _freeHead = NO_SLOT;
};

} // namespace nuts_bolts
