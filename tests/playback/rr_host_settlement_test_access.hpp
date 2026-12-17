#pragma once

// Shared test-only access to the app-internal ExecutionHost owner P slot and settlement recovery
// state. `app/player/src/execution_host.hpp` declares this exact struct as a friend, so the same
// definition must be used by every case unit compiled into one binary. It stays app-internal: the
// struct is never installed, exported or reachable from `include/cuexis/**`.

#include "../../app/player/src/execution_host.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>

namespace cuexis::player {

struct HostSettlementTestAccess final {
    static auto owns(ExecutionHost& host) -> bool {
        return host.settlementBuffer_.has_value();
    }
    static auto take(ExecutionHost& host) -> playback::GameplaySettlementBuffer {
        return host.takeSettlementBuffer();
    }
    static void give(ExecutionHost& host, std::shared_ptr<playback::GameplaySettlementBuffer> b) {
        host.returnSettlementBuffer(std::move(b));
    }
    static auto recoveryCount(ExecutionHost& host) -> std::size_t {
        return (host.settlementRecoveryId_ ? 1U : 0U) + (host.settlementAckRetryId_ ? 1U : 0U) +
               (host.recoveredSettlementBuffer_ ? 1U : 0U) +
               (host.recoveredSettlementError_ ? 1U : 0U);
    }
    static auto worker(ExecutionHost& host) -> playback::detail::SessionWorker& {
        return *host.session_;
    }
    static auto post(ExecutionHost& host, playback::detail::GameplaySettlementCommand& command)
        -> std::shared_ptr<playback::detail::SessionSettlementReply> {
        return host.settlementCommand(command);
    }
    static void drain(ExecutionHost& host) {
        host.drainSettlementRecovery();
    }
    static auto exhausted(ExecutionHost& host) -> bool {
        return host.settlementRecoveryExhausted_;
    }
    static auto ackRetry(ExecutionHost& host) -> bool {
        return host.settlementAckRetryId_.has_value();
    }
    static void seedAckRetry(ExecutionHost& host) {
        host.settlementAckRetryId_ = std::numeric_limits<std::uint64_t>::max();
    }
    static void seedExhausted(ExecutionHost& host) {
        host.settlementRecoveryExhausted_ = true;
    }
    static void seedRecoveryId(ExecutionHost& host, std::uint64_t id) {
        host.settlementRecoveryId_ = id;
    }
    static auto flush(ExecutionHost& host, const playback::ClockObservation& clock) -> bool {
        try {
            host.flush(clock, true);
            return true;
        } catch (...) {
            return false;
        }
    }
    static auto flushCapture(ExecutionHost& host, const playback::ClockObservation& clock)
        -> std::optional<playback::GameplayAdvanceDecision> {
        host.flush(clock, true);
        return host.capturedSealedAdvance_;
    }
    static auto captureDecisionError(const ExecutionHost& host,
                                     const playback::detail::SessionSettlementReply& settled,
                                     bool hasWaitingAdvance) -> std::optional<core::Error> {
        return host.captureSettlementDecisionError(settled, hasWaitingAdvance);
    }
    // White-box delivery probe: the identity gate is inside the host helper, so a test can prove a
    // foreign RunKey delivers nothing while the active key delivers the same buffer prefix.
    static void deliverEvents(ExecutionHost& host, playback::GameplayRunKey run,
                              const playback::GameplayAdvanceOutcome& outcome,
                              const playback::GameplaySettlementBuffer& buffer) {
        host.deliverSettlementEvents(run, outcome, buffer);
    }
    // White-box reply probe: the whole top-level settlement gate (run, segment and the admitted
    // advance request) must run before either the event rail or the one-shot score rail.
    static void consume(ExecutionHost& host,
                        const playback::detail::SessionSettlementReply& reply) {
        host.consumeSettlementReply(reply);
    }
    // Seeds the request the host is currently allowed to settle. A real reply has already recorded
    // it when its envelope was posted; a synthetic identity-gate reply sets it here.
    static void expectAdvance(ExecutionHost& host,
                              const playback::GameplayAdvanceRequest& request) {
        host.expectedSettlementRequest_ = request;
    }
};

} // namespace cuexis::player
