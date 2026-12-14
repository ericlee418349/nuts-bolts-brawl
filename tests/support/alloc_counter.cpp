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

void* rawAlloc(std::size_t size) noexcept {
    return std::malloc(size == 0 ? 1 : size);
}

void rawFree(void* p) noexcept {
    std::free(p);
}

void* rawAlignedAlloc(std::size_t size, std::size_t align) noexcept {
    if (size == 0) size = 1;
#ifdef _MSC_VER
    return _aligned_malloc(size, align);
#else
    // aligned_alloc requires size to be a multiple of alignment.
    return std::aligned_alloc(align, (size + align - 1) / align * align);
#endif
}

void rawAlignedFree(void* p) noexcept {
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}

void* allocOrThrow(std::size_t size) {
    countAllocation(size);
    if (g_failAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = rawAlloc(size)) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

void* alignedAllocOrThrow(std::size_t size, std::align_val_t al) {
    countAllocation(size);
    if (g_failAllocations) throw std::bad_alloc();
    for (;;) {
        if (void* p = rawAlignedAlloc(size, static_cast<std::size_t>(al))) return p;
        std::new_handler h = std::get_new_handler();
        if (!h) throw std::bad_alloc();
        h();
    }
}

} // namespace

namespace nuts_bolts::test {
u64 allocationCount() {
    return g_allocCount;
}

u64 lastAllocationSize() {
    return g_lastSize;
}

bool setFailAllocations(bool fail) {
    const bool previous = g_failAllocations;
    g_failAllocations = fail;
    return previous;
}
} // namespace nuts_bolts::test

// ---- Global replacements (only new counts) ----
void* operator new(std::size_t n) {
    return allocOrThrow(n);
}
void* operator new[](std::size_t n) {
    return allocOrThrow(n);
}
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return rawAlloc(n);
}
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return rawAlloc(n);
}
void* operator new(std::size_t n, std::align_val_t a) {
    return alignedAllocOrThrow(n, a);
}
void* operator new[](std::size_t n, std::align_val_t a) {
    return alignedAllocOrThrow(n, a);
}
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return rawAlignedAlloc(n, static_cast<std::size_t>(a));
}
void* operator new[](std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept {
    countAllocation(n);
    return rawAlignedAlloc(n, static_cast<std::size_t>(a));
}

void operator delete(void* p) noexcept {
    rawFree(p);
}
void operator delete[](void* p) noexcept {
    rawFree(p);
}
void operator delete(void* p, std::size_t) noexcept {
    rawFree(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    rawFree(p);
}
void operator delete(void* p, const std::nothrow_t&) noexcept {
    rawFree(p);
}
void operator delete[](void* p, const std::nothrow_t&) noexcept {
    rawFree(p);
}
void operator delete(void* p, std::align_val_t) noexcept {
    rawAlignedFree(p);
}
void operator delete[](void* p, std::align_val_t) noexcept {
    rawAlignedFree(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    rawAlignedFree(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept {
    rawAlignedFree(p);
}
void operator delete(void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    rawAlignedFree(p);
}
void operator delete[](void* p, std::align_val_t, const std::nothrow_t&) noexcept {
    rawAlignedFree(p);
}
