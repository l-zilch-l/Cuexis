#include <catch2/catch_test_macros.hpp>

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/canonical_ingress.hpp>
#include <cuexis/judgement/judgement_session.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/runtime_recovery.hpp>

#include "execution_kernel_test_fixture.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace cuexis::judgement;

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

auto identityDeclarations() -> PreparedIdentityDeclarations {
    PreparedIdentityDeclarations value;
    value.engine.judgementSemanticRevision = "oracle.test.judgement.v1";
    value.engine.factSemanticRevision = "oracle.test.fact.v1";
    value.engine.fixedPointTableId = "oracle.test.fixed.v1";
    value.engine.coordinationPhaseOrderToken = "oracle.test.order.v1";
    value.ruleset.interfaceProjectionToken = "oracle.test.ruleset.v1";
    value.session.judgementConfigToken = "oracle.test.config.v1";
    return value;
}

auto normalizedScore() -> PreparedNormalizedScore {
    PreparedNormalizedScore value;
    value.mode.id = "oracle.test.mode";
    value.mode.total = 100;
    value.mode.mj = 100;
    value.mode.mc = 0;
    value.mode.onExhausted = ComboAction::keep;
    value.mode.comboRewards.push_back(ComboRewardSegment{1, 0, 0});
    value.mode.rules.push_back(
        ScoreRuleRow{PhaseKind::tap, Outcome::hit, std::nullopt, true, 1, ComboAction::increment});
    value.mode.rules.push_back(
        ScoreRuleRow{PhaseKind::tap, Outcome::miss, std::nullopt, false, 0, ComboAction::keep});
    value.units.push_back(ScoreUnit{{0}});
    value.basis = ScoreBasis{1, 0};
    return value;
}

auto requirement() -> runtime::PreparedRequirement {
    runtime::PreparedRequirement value;
    value.stableId = StableDeclarationId{"oracle.test", 0};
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

auto independentPrepared(std::string_view identity = "prepared.oracle.test")
    -> runtime::PreparedGameplay {
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    auto policy = runtimePolicy();
    auto declarations = identityDeclarations();
    auto score = normalizedScore();
    auto requirements = std::vector<runtime::PreparedRequirement>{requirement()};
    const runtime::CompiledGameplayView view{
        timebase,
        policy,
        declarations,
        "content.oracle.test",
        identity,
        "execution.oracle.test",
        nullptr,
        &score,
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
                                         "calibration.oracle.test",
                                         "",
                                         "",
                                         "",
                                         std::nullopt};
}

auto canonicalInput(std::uint64_t sequence, Tick tick) -> CanonicalInput {
    return CanonicalInput{
        CanonicalObservationKey{ObservationTick{tick}, "domain.test", "keyboard", "channel.test",
                                InputAction::press, std::nullopt, std::nullopt},
        IngressSequence{sequence},
    };
}

auto makeSession(runtime::PreparedGameplay preparedValue, RunKey run) -> JudgementSession {
    auto created = JudgementSession::create();
    REQUIRE(created);
    auto session = std::move(*created);
    REQUIRE(session.configure(configuration(preparedValue)));
    REQUIRE(session.prepare(preparedValue, run));
    return session;
}

auto sameFullReplay(const runtime::ReplaySnapshot& left, const runtime::ReplaySnapshot& right)
    -> bool {
    return left.records == right.records && left.pending == right.pending &&
           left.events == right.events && left.frontier == right.frontier && left.j == right.j &&
           left.c == right.c && left.score == right.score && left.run == right.run &&
           left.state == right.state && left.fault.stage == right.fault.stage &&
           left.fault.reason == right.fault.reason &&
           left.acceptedThrough == right.acceptedThrough &&
           left.nextSequence == right.nextSequence && left.receiveClosed == right.receiveClosed &&
           left.completed == right.completed && left.combo == right.combo &&
           left.maxCombo == right.maxCombo && left.factCursor == right.factCursor &&
           left.remainingPerUnit == right.remainingPerUnit &&
           left.settledPerUnit == right.settledPerUnit;
}

} // namespace

