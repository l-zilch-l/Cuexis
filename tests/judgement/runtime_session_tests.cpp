#include <catch2/catch_test_macros.hpp>

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/canonical_ingress.hpp>
#include <cuexis/judgement/execution_scheduler.hpp>
#include <cuexis/judgement/judgement_session.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/recovery_codec.hpp>
#include <cuexis/judgement/runtime_recovery.hpp>

#include "execution_kernel_test_fixture.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace {

using namespace cuexis::judgement;

auto runtimeContextValue(const cuexis::core::Error& error, std::string_view key)
    -> std::string_view {
    for (const auto& entry : error.context()) {
        if (entry.key == key)
            return entry.value;
    }
    return {};
}

auto measured(TickSpan value) {
    return runtime::MeasuredParameter<TickSpan>::measured(value);
}

auto runtimePolicy() -> runtime::LatePolicyParameters {
    runtime::LatePolicyParameters policy;
    policy.finalizationWatermark = measured(TickSpan{8});
    policy.maxQueueHop = measured(TickSpan{4});
    policy.windowCloseThreshold = measured(TickSpan{3});
    policy.windowOpenThreshold = measured(TickSpan{2});
    policy.policy = runtime::LateEventPolicy::queueNextTick;
    return policy;
}

auto identities() -> PreparedIdentityDeclarations {
    PreparedIdentityDeclarations value;
    value.engine.judgementSemanticRevision = "session.test.judgement.v1";
    value.engine.factSemanticRevision = "session.test.fact.v1";
    value.engine.fixedPointTableId = "session.test.fixed.v1";
    value.engine.coordinationPhaseOrderToken = "session.test.order.v1";
    value.ruleset.interfaceProjectionToken = "session.test.ruleset.v1";
    value.session.judgementConfigToken = "session.test.config.v1";
    return value;
}

auto score() -> PreparedNormalizedScore {
    PreparedNormalizedScore value;
    value.mode.id = "session.test.mode";
    value.mode.total = 100;
    value.mode.mj = 100;
    value.mode.mc = 0;
    value.mode.onExhausted = ComboAction::keep;
    value.mode.comboRewards.push_back(ComboRewardSegment{1, 0, 0});
    value.mode.rules.push_back(
        ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::nullopt, true, 1, ComboAction::keep});
    value.mode.rules.push_back(
        ScoreRuleRow{PhaseKind::tap, Outcome::miss, std::nullopt, false, 0, ComboAction::keep});
    value.units.push_back(ScoreUnit{{0}});
    value.basis = ScoreBasis{1, 0};
    return value;
}

auto requirement() -> runtime::PreparedRequirement {
    runtime::PreparedRequirement value;
    value.stableId = StableDeclarationId{"session.test", 0};
    value.identity = RequirementIdentity{"entry", "invocation", "module", "export", {}, "local"};
    value.phases = {PhaseDeclaration{PhaseKind::tap, 0}};
    value.timing.end = Tick{1050};
    value.timing.successWindows = {
        runtime::SuccessWindow{Tick{950}, Tick{1050}, value.phases.front()}};
    value.timing.phaseTargets = {runtime::PhaseTarget{PhaseKind::tap, Tick{1000}}};
    value.deadline = Tick{1050};
    value.measure = {runtime::CompiledMeasureComponent{
        PhaseKind::tap, FactCategory::tap, runtime::GradePresence::absent, {}, std::nullopt}};
    value.atomBindings = {runtime::AtomBinding{"tap", "domain.test", "keyboard", "channel.test",
                                               runtime::InputAction::press, std::nullopt, false}};
    return value;
}

auto prepared(std::string_view preparedIdentity = "prepared.session.test", bool scored = true,
              bool rpa = false) -> runtime::PreparedGameplay {
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    auto policy = runtimePolicy();
    auto declarations = identities();
    if (rpa)
        declarations.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
    auto scoreValue = score();
    auto requirements = std::vector<runtime::PreparedRequirement>{requirement()};
    const runtime::CompiledGameplayView view{
        timebase,
        policy,
        declarations,
        "content.session.test",
        preparedIdentity,
        rpa ? "gameplay.execution.t4-k4.rpa.v1" : "execution.session.test",
        nullptr,
        scored ? &scoreValue : nullptr,
        requirements,
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto result = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(result);
    return std::move(*result);
}

auto configuration(const runtime::PreparedGameplay& preparedValue)
    -> runtime::SessionConfiguration {
    const auto records = preparedValue.records();
    return runtime::SessionConfiguration{records.timebase,
                                         records.latePolicy,
                                         preparedValue.identityDeclarations(),
                                         "calibration.session.test",
                                         "",
                                         "",
                                         "",
                                         std::nullopt};
}

auto canonicalInput(std::uint64_t sequence = 99, Tick tick = Tick{1000},
                    InputAction action = InputAction::press) -> CanonicalInput {
    return CanonicalInput{
        CanonicalObservationKey{ObservationTick{tick}, "domain.test", "keyboard", "channel.test",
                                action, std::nullopt, std::nullopt},
        IngressSequence{sequence},
    };
}

auto dummyRecoveryInputs(std::optional<RunKey> run = std::nullopt) -> RecoveryInputs {
    kernel_fixture::KernelFixture fixture;
    RecoveryInputs inputs{fixture.configuration(), fixture.prepared()};
    inputs.run = run;
    return inputs;
}

auto runtimeRecoveryInputs(const runtime::PreparedGameplay& preparedValue,
                           std::optional<RunKey> run, std::optional<Tick> frontier = std::nullopt)
    -> RuntimeRecoveryInputs {
    return RuntimeRecoveryInputs{preparedValue, configuration(preparedValue), run, frontier};
}

auto runtimeSession(const runtime::PreparedGameplay& preparedValue, RunKey run)
    -> JudgementSession {
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, run));
    return session;
}

