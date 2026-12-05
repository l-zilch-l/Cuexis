#include <cuexis/judgement/advance_kernel.hpp>

#include "advance_testing.hpp"

#include <algorithm>
#include <limits>
#include <new>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace cuexis::judgement::runtime {
namespace {

//  Test injection points; the values match `detail::AdvanceFaultPoint` in `advance_testing.hpp`.
constexpr std::uint8_t kBeforeSeal = 1;
constexpr std::uint8_t kAfterSealFold = 2;
constexpr std::uint8_t kBeforeNumbering = 3;
constexpr std::uint8_t kReentrantSeal = 4;
constexpr std::uint8_t kAllocationBeforeSeal = 5;
constexpr std::uint8_t kArithmeticBeforeSeal = 6;
constexpr std::uint8_t kSnapshotAllocationFailure = 7;

//  The production classification of one transaction exception: an allocation failure is a
//  resource fault, a checked-arithmetic failure is an arithmetic fault, everything else is an
//  invariant violation.
auto faultReasonFromCurrentException() noexcept -> AdvanceFaultReason {
    try {
        throw;
    } catch (const std::bad_alloc&) {
        return AdvanceFaultReason::resource;
    } catch (const std::overflow_error&) {
        return AdvanceFaultReason::arithmetic;
    } catch (...) {
        return AdvanceFaultReason::invariant;
    }
}

struct TransactionGuard final {
    bool& flag;
    explicit TransactionGuard(bool& value) noexcept : flag(value) {
        flag = true;
    }
    ~TransactionGuard() {
        flag = false;
    }
};

auto kernelError(std::string code, std::string reason, std::string path, std::string message)
    -> core::Error {
    return core::Error{std::move(code), std::move(message)}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", std::move(path));
}

auto capacityError(std::size_t required, std::size_t provided) -> core::Error {
    return core::Error{"judgement.advance.output_capacity_insufficient",
                       "the settlement slots are too small"}
        .withContext("category", "budget_exceeded")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", "budget")
        .withContext("fieldPath", "/slots")
        .withContext("required", std::to_string(required))
        .withContext("provided", std::to_string(provided));
}

auto lateError(std::string message) -> core::Error {
    return core::Error{"judgement.late.rejected", std::move(message)}
        .withContext("category", "late_policy_incomplete")
        .withContext("severity", "error")
        .withContext("faulted", "false");
}

auto validateLate(const LatePolicyParameters& late) -> core::Result<void> {
    if (!late.policy || !late.windowOpenThreshold.isMeasured() ||
        !late.windowCloseThreshold.isMeasured() || !late.finalizationWatermark.isMeasured() ||
        !late.maxQueueHop.isMeasured()) {
        return core::unexpected(lateError("the late policy is incomplete"));
    }
    const auto open = late.windowOpenThreshold.measuredValue()->value();
    const auto close = late.windowCloseThreshold.measuredValue()->value();
    const auto finalization = late.finalizationWatermark.measuredValue()->value();
    const auto hop = late.maxQueueHop.measuredValue()->value();
    if (open < 0 || close < 0 || finalization <= close ||
        (*late.policy == LateEventPolicy::rejectLate && hop != 0) ||
        (*late.policy == LateEventPolicy::queueNextTick &&
         (hop < 1 || hop > finalization - close))) {
        return core::unexpected(lateError("the late policy has an invalid O/C/F/H relationship"));
    }
    return {};
}

auto sameTimebase(const PreparedTimebase& left, const PreparedTimebase& right) noexcept -> bool {
    return left.identity == right.identity &&
           left.microsecondsNumerator == right.microsecondsNumerator &&
           left.microsecondsDenominator == right.microsecondsDenominator &&
           left.origin == right.origin;
}

auto hasPhase(const PreparedRequirement& requirement, PhaseKind kind) -> bool {
    return std::any_of(requirement.phases.begin(), requirement.phases.end(),
                       [kind](const auto& phase) { return phase.kind == kind; });
}

auto lastTailEndOf(const PreparedRequirement& requirement) -> Tick {
    std::optional<Tick> end;
    for (const auto& window : requirement.timing.successWindows) {
        if (window.phase.kind == PhaseKind::tail && (!end || window.end > *end)) {
            end = window.end;
        }
    }
    return end.value_or(requirement.deadline);
}

} // namespace

AdvanceKernel::AdvanceKernel(PreparedGameplay prepared, RunKey run, LatePolicyParameters late)
    : prepared_(std::move(prepared)), run_(run), late_(std::move(late)) {
    const auto records = prepared_->records();
    const auto requirements = records.requirements;
    runs_.resize(requirements.size());
    phaseOffsets_.reserve(requirements.size());
    std::size_t offset = 0;
    for (const auto& requirement : requirements) {
        phaseOffsets_.push_back(offset);
        offset += requirement.phases.size();
        terminalHorizon_ = std::max(terminalHorizon_, requirement.deadline);
        terminalHorizon_ = std::max(terminalHorizon_, lastTailEndOf(requirement));
        if (requirement.timing.body) {
            terminalHorizon_ = std::max(terminalHorizon_, requirement.timing.body->end);
        }
    }
    settlementCapacity_ = offset;
    const auto* score = prepared_->records().normalizedScore;
    if (score != nullptr) {
        units_.reserve(score->units.size());
        for (const auto& unit : score->units) {
            units_.push_back(UnitRun{unit.phaseIndices, unit.phaseIndices.size(), false});
        }
    }
    state_ = AdvanceSessionState::prepared;
}

AdvanceKernel::AdvanceKernel(AdvanceKernel&& other) noexcept
    : runs_(std::move(other.runs_)), units_(std::move(other.units_)),
      phaseOffsets_(std::move(other.phaseOffsets_)), staged_(std::move(other.staged_)),
      j_(other.j_), c_(other.c_), score_(other.score_), combo_(other.combo_),
      maxCombo_(other.maxCombo_), prepared_(std::move(other.prepared_)),
      configuration_(std::move(other.configuration_)), run_(other.run_),
      late_(std::move(other.late_)), owner_(std::move(other.owner_)), state_(other.state_),
      fault_(other.fault_), inTransaction_(false), completed_(other.completed_),
      settlementCapacity_(other.settlementCapacity_), terminalHorizon_(other.terminalHorizon_),
      frontier_(other.frontier_), acceptedThrough_(other.acceptedThrough_),
      nextSequence_(other.nextSequence_), receiveClosed_(other.receiveClosed_),
      archive_(std::move(other.archive_)), records_(std::move(other.records_)),
      settled_(std::move(other.settled_)), pending_(std::move(other.pending_)),
      testFaultPoint_(other.testFaultPoint_), testSealOrdinal_(other.testSealOrdinal_),
      testAtSeal_(std::move(other.testAtSeal_)) {
    other.prepared_.reset();
    other.state_ = AdvanceSessionState::unprepared;
    other.inTransaction_ = false;
    other.staged_.clear();
}

