// Independent runtime consumer of the judgement library. It links Core and Judgement only and
// exercises the owning prepared record, the v3 advance kernel, canonical ingress, StopCut and the
// in-memory replay without relying on an author, Chart, Playback or compile-side target.
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/judgement_session_runtime.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <cuexis/judgement/phase_types.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/prepared_identity.hpp>

#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace cuexis::judgement;

int failures = 0;

void check(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "rr_judgement_runtime: " << message << '\n';
        ++failures;
    }
}

auto contextValue(const cuexis::core::Error& error, std::string_view key) -> std::string_view {
    for (const auto& entry : error.context()) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return {};
}

void expectFailure(const auto& result, std::string_view code, std::string_view reason,
                   std::string_view path, std::string_view label) {
    if (result) {
        check(false, std::string{label} + ": unexpectedly succeeded");
        return;
    }
    check(result.error().code() == code, std::string{label} + ": wrong error code");
    if (!reason.empty()) {
        check(contextValue(result.error(), "reason") == reason,
              std::string{label} + ": wrong rejection reason");
    }
    if (!path.empty()) {
        check(contextValue(result.error(), "fieldPath") == path,
              std::string{label} + ": wrong field path");
    }
}

auto makeIdentities() -> PreparedIdentityDeclarations {
    PreparedIdentityDeclarations identities;
    identities.engine.judgementSemanticRevision = "judgement.consumer.v1";
    identities.engine.factSemanticRevision = "fact.consumer.v1";
    identities.engine.fixedPointTableId = "fixed-point.consumer.v1";
    identities.engine.coordinationPhaseOrderToken = "coordination.consumer.v1";
    identities.engine.executionProfileToken = "execution.consumer.v1";
    identities.engine.lateAlgorithmToken = "late.consumer.v1";
    identities.ruleset.interfaceProjectionToken = "ruleset.consumer.v1";
    identities.ruleset.moduleOrder = {"module.alpha", "module.beta"};
    identities.ruleset.buildHash = "build.consumer.v1";
    identities.session.loadoutToken = "loadout.consumer.v1";
    identities.session.defaultGraceSourceToken = "grace.consumer.v1";
    identities.session.normalizationProfileToken = "normalization.consumer.v1";
    identities.session.judgementConfigToken = "judgement.config.consumer.v1";
    return identities;
}

auto makeLatePolicy() -> runtime::LatePolicyParameters {
    runtime::LatePolicyParameters policy;
    policy.finalizationWatermark = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{8});
    policy.maxQueueHop = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{4});
    policy.windowCloseThreshold = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{3});
    policy.windowOpenThreshold = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{2});
    policy.policy = runtime::LateEventPolicy::queueNextTick;
    return policy;
}

auto makeSessionConfiguration() -> runtime::SessionConfiguration {
    return runtime::SessionConfiguration{
        runtime::PreparedTimebase{"engine.tick.us.v1", 1, 1, Tick{0}},
        makeLatePolicy(),
        makeIdentities(),
        "calibration.consumer.v1",
        "execution.consumer",
        "late.consumer.v1",
        "fact.consumer.v1",
        std::nullopt,
    };
}
auto makeRequirement() -> runtime::PreparedRequirement {
    runtime::PreparedRequirement requirement;
    requirement.stableId = StableDeclarationId{"consumer.document", 0};
    requirement.identity = RequirementIdentity{
        "chart.consumer", "invocation.consumer", "module.consumer", "export.consumer", {},
        "requirement.tap"};
    requirement.phases = {PhaseDeclaration{PhaseKind::tap, 0}};
    requirement.timing.end = Tick{1050};
    requirement.timing.successWindows = {
        runtime::SuccessWindow{Tick{950}, Tick{1050}, requirement.phases.front()}};
    requirement.timing.phaseTargets = {runtime::PhaseTarget{PhaseKind::tap, Tick{1000}}};
    requirement.deadline = Tick{1050};
    requirement.atomBindings = {runtime::AtomBinding{"atom.press", "domain.consumer", "keyboard",
                                                     "channel.zero", runtime::InputAction::press,
                                                     std::nullopt, false}};
    return requirement;
}