TEST_CASE(
    "runtime recovery preserves the complete replay oracle after prepared and source scope exit") {
    constexpr RunKey run{71, 3};
    std::optional<SnapshotPayload> snapshot;
    runtime::ReplaySnapshot oracle;

    {
        auto originalPrepared = independentPrepared();
        auto source = makeSession(std::move(originalPrepared), run);
        std::vector<CanonicalInput> batch{canonicalInput(0, Tick{1000}),
                                          canonicalInput(1, Tick{1002})};
        auto receipts = detail::receiveCanonicalBatch(source, batch);
        REQUIRE(receipts);
        REQUIRE(receipts->size() == 2);

        std::vector<SettlementEvent> slots(1);
        auto advanced = source.advance(Tick{1001}, run, slots);
        REQUIRE(advanced);
        CHECK(advanced->status == AdvanceStatus::ongoing);

        std::vector<CanonicalInput> late{canonicalInput(2, Tick{900})};
        auto rejected = detail::receiveCanonicalBatch(source, late);
        REQUIRE(rejected);
        REQUIRE(rejected->size() == 1);
        CHECK_FALSE((*rejected)[0].accepted);

        auto captured = source.snapshot();
        REQUIRE(captured);
        snapshot = std::move(*captured);
        auto capturedReplay = detail::SessionAccess::replay(source);
        REQUIRE(capturedReplay);
        oracle = *capturedReplay;

        REQUIRE(oracle.records.size() == 3);
        REQUIRE(oracle.pending.size() == 1);
        REQUIRE(oracle.events.size() == 1);
        REQUIRE(oracle.factCursor == oracle.events.size());
        REQUIRE(oracle.remainingPerUnit.size() == 1);
        REQUIRE(oracle.settledPerUnit.size() == 1);
        CHECK(oracle.run == run);
        CHECK(oracle.state == runtime::AdvanceSessionState::prepared);
        CHECK(oracle.fault.stage == AdvanceFaultStage::none);
        CHECK(oracle.fault.reason == AdvanceFaultReason::none);
        CHECK(oracle.j == 1);
        CHECK(oracle.c == 0);
        CHECK(oracle.score == 100);
        CHECK(oracle.combo == 1);
        CHECK(oracle.maxCombo == 1);
        CHECK(oracle.remainingPerUnit == std::vector<std::uint32_t>{0});
        CHECK(oracle.settledPerUnit == std::vector<bool>{true});
        CHECK_FALSE(oracle.receiveClosed);
        CHECK_FALSE(oracle.completed);
    }

    auto replacementPrepared = independentPrepared();
    auto replacementConfiguration = configuration(replacementPrepared);
    auto recovered = JudgementSession::recover(
        *snapshot,
        RuntimeRecoveryInputs{replacementPrepared, replacementConfiguration, run, oracle.frontier});
    REQUIRE(recovered);
    auto recoveredReplay = detail::SessionAccess::replay(*recovered);
    REQUIRE(recoveredReplay);

    CHECK(sameFullReplay(oracle, *recoveredReplay));
    CHECK(recoveredReplay->records == oracle.records);
    CHECK(recoveredReplay->pending == oracle.pending);
    CHECK(recoveredReplay->events == oracle.events);
    CHECK(recoveredReplay->frontier == oracle.frontier);
    CHECK(recoveredReplay->j == oracle.j);
    CHECK(recoveredReplay->c == oracle.c);
    CHECK(recoveredReplay->score == oracle.score);
    CHECK(recoveredReplay->run == oracle.run);
    CHECK(recoveredReplay->state == oracle.state);
    CHECK(recoveredReplay->fault.stage == oracle.fault.stage);
    CHECK(recoveredReplay->fault.reason == oracle.fault.reason);
    CHECK(recoveredReplay->acceptedThrough == oracle.acceptedThrough);
    CHECK(recoveredReplay->nextSequence == oracle.nextSequence);
    CHECK(recoveredReplay->receiveClosed == oracle.receiveClosed);
    CHECK(recoveredReplay->completed == oracle.completed);
    CHECK(recoveredReplay->combo == oracle.combo);
    CHECK(recoveredReplay->maxCombo == oracle.maxCombo);
    CHECK(recoveredReplay->factCursor == oracle.factCursor);
    CHECK(recoveredReplay->remainingPerUnit == oracle.remainingPerUnit);
    CHECK(recoveredReplay->settledPerUnit == oracle.settledPerUnit);
}