auto sameReplayState(const runtime::ReplaySnapshot& left, const runtime::ReplaySnapshot& right)
    -> bool {
    return left.records == right.records && left.pending == right.pending &&
           left.events == right.events && left.frontier == right.frontier &&
           left.acceptedThrough == right.acceptedThrough &&
           left.nextSequence == right.nextSequence && left.completed == right.completed &&
           left.receiveClosed == right.receiveClosed;
}

} // namespace

TEST_CASE("a JudgementSession owns the v3 kernel and exposes its transaction cursor") {
    auto preparedValue = prepared();
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    CHECK_FALSE(session.prepare(preparedValue, RunKey{0, 7}));
    CHECK_FALSE(session.hasPreparedState());
    REQUIRE(session.prepare(preparedValue, RunKey{11, 7}));
    CHECK(session.hasPreparedState());

    auto capacity = detail::SessionAccess::settlementCapacity(session);
    REQUIRE(capacity);
    CHECK(*capacity == 1);
    auto dictionary = detail::SessionAccess::dictionary(session);
    REQUIRE(dictionary);
    REQUIRE(*dictionary != nullptr);
    CHECK((*dictionary)->phases.size() == 1);
    auto identity = detail::SessionAccess::preparedIdentity(session);
    REQUIRE(identity);
    CHECK(*identity == "prepared.session.test");
    auto run = detail::SessionAccess::run(session);
    REQUIRE(run);
    CHECK(*run == RunKey{11, 7});
    auto accepted = detail::SessionAccess::acceptedIngressThrough(session);
    REQUIRE(accepted);
    CHECK_FALSE(accepted->has_value());

    auto receipts = session.submitCanonical({canonicalInput()});
    REQUIRE(receipts);
    REQUIRE(receipts->size() == 1);
    CHECK(receipts->front().dispatchTick == Tick{1000});
    CHECK_FALSE(receipts->front().wasForwarded);

    auto replay = detail::SessionAccess::replay(session);
    REQUIRE(replay);
    REQUIRE(replay->records.size() == 1);
    CHECK(replay->records.front().sequence.value() == 0);
    CHECK(replay->acceptedThrough->value() == 0);
    CHECK(replay->nextSequence.value() == 1);

    std::vector<SettlementEvent> slots(*capacity);
    auto outcome = session.advance(Tick{1053}, RunKey{11, 7}, slots);
    REQUIRE(outcome);
    CHECK(outcome->status == AdvanceStatus::completed);
    CHECK(outcome->written == 1);
    CHECK(slots.front().outcome == Outcome::hit);
    CHECK(outcome->score.has_value());

    replay = detail::SessionAccess::replay(session);
    REQUIRE(replay);
    CHECK(replay->completed);
    CHECK(replay->events.size() == 1);
    CHECK(replay->nextSequence.value() == 1);

    CHECK_FALSE(session.submit(std::vector<ClockedIngress>{}));
    CHECK_FALSE(session.advance(Tick{1053}, false));
}

TEST_CASE("an in-memory v3 snapshot restores the same run without re-emitting history") {
    auto preparedValue = prepared();
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, RunKey{12, 1}));
    REQUIRE(session.submitCanonical({canonicalInput(3)}));

    std::vector<SettlementEvent> firstSlots(1);
    auto first = session.advance(Tick{1001}, RunKey{12, 1}, firstSlots);
    REQUIRE(first);
    REQUIRE(first->written == 1);

    auto snapshot = session.snapshot();
    REQUIRE(snapshot);
    auto recovered =
        JudgementSession::recover(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{12, 1}));
    REQUIRE(recovered);

    std::vector<SettlementEvent> nextSlots(1);
    auto next = recovered->advance(Tick{1053}, RunKey{12, 1}, nextSlots);
    REQUIRE(next);
    CHECK(next->status == AdvanceStatus::completed);
    CHECK(next->written == 0);

    auto replay = detail::SessionAccess::replay(*recovered);
    REQUIRE(replay);
    CHECK(replay->events.size() == 1);
    CHECK(replay->records.size() == 1);
    CHECK(replay->nextSequence.value() == 1);

    auto encoded = encodeSnapshot(*snapshot);
    REQUIRE_FALSE(encoded);
    CHECK(encoded.error().code() == "codec.version_unsupported");
}

