#pragma once

#include "core/assert.hpp"
#include "core/handle.hpp"
#include "core/types.hpp"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace po {

// Dense-storage generational map. Values are packed contiguously (swap-and-pop on remove);
// handles stay valid across moves and become stale once their slot is reused.
template <class T, class Tag = T>
class SlotMap {
public:
    using HandleType = Handle<Tag>;

    HandleType insert(T value) {
        u32 slot;
        if (_freeHead != kNoSlot) {
            slot = _freeHead;
            _freeHead = _slots[slot].denseOrNextFree;
        } else {
            PO_ASSERT(_slots.size() <= HandleType::kMaxIndex, "SlotMap index overflow");
            slot = static_cast<u32>(_slots.size());
            _slots.push_back(Slot{0, 1});
        }
        _slots[slot].denseOrNextFree = static_cast<u32>(_values.size());
        _values.push_back(std::move(value));
        _denseToSlot.push_back(slot);
        return HandleType::make(slot, _slots[slot].generation);
    }

    bool remove(HandleType h) {
        if (!contains(h)) {
            return false;
        }
        const u32 slot = h.index();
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
        _slots[slot].generation = nextGeneration(_slots[slot].generation);
        _slots[slot].denseOrNextFree = _freeHead;
        _freeHead = slot;
        return true;
    }

    T* get(HandleType h) { return contains(h) ? &_values[_slots[h.index()].denseOrNextFree] : nullptr; }
    const T* get(HandleType h) const {
        return contains(h) ? &_values[_slots[h.index()].denseOrNextFree] : nullptr;
    }

    bool contains(HandleType h) const {
        if (h.isNull() || h.index() >= _slots.size()) {
            return false;
        }
        const Slot& s = _slots[h.index()];
        // A free slot's generation was already advanced, so no live handle can match it;
        // the dense back-pointer check guards against hand-forged handles.
        return s.generation == h.generation() && s.denseOrNextFree < _values.size() &&
               _denseToSlot[s.denseOrNextFree] == h.index();
    }

    u32 size() const { return static_cast<u32>(_values.size()); }
    std::span<T> values() { return _values; }
    std::span<const T> values() const { return _values; }

    HandleType handleAt(u32 denseIndex) const {
        PO_ASSERT(denseIndex < _values.size(), "SlotMap::handleAt out of range");
        const u32 slot = _denseToSlot[denseIndex];
        return HandleType::make(slot, _slots[slot].generation);
    }

private:
    static constexpr u32 kNoSlot = 0xFFFFFFFFu;
    struct Slot {
        u32 denseOrNextFree;
        u32 generation;
    };

    std::vector<T> _values;
    std::vector<u32> _denseToSlot;
    std::vector<Slot> _slots;
    u32 _freeHead = kNoSlot;
};

} // namespace po