TEST_CASE("runtime replay retains a production fault classification") {
    constexpr RunKey run{73, 5};
    auto preparedValue = independentPrepared("prepared.fault.test");
    auto session = makeSession(std::move(preparedValue), run);
    std::vector<CanonicalInput> batch{canonicalInput(0, Tick{1000})};
    REQUIRE(detail::receiveCanonicalBatch(session, batch));

    REQUIRE(detail::KernelTestAccess::injectAdvance(session, 5, 1, {}));
    std::vector<SettlementEvent> slots(1);
    auto faulted = session.advance(Tick{1001}, run, slots);
    REQUIRE(faulted);
    CHECK(faulted->status == AdvanceStatus::faulted);
    CHECK(faulted->fault.stage == AdvanceFaultStage::kernel);
    CHECK(faulted->fault.reason == AdvanceFaultReason::resource);
    CHECK_FALSE(faulted->score.has_value());

    auto replay = detail::SessionAccess::replay(session);
    REQUIRE(replay);
    CHECK(replay->state == runtime::AdvanceSessionState::faulted);
    CHECK(replay->fault.stage == AdvanceFaultStage::kernel);
    CHECK(replay->fault.reason == AdvanceFaultReason::resource);
    CHECK(replay->events.empty());
    CHECK(replay->frontier == std::nullopt);

    auto snapshot = session.snapshot();
    REQUIRE_FALSE(snapshot);
    CHECK(snapshot.error().code() == "judgement.execution.relation_invalid");
}
TEST_CASE("an early StopCut returns completed status and normalized score") {
    constexpr RunKey run{72, 4};
    auto preparedValue = independentPrepared("prepared.stop.test");
    auto session = makeSession(std::move(preparedValue), run);
    std::vector<CanonicalInput> batch{canonicalInput(0, Tick{1000}), canonicalInput(1, Tick{1002})};
    auto receipts = detail::receiveCanonicalBatch(session, batch);
    REQUIRE(receipts);
    REQUIRE(receipts->size() == 2);

    auto accepted = detail::SessionAccess::acceptedIngressThrough(session);
    REQUIRE(accepted);
    REQUIRE(accepted->has_value());
    CHECK((*accepted)->value() == 1);

    auto capacity = detail::SessionAccess::settlementCapacity(session);
    REQUIRE(capacity);
    std::vector<SettlementEvent> slots(*capacity);
    auto stopped = session.advanceStopCut(runtime::StopCut{run, *accepted, Tick{1000}}, slots);
    REQUIRE(stopped);
    CHECK(stopped->run == run);
    CHECK(stopped->status == AdvanceStatus::completed);
    CHECK(stopped->score.has_value());
    CHECK(stopped->score->j == 1);
    CHECK(stopped->score->c == 0);
    CHECK(stopped->score->score == 100);
    CHECK(stopped->score->combo == 1);
    CHECK(stopped->score->maxCombo == 1);
    CHECK(stopped->written == 1);
    CHECK(stopped->processedThrough == Tick{1000});

    auto replay = detail::SessionAccess::replay(session);
    REQUIRE(replay);
    CHECK(replay->j == 1);
    CHECK(replay->c == 0);
    CHECK(replay->score == 100);
    CHECK(replay->combo == 1);
    CHECK(replay->maxCombo == 1);
    CHECK(replay->frontier == Tick{1000});
    CHECK(replay->remainingPerUnit == std::vector<std::uint32_t>{0});
    CHECK(replay->settledPerUnit == std::vector<bool>{true});
    CHECK(replay->events.size() == 1);
    CHECK(replay->pending.size() == 1);
    CHECK(replay->receiveClosed);
    CHECK(replay->completed);
}