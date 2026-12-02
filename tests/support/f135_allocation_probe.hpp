#pragma once

// F135 test-only allocation probe. The matching translation unit replaces the replaceable global
// allocation functions with counting forwarders to malloc/free, so a test can verify that a path
// performs zero allocations or keeps working while every allocation fails. The replacement is
// process-wide; callers enable counting or failure only around the exact operation under test.
//
// On MSVC Debug shared builds selected by tests/core, the executable replacement cannot observe
// allocations made by a linked DLL: the DLL links its own CRT allocation entry points. In that
// topology the test translation unit installs the debug CRT's process-wide allocation hook.
// Linux ELF shared builds use the executable's replaceable global allocation symbols directly;
// calibration against DSO allocations is recorded in the T-08 F135 review evidence.
#if defined(CUEXIS_CORE_STATIC_DEFINE)
#define CUEXIS_F135_PROCESS_CRT_HOOK 0
#define CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED 0
#elif defined(CUEXIS_F135_USE_CRT_HOOK) && defined(_MSC_VER) && defined(_DEBUG)
#define CUEXIS_F135_PROCESS_CRT_HOOK 1
#define CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED 0
#elif defined(__linux__) && defined(__ELF__) && (defined(__GNUC__) || defined(__clang__))
#define CUEXIS_F135_PROCESS_CRT_HOOK 0
#define CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED 1
#else
#define CUEXIS_F135_PROCESS_CRT_HOOK 0
#define CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED 0
#endif

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>

namespace f135_probe {

inline std::atomic<bool> tracking{};
inline std::atomic<bool> failAll{};
inline std::atomic<std::uint64_t> attempts{};
inline std::atomic<std::uint64_t> successes{};

// True when the probe observes allocation attempts across the executable/DLL boundary.
[[nodiscard]] inline constexpr auto usesProcessAllocationHook() noexcept -> bool {
    return CUEXIS_F135_PROCESS_CRT_HOOK != 0;
}

// True when attempts and successes cover every module participating in the measured operation.
// Static builds have one linked image, MSVC Debug shared builds use the process-wide CRT hook,
// and Linux ELF shared builds resolve the executable's replaceable global allocation symbols
// from the DSO.
[[nodiscard]] inline constexpr auto hasReliableAllocationObserver() noexcept -> bool {
#if defined(CUEXIS_CORE_STATIC_DEFINE)
    return true;
#else
    return usesProcessAllocationHook() || CUEXIS_F135_EXECUTABLE_INTERPOSES_SHARED != 0;
#endif
}

// Unsupported shared topologies have no observer covering allocations made inside the DLL. The
// owning-copy test uses distinct heap-backed string buffers there instead of treating an
// executable-local zero as proof that the DLL performed no allocation.
[[nodiscard]] inline constexpr auto usesStorageIdentityFallback() noexcept -> bool {
    return !hasReliableAllocationObserver();
}

inline void reset() noexcept {
    attempts.store(0, std::memory_order_relaxed);
    successes.store(0, std::memory_order_relaxed);
}
// Counts observed allocation attempts. In shared no-hook builds this covers only executable-local
// operator allocations; a zero does not prove that the DLL performed no allocation.
inline auto attemptCount() noexcept -> std::uint64_t {
    return attempts.load(std::memory_order_relaxed);
}
// Counts allocation requests allowed to proceed under the same observer coverage as attemptCount.
// The CRT hook records requests it permits; the non-hook replacement records successful malloc
// returns.
inline auto successCount() noexcept -> std::uint64_t {
    return successes.load(std::memory_order_relaxed);
}

// Counts allocations during the scope; no allocations should happen in the scope setup itself.
struct CountScope final {
    CountScope() noexcept {
        reset();
        tracking.store(true, std::memory_order_relaxed);
    }
    ~CountScope() {
        tracking.store(false, std::memory_order_relaxed);
    }
    CountScope(const CountScope&) = delete;
    auto operator=(const CountScope&) -> CountScope& = delete;
};

// Fails every allocation during the scope, emulating a sustained out-of-memory state.
struct FailScope final {
    FailScope() noexcept {
        reset();
        tracking.store(true, std::memory_order_relaxed);
        failAll.store(true, std::memory_order_relaxed);
    }
    ~FailScope() {
        failAll.store(false, std::memory_order_relaxed);
        tracking.store(false, std::memory_order_relaxed);
    }
    FailScope(const FailScope&) = delete;
    auto operator=(const FailScope&) -> FailScope& = delete;
};

} // namespace f135_probe