auto AdvanceKernel::operator=(AdvanceKernel&& other) noexcept -> AdvanceKernel& {
    if (this == &other) {
        return *this;
    }
    runs_ = std::move(other.runs_);
    units_ = std::move(other.units_);
    phaseOffsets_ = std::move(other.phaseOffsets_);
    staged_ = std::move(other.staged_);
    j_ = other.j_;
    c_ = other.c_;
    score_ = other.score_;
    combo_ = other.combo_;
    maxCombo_ = other.maxCombo_;
    prepared_ = std::move(other.prepared_);
    configuration_ = std::move(other.configuration_);
    run_ = other.run_;
    late_ = std::move(other.late_);
    owner_ = std::move(other.owner_);
    state_ = other.state_;
    fault_ = other.fault_;
    inTransaction_ = false;
    completed_ = other.completed_;
    settlementCapacity_ = other.settlementCapacity_;
    terminalHorizon_ = other.terminalHorizon_;
    frontier_ = other.frontier_;
    acceptedThrough_ = other.acceptedThrough_;
    nextSequence_ = other.nextSequence_;
    receiveClosed_ = other.receiveClosed_;
    archive_ = std::move(other.archive_);
    records_ = std::move(other.records_);
    settled_ = std::move(other.settled_);
    pending_ = std::move(other.pending_);
    testFaultPoint_ = other.testFaultPoint_;
    testSealOrdinal_ = other.testSealOrdinal_;
    testAtSeal_ = std::move(other.testAtSeal_);
    other.prepared_.reset();
    other.state_ = AdvanceSessionState::unprepared;
    other.inTransaction_ = false;
    other.staged_.clear();
    return *this;
}

AdvanceKernel::AdvanceKernel(const AdvanceKernel& other)
    : runs_(other.runs_), units_(other.units_), phaseOffsets_(other.phaseOffsets_),
      staged_(other.staged_), j_(other.j_), c_(other.c_), score_(other.score_),
      combo_(other.combo_), maxCombo_(other.maxCombo_), prepared_(other.prepared_),
      configuration_(other.configuration_), run_(other.run_), late_(other.late_),
      owner_(other.owner_), state_(other.state_), fault_(other.fault_), inTransaction_(false),
      completed_(other.completed_), settlementCapacity_(other.settlementCapacity_),
      terminalHorizon_(other.terminalHorizon_), frontier_(other.frontier_),
      acceptedThrough_(other.acceptedThrough_), nextSequence_(other.nextSequence_),
      receiveClosed_(other.receiveClosed_), archive_(other.archive_), records_(other.records_),
      settled_(other.settled_), pending_(other.pending_), testFaultPoint_(std::nullopt),
      testSealOrdinal_(1), testAtSeal_() {}

auto AdvanceKernel::captureSnapshot() const
    -> core::Result<std::shared_ptr<const AdvanceKernel>> try {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (inTransaction_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid", "snapshot_busy",
                                            "/snapshot", "a transaction is in progress"));
    }
    if (testFaultPoint_ == kSnapshotAllocationFailure)
        throw std::bad_alloc{};
    if (!prepared_ || state_ == AdvanceSessionState::faulted) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "snapshot_unavailable", "/snapshot",
                                            "the advance kernel has no recoverable run state"));
    }
    return std::shared_ptr<const AdvanceKernel>{new AdvanceKernel{*this}};
} catch (const std::exception&) {
    return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                        "snapshot_allocation_failed", "/snapshot",
                                        "the advance snapshot could not be allocated"));
}

auto AdvanceKernel::cloneForRecovery() const -> core::Result<AdvanceKernel> try {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (inTransaction_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid", "snapshot_busy",
                                            "/snapshot", "a transaction is in progress"));
    }
    if (!prepared_ || state_ != AdvanceSessionState::prepared) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "snapshot_terminal", "/snapshot",
                                            "a faulted advance run cannot be restored"));
    }
    if (completed_ || receiveClosed_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "snapshot_terminal", "/snapshot",
                                            "a terminal advance run cannot be restored"));
    }
    return AdvanceKernel{*this};
} catch (const std::exception&) {
    return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                        "snapshot_allocation_failed", "/snapshot",
                                        "the advance snapshot could not be copied"));
}

auto AdvanceKernel::sessionConfiguration() const noexcept
    -> const std::optional<SessionConfiguration>& {
    return configuration_;
}

auto AdvanceKernel::prepare(PreparedGameplay prepared, RunKey run) -> core::Result<AdvanceKernel> {
    if (run.sessionScope == 0 || run.runEpoch == 0) {
        return core::unexpected(kernelError("session.mutation_rejected", "run_zero", "/run",
                                            "the run key components must be non-zero"));
    }
    const auto records = prepared.records();
    if (records.ruleset != nullptr) {
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "a legacy ruleset cannot bind a v3 run"}
                .withContext("category", "invalid_relation")
                .withContext("severity", "error")
                .withContext("faulted", "false")
                .withContext("reason", "legacy_ruleset")
                .withContext("fieldPath", "/session/ruleset"));
    }
    if (records.normalizedScore == nullptr) {
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "the prepared run carries no normalized score"}
                .withContext("category", "invalid_relation")
                .withContext("severity", "error")
                .withContext("faulted", "false")
                .withContext("reason", "v3_score_missing")
                .withContext("fieldPath", "/score"));
    }
    auto valid = validateLate(records.latePolicy);
    if (!valid) {
        return core::unexpected(valid.error());
    }
    auto late = prepared.records().latePolicy;
    return AdvanceKernel{std::move(prepared), run, std::move(late)};
}

auto AdvanceKernel::prepare(SessionConfiguration configuration, PreparedGameplay prepared,
                            RunKey run) -> core::Result<AdvanceKernel> {
    if (configuration.legacyRulesetToken.has_value()) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "legacy_ruleset_unsupported", "/session/ruleset",
                                            "a v3 runtime session refuses a legacy ruleset"));
    }
    const auto records = prepared.records();
    if (!sameTimebase(configuration.timebase, records.timebase)) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "timebase_mismatch", "/timebase",
                                            "the session timebase differs from the prepared run"));
    }
    if (configuration.identityDeclarations != prepared.identityDeclarations()) {
        return core::unexpected(
            core::Error{"playback.gameplay.invalid",
                        "the session identity declarations differ from the prepared run"}
                .withContext("category", "identity_closure_incomplete")
                .withContext("severity", "error")
                .withContext("faulted", "false")
                .withContext("fieldPath", "/identityDeclarations"));
    }
    if (configuration.latePolicy != records.latePolicy) {
        return core::unexpected(
            kernelError("judgement.execution.relation_invalid", "late_policy_mismatch",
                        "/latePolicy", "the session late policy differs from the prepared run"));
    }
    if (!configuration.executionProfileToken.empty() &&
        configuration.executionProfileToken != records.executionProfile) {
        return core::unexpected(kernelError(
            "judgement.execution.relation_invalid", "execution_profile_override",
            "/session/executionProfile", "the session overrides the prepared execution profile"));
    }
    if (!configuration.lateAlgorithmToken.empty() &&
        configuration.lateAlgorithmToken !=
            prepared.identityDeclarations().engine.lateAlgorithmToken.value_or("")) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "late_algorithm_override", "/session/lateAlgorithm",
                                            "the session overrides the prepared late algorithm"));
    }
    if (!configuration.factSemanticRevision.empty() &&
        configuration.factSemanticRevision !=
            prepared.identityDeclarations().engine.factSemanticRevision) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "fact_semantics_override", "/session/factSemantic",
                                            "the session overrides the prepared fact semantics"));
    }
    auto kernel = prepare(std::move(prepared), run);
    if (!kernel) {
        return kernel;
    }
    kernel->configuration_ = std::move(configuration);
    return kernel;
}

