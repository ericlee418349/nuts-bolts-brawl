#include "alloc_counter.hpp"

#include <cstddef>
#include <cstdlib>
#include <new>

#ifdef _MSC_VER
#include <malloc.h>
#endif

namespace {

thread_local nuts_bolts::u64 g_allocCount = 0;
thread_local nuts_bolts::u64 g_lastSize = 0;

void countAllocation(std::size_t size) noexcept {
    ++g_allocCount;
    g_lastSize = size;
}
thread_local bool g_failAllocations = false;

void* allocateRaw(std::size_t size) noexcept {
    return std::malloc(size == 0 ? 1 : size);
}

void freeRaw(void* p) noexcept {
    std::free(p);
}

void* allocateAlignedRaw(std::size_t size, std::size_t align) noexcept {
    if (size == 0) size = 1;
#ifdef _MSC_VER
    return _aligned_malloc(size, align);
#else
    // aligned_alloc requires size to be a multiple of alignment.
    return std::aligned_alloc(align, (size + align - 1) / align * align);
#endif
}

void freeAlignedRaw(void* p) noexcept {
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}

void* allocateOrThrow(std::size_t size) {
    countAllocation(size);
    if (g_failAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = allocateRaw(size)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

void* allocateAlignedOrThrow(std::size_t size, std::align_val_t al) {
    countAllocation(size);
    if (g_failAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = allocateAlignedRaw(size, static_cast<std::size_t>(al))) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

} // namespace

namespace nuts_bolts::test {
u64 getAllocationCount() {
    return g_allocCount;
}

u64 getLastAllocationSize() {
    return g_lastSize;
}

bool setFailAllocations(bool shouldFail) {
    const bool previous = g_failAllocations;
    g_failAllocations = shouldFail;
    return previous;
}
} // namespace nuts_bolts::test

// ---- Global replacements (only new counts) ----
void* operator new(std::size_t n) {
    return allocateOrThrow(n);
}
void* operator new[](std::size_t n) {
    return allocateOrThrow(n);
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return allocateRaw(n);
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return allocateRaw(n);
}
void* operator new(std::size_t n, std::align_val_t a) {
    return allocateAlignedOrThrow(n, a);
}
void* operator new[](std::size_t n, std::align_val_t a) {
    return allocateAlignedOrThrow(n, a);
}
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return allocateAlignedRaw(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return allocateAlignedRaw(n, static_cast<std::size_t>(a));
}

void operator delete(void* p) noexcept {
    freeRaw(p);
}
void operator delete[](void* p) noexcept {
    freeRaw(p);
}
void operator delete(void* p, std::size_t) noexcept {
    freeRaw(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    freeRaw(p);
}
void operator delete(void* p, const std::nothrow_t&) noexcept {
    freeRaw(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept {
    freeRaw(p);
}
void operator delete(void* p, std::align_val_t) noexcept {
    freeAlignedRaw(p);
}
void operator delete[](void* p, std::align_val_t) noexcept {
    freeAlignedRaw(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    freeAlignedRaw(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept {
    freeAlignedRaw(p);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    freeAlignedRaw(p);
}
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    freeAlignedRaw(p);
}
