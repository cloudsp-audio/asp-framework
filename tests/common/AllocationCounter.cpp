#include "common/AllocationCounter.h"

#include <cstdlib>
#include <new>

#if defined(_MSC_VER) || defined(__MINGW32__)
#include <malloc.h>
#endif

// Replaces the global allocation functions for the whole test executable. This file must be
// linked directly into the executable (object library), never through a static library.

namespace {

thread_local std::size_t tEventCount = 0;
thread_local std::size_t tByteCount = 0;
thread_local std::size_t tReleaseCount = 0;
thread_local int tScopeDepth = 0;

void noteEvent() noexcept {
    if (tScopeDepth > 0)
        ++tEventCount;
}

void noteAllocation(std::size_t size) noexcept {
    noteEvent();
    if (tScopeDepth > 0)
        tByteCount += size;
}

void noteRelease() noexcept {
    noteEvent();
    if (tScopeDepth > 0)
        ++tReleaseCount;
}

void *allocate(std::size_t size) noexcept {
    noteAllocation(size);
    return std::malloc(size == 0 ? 1 : size);
}

void *allocateAligned(std::size_t size, std::align_val_t alignment) noexcept {
    noteAllocation(size);
    const auto align = static_cast<std::size_t>(alignment);
    if (size == 0)
        size = 1;
#if defined(_MSC_VER) || defined(__MINGW32__)
    return _aligned_malloc(size, align);
#else
    void *pointer = nullptr;
    const std::size_t safeAlign = align < sizeof(void *) ? sizeof(void *) : align;
    return posix_memalign(&pointer, safeAlign, size) == 0 ? pointer : nullptr;
#endif
}

void release(void *pointer) noexcept {
    if (pointer != nullptr)
        noteRelease();
    std::free(pointer);
}

void releaseAligned(void *pointer) noexcept {
    if (pointer != nullptr)
        noteRelease();
#if defined(_MSC_VER) || defined(__MINGW32__)
    _aligned_free(pointer);
#else
    std::free(pointer);
#endif
}

void *allocateOrThrow(std::size_t size) {
    if (void *pointer = allocate(size))
        return pointer;
    throw std::bad_alloc();
}

void *allocateAlignedOrThrow(std::size_t size, std::align_val_t alignment) {
    if (void *pointer = allocateAligned(size, alignment))
        return pointer;
    throw std::bad_alloc();
}

} // namespace

namespace analog_test {

AllocationScope::AllocationScope() noexcept
    : startCount_(tEventCount), startBytes_(tByteCount), startReleases_(tReleaseCount) {
    ++tScopeDepth;
}

AllocationScope::~AllocationScope() { --tScopeDepth; }

std::size_t AllocationScope::count() const noexcept { return tEventCount - startCount_; }

std::size_t AllocationScope::bytesAllocated() const noexcept { return tByteCount - startBytes_; }

std::size_t AllocationScope::releaseCount() const noexcept {
    return tReleaseCount - startReleases_;
}

} // namespace analog_test

void *operator new(std::size_t size) { return allocateOrThrow(size); }
void *operator new[](std::size_t size) { return allocateOrThrow(size); }
void *operator new(std::size_t size, const std::nothrow_t &) noexcept { return allocate(size); }
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept { return allocate(size); }
void *operator new(std::size_t size, std::align_val_t alignment) {
    return allocateAlignedOrThrow(size, alignment);
}
void *operator new[](std::size_t size, std::align_val_t alignment) {
    return allocateAlignedOrThrow(size, alignment);
}
void *operator new(std::size_t size, std::align_val_t alignment, const std::nothrow_t &) noexcept {
    return allocateAligned(size, alignment);
}
void *operator new[](std::size_t size, std::align_val_t alignment,
                     const std::nothrow_t &) noexcept {
    return allocateAligned(size, alignment);
}

void operator delete(void *pointer) noexcept { release(pointer); }
void operator delete[](void *pointer) noexcept { release(pointer); }
void operator delete(void *pointer, std::size_t) noexcept { release(pointer); }
void operator delete[](void *pointer, std::size_t) noexcept { release(pointer); }
void operator delete(void *pointer, const std::nothrow_t &) noexcept { release(pointer); }
void operator delete[](void *pointer, const std::nothrow_t &) noexcept { release(pointer); }
void operator delete(void *pointer, std::align_val_t) noexcept { releaseAligned(pointer); }
void operator delete[](void *pointer, std::align_val_t) noexcept { releaseAligned(pointer); }
void operator delete(void *pointer, std::size_t, std::align_val_t) noexcept {
    releaseAligned(pointer);
}
void operator delete[](void *pointer, std::size_t, std::align_val_t) noexcept {
    releaseAligned(pointer);
}
void operator delete(void *pointer, std::align_val_t, const std::nothrow_t &) noexcept {
    releaseAligned(pointer);
}
void operator delete[](void *pointer, std::align_val_t, const std::nothrow_t &) noexcept {
    releaseAligned(pointer);
}