auto AdvanceKernel::rejectWrongThread() const -> core::Error {
    return kernelError("session.mutation_rejected", "wrong_thread", "/session/owner",
                       "the advance kernel is bound to another thread");
}

auto AdvanceKernel::rejectState(std::string_view reason, std::string_view message) const
    -> core::Error {
    return kernelError("session.mutation_rejected", std::string{reason}, "/session/state",
                       std::string{message});
}

auto AdvanceKernel::rejectRun(std::string_view reason, std::string_view message) const
    -> core::Error {
    return kernelError("session.mutation_rejected", std::string{reason}, "/run",
                       std::string{message});
}

void AdvanceKernel::markFaulted(AdvanceFaultStage stage, AdvanceFaultReason reason) {
    state_ = AdvanceSessionState::faulted;
    fault_ = FaultCode{stage, reason};
}

auto AdvanceKernel::dictionary() const noexcept -> const SettlementDictionary& {
    static const SettlementDictionary empty;
    return prepared_ ? prepared_->settlementDictionary() : empty;
}

auto AdvanceKernel::route(Tick observation, bool& forwarded) const -> std::optional<Tick> {
    forwarded = false;
    if (!frontier_) {
        return observation;
    }
    const auto close =
        offsetTicks(*frontier_, TickSpan{-late_.windowCloseThreshold.measuredValue()->value()});
    if (!close) {
        return std::nullopt;
    }
    if (observation >= *close) {
        return observation;
    }
    const auto finalization =
        offsetTicks(observation, *late_.finalizationWatermark.measuredValue());
    if (!finalization || observation >= *finalization ||
        *late_.policy == LateEventPolicy::rejectLate) {
        return std::nullopt;
    }
    auto queued = offsetTicks(*close, TickSpan{1});
    if (!queued) {
        return std::nullopt;
    }
    const auto hop = differenceTicks(*queued, observation);
    if (!hop || hop->value() < 1 || hop->value() > late_.maxQueueHop.measuredValue()->value()) {
        return std::nullopt;
    }
    forwarded = true;
    return *queued;
}

auto AdvanceKernel::receiveCanonicalBatch(std::span<const TickRecord> records)
    -> core::Result<std::vector<IngressReceipt>> try {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (inTransaction_) {
        return core::unexpected(kernelError("session.mutation_rejected", "reentrant",
                                            "/session/owner",
                                            "the advance kernel is already in a transaction"));
    }
    if (state_ != AdvanceSessionState::prepared) {
        if (state_ == AdvanceSessionState::faulted) {
            return core::unexpected(
                rejectState("faulted", "the advance kernel is already faulted"));
        }
        return core::unexpected(
            rejectState("not_prepared", "the advance kernel has no prepared run"));
    }
    if (receiveClosed_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "receive_closed", "/receive",
                                            "the receive boundary is closed"));
    }
    if (testFaultPoint_ == kBeforeNumbering) {
        return core::unexpected(core::Error{"host.rpa.allocation_failed",
                                            "the ingress reservation could not be allocated"}
                                    .withContext("category", "budget_exceeded")
                                    .withContext("severity", "error")
                                    .withContext("faulted", "false")
                                    .withContext("reason", "allocation_failed")
                                    .withContext("fieldPath", "/records"));
    }
    for (std::size_t index = 0; index < records.size(); ++index) {
        const auto& record = records[index];
        if (record.domainToken.empty() || record.sourceClass.empty() ||
            record.channelToken.empty()) {
            return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                                "canonical_invalid", "/records",
                                                "a canonical record has an empty identity field"));
        }
        for (std::size_t prior = 0; prior < index; ++prior) {
            if (records[prior] == record) {
                return core::unexpected(kernelError("judgement.input.ingress_sequence_duplicate",
                                                    "duplicate", "/records",
                                                    "a canonical batch contains a duplicate"));
            }
        }
    }
    // A retransmitted canonical batch or record is idempotent: return the already committed
    // receipt without consuming another ingress sequence. A partial overlap is not a complete
    // retransmission and is rejected before numbering.
    for (std::size_t start = 0; start + records.size() <= records_.size(); ++start) {
        bool same = true;
        for (std::size_t index = 0; index < records.size(); ++index) {
            if (!(records_[start + index] == records[index])) {
                same = false;
                break;
            }
        }
        if (same) {
            return std::vector<IngressReceipt>{
                archive_.begin() + static_cast<std::ptrdiff_t>(start),
                archive_.begin() + static_cast<std::ptrdiff_t>(start + records.size())};
        }
    }
    for (const auto& record : records) {
        for (const auto& existing : records_) {
            if (existing == record) {
                return core::unexpected(kernelError("judgement.input.ingress_sequence_duplicate",
                                                    "duplicate", "/records",
                                                    "a canonical record was already received"));
            }
        }
    }
    if (!records.empty() &&
        records.size() > std::numeric_limits<std::uint64_t>::max() - nextSequence_.value()) {
        return core::unexpected(kernelError("host.rpa.capacity_exceeded", "capacity", "/records",
                                            "the sequence space is exhausted"));
    }
    if (records.empty())
        return std::vector<IngressReceipt>{};

    TransactionGuard guard{inTransaction_};
    //  Number the whole batch before any late/admission decision. All storage growth and all
    //  string/vector copies happen in a draft; the cursor and archive become visible only after
    //  the complete batch has been materialized.
    std::vector<IngressReceipt> receipts;
    receipts.reserve(records.size());
    auto sequence = nextSequence_.value();
    std::optional<IngressSequence> acceptedThrough = acceptedThrough_;
    for (const auto& record : records) {
        bool forwarded = false;
        const auto dispatch = route(record.observationTick, forwarded);
        IngressReceipt receipt;
        receipt.sequence = IngressSequence{sequence};
        receipt.dispatchTick = dispatch.value_or(record.observationTick);
        receipt.accepted = dispatch.has_value();
        receipt.forwarded = forwarded;
        if (!dispatch) {
            receipt.rejectionCode = "judgement.late.rejected";
        }
        ++sequence;
        acceptedThrough = receipt.sequence;
        receipts.push_back(std::move(receipt));
    }

    auto nextArchive = archive_;
    auto nextRecords = records_;
    auto nextPending = pending_;
    nextArchive.reserve(nextArchive.size() + receipts.size());
    nextRecords.reserve(nextRecords.size() + receipts.size());
    nextPending.reserve(nextPending.size() + receipts.size());
    for (std::size_t index = 0; index < receipts.size(); ++index) {
        nextArchive.push_back(receipts[index]);
        nextRecords.push_back(records[index]);
        if (receipts[index].accepted)
            nextPending.push_back(nextArchive.size() - 1);
    }

    archive_ = std::move(nextArchive);
    records_ = std::move(nextRecords);
    pending_ = std::move(nextPending);
    acceptedThrough_ = acceptedThrough;
    nextSequence_ = IngressSequence{sequence};
    return receipts;
} catch (const std::bad_alloc&) {
    return core::unexpected(
        core::Error{"host.rpa.allocation_failed", "the ingress reservation could not be allocated"}
            .withContext("category", "budget_exceeded")
            .withContext("severity", "error")
            .withContext("faulted", "false")
            .withContext("reason", "allocation_failed")
            .withContext("fieldPath", "/records"));
} catch (const std::exception&) {
    return core::unexpected(kernelError("host.rpa.allocation_failed", "allocation_failed",
                                        "/records", "the ingress reservation failed"));
}

