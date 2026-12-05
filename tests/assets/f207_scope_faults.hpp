#pragma once

#include "../../engine/assets/src/resource_manager_state_internal.hpp"

#include <cuexis/assets/resource_manager.hpp>
#include <cuexis/core/error.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace cuexis::assets::detail::f207_test {

struct Injection final {
    std::span<const AssetRecord> records;
    std::optional<core::Error> fallbackError;
    std::vector<AssetId>* lookups{};
    std::size_t* fallbackCalls{};
    std::vector<core::Error>* observedErrors{};
};

inline thread_local Injection* activeInjection{};

class ScopedInjection final {
  public:
    explicit ScopedInjection(Injection& injection) noexcept : previous_(activeInjection) {
        activeInjection = &injection;
    }

    ~ScopedInjection() {
        activeInjection = previous_;
    }

    ScopedInjection(const ScopedInjection&) = delete;
    auto operator=(const ScopedInjection&) -> ScopedInjection& = delete;

  private:
    Injection* previous_;
};

inline auto find(ResourceManagerState& state, const AssetId& id) -> const AssetRecord* {
    if (activeInjection != nullptr) {
        if (activeInjection->lookups != nullptr) {
            activeInjection->lookups->push_back(id);
        }
        for (const auto& record : activeInjection->records) {
            if (record.id == id) {
                return &record;
            }
        }
    }
    return state.database.find(id);
}

template <typename Tag>
auto fallback(ResourceManagerState& state) -> core::Result<ResourceLease<Tag>> {
    if (activeInjection != nullptr && activeInjection->fallbackCalls != nullptr) {
        ++*activeInjection->fallbackCalls;
    }
    if (activeInjection != nullptr && activeInjection->fallbackError) {
        return core::unexpected(*activeInjection->fallbackError);
    }
    return state.fallback<Tag>();
}

} // namespace cuexis::assets::detail::f207_test

#if defined(CUEXIS_F207_CAPTURE_ERRORS)
namespace cuexis::assets::detail {

inline constexpr auto originalAppendErrorDiagnostic = &appendErrorDiagnostic;

} // namespace cuexis::assets::detail

#define appendErrorDiagnostic f207_appendErrorDiagnostic

namespace cuexis::assets::detail {

inline void f207_appendErrorDiagnostic(core::Diagnostics& diagnostics, const core::Error& error,
                                       core::DiagnosticSeverity severity, std::string code,
                                       std::string message, const AssetId& id) {
    if (f207_test::activeInjection != nullptr &&
        f207_test::activeInjection->observedErrors != nullptr) {
        f207_test::activeInjection->observedErrors->push_back(error);
    }
    originalAppendErrorDiagnostic(diagnostics, error, severity, std::move(code), std::move(message),
                                  id);
}

} // namespace cuexis::assets::detail
#endif
