#pragma once

// Internal runtime-only declaration boundary for the owning T4/K4 session. This header keeps the
// same JudgementSession owner and all of its methods, but does not include the legacy recovery,
// kernel, ruleset, gameplay-prepare, assembler, graph or author-timebase chain. A runtime consumer
// can configure, prepare, submit, advance, StopCut, snapshot and recover without inheriting those
// private author dependencies. The legacy overload types are declared here but defined only by the
// compatibility header. No header is installed.

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/runtime_input.hpp>
#include <cuexis/judgement/runtime_recovery.hpp>

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace cuexis::judgement {

// Legacy compatibility declarations. Their complete definitions live in the historical recovery
// and author headers; runtime consumers never need to instantiate these overload parameters.
class PreparedGameplay;
class ReplayArchive;
class ReplayCheckpoint;
struct ClockedIngress;
struct CodecBudget;
struct KernelProjection;
struct RecoveryInputs;
struct ReplayCut;
struct ReplayEvaluation;
struct RpaControlRecord;
struct SessionConfiguration;
struct SnapshotDTO;

namespace detail {

class ProjectionStorage;
class SnapshotStorage;
class KernelTestAccess;
struct PublicationAccess;
struct SessionAccess;

} // namespace detail

class JudgementProjection final {
  public:
    [[nodiscard]] auto kernelView() const noexcept -> const KernelProjection&;
    JudgementProjection(const JudgementProjection&) noexcept = default;
    JudgementProjection(JudgementProjection&&) noexcept = default;
    auto operator=(const JudgementProjection&) noexcept -> JudgementProjection& = default;
    auto operator=(JudgementProjection&&) noexcept -> JudgementProjection& = default;
    ~JudgementProjection() noexcept = default;

  private:
    friend class JudgementSession;

    explicit JudgementProjection(std::shared_ptr<const detail::ProjectionStorage> storage) noexcept;

    std::shared_ptr<const detail::ProjectionStorage> storage_;
};

//  Self-owning snapshot payload. The frozen ownership rule is "self-owned, independently
//  verifiable, restoration does not depend on the original session"; the shared anchor expresses
//  it. As above, no field and no accessor is exposed in this batch.
class SnapshotPayload final {
  public:
    //  Legacy DTO access. A v3 in-memory snapshot has no DTO, so this is a safe empty value for
    //  that mode; callers must use isRuntimeV3() before interpreting it as legacy state.
    [[nodiscard]] auto state() const noexcept -> const SnapshotDTO&;
    [[nodiscard]] auto hasLegacyState() const noexcept -> bool;
    [[nodiscard]] auto isRuntimeV3() const noexcept -> bool;
    SnapshotPayload(const SnapshotPayload&) noexcept = default;
    SnapshotPayload(SnapshotPayload&&) noexcept = default;
    auto operator=(const SnapshotPayload&) noexcept -> SnapshotPayload& = default;
    auto operator=(SnapshotPayload&&) noexcept -> SnapshotPayload& = default;
    ~SnapshotPayload() noexcept = default;

  private:
    friend class JudgementSession;
    friend class detail::KernelTestAccess;
    friend auto encodeSnapshot(const SnapshotPayload&) -> core::Result<std::vector<std::byte>>;
    friend auto decodeSnapshot(std::span<const std::byte>, const RecoveryInputs&,
                               std::optional<CodecBudget>) -> core::Result<SnapshotPayload>;

    explicit SnapshotPayload(std::shared_ptr<const detail::SnapshotStorage> storage) noexcept;

    std::shared_ptr<const detail::SnapshotStorage> storage_;
};

//  Judgement session lifecycle skeleton. Every verb below is an entry point of the typed boundary;
//  see the file header for what is frozen and what is deliberately absent.
class JudgementSession final {
  public:
    //  create - the only verb with a success path in this batch. The returned session owns no
    //  judgement state, opens no device and needs no GPU, window, audio or render backend, so it
    //  is creatable and destructible headlessly.
    [[nodiscard]] static auto create() -> core::Result<JudgementSession>;

    ~JudgementSession() noexcept;
    JudgementSession(JudgementSession&& other) noexcept;
    auto operator=(JudgementSession&& other) noexcept -> JudgementSession&;

    //  A copy would be a second owner of the same session state, which the owner-thread rule
    //  forbids.
    JudgementSession(const JudgementSession&) = delete;
    auto operator=(const JudgementSession&) -> JudgementSession& = delete;

    //  configure - enters the configured phase. S7A-1 refuses: every configuration role (chart,
    //  ruleset, loadout, input mapping, timebase, judgement config) is unrepresentable here, and
    //  accepting nothing while reporting success would be a pseudo-success. A refused configure
    //  publishes nothing, so no half-configured session can exist.
    [[nodiscard]] auto configure() -> core::Result<void>;
    [[nodiscard]] auto configure(const SessionConfiguration& configuration) -> core::Result<void>;
    //  The v3 runtime configuration is a separate mode. It never falls back to the legacy kernel.
    [[nodiscard]] auto configure(const runtime::SessionConfiguration& configuration)
        -> core::Result<void>;

    //  prepare - freezes chart, ruleset, loadout, input mapping, timing and judgement config. It
    //  is atomic: a refused prepare publishes nothing and leaves no half-prepared session.
    //  S7A-1 has no prepared-graph, prepared-grace or arbitration-policy representation, so
    //  prepare cannot succeed. An unconfigured session refuses because the lifecycle order
    //  requires a configuration first; a configured session would still refuse rather than
    //  publish a guessed representation.
    [[nodiscard]] auto prepare() -> core::Result<void>;
    [[nodiscard]] auto prepare(const PreparedGameplay& prepared) -> core::Result<void>;
    //  Binds the v3 prepared handle and run key to this owner. A failed call leaves the existing
    //  legacy or v3 publication unchanged.
    [[nodiscard]] auto prepare(const runtime::PreparedGameplay& prepared, RunKey run)
        -> core::Result<void>;

    //  submit / advance - the single live and replay path of the ABI. Both require a prepared
    //  session plus a representable observation, event sequence and timebase; none exists in
    //  this batch, so both refuse.
    [[nodiscard]] auto submit() -> core::Result<void>;
    [[nodiscard]] auto advance() -> core::Result<void>;
    [[nodiscard]] auto submit(std::vector<ClockedIngress> batch)
        -> core::Result<std::vector<InputReceiptPending>>;
    [[nodiscard]] auto submitCanonical(std::vector<CanonicalInput> batch)
        -> core::Result<std::vector<InputReceiptPending>>;
    [[nodiscard]] auto controlRpa(const RpaControlRecord&) -> core::Result<void>;
    [[nodiscard]] auto archive() const -> core::Result<ReplayArchive>;
    [[nodiscard]] static auto evaluateReplay(const ReplayArchive&)
        -> core::Result<ReplayEvaluation>;
    [[nodiscard]] static auto recover(const SnapshotPayload&, const RecoveryInputs&)
        -> core::Result<JudgementSession>;
    [[nodiscard]] static auto recover(const SnapshotPayload&, const RuntimeRecoveryInputs&)
        -> core::Result<JudgementSession>;
    [[nodiscard]] auto restore(const SnapshotPayload&, const RecoveryInputs&) -> core::Result<void>;
    [[nodiscard]] auto restore(const SnapshotPayload&, const RuntimeRecoveryInputs&)
        -> core::Result<void>;
    [[nodiscard]] static auto checkpoint(const ReplayArchive&, Tick horizon)
        -> core::Result<ReplayCheckpoint>;
    [[nodiscard]] auto seek(const ReplayArchive&, Tick horizon) -> core::Result<void>;
    [[nodiscard]] auto seek(const ReplayArchive&, Tick horizon, const ReplayCut&,
                            std::span<const ReplayCheckpoint> = {}) -> core::Result<void>;
    // Internal transactional reconstruction for Playback: use the already validated current
    // identity, prepare one independent candidate, and leave this session unchanged on all paths.
    // The current run must be Prepared, preserving the existing Seek lifecycle rejection.
    [[nodiscard]] auto forkForSeek(const ReplayArchive&, Tick horizon, const ReplayCut&,
                                   std::span<const ReplayCheckpoint> = {}) const
        -> core::Result<JudgementSession>;
    [[nodiscard]] auto advance(Tick horizon, bool controlDrain = false)
        -> core::Result<JudgementProjection>;
    //  The v3 path. The session owns the only kernel and performs the run, horizon and slot
    //  pre-checks before handing the transaction to it.
    [[nodiscard]] auto advance(Tick horizon, RunKey run, std::span<SettlementEvent> slots)
        -> core::Result<AdvanceOutcome>;
    [[nodiscard]] auto advanceStopCut(const runtime::StopCut& cut, std::span<SettlementEvent> slots)
        -> core::Result<AdvanceOutcome>;
    //  Pause drain: seal exactly through the caller's frontier (no window-close offset) without
    //  closing receive. The bound run and prepared state stay unchanged; returned events are the
    //  newly sealed prefix and subsequent Resume/ordinary advance remain possible.
    [[nodiscard]] auto advanceToFrontier(Tick frontier, std::span<SettlementEvent> slots)
        -> core::Result<AdvanceOutcome>;
    //  Resume seal: seal the already-received Resume trace at the same cut. It does not allocate an
    //  ingress sequence or reopen/close receive; the caller owns trace submission and control
    //  proof.
    [[nodiscard]] auto resumeSeal(RunKey run, Tick cut, std::span<SettlementEvent> slots)
        -> core::Result<AdvanceOutcome>;

    //  query / snapshot - reads. Const-qualified, so no read path can modify the session. Both
    //  require a prepared session; the returned carriers are self-owning value types that never
    //  reference session storage.
    [[nodiscard]] auto query() const -> core::Result<JudgementProjection>;
    [[nodiscard]] auto snapshot() const -> core::Result<SnapshotPayload>;

    //  seek / reset - explicit transaction replacement, never an implicit rewind. Both require a
    //  prepared session, so both refuse here. On success a reset would return every mutable
    //  member to its created-phase value; a refused reset touches no state at all.
    [[nodiscard]] auto seek() -> core::Result<void>;
    [[nodiscard]] auto reset() -> core::Result<void>;

    //  Lifecycle read-back. Owner thread only, does not modify any state, and is never part of a
    //  projection or a snapshot. The returned value is the session's prepared flag itself:
    //  typed prepare/recover publishes it only after validation and owning storage succeed, and
    //  reset clears it. A refused prepare leaves no half-prepared session. Observation obeys the
    //  owner-thread precondition; Release builds do not add cross-thread safety.
    [[nodiscard]] auto hasPreparedState() const noexcept -> bool;

  private:
    struct Impl;
    friend class detail::KernelTestAccess;
    friend struct detail::PublicationAccess;
    friend struct detail::SessionAccess;

    explicit JudgementSession(std::unique_ptr<Impl> impl) noexcept;

    //  Entry invariant of every lifecycle verb: the session still owns its state and the caller
    //  runs on the owner thread. Debug-only; a moved-from session must only be destroyed or
    //  reassigned.
    void assertUsable() const noexcept;

    //  Mutable state of a session. Owner thread: the thread that called create(); unique owner, so
    //  it is never shared with another thread. Read time point: the entry of every lifecycle verb,
    //  as the ownership invariant above. Snapshot ownership: never part of a projection or a
    //  snapshot, which are self-owning. Reset behavior: not affected by a reset; ownership is
    //  never transferred by any verb. All other mutable members live in Impl, in the .cpp file.
    std::unique_ptr<Impl> impl_;
};

namespace detail {

//  Narrow internal access used by Playback/T-14 integration. It never exposes the kernel itself,
//  and every getter is owner-thread and v3-mode checked. The returned dictionary stays owned by the
//  prepared run; consumers copy it into their own buffer before the first advance.
struct SessionAccess final {
    //  Keep the v3 ingress producer narrow: the caller receives the kernel's actual
    //  sequence-bearing receipts and the same input objects are filled before return. This never
    //  exposes the kernel.
    [[nodiscard]] static auto receiveCanonicalBatch(JudgementSession& session,
                                                    std::vector<CanonicalInput>& batch)
        -> core::Result<std::vector<runtime::IngressReceipt>>;
    [[nodiscard]] static auto run(const JudgementSession& session) -> core::Result<RunKey>;
    [[nodiscard]] static auto preparedIdentity(const JudgementSession& session)
        -> core::Result<std::string_view>;
    [[nodiscard]] static auto settlementCapacity(const JudgementSession& session)
        -> core::Result<std::size_t>;
    [[nodiscard]] static auto dictionary(const JudgementSession& session)
        -> core::Result<const SettlementDictionary*>;
    [[nodiscard]] static auto acceptedIngressThrough(const JudgementSession& session)
        -> core::Result<std::optional<runtime::IngressSequence>>;
    [[nodiscard]] static auto nextSequence(const JudgementSession& session)
        -> core::Result<runtime::IngressSequence>;
    [[nodiscard]] static auto replay(const JudgementSession& session)
        -> core::Result<runtime::ReplaySnapshot>;
    // Narrow mode observation for the realtime scheduler. The legacy projection verb refuses a
    // runtime session by design; these two predicates let the scheduler choose its existing v3
    // branch without exposing the kernel or a second projection carrier.
    [[nodiscard]] static auto runtimeMode(const JudgementSession& session) -> bool;
    [[nodiscard]] static auto runtimeRpa(const JudgementSession& session) -> bool;
};

} // namespace detail

} // namespace cuexis::judgement