auto AdvanceKernel::acceptedIngressThrough() const noexcept -> std::optional<IngressSequence> {
    return acceptedThrough_;
}

auto AdvanceKernel::replay() const -> ReplaySnapshot {
    ReplaySnapshot snapshot;
    snapshot.records.reserve(archive_.size());
    for (std::size_t index = 0; index < archive_.size(); ++index) {
        const auto& receipt = archive_[index];
        snapshot.records.push_back(ReplayRecord{receipt.sequence, receipt.dispatchTick,
                                                receipt.accepted, receipt.rejectionCode,
                                                records_[index]});
    }
    snapshot.pending.reserve(pending_.size());
    for (const auto index : pending_) {
        if (index >= archive_.size())
            continue;
        const auto& receipt = archive_[index];
        snapshot.pending.push_back(ReplayRecord{receipt.sequence, receipt.dispatchTick,
                                                receipt.accepted, receipt.rejectionCode,
                                                records_[index]});
    }
    snapshot.events = settled_;
    snapshot.frontier = frontier_;
    snapshot.j = j_;
    snapshot.c = c_;
    snapshot.score = score_;
    snapshot.run = run_;
    snapshot.state = state_;
    snapshot.fault = fault_;
    snapshot.acceptedThrough = acceptedThrough_;
    snapshot.nextSequence = nextSequence_;
    snapshot.receiveClosed = receiveClosed_;
    snapshot.completed = completed_;
    snapshot.combo = combo_;
    snapshot.maxCombo = maxCombo_;
    snapshot.factCursor = settled_.size();
    snapshot.remainingPerUnit.reserve(units_.size());
    snapshot.settledPerUnit.reserve(units_.size());
    for (const auto& unit : units_) {
        snapshot.remainingPerUnit.push_back(static_cast<std::uint32_t>(unit.remaining));
        snapshot.settledPerUnit.push_back(unit.settled);
    }
    return snapshot;
}

auto AdvanceKernel::summaryOf(std::optional<Tick> processedThrough, std::size_t processed,
                              std::size_t written) const -> AdvanceSummary {
    const auto* normalized = prepared_ ? prepared_->records().normalizedScore : nullptr;
    AdvanceSummary summary;
    summary.processedThrough = processedThrough;
    summary.processedRecords = processed;
    summary.settledEvents = written;
    summary.written = written;
    summary.j = j_;
    summary.c = c_;
    summary.score = score_;
    summary.jMax = normalized ? normalized->basis.jMax : 0;
    summary.cMax = normalized ? normalized->basis.cMax : 0;
    summary.mj = normalized ? normalized->mode.mj : 0;
    summary.mc = normalized ? normalized->mode.mc : 0;
    summary.combo = combo_;
    summary.maxCombo = maxCombo_;
    summary.status = completed_ ? AdvanceStatus::completed : AdvanceStatus::ongoing;
    summary.fault = fault_;
    return summary;
}