TEST_CASE("terminal v3 snapshots refuse recovery") {
    auto preparedValue = prepared();
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, RunKey{13, 1}));
    REQUIRE(session.submitCanonical({canonicalInput()}));
    std::vector<SettlementEvent> slots(1);
    REQUIRE(session.advance(Tick{1053}, RunKey{13, 1}, slots));
    auto snapshot = session.snapshot();
    REQUIRE(snapshot);

    auto recovered =
        JudgementSession::recover(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{13, 1}));
    REQUIRE_FALSE(recovered);
    CHECK(recovered.error().code() == "judgement.execution.relation_invalid");
}

TEST_CASE("v3 StopCut uses the kernel cursor and closes recovery") {
    auto preparedValue = prepared();
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, RunKey{14, 1}));
    REQUIRE(session.submitCanonical({canonicalInput()}));

    auto accepted = detail::SessionAccess::acceptedIngressThrough(session);
    REQUIRE(accepted);
    REQUIRE(accepted->has_value());
    const runtime::StopCut wrongRun{RunKey{14, 2}, *accepted, Tick{1050}};
    CHECK_FALSE(session.advanceStopCut(wrongRun, std::span<SettlementEvent>{}));

    std::vector<SettlementEvent> slots(1);
    const runtime::StopCut cut{RunKey{14, 1}, *accepted, Tick{1000}};
    auto outcome = session.advanceStopCut(cut, slots);
    REQUIRE(outcome);
    CHECK(outcome->status == AdvanceStatus::completed);
    CHECK(outcome->processedThrough == Tick{1000});
    CHECK(outcome->written == 1);
    REQUIRE(outcome->score.has_value());
    CHECK(outcome->score->j == 1);
    CHECK(outcome->score->c == 0);
    CHECK(outcome->score->score == 100);
    auto replay = detail::SessionAccess::replay(session);
    REQUIRE(replay);
    CHECK(replay->completed);
    CHECK(replay->receiveClosed);
    CHECK(replay->frontier == Tick{1000});
    CHECK(replay->score == 100);
    CHECK(replay->remainingPerUnit == std::vector<std::uint32_t>{0});
    CHECK(replay->settledPerUnit == std::vector<bool>{true});

    auto repeated = session.advanceStopCut(cut, slots);
    REQUIRE_FALSE(repeated);
    CHECK(repeated.error().code() == "judgement.execution.relation_invalid");
    CHECK(runtimeContextValue(repeated.error(), "reason") == "receive_closed");
    CHECK(runtimeContextValue(repeated.error(), "fieldPath") == "/stopCut");
    auto afterRepeat = detail::SessionAccess::replay(session);
    REQUIRE(afterRepeat);
    CHECK(afterRepeat->completed);
    CHECK(afterRepeat->score == 100);
    CHECK(afterRepeat->events.size() == 1);
    CHECK(afterRepeat->pending.empty());

    auto snapshot = session.snapshot();
    REQUIRE(snapshot);
    auto recovered =
        JudgementSession::recover(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{14, 1}));
    REQUIRE_FALSE(recovered);
    CHECK(recovered.error().code() == "judgement.execution.relation_invalid");
    CHECK_FALSE(session.submitCanonical({canonicalInput()}));
}

TEST_CASE("v3 Pause drain and Resume seal keep the same owner cursor") {
    auto preparedValue = prepared();
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, RunKey{16, 1}));

    // Pause drain seals exactly through the requested frontier without the ordinary W offset.
    std::vector<SettlementEvent> slots(1);
    auto drain = session.advanceToFrontier(Tick{1001}, slots);
    REQUIRE(drain);
    CHECK(drain->status == AdvanceStatus::ongoing);
    CHECK(drain->processedThrough == Tick{1001});
    CHECK(drain->written == 0);
    auto afterDrain = detail::SessionAccess::replay(session);
    REQUIRE(afterDrain);
    CHECK(afterDrain->frontier == Tick{1001});
    CHECK_FALSE(afterDrain->receiveClosed);
    CHECK(afterDrain->events.empty());

    // Receive remains open for the Resume trace; the trace is numbered by the same producer.
    REQUIRE(session.submitCanonical({canonicalInput(99, Tick{1001})}));
    auto wrongRun = session.resumeSeal(RunKey{16, 2}, Tick{1001}, slots);
    REQUIRE_FALSE(wrongRun);
    CHECK(wrongRun.error().code() == "session.mutation_rejected");
    CHECK(runtimeContextValue(wrongRun.error(), "reason") == "run_mismatch");
    CHECK(runtimeContextValue(wrongRun.error(), "fieldPath") == "/run");

    auto resumed = session.resumeSeal(RunKey{16, 1}, Tick{1001}, slots);
    REQUIRE(resumed);
    CHECK(resumed->written == 1);
    CHECK(resumed->processedThrough == Tick{1001});
    CHECK(resumed->status == AdvanceStatus::ongoing);
    REQUIRE(slots.front().tick == Tick{1001});
    CHECK(slots.front().outcome == Outcome::hit);
    auto afterResume = detail::SessionAccess::replay(session);
    REQUIRE(afterResume);
    CHECK(afterResume->frontier == Tick{1001});
    CHECK_FALSE(afterResume->receiveClosed);
    CHECK(afterResume->events.size() == 1);
    CHECK(afterResume->nextSequence.value() == 1);
}

