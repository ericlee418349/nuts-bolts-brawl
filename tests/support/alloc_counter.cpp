#include "alloc_counter.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

#ifdef _MSC_VER
#include <malloc.h>
#endif

namespace {

thread_local nuts_bolts::u64 gAllocCount = 0;
thread_local nuts_bolts::u64 gLastSize = 0;

void CountAllocation(std::size_t size) noexcept {
    ++gAllocCount;
    gLastSize = size;
}
thread_local bool gFailAllocations = false;

void* AllocateRaw(std::size_t size) noexcept {
    return std::malloc(size == 0 ? 1 : size);
}

void FreeRaw(void* p) noexcept {
    std::free(p);
}

void* AllocateAlignedRaw(std::size_t size, std::size_t align) noexcept {
    if (size == 0) size = 1;
#ifdef _MSC_VER
    return _aligned_malloc(size, align);
#else
    // aligned_alloc requires size to be a multiple of alignment.
    return std::aligned_alloc(align, (size + align - 1) / align * align);
#endif
}

void FreeAlignedRaw(void* p) noexcept {
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}

void* AllocateOrThrow(std::size_t size) {
    CountAllocation(size);
    if (gFailAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = AllocateRaw(size)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

void* AllocateAlignedOrThrow(std::size_t size, std::align_val_t al) {
    CountAllocation(size);
    if (gFailAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = AllocateAlignedRaw(size, static_cast<std::size_t>(al))) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

} // namespace

namespace nuts_bolts::test {
u64 GetAllocationCount() {
    return gAllocCount;
}

u64 GetLastAllocationSize() {
    return gLastSize;
}

bool SetFailAllocations(bool shouldFail) {
    const bool previous = gFailAllocations;
    gFailAllocations = shouldFail;
    return previous;
}
} // namespace nuts_bolts::test

// ---- Global replacements (only new counts) ----
void* operator new(std::size_t n) {
    return AllocateOrThrow(n);
}
void* operator new[](std::size_t n) {
    return AllocateOrThrow(n);
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    CountAllocation(n);
    return AllocateRaw(n);
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    CountAllocation(n);
    return AllocateRaw(n);
}
void* operator new(std::size_t n, std::align_val_t a) {
    return AllocateAlignedOrThrow(n, a);
}
void* operator new[](std::size_t n, std::align_val_t a) {
    return AllocateAlignedOrThrow(n, a);
}
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    CountAllocation(n);
    return AllocateAlignedRaw(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    CountAllocation(n);
    return AllocateAlignedRaw(n, static_cast<std::size_t>(a));
}

void operator delete(void* p) noexcept {
    FreeRaw(p);
}
void operator delete[](void* p) noexcept {
    FreeRaw(p);
}
void operator delete(void* p, std::size_t) noexcept {
    FreeRaw(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    FreeRaw(p);
}
void operator delete(void* p, const std::nothrow_t&) noexcept {
    FreeRaw(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept {
    FreeRaw(p);
}
void operator delete(void* p, std::align_val_t) noexcept {
    FreeAlignedRaw(p);
}
void operator delete[](void* p, std::align_val_t) noexcept {
    FreeAlignedRaw(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    FreeAlignedRaw(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept {
    FreeAlignedRaw(p);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    FreeAlignedRaw(p);
}
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    FreeAlignedRaw(p);
}
