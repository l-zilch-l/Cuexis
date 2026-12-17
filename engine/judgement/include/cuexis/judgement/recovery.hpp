#pragma once

#include <array>
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/kernel_types.hpp>
#include <cuexis/judgement/runtime_input.hpp>
#include <optional>

namespace cuexis::judgement {
struct MatcherSnapshot final {
    std::vector<std::uint64_t> states;
    bool epsilonAttempted;
    friend auto operator==(const MatcherSnapshot&, const MatcherSnapshot&) -> bool = default;
};
struct IngressSnapshot final {
    std::vector<CanonicalInput> accepted;
    std::optional<ObservationTick> lastObservedTick;
    std::uint64_t nextId;
    bool exhausted;
    friend auto operator==(const IngressSnapshot&, const IngressSnapshot&) -> bool = default;
};
struct ReplayRecord final {
    std::vector<CanonicalInput> batch;
    std::vector<InputReceiptPending> admission;
    std::optional<Tick> horizon;
    std::shared_ptr<const KernelProjection> result;
    std::optional<RpaControlRecord> control{};
    std::optional<core::Error> rejection{};
    bool controlDrain{};
};
struct SnapshotDTO final {
    //  A safe empty carrier for callers that inspect a v3 in-memory payload through the legacy
    //  accessor. It never represents a recoverable legacy state and the codec still rejects v3.
    [[nodiscard]] static auto empty() -> const SnapshotDTO&;
    KernelProjection kernel;
    std::vector<MatcherSnapshot> matchers;
    std::vector<HeadContactOwnership> coverageHistory;
    std::vector<std::uint64_t> activeRequirements;
    std::uint64_t timerCursor, nextCommitId;
    bool commitIdsExhausted;
    IngressSnapshot ingress;
    std::vector<AdmittedObservation> pending;
    std::vector<ReplayRecord> rpaHistory{};
};
struct RecoveryInputs final {
    SessionConfiguration configuration;
    PreparedGameplay prepared;
    //  v3 same-run recovery carries the bound key; legacy recovery leaves this empty.
    std::optional<RunKey> run{};
};

struct ReplayData final {
    std::vector<ReplayRecord> records;
    std::uint64_t eventCount;
    PreparedIdentity identity;
};
namespace detail {
struct ExecutionPreparation;
struct NativeRecoveryIndex;
struct CanonicalReplayIdentityCache;
} // namespace detail
class ReplayArchive final {
  public:
    [[nodiscard]] auto data() const noexcept -> const ReplayData& {
        return *data_;
    }
    [[nodiscard]] auto anchor() const noexcept -> std::shared_ptr<const ReplayData> {
        return data_;
    }
    [[nodiscard]] auto dependencies() const noexcept -> const RecoveryInputs& {
        return *inputs_;
    }
    [[nodiscard]] auto canonicalIdentity() const -> core::Result<std::array<std::uint8_t, 32>>;
    ReplayArchive(std::shared_ptr<const ReplayData> data,
                  std::shared_ptr<const RecoveryInputs> inputs)
        : data_(std::move(data)), inputs_(std::move(inputs)) {}

  private:
    friend class detail::ExecutionKernel;
    // Only the kernel can attest that no mutable source alias escaped construction.
    // Public construction, even from an identical anchor, never grants this provenance.
    bool internallySealed_{false};
    std::shared_ptr<const ReplayData> data_;
    std::shared_ptr<const RecoveryInputs> inputs_;
    // Exact, immutable internal preparation. Public construction never creates this binding.
    std::shared_ptr<const detail::ExecutionPreparation> preparation_;
    std::shared_ptr<const detail::NativeRecoveryIndex> nativeRecovery_;
    // Only a kernel-created immutable owner may cache the canonical identity. External
    // constructors never mint this binding and always encode on request.
    std::shared_ptr<detail::CanonicalReplayIdentityCache> canonicalCache_;
};
struct ReplayCut final {
    std::uint64_t completeRecords;
    std::optional<Tick> partialHorizon;
    friend auto operator==(const ReplayCut&, const ReplayCut&) -> bool = default;
};
namespace detail {
struct CheckpointCertificate;
}
class ReplayCheckpoint final {
  public:
    ReplayCheckpoint(ReplayArchive a, ReplayCut c, Tick h, std::shared_ptr<const SnapshotDTO> s)
        : archive(std::move(a)), cut(c), horizon(h), state(std::move(s)) {}

    ReplayArchive archive;
    ReplayCut cut;
    Tick horizon;
    std::shared_ptr<const SnapshotDTO> state;

  private:
    friend class JudgementSession;
    friend class detail::ExecutionKernel;
    std::shared_ptr<const detail::CheckpointCertificate> certificate_;
};
[[nodiscard]] auto replayCutAt(const ReplayArchive&, Tick horizon) -> ReplayCut;
[[nodiscard]] auto sameReplayHistory(const ReplayArchive&, const ReplayArchive&) -> bool;
struct ReplayEvaluation final {
    bool evidenceValid;
    std::shared_ptr<const KernelProjection> result;
};
struct CodecBudget final {
    std::uint64_t maxBytes, maxRecords, maxElements;
    // Numerical budgets are accepted only in explicitly test-only decoding fixtures.
    bool testOnly;
};
[[nodiscard]] auto sameRecoveryError(const std::optional<core::Error>&,
                                     const std::optional<core::Error>&) -> bool;
[[nodiscard]] auto sameKernelResult(const KernelProjection&, const KernelProjection&) -> bool;
[[nodiscard]] auto sameSnapshot(const SnapshotDTO&, const SnapshotDTO&) -> bool;
} // namespace cuexis::judgement
