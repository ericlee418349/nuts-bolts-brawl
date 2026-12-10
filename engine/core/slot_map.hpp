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
        if (freeHead_ != kNoSlot) {
            slot = freeHead_;
            freeHead_ = slots_[slot].denseOrNextFree;
        } else {
            PO_ASSERT(slots_.size() <= HandleType::kMaxIndex, "SlotMap index overflow");
            slot = static_cast<u32>(slots_.size());
            slots_.push_back(Slot{0, 1});
        }
        slots_[slot].denseOrNextFree = static_cast<u32>(values_.size());
        values_.push_back(std::move(value));
        denseToSlot_.push_back(slot);
        return HandleType::make(slot, slots_[slot].generation);
    }

    bool remove(HandleType h) {
        if (!contains(h)) {
            return false;
        }
        const u32 slot = h.index();
        const u32 dense = slots_[slot].denseOrNextFree;
        const u32 last = static_cast<u32>(values_.size()) - 1;
        if (dense != last) {
            values_[dense] = std::move(values_[last]);
            const u32 movedSlot = denseToSlot_[last];
            denseToSlot_[dense] = movedSlot;
            slots_[movedSlot].denseOrNextFree = dense;
        }
        values_.pop_back();
        denseToSlot_.pop_back();
        slots_[slot].generation = nextGeneration(slots_[slot].generation);
        slots_[slot].denseOrNextFree = freeHead_;
        freeHead_ = slot;
        return true;
    }

    T* get(HandleType h) { return contains(h) ? &values_[slots_[h.index()].denseOrNextFree] : nullptr; }
    const T* get(HandleType h) const {
        return contains(h) ? &values_[slots_[h.index()].denseOrNextFree] : nullptr;
    }

    bool contains(HandleType h) const {
        if (h.isNull() || h.index() >= slots_.size()) {
            return false;
        }
        const Slot& s = slots_[h.index()];
        // A free slot's generation was already advanced, so no live handle can match it;
        // the dense back-pointer check guards against hand-forged handles.
        return s.generation == h.generation() && s.denseOrNextFree < values_.size() &&
               denseToSlot_[s.denseOrNextFree] == h.index();
    }

    u32 size() const { return static_cast<u32>(values_.size()); }
    std::span<T> values() { return values_; }
    std::span<const T> values() const { return values_; }

    HandleType handleAt(u32 denseIndex) const {
        PO_ASSERT(denseIndex < values_.size(), "SlotMap::handleAt out of range");
        const u32 slot = denseToSlot_[denseIndex];
        return HandleType::make(slot, slots_[slot].generation);
    }

private:
    static constexpr u32 kNoSlot = 0xFFFFFFFFu;
    struct Slot {
        u32 denseOrNextFree;
        u32 generation;
    };

    std::vector<T> values_;
    std::vector<u32> denseToSlot_;
    std::vector<Slot> slots_;
    u32 freeHead_ = kNoSlot;
};

} // namespace po
