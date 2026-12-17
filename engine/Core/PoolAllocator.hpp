#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <utility>

#include "Core/Assert.hpp"
#include "Core/Types.hpp"

namespace nuts_bolts {

// Fixed-capacity object pool with an intrusive free list threaded through unused slots.
// Objects still alive when the pool is destroyed are not destructed.
template <class T>
class PoolAllocator {
    union Slot {
        Slot* next;
        alignas(T) std::byte obj[sizeof(T)];
    };

public:
    explicit PoolAllocator(u32 capacity) : _slots(std::make_unique<Slot[]>(capacity)), _capacity(capacity) {
        for (u32 i = 0; i < capacity; ++i) _slots[i].next = (i + 1 < capacity) ? &_slots[i + 1] : nullptr;
        _freeHead = capacity > 0 ? &_slots[0] : nullptr;
    }

    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;

    // Returns nullptr when the pool is full.
    template <class... A>
    [[nodiscard]] T* Create(A&&... args) {
        if (!_freeHead) return nullptr;
        Slot* slot = _freeHead;
        Slot* next = slot->next; // must be read before construction overwrites the union
        T* obj = ::new (static_cast<void*>(slot->obj)) T(std::forward<A>(args)...);
        _freeHead = next;
        ++_size;
        return obj;
    }

    void Destroy(T* p) {
        NUTS_BOLTS_ASSERT(p != nullptr, "PoolAllocator::Destroy(nullptr)");
        NUTS_BOLTS_ASSERT(_size > 0, "PoolAllocator::Destroy on empty pool");
        // All validation happens before any mutation (including the destructor call).
        const auto addr = reinterpret_cast<std::uintptr_t>(p);
        const auto base = reinterpret_cast<std::uintptr_t>(_slots.get());
        const bool isInRange =
            addr >= base && addr - base < static_cast<std::uintptr_t>(_capacity) * sizeof(Slot);
        NUTS_BOLTS_ASSERT(isInRange && (addr - base) % sizeof(Slot) == 0,
                          "PoolAllocator::Destroy of foreign pointer");
        Slot* slot = reinterpret_cast<Slot*>(p);
        p->~T();
        slot->next = _freeHead;
        _freeHead = slot;
        --_size;
    }

    u32 size() const { return _size; }
    u32 Capacity() const { return _capacity; }

private:
    std::unique_ptr<Slot[]> _slots;
    u32 _capacity;
    u32 _size = 0;
    Slot* _freeHead = nullptr;
};

} // namespace nuts_bolts