auto makeScore() -> PreparedNormalizedScore {
    PreparedNormalizedScore score;
    score.mode.id = "consumer.mode";
    score.mode.total = 100;
    score.mode.mj = 90;
    score.mode.mc = 10;
    score.mode.onExhausted = ComboAction::reset;
    score.mode.comboRewards = {ComboRewardSegment{1, 1, 1}};
    score.mode.rules = {
        ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::nullopt, true, 2, ComboAction::increment},
        ScoreRuleRow{PhaseKind::tap, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
    };
    score.units = {ScoreUnit{{0}}};
    score.basis = ScoreBasis{2, 1};
    return score;
}

struct SourceFixture final {
    runtime::PreparedTimebase timebase;
    runtime::LatePolicyParameters latePolicy;
    PreparedIdentityDeclarations identities;
    PreparedNormalizedScore score;
    std::vector<runtime::PreparedRequirement> requirements;
};

auto makeSourceFixture() -> SourceFixture {
    return SourceFixture{runtime::PreparedTimebase{"engine.tick.us.v1", 1, 1, Tick{0}},
                         makeLatePolicy(),
                         makeIdentities(),
                         makeScore(),
                         {makeRequirement()}};
}

auto viewOf(SourceFixture& fixture) -> runtime::CompiledGameplayView {
    return runtime::CompiledGameplayView{
        fixture.timebase,
        fixture.latePolicy,
        fixture.identities,
        "content.consumer",
        "prepared.consumer",
        "execution.consumer",
        nullptr,
        &fixture.score,
        fixture.requirements,
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
}

auto prepareOwnedGameplay() -> cuexis::core::Result<runtime::PreparedGameplay> {
    auto source = makeSourceFixture();
    auto view = viewOf(source);
    return runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
}

auto prepareWithReversedWindow() -> cuexis::core::Result<runtime::PreparedGameplay> {
    auto source = makeSourceFixture();
    auto& window = source.requirements.front().timing.successWindows.front();
    window.start = Tick{1051};
    window.end = Tick{1050};
    auto view = viewOf(source);
    return runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
}

auto canonicalInput(Tick tick, InputAction action = InputAction::press) -> CanonicalInput {
    return CanonicalInput{
        CanonicalObservationKey{ObservationTick{tick}, "domain.consumer", "keyboard",
                                "channel.zero", action, std::nullopt},
        IngressSequence{0},
    };
}
auto tickRecord(Tick tick, runtime::InputAction action = runtime::InputAction::press)
    -> runtime::TickRecord {
    return runtime::TickRecord{tick,   "domain.consumer", "keyboard", "channel.zero",
                               action, std::nullopt};
}

void verifyPreparedValue(const runtime::PreparedGameplay& prepared) {
    const auto requirements = prepared.requirements();
    check(requirements.size() == 1, "prepared storage lost its requirement");
    if (!requirements.empty()) {
        check(requirements.front().stableId == StableDeclarationId{"consumer.document", 0},
              "prepared storage lost the stable declaration id");
        check(requirements.front().timing.successWindows.size() == 1,
              "prepared storage lost the success window");
    }
    check(prepared.identityDeclarations() == makeIdentities(),
          "prepared storage lost an identity declaration");
    check(prepared.records().timebase.identity == "engine.tick.us.v1",
          "prepared storage lost its timebase");
    check(prepared.records().normalizedScore != nullptr,
          "prepared storage lost the normalized score");
    check(prepared.settlementCapacity() == 1, "prepared phase capacity is not one");
    check(prepared.settlementDictionary().phases.size() == 1,
          "prepared settlement dictionary lost its phase");
}

void verifyNormalRun(runtime::PreparedGameplay prepared) {
    constexpr RunKey run{101, 1};
    auto kernelResult =
        runtime::AdvanceKernel::prepare(makeSessionConfiguration(), std::move(prepared), run);
    if (!kernelResult) {
        std::cerr << "rr_judgement_runtime: valid runtime kernel preparation was rejected: "
                  << kernelResult.error().code() << ": " << kernelResult.error().message()
                  << " (reason=" << contextValue(kernelResult.error(), "reason")
                  << ", fieldPath=" << contextValue(kernelResult.error(), "fieldPath") << ")\n";
        ++failures;
        return;
    }
    check(kernelResult->sessionConfiguration().has_value(),
          "runtime session configuration was not retained");
    auto& kernel = *kernelResult;
    check(kernel.settlementCapacity() == 1, "kernel settlement capacity changed");
    check(kernel.dictionary().phases.size() == 1, "kernel dictionary is not owned");

    auto early = kernel.advance(Tick{999});
    check(early.has_value(), "advance before the input dispatch was rejected");
    if (early) {
        check(early->processedRecords == 0, "advance before dispatch processed a record");
        check(early->processedThrough == Tick{999}, "early frontier is wrong");
    }
    check(kernel.replay().records.empty(), "early advance archived a record");
    check(kernel.replay().events.empty(), "early advance settled an event");

    const std::array<runtime::TickRecord, 1> batch{tickRecord(Tick{1000})};
    auto receipts = kernel.receiveCanonicalBatch(batch);
    check(receipts.has_value(), "valid canonical batch was rejected");
    if (receipts) {
        check(receipts->size() == 1, "canonical batch receipt count changed");
        if (!receipts->empty()) {
            check(receipts->front().sequence == runtime::IngressSequence{0},
                  "first canonical ingress did not receive sequence zero");
            check(receipts->front().accepted, "on-time canonical ingress was rejected");
            check(!receipts->front().forwarded, "on-time canonical ingress was forwarded");
            check(receipts->front().dispatchTick == Tick{1000},
                  "canonical ingress dispatch tick changed");
        }
    }
    check(kernel.nextSequence() == runtime::IngressSequence{1},
          "kernel ingress cursor did not advance exactly once");
    check(kernel.acceptedIngressThrough() == runtime::IngressSequence{0},
          "accepted ingress bound is not sequence zero");

    std::array<SettlementEvent, 1> slots{};
    auto advanced = kernel.advance(Tick{1050}, run, slots);
    check(advanced.has_value(), "valid v3 advance was rejected");
    if (advanced) {
        check(advanced->written == 1, "advance wrote the wrong slot count");
        check(advanced->settledEvents == 1, "advance settled the wrong event count");
        check(advanced->status == AdvanceStatus::completed, "advance did not complete the run");
        check(advanced->j == 2 && advanced->c == 1, "advance counters are wrong");
        check(advanced->score == 100, "advance normalized score is wrong");
        check(advanced->normalized.has_value(), "completed advance lost its score result");
        if (advanced->normalized) {
            check(advanced->normalized->score == 100, "normalized score result is wrong");
            check(advanced->normalized->jMax == 2 && advanced->normalized->cMax == 1,
                  "normalized score denominators are wrong");
        }
    }
    check(slots.front().tick == Tick{1000}, "settlement event tick is wrong");
    check(slots.front().phaseIndex == 0, "settlement event phase is wrong");
    check(slots.front().outcome == Outcome::hit, "settlement event outcome is not hit");
    check(slots.front().error.has_value() && slots.front().error->value() == 0,
          "settlement event exact error is not zero");
    check(slots.front().gradeIndex == std::numeric_limits<std::uint32_t>::max(),
          "ungraded tap invented a grade");

    const auto replay = kernel.replay();
    check(replay.records.size() == 1, "replay lost the canonical ingress");
    check(replay.events.size() == 1, "replay lost the settlement event");
    check(replay.frontier == Tick{1050}, "replay frontier is wrong");
    check(replay.j == 2 && replay.c == 1 && replay.score == 100, "replay Fold is wrong");
    if (!replay.records.empty()) {
        check(replay.records.front().sequence == runtime::IngressSequence{0},
              "replay renumbered an ingress record");
        check(replay.records.front().accepted, "replay lost the ingress acceptance");
    }
}

void verifyJudgementSessionRun(const runtime::PreparedGameplay& prepared) {
    constexpr RunKey run{303, 1};
    auto created = JudgementSession::create();
    check(created.has_value(), "JudgementSession::create failed");
    if (!created) {
        return;
    }
    auto session = std::move(*created);
    auto configured = session.configure(makeSessionConfiguration());
    check(configured.has_value(), "JudgementSession runtime configure failed");
    if (!configured) {
        return;
    }
    auto preparedResult = session.prepare(prepared, run);
    check(preparedResult.has_value(), "JudgementSession runtime prepare failed");
    if (!preparedResult) {
        return;
    }
    check(session.hasPreparedState(), "JudgementSession did not publish prepared state");
    auto capacity = detail::SessionAccess::settlementCapacity(session);
    check(capacity.has_value() && *capacity == 1, "JudgementSession settlement capacity is wrong");
    if (!capacity || *capacity != 1) {
        return;
    }
    auto identity = detail::SessionAccess::preparedIdentity(session);
    check(identity.has_value() && *identity == "prepared.consumer",
          "JudgementSession lost the prepared identity");
    auto accepted = detail::SessionAccess::acceptedIngressThrough(session);
    check(accepted.has_value() && !accepted->has_value(),
          "JudgementSession accepted an ingress prefix before submission");

    auto receipts = session.submitCanonical({canonicalInput(Tick{1000})});
    check(receipts.has_value() && receipts->size() == 1,
          "JudgementSession canonical submission failed");
    if (receipts && !receipts->empty()) {
        check(receipts->front().dispatchTick == Tick{1000},
              "JudgementSession changed the canonical dispatch tick");
        check(!receipts->front().wasForwarded,
              "JudgementSession forwarded an on-time canonical input");
    }

    auto snapshot = session.snapshot();
    check(snapshot.has_value(), "JudgementSession v3 snapshot failed");
    if (snapshot) {
        check(snapshot->isRuntimeV3(), "JudgementSession snapshot is not marked v3");
        check(!snapshot->hasLegacyState(),
              "JudgementSession v3 snapshot invented legacy DTO state");
    }

    if (snapshot) {
        const RuntimeRecoveryInputs recoveryInputs{prepared, makeSessionConfiguration(), run};
        auto recovered = JudgementSession::recover(*snapshot, recoveryInputs);
        check(recovered.has_value(), "JudgementSession v3 recovery failed");
        if (recovered) {
            std::array<SettlementEvent, 1> recoveredSlots{};
            auto resumed = recovered->advance(Tick{1050}, run, recoveredSlots);
            check(resumed.has_value(), "recovered JudgementSession advance failed");
            if (resumed) {
                check(resumed->status == AdvanceStatus::completed,
                      "recovered JudgementSession did not complete the same run");
                check(resumed->written == 1, "recovered JudgementSession wrote the wrong slots");
            }
            auto recoveredReplay = detail::SessionAccess::replay(*recovered);
            check(recoveredReplay.has_value() && recoveredReplay->run == run &&
                      recoveredReplay->records.size() == 1 && recoveredReplay->events.size() == 1 &&
                      recoveredReplay->nextSequence.value() == 1,
                  "recovered JudgementSession lost same-run history");
        }
    }

    std::array<SettlementEvent, 1> slots{};
    auto outcome = session.advance(Tick{1050}, run, slots);
    check(outcome.has_value(), "JudgementSession v3 advance failed");
    if (outcome) {
        check(outcome->written == 1, "JudgementSession wrote the wrong slot count");
        check(outcome->status == AdvanceStatus::completed,
              "JudgementSession did not complete the run");
        check(outcome->score.has_value() && outcome->score->score == 100,
              "JudgementSession normalized score is wrong");
    }
    check(slots.front().tick == Tick{1000}, "JudgementSession event tick is wrong");
    check(slots.front().outcome == Outcome::hit, "JudgementSession event is not a hit");

    auto replay = detail::SessionAccess::replay(session);
    check(replay.has_value(), "JudgementSession replay query failed");
    if (replay) {
        check(replay->run == run, "JudgementSession replay lost the run key");
        check(replay->completed, "JudgementSession replay lost completion");
        check(replay->records.size() == 1, "JudgementSession replay lost ingress");
        check(replay->events.size() == 1, "JudgementSession replay lost the event");
        check(replay->nextSequence.value() == 1,
              "JudgementSession replay re-used an ingress sequence");
    }
}

void verifyJudgementSessionStopCut(const runtime::PreparedGameplay& prepared) {
    constexpr RunKey run{404, 1};
    auto created = JudgementSession::create();
    check(created.has_value(), "JudgementSession StopCut create failed");
    if (!created) {
        return;
    }
    auto session = std::move(*created);
    check(session.configure(makeSessionConfiguration()).has_value(),
          "JudgementSession StopCut configure failed");
    check(session.prepare(prepared, run).has_value(), "JudgementSession StopCut prepare failed");

    auto receipts =
        session.submitCanonical({canonicalInput(Tick{1100}), canonicalInput(Tick{1000})});
    check(receipts.has_value() && receipts->size() == 2,
          "JudgementSession StopCut canonical submission failed");
    auto accepted = detail::SessionAccess::acceptedIngressThrough(session);
    check(accepted.has_value() && accepted->has_value() &&
              accepted->value() == runtime::IngressSequence{1},
          "JudgementSession StopCut cursor is wrong");
    if (!accepted || !accepted->has_value()) {
        return;
    }

    std::array<SettlementEvent, 1> slots{};
    const runtime::StopCut cut{run, *accepted, Tick{1000}};
    auto stopped = session.advanceStopCut(cut, slots);
    check(stopped.has_value() && stopped->written == 1,
          "JudgementSession StopCut did not write one event");
    if (stopped) {
        check(stopped->status == AdvanceStatus::completed,
              "JudgementSession early StopCut did not complete");
        check(stopped->processedThrough == Tick{1000},
              "JudgementSession StopCut processed beyond its cutoff");
        check(stopped->score.has_value() && stopped->score->j == 2 && stopped->score->jMax == 2 &&
                  stopped->score->c == 1 && stopped->score->cMax == 1 && stopped->score->mj == 90 &&
                  stopped->score->mc == 10 && stopped->score->score == 100 &&
                  stopped->score->combo == 1 && stopped->score->maxCombo == 1,
              "JudgementSession StopCut normalized score is wrong");
    }
    check(slots.front().tick == Tick{1000}, "JudgementSession StopCut event tick is wrong");
    check(slots.front().outcome == Outcome::hit, "JudgementSession StopCut event is not a hit");
    check(!session.submitCanonical({canonicalInput(Tick{1001})}),
          "JudgementSession accepted input after StopCut");
    auto replay = detail::SessionAccess::replay(session);
    check(replay.has_value() && replay->records.size() == 2 && replay->events.size() == 1 &&
              replay->receiveClosed,
          "JudgementSession StopCut replay is wrong");
    if (replay) {
        check(replay->completed, "JudgementSession StopCut replay did not complete");
        check(replay->frontier == Tick{1000}, "JudgementSession StopCut replay frontier is wrong");
        check(replay->score == 100, "JudgementSession StopCut replay score is wrong");
        check(replay->combo == 1 && replay->maxCombo == 1,
              "JudgementSession StopCut replay combo is wrong");
        check(replay->remainingPerUnit == std::vector<std::uint32_t>{0} &&
                  replay->settledPerUnit == std::vector<bool>{true},
              "JudgementSession StopCut prefix unit is wrong");
        check(replay->pending.size() == 1 &&
                  replay->pending.front().sequence == runtime::IngressSequence{0} &&
                  replay->pending.front().dispatchTick == Tick{1100} &&
                  replay->pending.front().record.observationTick == Tick{1100},
              "JudgementSession StopCut future input was not left pending");
    }

    std::array<SettlementEvent, 1> repeatedSlots{};
    auto repeated = session.advanceStopCut(cut, repeatedSlots);
    expectFailure(repeated, "judgement.execution.relation_invalid", "receive_closed", "/stopCut",
                  "repeated JudgementSession StopCut");
    check(repeatedSlots.front().tick == Tick{0},
          "repeated JudgementSession StopCut wrote a settlement slot");
    auto afterRepeat = detail::SessionAccess::replay(session);
    check(afterRepeat.has_value() && afterRepeat->events.size() == 1 && afterRepeat->score == 100 &&
              afterRepeat->completed && afterRepeat->frontier == Tick{1000} &&
              afterRepeat->pending.size() == 1,
          "repeated JudgementSession StopCut changed terminal state");

    std::array<SettlementEvent, 1> postStopSlots{};
    auto postStop = session.advance(Tick{1050}, run, postStopSlots);
    expectFailure(postStop, "judgement.execution.relation_invalid", "receive_closed", "/horizon",
                  "post-Stop JudgementSession advance");
    check(postStopSlots.front().tick == Tick{0},
          "post-Stop JudgementSession advance wrote a settlement slot");
    auto afterPostStop = detail::SessionAccess::replay(session);
    check(afterPostStop.has_value() && afterPostStop->events.size() == 1 &&
              afterPostStop->score == 100 && afterPostStop->completed &&
              afterPostStop->frontier == Tick{1000} && afterPostStop->pending.size() == 1,
          "post-Stop JudgementSession advance changed terminal state");
}

void verifyStopCutRun(runtime::PreparedGameplay prepared) {
    constexpr RunKey run{202, 3};
    auto kernelResult = runtime::AdvanceKernel::prepare(std::move(prepared), run);
    if (!kernelResult) {
        check(false, "StopCut kernel preparation was rejected");
        return;
    }
    auto& kernel = *kernelResult;
    const std::array<runtime::TickRecord, 2> batch{tickRecord(Tick{1100}), tickRecord(Tick{1000})};
    auto receipts = kernel.receiveCanonicalBatch(batch);
    check(receipts.has_value() && receipts->size() == 2,
          "StopCut fixture did not receive two sequenced records");
    check(kernel.acceptedIngressThrough() == runtime::IngressSequence{1},
          "StopCut fixture cursor is not sequence one");

    const runtime::StopCut wrongBound{run, runtime::IngressSequence{0}, Tick{1000}};
    const auto rejected = kernel.advanceStopCut(wrongBound, std::span<SettlementEvent>{});
    expectFailure(rejected, "judgement.execution.relation_invalid", "bound_mismatch",
                  "/acceptedThrough", "StopCut wrong bound");
    check(!kernel.receiveClosed(), "rejected StopCut closed the receive boundary");

    std::array<SettlementEvent, 1> slots{};
    const runtime::StopCut cut{run, runtime::IngressSequence{1}, Tick{1000}};
    auto stopped = kernel.advanceStopCut(cut, slots);
    check(stopped.has_value(), "valid StopCut was rejected");
    if (stopped) {
        check(stopped->processedRecords == 1, "StopCut processed a record beyond its cutoff");
        check(stopped->settledEvents == 1, "StopCut settled the wrong event count");
        check(stopped->written == 1, "StopCut wrote the wrong slot count");
    }
    check(kernel.receiveClosed(), "valid StopCut did not close receive");
    check(kernel.frontier() == Tick{1000}, "StopCut frontier is wrong");
    check(slots.front().tick == Tick{1000}, "StopCut settled the wrong tick");

    const auto closedInput =
        kernel.receiveCanonicalBatch(std::array<runtime::TickRecord, 1>{tickRecord(Tick{1001})});
    expectFailure(closedInput, "judgement.execution.relation_invalid", "receive_closed", "/receive",
                  "post-Stop receive");

    const auto replay = kernel.replay();
    check(replay.records.size() == 2, "StopCut replay lost true ingress numbering");
    check(replay.events.size() == 1, "StopCut replay lost the sealed event");
    check(replay.frontier == Tick{1000}, "StopCut replay frontier is wrong");
    check(kernel.nextSequence() == runtime::IngressSequence{2},
          "post-Stop input consumed an ingress sequence");
    if (replay.records.size() == 2) {
        check(replay.records[0].sequence == runtime::IngressSequence{0},
              "StopCut replay renumbered the first record");
        check(replay.records[1].sequence == runtime::IngressSequence{1},
              "StopCut replay renumbered the second record");
    }
}

// Kernel-level recovery guard only. This is not evidence for the public
// JudgementSession::recover boundary; that boundary is exercised by
// verifyJudgementSessionRun's snapshot path and remains blocked until the
// producer exposes a v3 recovery input.
void verifyKernelRecoveryGuard(runtime::PreparedGameplay prepared) {
    constexpr RunKey run{303, 5};
    auto kernelResult = runtime::AdvanceKernel::prepare(std::move(prepared), run);
    if (!kernelResult) {
        check(false, "recovery kernel preparation was rejected");
        return;
    }
    std::optional<runtime::AdvanceKernel> kernel{std::move(*kernelResult)};
    const std::array<runtime::TickRecord, 1> batch{tickRecord(Tick{1000})};
    check(kernel->receiveCanonicalBatch(batch).has_value(),
          "recovery fixture did not receive its canonical record");

    std::array<SettlementEvent, 1> firstSlots{};
    auto first = kernel->advance(Tick{1000}, run, firstSlots);
    check(first.has_value(), "recovery fixture did not advance to its first seal");
    if (first) {
        check(first->status == AdvanceStatus::ongoing, "recovery fixture completed too early");
        check(first->processedThrough == Tick{1000}, "recovery fixture frontier is wrong");
        check(first->j == 2 && first->c == 1 && first->score == 100,
              "recovery fixture Fold is wrong");
    }

    auto captured = kernel->captureSnapshot();
    check(captured.has_value(), "the open run could not be captured");
    if (!captured) {
        return;
    }
    auto snapshot = std::move(*captured);
    check(snapshot->replay().records.size() == 1, "captured snapshot lost ingress");
    check(snapshot->replay().events.size() == 1, "captured snapshot lost the sealed event");
    check(snapshot->preparedIdentity() == kernel->preparedIdentity(),
          "captured snapshot lost the prepared identity");
    const auto snapshotReplay = snapshot->replay();
    check(snapshotReplay.run == run, "captured snapshot lost its run key");
    check(snapshotReplay.state == runtime::AdvanceSessionState::prepared,
          "captured snapshot changed the session state");
    check(snapshotReplay.fault.stage == AdvanceFaultStage::none &&
              snapshotReplay.fault.reason == AdvanceFaultReason::none,
          "captured snapshot invented a fault");
    check(snapshotReplay.acceptedThrough == runtime::IngressSequence{0},
          "captured snapshot lost its accepted ingress bound");
    check(snapshotReplay.nextSequence == runtime::IngressSequence{1},
          "captured snapshot lost its next ingress sequence");
    check(!snapshotReplay.receiveClosed, "captured snapshot closed receive early");
    check(!snapshotReplay.completed, "captured snapshot completed too early");
    check(snapshotReplay.combo == 1 && snapshotReplay.maxCombo == 1,
          "captured snapshot lost the combo Fold");
    check(snapshotReplay.factCursor == 1, "captured snapshot lost the fact cursor");
    check(snapshotReplay.remainingPerUnit == std::vector<std::uint32_t>{0},
          "captured snapshot lost the unit remainder");
    check(snapshotReplay.settledPerUnit == std::vector<bool>{true},
          "captured snapshot lost the unit settlement bit");

    kernel.reset();
    auto recoveredResult = snapshot->cloneForRecovery();
    check(recoveredResult.has_value(), "the open snapshot could not be recovered");
    if (!recoveredResult) {
        return;
    }
    auto& recovered = *recoveredResult;
    check(recovered.run() == run, "recovery changed the run key");
    check(recovered.state() == runtime::AdvanceSessionState::prepared,
          "recovery returned a non-prepared kernel");
    check(recovered.acceptedIngressThrough() == runtime::IngressSequence{0},
          "recovery changed the accepted ingress bound");
    check(recovered.nextSequence() == runtime::IngressSequence{1},
          "recovery changed the next ingress sequence");
    check(recovered.frontier() == Tick{1000}, "recovery changed the sealed frontier");
    const auto recoveredReplay = recovered.replay();
    check(recoveredReplay.records.size() == 1, "recovery lost the accepted ingress");
    check(recoveredReplay.events.size() == 1, "recovery replayed or lost a historical event");
    check(recoveredReplay.j == 2 && recoveredReplay.c == 1 && recoveredReplay.score == 100,
          "recovery changed the historical Fold");

    const std::array<runtime::TickRecord, 1> nextBatch{
        runtime::TickRecord{Tick{1040}, "domain.consumer", "keyboard", "channel.unbound",
                            runtime::InputAction::press, std::nullopt}};
    auto nextReceipt = recovered.receiveCanonicalBatch(nextBatch);
    check(nextReceipt.has_value(), "recovered run refused a new canonical batch");
    if (nextReceipt && !nextReceipt->empty()) {
        check(nextReceipt->front().sequence == runtime::IngressSequence{1},
              "recovered run did not continue the ingress sequence");
    }

    std::array<SettlementEvent, 1> resumedSlots{};
    auto resumed = recovered.advance(Tick{1050}, run, resumedSlots);
    check(resumed.has_value(), "recovered run could not advance to completion");
    if (resumed) {
        check(resumed->status == AdvanceStatus::completed,
              "recovered run did not complete normally");
        check(resumed->settledEvents == 0 && resumed->written == 0,
              "recovered run re-emitted a historical event");
        check(resumed->normalized.has_value() && resumed->normalized->score == 100,
              "recovered run did not deliver the one completion score");
    }
    const auto resumedReplay = recovered.replay();
    check(resumedReplay.records.size() == 2, "recovered run lost its continued ingress");
    check(resumedReplay.events.size() == 1, "recovered run duplicated a historical event");
    check(resumedReplay.frontier == Tick{1050}, "recovered run frontier is wrong");
    check(resumedReplay.run == run, "recovered replay lost the run key");
    check(resumedReplay.state == runtime::AdvanceSessionState::prepared,
          "recovered replay changed the session state");
    check(resumedReplay.fault.stage == AdvanceFaultStage::none &&
              resumedReplay.fault.reason == AdvanceFaultReason::none,
          "recovered replay invented a fault");
    check(resumedReplay.completed, "recovered replay lost normal completion");
    check(resumedReplay.combo == 1 && resumedReplay.maxCombo == 1,
          "recovered replay changed the combo Fold");
    check(resumedReplay.factCursor == 1, "recovered replay changed the fact cursor");
    check(resumedReplay.remainingPerUnit == std::vector<std::uint32_t>{0},
          "recovered replay changed the unit remainder");
    check(resumedReplay.settledPerUnit == std::vector<bool>{true},
          "recovered replay changed the unit settlement bit");
    check(recovered.acceptedIngressThrough() == runtime::IngressSequence{1},
          "recovered run accepted bound is wrong");
    check(recovered.nextSequence() == runtime::IngressSequence{2},
          "recovered run re-used an ingress sequence");

    const auto terminalClone = recovered.cloneForRecovery();
    expectFailure(terminalClone, "judgement.execution.relation_invalid", "snapshot_terminal",
                  "/snapshot", "terminal recovery");
    check(snapshot->replay().frontier == Tick{1000},
          "recovering another kernel mutated the captured snapshot");
}
void verifyRejectedInputs() {
    auto prepared = prepareOwnedGameplay();
    if (!prepared) {
        check(false, "negative fixtures could not prepare a valid run");
        return;
    }
    auto zeroRun = runtime::AdvanceKernel::prepare(*prepared, RunKey{0, 1});
    expectFailure(zeroRun, "session.mutation_rejected", "run_zero", "/run", "zero RunKey");

    auto legacyConfiguration = makeSessionConfiguration();
    legacyConfiguration.legacyRulesetToken = "legacy.ruleset";
    auto legacy = runtime::AdvanceKernel::prepare(legacyConfiguration, *prepared, RunKey{404, 1});
    expectFailure(legacy, "judgement.execution.relation_invalid", "legacy_ruleset_unsupported",
                  "/session/ruleset", "legacy session ruleset");

    auto reversedWindow = prepareWithReversedWindow();
    expectFailure(reversedWindow, "judgement.execution.relation_invalid", "success_window_order",
                  "", "reversed success window");
}

} // namespace

int main() {
    auto prepared = prepareOwnedGameplay();
    if (!prepared) {
        std::cerr << "rr_judgement_runtime: fixture prepare failed: " << prepared.error().code()
                  << ": " << prepared.error().message() << '\n';
        return 1;
    }

    verifyPreparedValue(*prepared);
    verifyNormalRun(*prepared);
    verifyJudgementSessionRun(*prepared);
    verifyJudgementSessionStopCut(*prepared);
    verifyStopCutRun(*prepared);
    verifyKernelRecoveryGuard(*prepared);
    verifyRejectedInputs();

    if (failures != 0) {
        std::cerr << "rr_judgement_runtime: " << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "rr_judgement_runtime: ok (prepare, session advance, recovery, StopCut, replay, "
                 "negative)\n";
    return 0;
}