auto AdvanceKernel::runTransaction(Tick horizon, const RunKey* run,
                                   std::span<SettlementEvent> slots, bool enforceSlots,
                                   bool closeReceive, bool sealThroughHorizon)
    -> core::Result<AdvanceSummary> {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (inTransaction_) {
        return core::unexpected(kernelError("session.mutation_rejected", "reentrant",
                                            "/session/owner",
                                            "the advance kernel is already in a transaction"));
    }
    if (state_ != AdvanceSessionState::prepared) {
        if (state_ == AdvanceSessionState::faulted) {
            return core::unexpected(
                rejectState("faulted", "the advance kernel is already faulted"));
        }
        return core::unexpected(
            rejectState("not_prepared", "the advance kernel has no prepared run"));
    }
    if (receiveClosed_) {
        if (closeReceive) {
            return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                                "receive_closed", "/stopCut",
                                                "a StopCut was already accepted"));
        }
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "receive_closed", "/horizon",
                                            "a StopCut closed further advance"));
    }
    if (run != nullptr && *run != run_) {
        return core::unexpected(rejectRun("run_mismatch", "the advance call names another run"));
    }
    if (frontier_ && horizon < *frontier_) {
        return core::unexpected(kernelError("judgement.timebase.time_reversal", "horizon_reversed",
                                            "/horizon", "the advance horizon moved backwards"));
    }
    if (enforceSlots && slots.size() < settlementCapacity_) {
        return core::unexpected(capacityError(settlementCapacity_, slots.size()));
    }
    TransactionGuard guard{inTransaction_};
    if (closeReceive) {
        receiveClosed_ = true;
    }

    //  Ordinary advance finalizes timers only through `horizon - windowCloseThreshold`; the StopCut
    //  and Pause/Resume control entries carry their exact frontier and seal through it without the
    //  offset. `closeReceive` and `sealThroughHorizon` are separate because Pause drain seals a
    //  direct frontier while keeping capture/kernel receive open for Resume.
    auto sealLimit = horizon;
    if (!sealThroughHorizon) {
        auto limit =
            offsetTicks(horizon, TickSpan{-late_.windowCloseThreshold.measuredValue()->value()});
        if (!limit) {
            return core::unexpected(
                kernelError("judgement.timebase.tick_overflow", "tick_overflow", "/horizon",
                            "the close-threshold seal limit is not representable"));
        }
        sealLimit = *limit;
    }

    staged_.clear();
    auto makeSummary = [this, enforceSlots](std::optional<Tick> through, std::size_t processed,
                                            std::size_t written) {
        auto summary = summaryOf(through, processed, written);
        if (!enforceSlots) {
            summary.written = 0;
        }
        return summary;
    };

    std::size_t writtenTotal = 0;
    std::size_t processedSealed = 0;
    std::size_t sealOrdinal = 0;
    std::optional<Tick> sealedFrontier = frontier_;
    auto committedRuns = runs_;
    auto committedPending = pending_;
    AdvanceFaultStage stage = AdvanceFaultStage::kernel;
    auto faultSummary = [&](AdvanceFaultStage faultStage, AdvanceFaultReason reason) {
        runs_ = std::move(committedRuns);
        pending_ = std::move(committedPending);
        staged_.clear();
        markFaulted(faultStage, reason);
        auto summary = makeSummary(sealedFrontier, processedSealed, writtenTotal);
        summary.status = AdvanceStatus::faulted;
        summary.fault = fault_;
        summary.normalized.reset();
        return summary;
    };

    try {
        //  Candidate seals: every tick that can carry a dispatch or a due timer, plus the horizon.
        // A dispatch or a timer that becomes sealable can be behind the horizon used for late
        // routing. Use its real tick for ordering and keep the published frontier monotonic.
        std::vector<Tick> ticks;
        const auto requirements = prepared_->requirements();
        ticks.reserve(pending_.size() + (3 * requirements.size()) + 1);
        std::vector<std::size_t> dispatched;
        for (const auto index : pending_) {
            const auto dispatch = archive_[index].dispatchTick;
            if (dispatch <= horizon) {
                dispatched.push_back(index);
                ticks.push_back(dispatch);
            }
        }
        const auto addTimerTick = [&](Tick timer) {
            if (timer <= sealLimit) {
                ticks.push_back(timer);
            }
        };
        for (std::size_t index = 0; index < requirements.size(); ++index) {
            if (runs_[index].stage == RequirementRun::Stage::done) {
                continue;
            }
            const auto& requirement = requirements[index];
            addTimerTick(requirement.deadline);
            if (requirement.timing.body) {
                addTimerTick(requirement.timing.body->end);
            }
            if (hasPhase(requirement, PhaseKind::tail)) {
                addTimerTick(lastTailEnd(requirement));
            }
        }
        ticks.push_back(horizon);
        std::sort(ticks.begin(), ticks.end());
        ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
        std::sort(dispatched.begin(), dispatched.end(), [this](auto left, auto right) {
            return std::tie(archive_[left].dispatchTick, archive_[left].sequence) <
                   std::tie(archive_[right].dispatchTick, archive_[right].sequence);
        });

        auto dispatchedCursor = dispatched.cbegin();
        for (const auto tick : ticks) {
            const auto batchEnd =
                std::find_if(dispatchedCursor, dispatched.cend(),
                             [&](auto index) { return archive_[index].dispatchTick > tick; });
            // An owner release cannot settle across an unsealed BodyEnd or Tail close. Keep
            // that tick's input pending so the timer sees it on the next seal, even after a
            // repeated advance or a jump past the closing window.
            const bool waitsForTimer =
                tick > sealLimit && std::any_of(dispatchedCursor, batchEnd, [&](auto index) {
                    const auto& record = records_[index];
                    if (record.action != InputAction::release) {
                        return false;
                    }
                    const auto owner = releaseOwnerFor(record);
                    if (!owner) {
                        return false;
                    }
                    const auto& requirement = requirements[*owner];
                    if (runs_[*owner].stage == RequirementRun::Stage::body &&
                        requirement.timing.body) {
                        const auto end = requirement.timing.body->end;
                        return sealLimit < end && end <= tick;
                    }
                    const auto end = lastTailEnd(requirement);
                    return sealLimit < end && end <= tick;
                });
            if (waitsForTimer) {
                break;
            }
            staged_.clear();
            settleTimers(tick, sealLimit);
            std::size_t processedThisTick = 0;
            for (; dispatchedCursor != batchEnd; ++dispatchedCursor) {
                const auto index = *dispatchedCursor;
                settleRecord(index);
                pending_.erase(std::find(pending_.begin(), pending_.end(), index));
                ++processedThisTick;
            }
            //  Timers whose stage became complete on this tick's records settle in the same seal.
            settleTimers(tick, sealLimit);
            const bool eventBearing = !staged_.empty();
            if (eventBearing) {
                ++sealOrdinal;
            }
            if (eventBearing && sealOrdinal == testSealOrdinal_) {
                if (testFaultPoint_ == kBeforeSeal) {
                    throw std::runtime_error{"injected transaction failure"};
                }
                if (testFaultPoint_ == kAllocationBeforeSeal) {
                    throw std::bad_alloc{};
                }
                if (testFaultPoint_ == kArithmeticBeforeSeal) {
                    throw std::overflow_error{"injected checked arithmetic failure"};
                }
            }
            const auto count = staged_.size();
            //  The settled history insert may allocate; it runs before any slot or frontier is
            //  published, so a failure keeps the whole call unsealed.
            settled_.insert(settled_.end(), staged_.begin(), staged_.end());
            if (enforceSlots) {
                for (std::size_t index = 0; index < count; ++index) {
                    slots[writtenTotal + index] = staged_[index];
                }
            }
            frontier_ = std::max(frontier_.value_or(tick), tick);
            sealedFrontier = frontier_;
            processedSealed += processedThisTick;
            writtenTotal += count;
            committedRuns = runs_;
            committedPending = pending_;
            if (eventBearing) {
                stage = AdvanceFaultStage::fold;
                if (testFaultPoint_ == kAfterSealFold && sealOrdinal == testSealOrdinal_) {
                    throw std::runtime_error{"injected Fold failure"};
                }
                for (const auto& event : staged_) {
                    applyFold(event);
                }
                stage = AdvanceFaultStage::kernel;
            }
            if (eventBearing && testFaultPoint_ == kReentrantSeal &&
                sealOrdinal == testSealOrdinal_ && testAtSeal_) {
                auto callback = std::move(testAtSeal_);
                testAtSeal_ = {};
                callback();
            }
            staged_.clear();
        }
    } catch (...) {
        return faultSummary(stage, faultReasonFromCurrentException());
    }
    score_ = computeScore();
    const bool terminal = std::all_of(runs_.begin(), runs_.end(), [](const auto& run) {
        return run.stage == RequirementRun::Stage::done;
    });
    // A successful StopCut closes the run at its cutoff. It is a completed prefix even when the
    // natural terminal horizon has not been reached; accepted work beyond the cutoff stays pending
    // and is never folded into the delivered score.
    const bool finished =
        closeReceive ||
        (frontier_.has_value() && *frontier_ >= terminalHorizon_ && pending_.empty() && terminal);
    auto summary = makeSummary(sealedFrontier, processedSealed, writtenTotal);
    if (finished) {
        summary.status = AdvanceStatus::completed;
        if (!completed_) {
            const auto* normalized = prepared_ ? prepared_->records().normalizedScore : nullptr;
            summary.normalized = NormalizedScoreResult{static_cast<std::uint64_t>(j_),
                                                       normalized ? normalized->basis.jMax : 0,
                                                       static_cast<std::uint64_t>(c_),
                                                       normalized ? normalized->basis.cMax : 0,
                                                       normalized ? normalized->mode.mj : 0,
                                                       normalized ? normalized->mode.mc : 0,
                                                       score_,
                                                       combo_,
                                                       maxCombo_};
            completed_ = true;
        }
    }
    return summary;
}

