#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <utility>

#include "core/assert.hpp"
#include "core/types.hpp"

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
    explicit PoolAllocator(u32 capacity) : slots_(std::make_unique<Slot[]>(capacity)), capacity_(capacity) {
        for (u32 i = 0; i < capacity; ++i) slots_[i].next = (i + 1 < capacity) ? &slots_[i + 1] : nullptr;
        freeHead_ = capacity > 0 ? &slots_[0] : nullptr;
    }

    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;

    // Returns nullptr when the pool is full.
    template <class... A>
    [[nodiscard]] T* create(A&&... args) {
        if (!freeHead_) return nullptr;
        Slot* slot = freeHead_;
        Slot* next = slot->next; // must be read before construction overwrites the union
        T* obj = ::new (static_cast<void*>(slot->obj)) T(std::forward<A>(args)...);
        freeHead_ = next;
        ++size_;
        return obj;
    }

    void destroy(T* p) {
        NUTS_BOLTS_ASSERT(p != nullptr, "PoolAllocator::destroy(nullptr)");
        NUTS_BOLTS_ASSERT(size_ > 0, "PoolAllocator::destroy on empty pool");
        // All validation happens before any mutation (including the destructor call).
        const auto addr = reinterpret_cast<std::uintptr_t>(p);
        const auto base = reinterpret_cast<std::uintptr_t>(slots_.get());
        const bool isInRange =
            addr >= base && addr - base < static_cast<std::uintptr_t>(capacity_) * sizeof(Slot);
        NUTS_BOLTS_ASSERT(isInRange && (addr - base) % sizeof(Slot) == 0,
                          "PoolAllocator::destroy of foreign pointer");
        Slot* slot = reinterpret_cast<Slot*>(p);
        p->~T();
        slot->next = freeHead_;
        freeHead_ = slot;
        --size_;
    }

    u32 size() const { return size_; }
    u32 capacity() const { return capacity_; }

private:
    std::unique_ptr<Slot[]> slots_;
    u32 capacity_;
    u32 size_ = 0;
    Slot* freeHead_ = nullptr;
};

} // namespace nuts_bolts
