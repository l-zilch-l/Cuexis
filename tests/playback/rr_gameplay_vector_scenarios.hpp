#pragma once

//  Shared PA-03 gameplay vector scenarios extracted from rr_advance_contract_tests.cpp.
//  The runners consume one owning PreparedGameplay and return the kernel outcome plus the
//  settlement slots, so a future compile/carrier matrix can feed the same scenario through
//  Source, Capsule5 and Graph2 without duplicating the kernel setup. The Hold/phase fixtures
//  themselves stay with the kernel contract tests until a carrier-capable source fixture exists.

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cuexis::playback_test {

struct VectorRun final {
    judgement::runtime::AdvanceSummary outcome{};
    std::vector<judgement::SettlementEvent> slots;
};

[[nodiscard]] inline auto
record(std::int64_t tick, std::string channel = "channel.zero",
       judgement::runtime::InputAction action = judgement::runtime::InputAction::press)
    -> judgement::runtime::TickRecord {
    return {judgement::Tick{tick}, "domain.binding.one", "keyboard", std::move(channel), action,
            std::nullopt};
}

[[nodiscard]] inline auto runGp02Hold(const judgement::runtime::PreparedGameplay& prepared,
                                      std::optional<judgement::Tick> release)
    -> core::Result<VectorRun> {
    auto kernel = judgement::runtime::AdvanceKernel::prepare(prepared, judgement::RunKey{9, 1});
    if (!kernel)
        return core::unexpected(std::move(kernel.error()));
    std::vector<judgement::runtime::TickRecord> batch{record(900)};
    if (release)
        batch.push_back(
            record(release->value(), "channel.zero", judgement::runtime::InputAction::release));
    if (!kernel->receiveCanonicalBatch(std::move(batch)))
        return core::unexpected(std::move(kernel.error()));
    std::vector<judgement::SettlementEvent> slots(prepared.settlementCapacity());
    auto advanced = kernel->advance(judgement::Tick{1103}, slots);
    if (!advanced)
        return core::unexpected(std::move(advanced.error()));
    return VectorRun{std::move(*advanced), std::move(slots)};
}

[[nodiscard]] inline auto runGp04Units(const judgement::runtime::PreparedGameplay& prepared,
                                       std::vector<std::size_t> order, bool stagger = false)
    -> core::Result<VectorRun> {
    auto kernel = judgement::runtime::AdvanceKernel::prepare(prepared, judgement::RunKey{11, 1});
    if (!kernel)
        return core::unexpected(std::move(kernel.error()));
    std::vector<judgement::runtime::TickRecord> batch;
    batch.reserve(order.size());
    for (const auto index : order) {
        batch.push_back(record(stagger ? 1100 : 1000, "channel." + std::to_string(index)));
    }
    if (!kernel->receiveCanonicalBatch(std::move(batch)))
        return core::unexpected(std::move(kernel.error()));
    std::vector<judgement::SettlementEvent> slots(order.size());
    auto advanced = kernel->advance(judgement::Tick{stagger ? 1100 : 1000}, slots);
    if (!advanced)
        return core::unexpected(std::move(advanced.error()));
    return VectorRun{std::move(*advanced), std::move(slots)};
}

} // namespace cuexis::playback_test