auto AdvanceKernel::advanceInternal(Tick horizon, const RunKey* run,
                                    std::span<SettlementEvent> slots, bool enforceSlots)
    -> core::Result<AdvanceSummary> {
    return runTransaction(horizon, run, slots, enforceSlots, false, false);
}

auto AdvanceKernel::advance(Tick horizon) -> core::Result<AdvanceSummary> {
    return advanceInternal(horizon, nullptr, std::span<SettlementEvent>{}, false);
}

auto AdvanceKernel::advance(Tick horizon, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    return advanceInternal(horizon, nullptr, slots, true);
}

auto AdvanceKernel::advance(Tick horizon, RunKey run, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    return advanceInternal(horizon, &run, slots, true);
}

auto AdvanceKernel::stopCutInternal(const StopCut& cut, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (inTransaction_) {
        return core::unexpected(kernelError("session.mutation_rejected", "reentrant",
                                            "/session/owner",
                                            "the advance kernel is already in a transaction"));
    }
    if (state_ != AdvanceSessionState::prepared) {
        if (state_ == AdvanceSessionState::faulted) {
            return core::unexpected(
                rejectState("faulted", "the advance kernel is already faulted"));
        }
        return core::unexpected(
            rejectState("not_prepared", "the advance kernel has no prepared run"));
    }
    if (receiveClosed_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "receive_closed", "/stopCut",
                                            "a StopCut was already accepted"));
    }
    if (cut.run != run_) {
        return core::unexpected(rejectRun("run_mismatch", "the StopCut names another run"));
    }
    if (cut.acceptedThrough != acceptedThrough_) {
        return core::unexpected(kernelError("judgement.execution.relation_invalid",
                                            "bound_mismatch", "/acceptedThrough",
                                            "the StopCut upper bound is not the kernel cursor"));
    }
    if (frontier_ && cut.cutoff < *frontier_) {
        return core::unexpected(kernelError("judgement.timebase.time_reversal", "cutoff_reversed",
                                            "/cutoff",
                                            "the Stop cutoff precedes the sealed frontier"));
    }
    if (slots.size() < settlementCapacity_) {
        return core::unexpected(capacityError(settlementCapacity_, slots.size()));
    }
    return runTransaction(cut.cutoff, &run_, slots, true, true, true);
}

auto AdvanceKernel::advanceStopCut(const StopCut& cut, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    return stopCutInternal(cut, slots);
}

auto AdvanceKernel::frontierInternal(const RunKey* run, Tick frontier,
                                     std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    return runTransaction(frontier, run, slots, true, false, true);
}

auto AdvanceKernel::advanceToFrontier(Tick frontier, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    return frontierInternal(nullptr, frontier, slots);
}

auto AdvanceKernel::resumeSeal(RunKey run, Tick cut, std::span<SettlementEvent> slots)
    -> core::Result<AdvanceSummary> {
    if (!owner_.isCurrent()) {
        return core::unexpected(rejectWrongThread());
    }
    if (run != run_) {
        return core::unexpected(rejectRun("run_mismatch", "the Resume seal names another run"));
    }
    return frontierInternal(&run, cut, slots);
}

namespace {

auto sameChannel(const TickRecord& left, const TickRecord& right) -> bool {
    return left.domainToken == right.domainToken && left.sourceClass == right.sourceClass &&
           left.channelToken == right.channelToken;
}

auto matchesBinding(const AtomBinding& binding, const TickRecord& record) -> bool {
    return binding.domainToken == record.domainToken && binding.sourceClass == record.sourceClass &&
           binding.channelToken == record.channelToken && binding.action == record.action &&
           (!binding.amountRange ||
            (record.amount && *record.amount >= binding.amountRange->minimum &&
             *record.amount <= binding.amountRange->maximum));
}

using Competition = std::pair<std::string_view, ClaimPolicyDeclaration::CompetitionKey>;

auto competitionOf(const PreparedRequirement& requirement) -> std::optional<Competition> {
    if (requirement.resourceClaims.empty()) {
        if (requirement.independentCompetition) {
            return Competition{"@independent", *requirement.independentCompetition};
        }
    } else {
        const auto& claim = requirement.resourceClaims.front();
        if (claim.claimPolicy.competition) {
            return Competition{claim.resourceId, *claim.claimPolicy.competition};
        }
    }
    return std::nullopt;
}

} // namespace

auto AdvanceKernel::releaseOwnerFor(const TickRecord& record) const -> std::optional<std::size_t> {
    for (std::size_t index = 0; index < runs_.size(); ++index) {
        const auto& run = runs_[index];
        if (run.stage != RequirementRun::Stage::body && run.stage != RequirementRun::Stage::tail) {
            continue;
        }
        if (sameChannel(records_[*run.successfulPress], record)) {
            return index;
        }
    }
    return std::nullopt;
}

auto AdvanceKernel::resourceAvailableFor(const PreparedRequirement& requirement) const -> bool {
    if (requirement.resourceClaims.empty()) {
        return true;
    }
    const auto& claim = requirement.resourceClaims.front();
    const auto resources = prepared_->resources();
    const auto resource = std::find_if(resources.begin(), resources.end(), [&](const auto& value) {
        return value.resourceId == claim.resourceId;
    });
    if (resource == resources.end()) {
        return false;
    }
    // A successful head holds its slot until done. A successful tap or an ended hold
    // leaves the slot terminal only when the prepared resource declares that policy.
    return std::none_of(
        resource->requirementIndices.begin(), resource->requirementIndices.end(), [&](auto index) {
            const auto& run = runs_[index];
            return run.successfulPress &&
                   (run.stage != RequirementRun::Stage::done || resource->terminalAfterTermination);
        });
}