TEST_CASE("restore replaces a prepared v3 session with the snapshot owner") {
    auto preparedValue = prepared();
    auto sourceCreated = JudgementSession::create();
    REQUIRE(sourceCreated);
    auto source = std::move(*sourceCreated);
    REQUIRE(source.configure(configuration(preparedValue)));
    REQUIRE(source.prepare(preparedValue, RunKey{15, 1}));
    REQUIRE(source.submitCanonical({canonicalInput()}));
    auto snapshot = source.snapshot();
    REQUIRE(snapshot);

    auto targetCreated = JudgementSession::create();
    REQUIRE(targetCreated);
    auto target = std::move(*targetCreated);
    REQUIRE(target.configure(configuration(preparedValue)));
    REQUIRE(target.prepare(preparedValue, RunKey{15, 1}));
    REQUIRE(target.restore(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{15, 1})));
    auto replay = detail::SessionAccess::replay(target);
    REQUIRE(replay);
    CHECK(replay->records.size() == 1);
    CHECK(replay->nextSequence.value() == 1);

    auto accepted = detail::SessionAccess::acceptedIngressThrough(target);
    REQUIRE(accepted);
    CHECK(accepted->has_value());
    CHECK(accepted->value().value() == 0);
}

TEST_CASE("v3 prepare refuses an unscored prepared run without publishing state") {
    auto unscored = prepared("prepared.unscored", false);
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(unscored)));

    auto preparedResult = session.prepare(unscored, RunKey{20, 1});
    REQUIRE_FALSE(preparedResult);
    CHECK(preparedResult.error().code() == "playback.gameplay.invalid");
    CHECK(runtimeContextValue(preparedResult.error(), "reason") == "v3_score_missing");
    CHECK_FALSE(session.hasPreparedState());
}

TEST_CASE("canonical ingress producer backfills the kernel sequence and is idempotent") {
    auto preparedValue = prepared();
    auto session = runtimeSession(preparedValue, RunKey{21, 1});

    std::vector<CanonicalInput> batch{canonicalInput(41, Tick{1000}),
                                      canonicalInput(42, Tick{1002})};
    auto first = detail::receiveCanonicalBatch(session, batch);
    REQUIRE(first);
    REQUIRE(first->size() == 2);
    CHECK(batch[0].sequence.value() == 0);
    CHECK(batch[1].sequence.value() == 1);
    CHECK((*first)[0].sequence.value() == 0);
    CHECK((*first)[1].sequence.value() == 1);

    auto before = detail::SessionAccess::replay(session);
    REQUIRE(before);
    const auto beforeState = *before;
    REQUIRE(beforeState.records.size() == 2);
    CHECK(beforeState.records[0].sequence.value() == 0);
    CHECK(beforeState.records[1].sequence.value() == 1);

    auto retransmit = batch;
    auto repeated = detail::receiveCanonicalBatch(session, retransmit);
    REQUIRE(repeated);
    CHECK(retransmit[0].sequence.value() == 0);
    CHECK(retransmit[1].sequence.value() == 1);
    CHECK((*repeated)[0].sequence.value() == 0);
    CHECK((*repeated)[1].sequence.value() == 1);
    auto afterRepeat = detail::SessionAccess::replay(session);
    REQUIRE(afterRepeat);
    CHECK(sameReplayState(beforeState, *afterRepeat));

    std::vector<CanonicalInput> single{batch[1]};
    auto singleRepeat = detail::receiveCanonicalBatch(session, single);
    REQUIRE(singleRepeat);
    CHECK(single[0].sequence.value() == 1);
    CHECK((*singleRepeat)[0].sequence.value() == 1);

    std::vector<CanonicalInput> duplicateBatch{batch[0], batch[0]};
    auto duplicate = detail::receiveCanonicalBatch(session, duplicateBatch);
    REQUIRE_FALSE(duplicate);
    CHECK(duplicate.error().code() == "judgement.input.ingress_sequence_duplicate");
    CHECK(runtimeContextValue(duplicate.error(), "reason") == "duplicate");

    std::vector<CanonicalInput> partialBatch{batch[0], canonicalInput(43, Tick{1003})};
    auto partial = detail::receiveCanonicalBatch(session, partialBatch);
    REQUIRE_FALSE(partial);
    CHECK(partial.error().code() == "judgement.input.ingress_sequence_duplicate");
    CHECK(runtimeContextValue(partial.error(), "reason") == "duplicate");
    auto afterPartial = detail::SessionAccess::replay(session);
    REQUIRE(afterPartial);
    CHECK(sameReplayState(beforeState, *afterPartial));
}

