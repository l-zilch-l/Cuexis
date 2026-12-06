// F135 test-only replacement of the replaceable global allocation functions. Forwarding to
// malloc/free keeps the normal topology unchanged; only the probe flags change behaviour.
//
// The replaceable family must be replaced as a whole: libstdc++ obtains temporary buffers (for
// example stable_sort's) through the nothrow overload and returns them through the sized delete
// overload. Replacing only the plain pair leaves an allocation/deallocation mismatch that
// AddressSanitizer reports even though the probe is test-only.
//
// When the process-wide CRT hook is available it is the allocator observer and failure injector.
// The global replacements below still forward to malloc/free, but must not also count or reject
// allocations or the same allocation would be observed twice / rejected before the hook sees it.
// Successes count requests the hook permits to proceed; failures injected by the probe are
// therefore counted as attempts without a success.

#include "f135_allocation_probe.hpp"

#if CUEXIS_F135_PROCESS_CRT_HOOK
#include <crtdbg.h>
#endif

namespace {

#if CUEXIS_F135_PROCESS_CRT_HOOK
int __cdecl allocationHook(int allocType, void*, std::size_t, int, long, const unsigned char*,
                           int) {
    if (!f135_probe::tracking.load(std::memory_order_relaxed))
        return 1;

    if (allocType == _HOOK_ALLOC || allocType == _HOOK_REALLOC) {
        f135_probe::attempts.fetch_add(1, std::memory_order_relaxed);
        if (f135_probe::failAll.load(std::memory_order_relaxed))
            return 0;
        f135_probe::successes.fetch_add(1, std::memory_order_relaxed);
    }
    return 1;
}

struct AllocationHookInstaller final {
    AllocationHookInstaller() noexcept {
        _CrtSetAllocHook(allocationHook);
    }
};

const AllocationHookInstaller allocationHookInstaller;
#endif

void* allocate(std::size_t size) {
#if !CUEXIS_F135_PROCESS_CRT_HOOK
    if (f135_probe::tracking.load(std::memory_order_relaxed))
        f135_probe::attempts.fetch_add(1, std::memory_order_relaxed);
    if (f135_probe::failAll.load(std::memory_order_relaxed))
        throw std::bad_alloc{};
#endif
    void* memory = std::malloc(size == 0 ? 1 : size);
    if (memory == nullptr)
        throw std::bad_alloc{};
#if !CUEXIS_F135_PROCESS_CRT_HOOK
    if (f135_probe::tracking.load(std::memory_order_relaxed))
        f135_probe::successes.fetch_add(1, std::memory_order_relaxed);
#endif
    return memory;
}

void release(void* memory) noexcept {
    std::free(memory);
}

} // namespace

void* operator new(std::size_t size) {
    return allocate(size);
}
void* operator new[](std::size_t size) {
    return allocate(size);
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return allocate(size);
    } catch (...) {
        return nullptr;
    }
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    try {
        return allocate(size);
    } catch (...) {
        return nullptr;
    }
}
void operator delete(void* memory) noexcept {
    release(memory);
}
void operator delete[](void* memory) noexcept {
    release(memory);
}
void operator delete(void* memory, std::size_t) noexcept {
    release(memory);
}
void operator delete[](void* memory, std::size_t) noexcept {
    release(memory);
}
void operator delete(void* memory, const std::nothrow_t&) noexcept {
    release(memory);
}
void operator delete[](void* memory, const std::nothrow_t&) noexcept {
    release(memory);
}