auto AdvanceKernel::requirementIndexFor(const TickRecord& record, Tick dispatch) const
    -> std::optional<std::size_t> {
    if (record.action == InputAction::release) {
        return releaseOwnerFor(record);
    }
    if (record.action != InputAction::press) {
        return std::nullopt;
    }

    const auto requirements = prepared_->requirements();
    const bool channelOwned = releaseOwnerFor(record).has_value();
    std::optional<std::size_t> selected;
    std::optional<Competition> selectedKey;
    for (std::size_t index = 0; index < requirements.size(); ++index) {
        const auto& requirement = requirements[index];
        if (runs_[index].stage != RequirementRun::Stage::dormant ||
            dispatch >= requirement.deadline ||
            (!requirement.resourceClaims.empty() &&
             requirement.resourceClaims.front().intent == ResourceClaimIntent::observe)) {
            continue;
        }
        const bool hasTap =
            std::any_of(requirement.phases.begin(), requirement.phases.end(),
                        [](const auto& phase) { return phase.kind == PhaseKind::tap; });
        const auto root = hasTap ? PhaseKind::tap : PhaseKind::head;
        if ((!hasTap && (channelOwned || !requirement.timing.body ||
                         dispatch > requirement.timing.body->start)) ||
            !inWindow(requirement, root, record.observationTick) ||
            !inWindow(requirement, root, dispatch) ||
            !std::any_of(requirement.atomBindings.begin(), requirement.atomBindings.end(),
                         [&](const auto& binding) {
                             return !binding.tailOnly && matchesBinding(binding, record);
                         }) ||
            !resourceAvailableFor(requirement)) {
            continue;
        }
        // Keep the legacy (resource or independent group, priority, tie rank) ordering.
        // Bare tick fixtures without a declared key retain their prepared order.
        const auto key = competitionOf(requirement);
        if (!selected || (key && (!selectedKey || *key < *selectedKey))) {
            selected = index;
            selectedKey = key;
        }
    }
    return selected;
}

auto AdvanceKernel::phaseOffset(std::size_t requirement) const -> std::size_t {
    return phaseOffsets_.at(requirement);
}

auto AdvanceKernel::inWindow(const PreparedRequirement& requirement, PhaseKind kind,
                             Tick tick) const -> bool {
    return std::any_of(requirement.timing.successWindows.begin(),
                       requirement.timing.successWindows.end(), [&](const auto& window) {
                           return window.phase.kind == kind && tick >= window.start &&
                                  tick < window.end;
                       });
}

auto AdvanceKernel::targetOf(const PreparedRequirement& requirement, PhaseKind kind) const -> Tick {
    for (const auto& target : requirement.timing.phaseTargets) {
        if (target.phase == kind) {
            return target.chartTick;
        }
    }
    return Tick{0};
}

auto AdvanceKernel::lastTailEnd(const PreparedRequirement& requirement) const -> Tick {
    return lastTailEndOf(requirement);
}

auto AdvanceKernel::gradeIndex(std::size_t requirement, PhaseKind phase, std::int64_t error) const
    -> std::optional<std::uint32_t> {
    const auto& preparedRequirement = prepared_->requirements()[requirement];
    for (const auto& component : preparedRequirement.measure) {
        if (component.phase != phase || !component.gradeTableIndex) {
            continue;
        }
        const auto* score = prepared_->records().normalizedScore;
        if (score == nullptr || *component.gradeTableIndex >= score->gradeTables.size()) {
            return std::nullopt;
        }
        const auto* grade = preparedGradeAt(score->gradeTables[*component.gradeTableIndex], error);
        if (grade == nullptr) {
            return std::nullopt;
        }
        const auto& grades = prepared_->settlementDictionary().grades;
        const auto found = std::find(grades.begin(), grades.end(), *grade);
        if (found == grades.end()) {
            return std::nullopt;
        }
        return static_cast<std::uint32_t>(found - grades.begin());
    }
    return std::nullopt;
}

//  The direction is independent of the grade: it reads the selected table's own exact band, so an
//  error inside [exactStart, exactEnd) is Exact even when the grading interval around it differs.
//  A phase with no selected table has no direction evidence at all.
auto AdvanceKernel::directionOf(std::size_t requirement, PhaseKind phase, std::int64_t error) const
    -> std::optional<TimingDirection> {
    const auto& preparedRequirement = prepared_->requirements()[requirement];
    for (const auto& component : preparedRequirement.measure) {
        if (component.phase != phase || !component.gradeTableIndex) {
            continue;
        }
        const auto* score = prepared_->records().normalizedScore;
        if (score == nullptr || *component.gradeTableIndex >= score->gradeTables.size()) {
            return std::nullopt;
        }
        const auto& table = score->gradeTables[*component.gradeTableIndex];
        if (error < table.exactStart) {
            return TimingDirection::early;
        }
        if (error >= table.exactEnd) {
            return TimingDirection::late;
        }
        return TimingDirection::exact;
    }
    return std::nullopt;
}

auto AdvanceKernel::emit(std::size_t requirement, PhaseKind phase, Tick tick, Outcome outcome,
                         std::optional<std::int64_t> error) -> SettlementEvent {
    SettlementEvent event{};
    event.gradeIndex = std::numeric_limits<std::uint32_t>::max();
    event.tick = tick;
    const auto& phases = prepared_->requirements()[requirement].phases;
    const auto declaration = std::find_if(phases.begin(), phases.end(),
                                          [&](const auto& value) { return value.kind == phase; });
    if (declaration == phases.end()) {
        throw std::logic_error{"settlement phase is not declared by the selected requirement"};
    }
    const auto index = static_cast<std::size_t>(declaration - phases.begin());
    event.phaseIndex = static_cast<std::uint32_t>(phaseOffset(requirement) + index);
    event.outcome = outcome;
    event.error = error ? std::optional<TickDelta>{TickDelta{*error}} : std::nullopt;
    if (error) {
        event.gradeIndex = gradeIndex(requirement, phase, *error)
                               .value_or(std::numeric_limits<std::uint32_t>::max());
        event.direction = directionOf(requirement, phase, *error);
    }
    staged_.push_back(event);
    return event;
}

auto AdvanceKernel::computeScore() const -> std::uint32_t {
    const auto* score = prepared_ ? prepared_->records().normalizedScore : nullptr;
    if (score == nullptr) {
        return 0;
    }
    const auto output = normalizedScoreOutput(score->mode.mj, score->mode.mc, score->mode.total,
                                              static_cast<std::uint64_t>(j_), score->basis.jMax,
                                              static_cast<std::uint64_t>(c_), score->basis.cMax);
    return output ? output.value() : 0;
}