TEST_CASE("runtime scheduler admissions preserve the kernel-assigned ingress sequence") {
    auto preparedValue = prepared("prepared.session.test", true, true);
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    auto sessionConfiguration = configuration(preparedValue);
    sessionConfiguration.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
    REQUIRE(session.configure(sessionConfiguration));
    auto preparedResult = session.prepare(preparedValue, RunKey{31, 1});
    if (!preparedResult) {
        UNSCOPED_INFO(preparedResult.error().code() << ": " << preparedResult.error().message());
        for (const auto& entry : preparedResult.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(preparedResult);
    auto scheduler = ExecutionScheduler::create(session, RpaContext{31, 1, 1}, TickSpan{3}, 8);
    if (!scheduler) {
        UNSCOPED_INFO(scheduler.error().code() << ": " << scheduler.error().message());
        for (const auto& entry : scheduler.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(scheduler);

    auto input = canonicalInput(77, Tick{1000});
    input.key.sourceLocalPosition = 0;
    const ClosedCaptureBatch batch{Tick{1000}, Tick{1001}, 0, 0, 1, 1, {input}, false, 0};
    REQUIRE(scheduler->deliver(CaptureMessage{RpaContext{31, 1, 1}, 0, batch}));

    REQUIRE(scheduler->admissions().size() == 1);
    const auto& admission = scheduler->admissions().front();
    REQUIRE(admission.members.size() == 1);
    CHECK(admission.members[0].sequence.value() == 0);
    REQUIRE(admission.receipts.size() == 1);
    CHECK(admission.receipts[0].observationKey == admission.members[0].key);
}

TEST_CASE(
    "same-run v3 recovery keeps settled pending and rejected records after source destruction") {
    auto preparedValue = prepared();
    std::optional<SnapshotPayload> snapshot;
    runtime::ReplaySnapshot oracle;
    {
        auto source = runtimeSession(preparedValue, RunKey{22, 1});
        std::vector<CanonicalInput> batch{canonicalInput(51, Tick{1000}),
                                          canonicalInput(52, Tick{1002})};
        auto receipts = detail::receiveCanonicalBatch(source, batch);
        REQUIRE(receipts);
        REQUIRE(receipts->size() == 2);

        std::vector<SettlementEvent> slots(1);
        auto advanced = source.advance(Tick{1001}, RunKey{22, 1}, slots);
        REQUIRE(advanced);
        CHECK(advanced->written == 1);

        std::vector<CanonicalInput> late{canonicalInput(53, Tick{900})};
        auto rejected = detail::receiveCanonicalBatch(source, late);
        REQUIRE(rejected);
        REQUIRE(rejected->size() == 1);
        CHECK_FALSE((*rejected)[0].accepted);
        CHECK((*rejected)[0].sequence.value() == 2);

        auto captured = source.snapshot();
        REQUIRE(captured);
        snapshot = std::move(*captured);
        auto capturedReplay = detail::SessionAccess::replay(source);
        REQUIRE(capturedReplay);
        oracle = *capturedReplay;
        REQUIRE(oracle.records.size() == 3);
        REQUIRE(oracle.pending.size() == 1);
        REQUIRE(oracle.events.size() == 1);
        REQUIRE(oracle.acceptedThrough.has_value());
        CHECK(oracle.acceptedThrough->value() == 2);
        CHECK(oracle.records[2].accepted == false);
        CHECK(oracle.records[2].rejectionCode == "judgement.late.rejected");
    }

    REQUIRE(snapshot.has_value());
    CHECK(snapshot->isRuntimeV3());
    CHECK_FALSE(snapshot->hasLegacyState());
    CHECK(&snapshot->state() == &SnapshotDTO::empty());

    auto recovered = JudgementSession::recover(
        *snapshot, runtimeRecoveryInputs(preparedValue, RunKey{22, 1}, Tick{1001}));
    REQUIRE(recovered);
    auto recoveredReplay = detail::SessionAccess::replay(*recovered);
    REQUIRE(recoveredReplay);
    CHECK(sameReplayState(oracle, *recoveredReplay));
    REQUIRE(recoveredReplay->pending.size() == 1);
    CHECK(recoveredReplay->pending.front().sequence.value() == 1);
    CHECK(recoveredReplay->events.size() == 1);

    std::vector<SettlementEvent> resumedSlots(1);
    auto resumed = recovered->advance(Tick{1003}, RunKey{22, 1}, resumedSlots);
    REQUIRE(resumed);
    CHECK(resumed->written == 0);
    auto afterResume = detail::SessionAccess::replay(*recovered);
    REQUIRE(afterResume);
    CHECK(afterResume->records.size() == 3);
    CHECK(afterResume->pending.empty());
    CHECK(afterResume->events.size() == 1);
    CHECK(afterResume->nextSequence.value() == 3);
}

TEST_CASE("runtime recovery inputs reject run identity configuration and frontier mismatches") {
    auto preparedValue = prepared();
    auto source = runtimeSession(preparedValue, RunKey{23, 1});
    auto snapshot = source.snapshot();
    REQUIRE(snapshot);

    auto missing = runtimeRecoveryInputs(preparedValue, std::nullopt);
    auto missingResult = JudgementSession::recover(*snapshot, missing);
    REQUIRE_FALSE(missingResult);
    CHECK(runtimeContextValue(missingResult.error(), "reason") == "run_missing");

    auto wrongRun = runtimeRecoveryInputs(preparedValue, RunKey{23, 2});
    auto wrongRunResult = JudgementSession::recover(*snapshot, wrongRun);
    REQUIRE_FALSE(wrongRunResult);
    CHECK(runtimeContextValue(wrongRunResult.error(), "reason") == "run_mismatch");

    auto otherPrepared = prepared("prepared.other");
    auto wrongIdentity = runtimeRecoveryInputs(otherPrepared, RunKey{23, 1});
    auto wrongIdentityResult = JudgementSession::recover(*snapshot, wrongIdentity);
    REQUIRE_FALSE(wrongIdentityResult);
    CHECK(runtimeContextValue(wrongIdentityResult.error(), "reason") == "identity_mismatch");

    auto wrongConfiguration = configuration(preparedValue);
    wrongConfiguration.calibrationIdentityToken = "calibration.other";
    auto configurationResult = JudgementSession::recover(
        *snapshot, RuntimeRecoveryInputs{preparedValue, wrongConfiguration, RunKey{23, 1}});
    REQUIRE_FALSE(configurationResult);
    CHECK(runtimeContextValue(configurationResult.error(), "reason") == "configuration_mismatch");

    auto wrongFrontier = runtimeRecoveryInputs(preparedValue, RunKey{23, 1}, Tick{999});
    auto frontierResult = JudgementSession::recover(*snapshot, wrongFrontier);
    REQUIRE_FALSE(frontierResult);
    CHECK(runtimeContextValue(frontierResult.error(), "reason") == "frontier_mismatch");

    auto legacyCarrier = dummyRecoveryInputs(RunKey{23, 1});
    auto legacyResult = JudgementSession::recover(*snapshot, legacyCarrier);
    REQUIRE_FALSE(legacyResult);
    CHECK(runtimeContextValue(legacyResult.error(), "reason") ==
          "runtime_recovery_inputs_required");
}

TEST_CASE("restore rejects a different target identity or frontier without changing target state") {
    auto preparedValue = prepared();
    auto source = runtimeSession(preparedValue, RunKey{24, 1});
    std::vector<CanonicalInput> sourceBatch{canonicalInput(61, Tick{1000})};
    REQUIRE(detail::receiveCanonicalBatch(source, sourceBatch));
    std::vector<SettlementEvent> sourceSlots(1);
    REQUIRE(source.advance(Tick{1001}, RunKey{24, 1}, sourceSlots));
    auto snapshot = source.snapshot();
    REQUIRE(snapshot);

    auto wrongRunTarget = runtimeSession(preparedValue, RunKey{24, 2});
    auto wrongRunBefore = detail::SessionAccess::replay(wrongRunTarget);
    REQUIRE(wrongRunBefore);
    auto wrongRunRestore =
        wrongRunTarget.restore(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{24, 1}));
    REQUIRE_FALSE(wrongRunRestore);
    CHECK(runtimeContextValue(wrongRunRestore.error(), "reason") == "run_mismatch");
    auto wrongRunAfter = detail::SessionAccess::replay(wrongRunTarget);
    REQUIRE(wrongRunAfter);
    CHECK(sameReplayState(*wrongRunBefore, *wrongRunAfter));

    auto otherPrepared = prepared("prepared.restore.other");
    auto wrongIdentityTarget = runtimeSession(otherPrepared, RunKey{24, 1});
    auto wrongIdentityBefore = detail::SessionAccess::replay(wrongIdentityTarget);
    REQUIRE(wrongIdentityBefore);
    auto wrongIdentityRestore =
        wrongIdentityTarget.restore(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{24, 1}));
    REQUIRE_FALSE(wrongIdentityRestore);
    CHECK(runtimeContextValue(wrongIdentityRestore.error(), "reason") == "identity_mismatch");
    auto wrongIdentityAfter = detail::SessionAccess::replay(wrongIdentityTarget);
    REQUIRE(wrongIdentityAfter);
    CHECK(sameReplayState(*wrongIdentityBefore, *wrongIdentityAfter));

    auto wrongConfiguration = configuration(preparedValue);
    wrongConfiguration.calibrationIdentityToken = "calibration.restore.other";
    auto targetCreated = JudgementSession::create();
    REQUIRE(targetCreated);
    auto wrongConfigurationTarget = std::move(*targetCreated);
    REQUIRE(wrongConfigurationTarget.configure(wrongConfiguration));
    REQUIRE(wrongConfigurationTarget.prepare(preparedValue, RunKey{24, 1}));
    auto configurationBefore = detail::SessionAccess::replay(wrongConfigurationTarget);
    REQUIRE(configurationBefore);
    auto configurationRestore = wrongConfigurationTarget.restore(
        *snapshot, runtimeRecoveryInputs(preparedValue, RunKey{24, 1}));
    REQUIRE_FALSE(configurationRestore);
    CHECK(runtimeContextValue(configurationRestore.error(), "reason") == "configuration_mismatch");
    auto configurationAfter = detail::SessionAccess::replay(wrongConfigurationTarget);
    REQUIRE(configurationAfter);
    CHECK(sameReplayState(*configurationBefore, *configurationAfter));

    auto frontierTarget = runtimeSession(preparedValue, RunKey{24, 1});
    std::vector<SettlementEvent> aheadSlots(1);
    REQUIRE(frontierTarget.advance(Tick{1002}, RunKey{24, 1}, aheadSlots));
    auto frontierBefore = detail::SessionAccess::replay(frontierTarget);
    REQUIRE(frontierBefore);
    auto frontierRestore =
        frontierTarget.restore(*snapshot, runtimeRecoveryInputs(preparedValue, RunKey{24, 1}));
    REQUIRE_FALSE(frontierRestore);
    CHECK(runtimeContextValue(frontierRestore.error(), "reason") == "frontier_reversed");
    auto frontierAfter = detail::SessionAccess::replay(frontierTarget);
    REQUIRE(frontierAfter);
    CHECK(sameReplayState(*frontierBefore, *frontierAfter));

    auto emptySource = runtimeSession(preparedValue, RunKey{24, 3});
    auto emptySnapshot = emptySource.snapshot();
    REQUIRE(emptySnapshot);
    auto historyTarget = runtimeSession(preparedValue, RunKey{24, 3});
    std::vector<CanonicalInput> historyBatch{canonicalInput(62, Tick{1000})};
    REQUIRE(detail::receiveCanonicalBatch(historyTarget, historyBatch));
    auto historyBefore = detail::SessionAccess::replay(historyTarget);
    REQUIRE(historyBefore);
    auto historyRestore =
        historyTarget.restore(*emptySnapshot, runtimeRecoveryInputs(preparedValue, RunKey{24, 3}));
    REQUIRE_FALSE(historyRestore);
    CHECK(runtimeContextValue(historyRestore.error(), "reason") == "history_reversed");
    auto historyAfter = detail::SessionAccess::replay(historyTarget);
    REQUIRE(historyAfter);
    CHECK(sameReplayState(*historyBefore, *historyAfter));
}

TEST_CASE("snapshot is unavailable inside an advance transaction and has a safe empty state") {
    auto preparedValue = prepared();
    auto session = runtimeSession(preparedValue, RunKey{25, 1});
    std::vector<CanonicalInput> batch{canonicalInput(71, Tick{1000})};
    REQUIRE(detail::receiveCanonicalBatch(session, batch));

    bool callbackRan = false;
    auto injected = detail::KernelTestAccess::injectAdvance(session, 4, 1, [&] {
        callbackRan = true;
        auto middle = session.snapshot();
        REQUIRE_FALSE(middle);
        CHECK(middle.error().code() == "judgement.execution.relation_invalid");
        CHECK(runtimeContextValue(middle.error(), "reason") == "snapshot_busy");
    });
    REQUIRE(injected);

    std::vector<SettlementEvent> slots(1);
    auto advanced = session.advance(Tick{1001}, RunKey{25, 1}, slots);
    REQUIRE(advanced);
    CHECK(callbackRan);

    auto allocationInjected = detail::KernelTestAccess::injectAdvance(session, 7, 1, {});
    REQUIRE(allocationInjected);
    auto allocationFailure = session.snapshot();
    REQUIRE_FALSE(allocationFailure);
    CHECK(allocationFailure.error().code() == "judgement.execution.relation_invalid");
    CHECK(runtimeContextValue(allocationFailure.error(), "reason") == "snapshot_allocation_failed");
    REQUIRE(detail::KernelTestAccess::injectAdvance(session, 0, 1, {}));

    auto snapshot = session.snapshot();
    REQUIRE(snapshot);
    CHECK(snapshot->isRuntimeV3());
    CHECK_FALSE(snapshot->hasLegacyState());
    CHECK(&snapshot->state() == &SnapshotDTO::empty());
    auto encoded = encodeSnapshot(*snapshot);
    REQUIRE_FALSE(encoded);
    CHECK(encoded.error().code() == "codec.version_unsupported");
}

TEST_CASE("v3 kernel move preserves owner and SessionAccess rejects a foreign thread") {
    auto preparedValue = prepared();
    auto kernel = runtime::AdvanceKernel::prepare(preparedValue, RunKey{26, 1});
    REQUIRE(kernel);

    bool kernelDenied = false;
    std::string kernelReason;
    std::thread mover([&] {
        std::optional<runtime::AdvanceKernel> moved;
        moved.emplace(std::move(*kernel));
        std::vector<SettlementEvent> slots(1);
        auto result = moved->advance(Tick{1001}, RunKey{26, 1}, slots);
        if (!result) {
            kernelDenied = true;
            kernelReason = std::string{runtimeContextValue(result.error(), "reason")};
        }
    });
    mover.join();
    CHECK(kernelDenied);
    CHECK(kernelReason == "wrong_thread");

    auto session = runtimeSession(preparedValue, RunKey{26, 2});
    bool accessDenied = false;
    std::string accessReason;
    std::thread reader([&] {
        auto result = detail::SessionAccess::run(session);
        if (!result) {
            accessDenied = true;
            accessReason = std::string{runtimeContextValue(result.error(), "reason")};
        }
    });
    reader.join();
    CHECK(accessDenied);
    CHECK(accessReason == "wrong_thread");
}

TEST_CASE("legacy codec and seek surfaces reject a v3 recovery marker") {
    auto marker = dummyRecoveryInputs(RunKey{27, 1});
    kernel_fixture::KernelFixture fixture;
    auto legacySession = fixture.session();
    auto legacyArchive = legacySession.archive();
    REQUIRE(legacyArchive);
    auto tagged =
        ReplayArchive{legacyArchive->anchor(), std::make_shared<const RecoveryInputs>(marker)};
    auto encoded = encodeReplay(tagged);
    REQUIRE_FALSE(encoded);
    CHECK(encoded.error().code() == "codec.version_unsupported");
    auto identity = tagged.canonicalIdentity();
    REQUIRE_FALSE(identity);
    CHECK(identity.error().code() == "codec.version_unsupported");

    auto checkpoint = JudgementSession::checkpoint(tagged, Tick{1000});
    REQUIRE_FALSE(checkpoint);
    CHECK(checkpoint.error().code() == "codec.version_unsupported");

    auto preparedValue = prepared();
    auto session = runtimeSession(preparedValue, RunKey{27, 1});
    auto sought = session.seek(tagged, Tick{1000});
    REQUIRE_FALSE(sought);
    CHECK(sought.error().code() == "codec.version_unsupported");
    auto forked = session.forkForSeek(tagged, Tick{1000}, ReplayCut{});
    REQUIRE_FALSE(forked);
    CHECK(forked.error().code() == "codec.version_unsupported");

    std::vector<std::byte> emptyBytes;
    auto decodedSnapshot = decodeSnapshot(emptyBytes, marker);
    REQUIRE_FALSE(decodedSnapshot);
    CHECK(decodedSnapshot.error().code() == "codec.version_unsupported");
    auto decodedReplay = decodeReplay(emptyBytes, marker);
    REQUIRE_FALSE(decodedReplay);
    CHECK(decodedReplay.error().code() == "codec.version_unsupported");
}

TEST_CASE("DS-T02 current publication keeps the matching prepared JudgementSession intact after "
          "a failed B replacement",
          "[judgement][t-02][atomic][current-publication][session-link]") {
    KernelFixture fixture;
    PreparedGameplayPublication publication;
    REQUIRE(prepareResolvedInto(publication, {fixture.assembly, {}}));
    const auto* activeAfterA = publication.active();
    REQUIRE(activeAfterA != nullptr);
    const auto preparedIdentityAfterA = activeAfterA->assembled().prepared;

    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(fixture.configuration()));
    REQUIRE(session.prepare(*activeAfterA));
    REQUIRE(session.hasPreparedState());

    REQUIRE(session.submit({kernel_fixture::input(900, 1, InputAction::press)}));
    auto beforeResult = session.advance(Tick{903});
    REQUIRE(beforeResult);
    const auto& before = beforeResult->kernelView();
    REQUIRE_FALSE(before.facts.empty());
    const auto beforeIdentity = before.judgementIdentity.canonicalBytes().toHex();
    const auto beforeFacts = before.facts.materialize();
    const auto beforeSealedCursor = before.sealedFactCursor;
    const auto beforeFoldCursor = before.fold ? before.fold->factCursor : beforeSealedCursor;
    const auto beforeProcessedFrontier = before.processedFrontier;
    const auto beforeFold = before.fold;

    auto planB = fixture.assembly;
    planB.graphRevision = fixture.assembly.graphRevision + 100U;
    planB.sources.front().document.requirements.front().timing.reset();
    auto rejectedB = prepareResolvedInto(publication, {planB, {}});
    REQUIRE_FALSE(rejectedB);
    CHECK_FALSE(rejectedB.error().code().empty());
    CHECK(runtimeContextValue(rejectedB.error(), "category") == "invalid_relation");
    CHECK(publication.active() == activeAfterA);
    REQUIRE(publication.active() != nullptr);
    CHECK(publication.active()->assembled().prepared == preparedIdentityAfterA);
    CHECK(session.hasPreparedState());

    auto afterFailure = session.query();
    REQUIRE(afterFailure);
    const auto& after = afterFailure->kernelView();
    CHECK(after.judgementIdentity.canonicalBytes().toHex() == beforeIdentity);
    CHECK(after.facts.materialize() == beforeFacts);
    CHECK(after.sealedFactCursor == beforeSealedCursor);
    CHECK((after.fold ? after.fold->factCursor : after.sealedFactCursor) == beforeFoldCursor);
    CHECK(after.processedFrontier == beforeProcessedFrontier);
    REQUIRE(after.fold.has_value() == beforeFold.has_value());
    if (after.fold && beforeFold)
        CHECK(*after.fold == *beforeFold);

    REQUIRE(session.submit({kernel_fixture::input(1000, 2, InputAction::release)}));
    auto continued = session.advance(Tick{1103});
    REQUIRE(continued);
    const auto& afterContinue = continued->kernelView();
    CHECK(afterContinue.judgementIdentity.canonicalBytes().toHex() == beforeIdentity);
    CHECK(afterContinue.facts.size() > beforeFacts.size());
    CHECK(afterContinue.sealedFactCursor >= beforeSealedCursor);
    CHECK((afterContinue.fold ? afterContinue.fold->factCursor : afterContinue.sealedFactCursor) >=
          beforeFoldCursor);
}