void AdvanceKernel::applyFold(const SettlementEvent& event) {
    const auto* score = prepared_->records().normalizedScore;
    if (score == nullptr) {
        return;
    }
    const auto& phases = prepared_->settlementDictionary().phases;
    if (event.phaseIndex >= phases.size()) {
        return;
    }
    const auto phase = phases[event.phaseIndex].phase;
    std::optional<std::string> grade;
    if (event.gradeIndex != std::numeric_limits<std::uint32_t>::max()) {
        const auto& grades = prepared_->settlementDictionary().grades;
        if (event.gradeIndex < grades.size()) {
            grade = grades[event.gradeIndex];
        }
    }
    const auto* rule = static_cast<const ScoreRuleRow*>(nullptr);
    for (const auto& candidate : score->mode.rules) {
        if (candidate.phase == phase && candidate.outcome == event.outcome &&
            candidate.grade == grade) {
            rule = &candidate;
            break;
        }
    }
    auto unit = units_.end();
    for (auto candidate = units_.begin(); candidate != units_.end(); ++candidate) {
        if (std::find(candidate->phases.begin(), candidate->phases.end(), event.phaseIndex) !=
            candidate->phases.end()) {
            unit = candidate;
            break;
        }
    }
    if (unit == units_.end()) {
        return;
    }
    if (rule != nullptr && rule->qualifies && !unit->settled) {
        j_ += rule->judgePoints;
        switch (rule->combo) {
        case ComboAction::increment: {
            ++combo_;
            maxCombo_ = std::max(maxCombo_, combo_);
            const auto reward = comboReward(score->mode, combo_);
            if (reward) {
                c_ += static_cast<std::int64_t>(*reward);
            }
            break;
        }
        case ComboAction::reset:
            combo_ = 0;
            break;
        case ComboAction::keep:
            break;
        }
        unit->settled = true;
        unit->remaining = 0;
        return;
    }
    if (unit->settled) {
        return;
    }
    if (unit->remaining > 0) {
        --unit->remaining;
    }
    if (unit->remaining == 0) {
        if (score->mode.onExhausted == ComboAction::reset) {
            combo_ = 0;
        }
    }
}

void AdvanceKernel::settleRecord(std::size_t recordIndex) {
    const auto& record = records_[recordIndex];
    const auto dispatch = archive_[recordIndex].dispatchTick;
    const auto selected = requirementIndexFor(record, dispatch);
    if (!selected) {
        return;
    }
    const auto requirement = *selected;
    auto& run = runs_[requirement];
    const auto& preparedRequirement = prepared_->requirements()[requirement];
    if (record.action == InputAction::press) {
        const bool hasTap =
            std::any_of(preparedRequirement.phases.begin(), preparedRequirement.phases.end(),
                        [](const auto& phase) { return phase.kind == PhaseKind::tap; });
        if (hasTap) {
            const auto target = targetOf(preparedRequirement, PhaseKind::tap);
            const auto error = record.observationTick.value() - target.value();
            emit(requirement, PhaseKind::tap, dispatch, Outcome::hit, error);
            run.stage = RequirementRun::Stage::done;
        } else {
            emit(requirement, PhaseKind::head, dispatch, Outcome::hit, std::nullopt);
            run.stage = RequirementRun::Stage::body;
        }
        run.successfulPress = recordIndex;
        return;
    }
    const auto observation = record.observationTick;
    const bool hasTail = hasPhase(preparedRequirement, PhaseKind::tail);
    bool bodyMissed = false;
    if (run.stage == RequirementRun::Stage::body) {
        const bool bodyHit =
            preparedRequirement.timing.body && observation >= preparedRequirement.timing.body->end;
        if (!bodyHit) {
            const auto target = targetOf(preparedRequirement, PhaseKind::body);
            const auto error = observation.value() - target.value();
            emit(requirement, PhaseKind::body, dispatch, Outcome::miss, error);
            bodyMissed = true;
        } else {
            emit(requirement, PhaseKind::body, dispatch, Outcome::hit, std::nullopt);
        }
        run.stage = RequirementRun::Stage::tail;
    }
    if (bodyMissed || !hasTail) {
        if (bodyMissed && hasTail) {
            emit(requirement, PhaseKind::tail, dispatch, Outcome::miss, std::nullopt);
        }
        run.stage = RequirementRun::Stage::done;
        return;
    }
    const auto tailTarget = targetOf(preparedRequirement, PhaseKind::tail);
    const auto tailEnd = std::min(lastTailEnd(preparedRequirement), preparedRequirement.deadline);
    const bool tailHit =
        dispatch < tailEnd && inWindow(preparedRequirement, PhaseKind::tail, observation) &&
        inWindow(preparedRequirement, PhaseKind::tail, dispatch) &&
        std::any_of(
            preparedRequirement.atomBindings.begin(), preparedRequirement.atomBindings.end(),
            [&](const auto& binding) { return matchesBinding(binding, record); });
    if (tailHit) {
        const auto error = observation.value() - tailTarget.value();
        emit(requirement, PhaseKind::tail, dispatch, Outcome::hit, error);
    } else if (dispatch < tailEnd && observation < tailEnd) {
        const auto error = observation.value() - tailTarget.value();
        emit(requirement, PhaseKind::tail, dispatch, Outcome::miss, error);
    } else {
        emit(requirement, PhaseKind::tail, tailEnd, Outcome::miss, std::nullopt);
    }
    run.stage = RequirementRun::Stage::done;
}

void AdvanceKernel::settleTimers(Tick tick, Tick sealLimit) {
    const auto requirements = prepared_->requirements();
    for (std::size_t index = 0; index < runs_.size(); ++index) {
        auto& run = runs_[index];
        const auto& requirement = requirements[index];
        if (run.stage == RequirementRun::Stage::body && requirement.timing.body &&
            tick >= requirement.timing.body->end && sealLimit >= requirement.timing.body->end) {
            const auto bodyEnd = requirement.timing.body->end;
            const auto& press = records_[*run.successfulPress];
            const bool interrupted = std::any_of(pending_.begin(), pending_.end(), [&](auto input) {
                const auto& record = records_[input];
                return archive_[input].dispatchTick == bodyEnd &&
                       record.action == InputAction::release && record.observationTick < bodyEnd &&
                       sameChannel(press, record);
            });
            const bool hasTail = hasPhase(requirement, PhaseKind::tail);
            emit(index, PhaseKind::body, bodyEnd, interrupted ? Outcome::miss : Outcome::hit,
                 std::nullopt);
            if (interrupted && hasTail) {
                emit(index, PhaseKind::tail, bodyEnd, Outcome::miss, std::nullopt);
            }
            run.stage =
                !interrupted && hasTail ? RequirementRun::Stage::tail : RequirementRun::Stage::done;
        }
        const auto tailEnd = lastTailEnd(requirement);
        if (run.stage == RequirementRun::Stage::tail && tick >= tailEnd && sealLimit >= tailEnd) {
            emit(index, PhaseKind::tail, tailEnd, Outcome::miss, std::nullopt);
            run.stage = RequirementRun::Stage::done;
        }
        if (run.stage == RequirementRun::Stage::dormant && tick >= requirement.deadline &&
            sealLimit >= requirement.deadline) {
            for (const auto& phase : requirement.phases) {
                emit(index, phase.kind, requirement.deadline, Outcome::miss, std::nullopt);
            }
            run.stage = RequirementRun::Stage::done;
        }
    }
}

} // namespace cuexis::judgement::runtime
