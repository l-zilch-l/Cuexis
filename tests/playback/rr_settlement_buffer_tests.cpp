// T-10 Playback owning settlement DTO and post-seal projection.
//
// This case covers the Playback side of the advance contract: the owning value types, the owning
// settlement buffer and dictionary, the buffer-bound advance facade, the field-for-field projection
// of the GP-02 vectors, the empty run, the pre-check rejections, the kernel/Fold fault delivery and
// the post-seal allocation window. The kernel transaction and the GP-03 pre-check matrix live in
// `cuexis_rr_advance_contract`; the real-time scheduler reply path belongs to T-14 and is not
// exercised here.
//
// This fixture binds real runtime::PreparedGameplay through GameplaySettlementAccess so each case
// controls its run key and canonical ingress. The installed consumer exercises public
// prepare/commit.

#include <cuexis/judgement/advance.hpp>
#include <cuexis/judgement/advance_kernel.hpp>
#include <cuexis/judgement/canonical_ingress.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <cuexis/judgement/phase_types.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/prepared_identity.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>

#include "advance_testing.hpp"
#include "execution_testing.hpp"
#include "playback_settlement_internal.hpp"

#if defined(CUEXIS_SETTLEMENT_BUFFER_ALLOCATION_PROBE)
#include "../support/f135_allocation_probe.hpp"
#endif

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using namespace cuexis::judgement;

using cuexis::playback::GameplayAdvanceOutcome;
using cuexis::playback::GameplayAdvanceStatus;
using cuexis::playback::GameplayNormalizedScoreResult;
using cuexis::playback::GameplayOutcome;
using cuexis::playback::GameplayPhase;
using cuexis::playback::GameplayRunKey;
using cuexis::playback::GameplaySettlementBuffer;
using cuexis::playback::GameplaySettlementDictionary;
using cuexis::playback::GameplaySettlementEvent;
using cuexis::playback::GameplayTick;
using cuexis::playback::GameplayTimingDirection;
using cuexis::playback::PlaybackSession;

namespace experimental = cuexis::playback::experimental;
namespace settlement = cuexis::playback::detail;

// A minimal legacy content used only to exercise an ordinary PlaybackSession update while
// the independent v3 settlement binding remains live.
constexpr std::string_view kSettlementSessionChart = R"json(
{
  "format":"cuexis.chart","version":1,
  "chartId":"019b0000-0000-7abc-8def-000000000401","metadata":{},
  "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
  "templates":[],"behaviors":[],
  "objects":[{"id":"019b0000-0000-7abc-8def-000000000410","parent":null,
    "components":{"cuexis.element":{"version":1}},"extensions":{}}],
  "requiredExtensions":[],"extensions":{}
}
)json";

// ---------------------------------------------------------------------------------------------
// The runtime fixtures. They build a real prepared run; no settlement value is fabricated.
// ---------------------------------------------------------------------------------------------

auto runtimePolicy() -> runtime::LatePolicyParameters {
    runtime::LatePolicyParameters policy;
    policy.finalizationWatermark = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{8});
    policy.maxQueueHop = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{4});
    policy.windowCloseThreshold = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{3});
    policy.windowOpenThreshold = runtime::MeasuredParameter<TickSpan>::measured(TickSpan{2});
    policy.policy = runtime::LateEventPolicy::queueNextTick;
    return policy;
}

auto runtimeIdentities() -> PreparedIdentityDeclarations {
    PreparedIdentityDeclarations identities;
    identities.engine.judgementSemanticRevision = "judgement.t4-k4.v1";
    identities.engine.factSemanticRevision = "fact.semantic.phase-local.v1";
    identities.engine.fixedPointTableId = "fixed-point.none.v1";
    identities.engine.coordinationPhaseOrderToken = "coordination.six-eight.t4-k4.v1";
    identities.ruleset.interfaceProjectionToken = "ruleset.one";
    identities.session.judgementConfigToken = "judgement.config.one";
    return identities;
}

auto gp02Score() -> PreparedNormalizedScore {
    PreparedNormalizedScore score;
    auto& mode = score.mode;
    mode.id = "hold";
    mode.total = 100;
    mode.mj = 90;
    mode.mc = 10;
    mode.onExhausted = ComboAction::reset;
    mode.comboRewards = {ComboRewardSegment{1, 1, 1}};
    mode.rules = {
        ScoreRuleRow{PhaseKind::head, Outcome::hit, std::nullopt, true, 2, ComboAction::increment},
        ScoreRuleRow{PhaseKind::head, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::nullopt, true, 2, ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::string{"break"}, true, 2,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::string{"break"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::body, Outcome::hit, std::string{"release"}, true, 2,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::body, Outcome::miss, std::string{"release"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::hit, std::string{"break"}, true, 6,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::string{"break"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::hit, std::string{"release"}, true, 6,
                     ComboAction::increment},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::string{"release"}, true, 1,
                     ComboAction::reset},
        ScoreRuleRow{PhaseKind::tail, Outcome::miss, std::nullopt, false, 0, ComboAction::keep},
    };
    PreparedGradeTable table;
    table.id = "main";
    // The contract's Exact band is [target-10, target+15): -50 is Early, 11 is Exact, 19 is Late.
    // The grade intervals are independent of that band and still resolve each error to a grade.
    table.exactStart = -10;
    table.exactEnd = 15;
    table.intervals = {PreparedGradeInterval{-154, 0, "break"},
                       PreparedGradeInterval{0, 20, "release"}};
    score.gradeTables = {table};
    score.units = {ScoreUnit{{0}}, ScoreUnit{{1}}, ScoreUnit{{2}}};
    score.basis = ScoreBasis{10, 6};
    return score;
}

auto gp02Requirement() -> runtime::PreparedRequirement {
    runtime::PreparedRequirement requirement;
    requirement.stableId = StableDeclarationId{"doc.alpha", 77};
    requirement.identity = RequirementIdentity{
        "chart.one", "invocation.one", "module.one", "export.one", {}, "req.hold"};
    requirement.phases = {PhaseDeclaration{PhaseKind::head, 0},
                          PhaseDeclaration{PhaseKind::body, 0},
                          PhaseDeclaration{PhaseKind::tail, 0}};
    requirement.timing.end = Tick{1040};
    requirement.timing.body = TimeInterval{Tick{900}, Tick{1000}};
    requirement.timing.successWindows = {
        runtime::SuccessWindow{Tick{850}, Tick{901}, requirement.phases[0]},
        runtime::SuccessWindow{Tick{900}, Tick{1000}, requirement.phases[1]},
        runtime::SuccessWindow{Tick{1000}, Tick{1010}, requirement.phases[2]},
        runtime::SuccessWindow{Tick{1015}, Tick{1020}, requirement.phases[2]}};
    requirement.timing.phaseTargets = {runtime::PhaseTarget{PhaseKind::head, Tick{900}},
                                       runtime::PhaseTarget{PhaseKind::body, Tick{1000}},
                                       runtime::PhaseTarget{PhaseKind::tail, Tick{1000}}};
    requirement.deadline = Tick{1040};
    requirement.atomBindings = {
        runtime::AtomBinding{"atom.press", "domain.binding.one", "keyboard", "channel.zero",
                             runtime::InputAction::press, std::nullopt, false},
        runtime::AtomBinding{"atom.release", "domain.binding.one", "keyboard", "channel.zero",
                             runtime::InputAction::release, std::nullopt, false}};
    requirement.measure = {
        runtime::CompiledMeasureComponent{
            PhaseKind::body, FactCategory::holdBody, runtime::GradePresence::declared, {}, 0},
        runtime::CompiledMeasureComponent{
            PhaseKind::tail, FactCategory::holdTail, runtime::GradePresence::declared, {}, 0}};
    return requirement;
}

auto gp02Prepared() -> runtime::PreparedGameplay {
    std::vector<runtime::PreparedRequirement> requirements = {gp02Requirement()};
    auto score = gp02Score();
    auto policy = runtimePolicy();
    auto identities = runtimeIdentities();
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    runtime::CompiledGameplayView view{
        timebase,
        policy,
        identities,
        "content.one",
        "prepared.one",
        "execution.one",
        nullptr,
        &score,
        requirements,
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto prepared = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(prepared);
    return std::move(*prepared);
}

// The same GP-02 shape with a non-empty emission path on the requirement identity: the dictionary
// must copy every step (node id and repeat index), not only the five flat identity strings.
auto pathPrepared() -> runtime::PreparedGameplay {
    std::vector<runtime::PreparedRequirement> requirements = {gp02Requirement()};
    requirements.front().identity.emissionPath = {EmissionPathStep{"node.alpha", 0},
                                                  EmissionPathStep{"node.beta", 2}};
    auto score = gp02Score();
    auto policy = runtimePolicy();
    auto identities = runtimeIdentities();
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    runtime::CompiledGameplayView view{
        timebase,
        policy,
        identities,
        "content.one",
        "prepared.path",
        "execution.one",
        nullptr,
        &score,
        requirements,
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto prepared = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(prepared);
    return std::move(*prepared);
}

// The short Hold shape: body and its only Body window are `[850, 851)`, the Tail target is 1000
// and the requirement selects no grade table, so a settled Tail Miss keeps its real error while
// both the grade and the direction stay absent.
auto shortHoldRequirement() -> runtime::PreparedRequirement {
    runtime::PreparedRequirement requirement;
    requirement.stableId = StableDeclarationId{"doc.hold", 0};
    requirement.identity = RequirementIdentity{
        "chart.hold", "invocation.hold", "module.hold", "export.hold", {}, "hold.short"};
    requirement.phases = {PhaseDeclaration{PhaseKind::head, 0},
                          PhaseDeclaration{PhaseKind::body, 1},
                          PhaseDeclaration{PhaseKind::tail, 2}};
    requirement.timing.end = Tick{1040};
    requirement.timing.successWindows = {
        runtime::SuccessWindow{Tick{850}, Tick{901}, requirement.phases[0]},
        runtime::SuccessWindow{Tick{850}, Tick{851}, requirement.phases[1]},
        runtime::SuccessWindow{Tick{1000}, Tick{1010}, requirement.phases[2]},
        runtime::SuccessWindow{Tick{1015}, Tick{1020}, requirement.phases[2]}};
    requirement.timing.body = TimeInterval{Tick{850}, Tick{851}};
    requirement.timing.phaseTargets = {runtime::PhaseTarget{PhaseKind::head, Tick{850}},
                                       runtime::PhaseTarget{PhaseKind::body, Tick{851}},
                                       runtime::PhaseTarget{PhaseKind::tail, Tick{1000}}};
    requirement.deadline = Tick{1040};
    requirement.atomBindings = {
        runtime::AtomBinding{"atom.press", "domain.binding.one", "keyboard", "channel.zero",
                             runtime::InputAction::press, std::nullopt, false},
        runtime::AtomBinding{"atom.release", "domain.binding.one", "keyboard", "channel.zero",
                             runtime::InputAction::release, std::nullopt, false}};
    return requirement;
}

auto shortHoldPrepared() -> runtime::PreparedGameplay {
    std::vector<runtime::PreparedRequirement> requirements = {shortHoldRequirement()};
    auto score = gp02Score();
    score.units.clear();
    score.basis = ScoreBasis{0, 0};
    auto policy = runtimePolicy();
    auto identities = runtimeIdentities();
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    runtime::CompiledGameplayView view{
        timebase,
        policy,
        identities,
        "content.one",
        "prepared.one",
        "execution.one",
        nullptr,
        &score,
        requirements,
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto prepared = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(prepared);
    return std::move(*prepared);
}

// A legal v3 empty run: a normalized score exists, the units are empty and the basis is zero.
auto emptyPrepared() -> runtime::PreparedGameplay {
    PreparedNormalizedScore score;
    score.mode.id = "empty";
    score.mode.total = 0;
    score.mode.mj = 0;
    score.mode.mc = 0;
    score.mode.onExhausted = ComboAction::keep;
    score.mode.comboRewards = {ComboRewardSegment{1, 1, 1}};
    score.mode.rules = {};
    score.gradeTables = {};
    score.units = {};
    score.basis = ScoreBasis{0, 0};
    auto policy = runtimePolicy();
    auto identities = runtimeIdentities();
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    runtime::CompiledGameplayView view{
        timebase,
        policy,
        identities,
        "content.empty",
        "prepared.empty",
        "execution.one",
        nullptr,
        &score,
        std::span<const runtime::PreparedRequirement>{},
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto prepared = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(prepared);
    return std::move(*prepared);
}

// A prepared run without a normalized score is what a legacy-only content yields here; the v3
// binding must refuse it instead of running an unscored session.
auto unscoredPrepared() -> runtime::PreparedGameplay {
    auto policy = runtimePolicy();
    auto identities = runtimeIdentities();
    const runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1, Tick{0}};
    runtime::CompiledGameplayView view{
        timebase,
        policy,
        identities,
        "content.legacy",
        "prepared.legacy",
        "execution.one",
        nullptr,
        nullptr,
        std::span<const runtime::PreparedRequirement>{},
        std::span<const runtime::PreparedResource>{},
        std::span<const runtime::PreparedTimerKey>{},
    };
    auto prepared = runtime::prepareCompiledGameplay(view, runtime::PrepareGameplayLimits{});
    REQUIRE(prepared);
    return std::move(*prepared);
}

auto tickRecord(std::int64_t tick, runtime::InputAction action = runtime::InputAction::press)
    -> runtime::TickRecord {
    return runtime::TickRecord{Tick{tick}, "domain.binding.one", "keyboard", "channel.zero",
                               action,     std::nullopt};
}

// ---------------------------------------------------------------------------------------------
// The seam helpers. `bindAndPrepare` is the test-only integration point of the v3 prepare path.
// ---------------------------------------------------------------------------------------------

auto bindAndPrepare(PlaybackSession& session, runtime::PreparedGameplay prepared, RunKey run)
    -> std::optional<GameplaySettlementBuffer> {
    auto attached = settlement::GameplaySettlementAccess::attach(session, std::move(prepared), run);
    if (!attached) {
        return std::nullopt;
    }
    auto buffer = experimental::prepareGameplaySettlementBuffer(session);
    if (!buffer) {
        return std::nullopt;
    }
    return std::optional<GameplaySettlementBuffer>{std::move(*buffer)};
}

auto canonicalAction(runtime::InputAction action) -> InputAction {
    switch (action) {
    case runtime::InputAction::press:
        return InputAction::press;
    case runtime::InputAction::release:
        return InputAction::release;
    case runtime::InputAction::update:
        return InputAction::update;
    }
    return InputAction::press;
}

auto canonicalBatch(std::vector<runtime::TickRecord> records) -> std::vector<CanonicalInput> {
    std::vector<CanonicalInput> batch;
    batch.reserve(records.size());
    for (const auto& record : records) {
        batch.push_back(CanonicalInput{
            CanonicalObservationKey{ObservationTick{record.observationTick}, record.domainToken,
                                    record.sourceClass, record.channelToken,
                                    canonicalAction(record.action), record.amount, std::nullopt},
            IngressSequence{},
        });
    }
    return batch;
}

auto receive(PlaybackSession& session, std::vector<runtime::TickRecord> records) -> bool {
    auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
    if (owner == nullptr) {
        return false;
    }
    const auto expectedSize = records.size();
    auto receipts = owner->submitCanonical(canonicalBatch(std::move(records)));
    return receipts.has_value() && receipts->size() == expectedSize;
}

auto injectAdvance(PlaybackSession& session, runtime::detail::AdvanceFaultPoint point,
                   std::size_t sealOrdinal = 1, std::function<void()> atSeal = {}) -> bool {
    auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
    if (owner == nullptr) {
        return false;
    }
    auto injected = cuexis::judgement::detail::KernelTestAccess::injectAdvance(
        *owner, static_cast<std::uint8_t>(point), sealOrdinal, std::move(atSeal));
    return injected.has_value();
}

auto clearAdvanceInjection(PlaybackSession& session) -> bool {
    auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
    if (owner == nullptr) {
        return false;
    }
    auto injected = cuexis::judgement::detail::KernelTestAccess::injectAdvance(
        *owner, static_cast<std::uint8_t>(runtime::detail::AdvanceFaultPoint::none), 1, {});
    return injected.has_value();
}

auto advanceBound(PlaybackSession& session, std::int64_t horizon, GameplayRunKey run,
                  GameplaySettlementBuffer& buffer)
    -> cuexis::core::Result<GameplayAdvanceOutcome> {
    return experimental::advanceGameplay(session, GameplayTick{horizon}, run, buffer);
}

auto contextValue(const cuexis::core::Error& error, std::string_view key) -> std::string {
    for (const auto& entry : error.context()) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return {};
}

// The T-14 validators are deliberately absent from this slice; the concepts pin the exact public
// surface the contract allows now, so adding one later has to be an explicit decision.
template <typename T>
concept HasRunAccessor = requires(const T& buffer) { buffer.run(); };
template <typename T>
concept HasPreparedIdentityAccessor = requires(const T& buffer) { buffer.preparedIdentity(); };
template <typename T>
concept HasCapacityAccessor = requires(const T& buffer) { buffer.capacity(); };

// ---------------------------------------------------------------------------------------------
// Expected projection values. They are written against the contract and the GP-02 vectors, not
// copied back from the run under test.
// ---------------------------------------------------------------------------------------------

struct ExpectedEvent final {
    std::int64_t tick{0};
    std::uint32_t phaseIndex{0};
    // UINT32_MAX: the phase selected no grade table, so the event carries no grade.
    std::uint32_t gradeIndex{std::numeric_limits<std::uint32_t>::max()};
    GameplayOutcome outcome{GameplayOutcome::Hit};
    GameplayPhase phase{GameplayPhase::Head};
    std::string_view grade{};
    // The real checked error when evidence exists; an absent value means no evidence at all.
    std::optional<std::int64_t> error;
    std::optional<GameplayTimingDirection> direction;
};

struct ExpectedSettlement final {
    std::uint64_t runEpoch{0};
    std::int64_t releaseTick{0};
    bool release{false};
    std::uint64_t j{0};
    std::uint64_t c{0};
    std::uint32_t score{0};
    std::uint32_t combo{0};
    std::uint32_t maxCombo{0};
    std::vector<ExpectedEvent> events;
};

// The four GP-02 vectors: release at 950, at 1011, no release, and release at 1019.
auto gp02Vectors() -> std::vector<ExpectedSettlement> {
    constexpr auto absent = std::numeric_limits<std::uint32_t>::max();
    return {
        ExpectedSettlement{
            1,
            950,
            true,
            3,
            1,
            29,
            0,
            1,
            {{900, 0, absent, GameplayOutcome::Hit, GameplayPhase::Head, {}, {}, {}},
             {950, 1, 0, GameplayOutcome::Miss, GameplayPhase::Body, "break", -50,
              GameplayTimingDirection::Early},
             {950, 2, absent, GameplayOutcome::Miss, GameplayPhase::Tail, {}, {}, {}}}},
        ExpectedSettlement{
            2,
            1011,
            true,
            5,
            3,
            50,
            0,
            2,
            {{900, 0, absent, GameplayOutcome::Hit, GameplayPhase::Head, {}, {}, {}},
             {1000, 1, absent, GameplayOutcome::Hit, GameplayPhase::Body, {}, {}, {}},
             {1011, 2, 1, GameplayOutcome::Miss, GameplayPhase::Tail, "release", 11,
              GameplayTimingDirection::Exact}}},
        ExpectedSettlement{
            3,
            0,
            false,
            4,
            3,
            41,
            0,
            2,
            {{900, 0, absent, GameplayOutcome::Hit, GameplayPhase::Head, {}, {}, {}},
             {1000, 1, absent, GameplayOutcome::Hit, GameplayPhase::Body, {}, {}, {}},
             {1020, 2, absent, GameplayOutcome::Miss, GameplayPhase::Tail, {}, {}, {}}}},
        ExpectedSettlement{
            4,
            1019,
            true,
            10,
            6,
            100,
            3,
            3,
            {{900, 0, absent, GameplayOutcome::Hit, GameplayPhase::Head, {}, {}, {}},
             {1000, 1, absent, GameplayOutcome::Hit, GameplayPhase::Body, {}, {}, {}},
             {1019, 2, 1, GameplayOutcome::Hit, GameplayPhase::Tail, "release", 19,
              GameplayTimingDirection::Late}}},
    };
}

void checkEvent(const GameplaySettlementEvent& event, const ExpectedEvent& expected,
                const GameplaySettlementDictionary& dictionary) {
    CHECK(event.tick.value == expected.tick);
    CHECK(event.phaseIndex == expected.phaseIndex);
    CHECK(event.gradeIndex == expected.gradeIndex);
    CHECK(event.outcome == expected.outcome);
    REQUIRE(event.error.has_value() == expected.error.has_value());
    if (expected.error) {
        CHECK(event.error.value() == expected.error.value());
    }
    REQUIRE(event.direction.has_value() == expected.direction.has_value());
    if (expected.direction) {
        CHECK(event.direction.value() == expected.direction.value());
    }
    // The dictionary is the only explanation of the event: the phase index resolves to the phase
    // the vector names, and a present grade index resolves to the expected grade string.
    REQUIRE(event.phaseIndex < dictionary.phases.size());
    CHECK(dictionary.phases[event.phaseIndex].phase == expected.phase);
    CHECK(dictionary.phases[event.phaseIndex].requirement.requirementLocalId == "req.hold");
    if (expected.gradeIndex != std::numeric_limits<std::uint32_t>::max()) {
        REQUIRE(expected.gradeIndex < dictionary.grades.size());
        CHECK(dictionary.grades[expected.gradeIndex] == expected.grade);
    }
}

auto sameSettlementEvent(const SettlementEvent& left, const SettlementEvent& right) -> bool {
    return left.tick == right.tick && left.phaseIndex == right.phaseIndex &&
           left.gradeIndex == right.gradeIndex && left.outcome == right.outcome &&
           left.error == right.error && left.direction == right.direction;
}

void receiveVectorInput(PlaybackSession& session, const ExpectedSettlement& expected) {
    std::vector<runtime::TickRecord> batch{tickRecord(900)};
    if (expected.release) {
        batch.push_back(tickRecord(expected.releaseTick, runtime::InputAction::release));
    }
    REQUIRE(receive(session, std::move(batch)));
}

} // namespace

TEST_CASE("rr_settlement_buffer", "[playback][judgement][rr][settlement]") {
    SECTION("the owning DTO keeps the contract shape and lifecycle") {
        // The value enumerations start at zero and stay narrow.
        STATIC_REQUIRE(static_cast<int>(GameplayAdvanceStatus::Ongoing) == 0);
        STATIC_REQUIRE(static_cast<int>(GameplayAdvanceStatus::Faulted) == 2);
        STATIC_REQUIRE(static_cast<int>(cuexis::playback::GameplayAdvanceFaultStage::Control) == 3);
        STATIC_REQUIRE(static_cast<int>(cuexis::playback::GameplayAdvanceFaultReason::Invariant) ==
                       3);
        STATIC_REQUIRE(static_cast<int>(GameplayTimingDirection::Early) == 0);
        STATIC_REQUIRE(static_cast<int>(GameplayTimingDirection::Late) == 2);
        STATIC_REQUIRE(sizeof(GameplayTimingDirection) == 1);
        STATIC_REQUIRE(sizeof(GameplayAdvanceStatus) == 1);

        //  The buffer is move-only, its moves and destructor are noexcept and the two readers are
        //  noexcept by declaration. Copying is deleted, not merely absent.
        STATIC_REQUIRE_FALSE(std::is_copy_constructible_v<GameplaySettlementBuffer>);
        STATIC_REQUIRE_FALSE(std::is_copy_assignable_v<GameplaySettlementBuffer>);
        STATIC_REQUIRE(std::is_nothrow_move_constructible_v<GameplaySettlementBuffer>);
        STATIC_REQUIRE(std::is_nothrow_move_assignable_v<GameplaySettlementBuffer>);
        STATIC_REQUIRE(std::is_nothrow_destructible_v<GameplaySettlementBuffer>);
        STATIC_REQUIRE(noexcept(std::declval<const GameplaySettlementBuffer&>().at(0)));
        STATIC_REQUIRE(noexcept(std::declval<const GameplaySettlementBuffer&>().dictionary()));

        //  The outcome and the event are fixed-size copyable values; only the dictionary owns
        //  strings and vectors.
        STATIC_REQUIRE(std::is_trivially_copyable_v<GameplaySettlementEvent>);
        STATIC_REQUIRE(std::is_nothrow_move_assignable_v<GameplayAdvanceOutcome>);
        STATIC_REQUIRE(std::is_trivially_copyable_v<GameplayNormalizedScoreResult>);
        STATIC_REQUIRE(std::is_trivially_copyable_v<GameplayRunKey>);

        GameplayRunKey run{7, 1};
        CHECK(run == GameplayRunKey{7, 1});
        CHECK(run != GameplayRunKey{8, 1});
        CHECK(GameplaySettlementEvent{}.gradeIndex == std::numeric_limits<std::uint32_t>::max());
        CHECK_FALSE(GameplaySettlementEvent{}.error.has_value());
        CHECK(GameplayAdvanceOutcome{}.status == GameplayAdvanceStatus::Ongoing);
        CHECK(GameplayAdvanceOutcome{}.fault.stage ==
              cuexis::playback::GameplayAdvanceFaultStage::None);
        CHECK_FALSE(GameplayAdvanceOutcome{}.score.has_value());

        //  The contract's minimal exported surface: the T-14 validators are deliberately absent in
        //  this slice, so a future addition is an explicit change rather than an accident.
        STATIC_REQUIRE(!HasRunAccessor<GameplaySettlementBuffer>);
        STATIC_REQUIRE(!HasPreparedIdentityAccessor<GameplaySettlementBuffer>);
        STATIC_REQUIRE(!HasCapacityAccessor<GameplaySettlementBuffer>);
    }

    SECTION("the GP-02 vectors project field for field") {
        for (const auto& expected : gp02Vectors()) {
            INFO("GP-02 vector run epoch " << expected.runEpoch);
            PlaybackSession session;
            const auto run = GameplayRunKey{9, expected.runEpoch};
            auto bufferValue =
                bindAndPrepare(session, gp02Prepared(), RunKey{9, expected.runEpoch});
            REQUIRE(bufferValue.has_value());
            auto& buffer = *bufferValue;

            REQUIRE(buffer.at(0) == std::nullopt);
            const auto& dictionary = buffer.dictionary();
            REQUIRE(dictionary.phases.size() == 3);
            CHECK(dictionary.phases[0].phase == GameplayPhase::Head);
            CHECK(dictionary.phases[1].phase == GameplayPhase::Body);
            CHECK(dictionary.phases[2].phase == GameplayPhase::Tail);
            CHECK(dictionary.phases[0].requirement.chartEntryId == "chart.one");
            CHECK(dictionary.phases[0].requirement.invocationId == "invocation.one");
            CHECK(dictionary.phases[0].requirement.moduleId == "module.one");
            CHECK(dictionary.phases[0].requirement.exportId == "export.one");
            CHECK(dictionary.phases[0].requirement.requirementLocalId == "req.hold");
            CHECK(dictionary.phases[0].requirement.emissionPath.empty());
            CHECK(dictionary.grades == std::vector<std::string>{"break", "release"});

            receiveVectorInput(session, expected);
            auto advanced = advanceBound(session, 1103, run, buffer);
            REQUIRE(advanced.has_value());
            const auto& outcome = *advanced;
            CHECK(outcome.run == run);
            CHECK(outcome.written == expected.events.size());
            CHECK(outcome.processedThrough == GameplayTick{1103});
            CHECK(outcome.status == GameplayAdvanceStatus::Completed);
            CHECK(outcome.fault.stage == cuexis::playback::GameplayAdvanceFaultStage::None);
            CHECK(outcome.fault.reason == cuexis::playback::GameplayAdvanceFaultReason::None);
            REQUIRE(outcome.score.has_value());
            CHECK(outcome.score->j == expected.j);
            CHECK(outcome.score->jMax == 10);
            CHECK(outcome.score->c == expected.c);
            CHECK(outcome.score->cMax == 6);
            CHECK(outcome.score->mj == 90);
            CHECK(outcome.score->mc == 10);
            CHECK(outcome.score->score == expected.score);
            CHECK(outcome.score->combo == expected.combo);
            CHECK(outcome.score->maxCombo == expected.maxCombo);

            for (std::size_t index = 0; index < expected.events.size(); ++index) {
                INFO("event " << index);
                auto event = buffer.at(index);
                REQUIRE(event.has_value());
                checkEvent(*event, expected.events[index], dictionary);
            }
            CHECK(buffer.at(expected.events.size()) == std::nullopt);

            //  A repeated completed call writes no new slot and delivers no second score, while
            //  the already-obtained values stay valid.
            const auto ownedEvent = buffer.at(0);
            auto again = advanceBound(session, 1103, run, buffer);
            REQUIRE(again.has_value());
            CHECK(again->status == GameplayAdvanceStatus::Completed);
            CHECK(again->written == 0);
            CHECK_FALSE(again->score.has_value());
            CHECK(again->processedThrough == GameplayTick{1103});
            CHECK(buffer.at(0) == std::nullopt);
            REQUIRE(ownedEvent.has_value());
            CHECK(ownedEvent->tick.value == 900);
        }
    }

    SECTION("the canonical producer and public entry share one kernel cursor") {
        PlaybackSession session;
        const auto run = GameplayRunKey{30, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{30, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
        REQUIRE(owner != nullptr);
        const auto* const ownerAddress = owner;
        auto ownerRun = cuexis::judgement::detail::SessionAccess::run(*owner);
        REQUIRE(ownerRun.has_value());
        CHECK(*ownerRun == RunKey{30, 1});
        const auto& bufferState = settlement::GameplaySettlementAccess::stateForTest(buffer);
        CHECK(bufferState.run == GameplayRunKey{30, 1});
        auto ownerIdentity = cuexis::judgement::detail::SessionAccess::preparedIdentity(*owner);
        REQUIRE(ownerIdentity.has_value());
        CHECK(bufferState.preparedIdentity == *ownerIdentity);
        auto ownerCapacity = cuexis::judgement::detail::SessionAccess::settlementCapacity(*owner);
        REQUIRE(ownerCapacity.has_value());
        CHECK(bufferState.capacity == *ownerCapacity);

        auto firstBatch = canonicalBatch({tickRecord(900)});
        auto firstReceipts = cuexis::judgement::detail::receiveCanonicalBatch(*owner, firstBatch);
        REQUIRE(firstReceipts.has_value());
        REQUIRE(firstReceipts->size() == 1);
        CHECK(firstBatch.front().sequence.value() == 0);
        CHECK(firstReceipts->front().sequence.value() == 0);

        auto secondBatch = canonicalBatch({tickRecord(1000)});
        auto secondReceipts = cuexis::judgement::detail::receiveCanonicalBatch(*owner, secondBatch);
        REQUIRE(secondReceipts.has_value());
        REQUIRE(secondReceipts->size() == 1);
        CHECK(secondBatch.front().sequence.value() == 1);
        CHECK(secondReceipts->front().sequence.value() == 1);

        auto afterProducer = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(afterProducer.has_value());
        REQUIRE(afterProducer->records.size() == 2);
        CHECK(afterProducer->records[0].sequence.value() == 0);
        CHECK(afterProducer->records[1].sequence.value() == 1);
        CHECK(afterProducer->nextSequence.value() == 2);
        REQUIRE(afterProducer->acceptedThrough.has_value());
        CHECK(afterProducer->acceptedThrough->value() == 1);

        // The public session entry delegates to the same producer. It must not start a second
        // cursor or replace the owner that the Playback binding already validated.
        auto publicReceipts = owner->submitCanonical(canonicalBatch({tickRecord(1100)}));
        REQUIRE(publicReceipts.has_value());
        REQUIRE(publicReceipts->size() == 1);
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) == ownerAddress);

        auto afterPublic = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(afterPublic.has_value());
        REQUIRE(afterPublic->records.size() == 3);
        CHECK(afterPublic->records[2].sequence.value() == 2);
        CHECK(afterPublic->nextSequence.value() == 3);
        REQUIRE(afterPublic->acceptedThrough.has_value());
        CHECK(afterPublic->acceptedThrough->value() == 2);
        auto next = cuexis::judgement::detail::SessionAccess::nextSequence(*owner);
        REQUIRE(next.has_value());
        CHECK(*next == afterPublic->nextSequence);
    }

    SECTION("a source replay read is non-consuming and the same owner continues through Stop") {
        PlaybackSession session;
        const auto run = GameplayRunKey{31, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{31, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
        REQUIRE(owner != nullptr);
        const auto* const ownerAddress = owner;

        auto firstBatch = canonicalBatch({tickRecord(900)});
        auto firstReceipts = cuexis::judgement::detail::receiveCanonicalBatch(*owner, firstBatch);
        REQUIRE(firstReceipts.has_value());
        REQUIRE(firstReceipts->size() == 1);
        CHECK(firstBatch.front().sequence.value() == 0);
        CHECK(firstReceipts->front().sequence.value() == 0);
        auto firstAdvance = advanceBound(session, 900, run, buffer);
        REQUIRE(firstAdvance.has_value());
        CHECK(firstAdvance->status == GameplayAdvanceStatus::Ongoing);
        CHECK(firstAdvance->written == 1);

        // A source replay is a read, not a cursor allocation. The next batch after this read must
        // receive sequence 1 rather than restarting at zero.
        auto source = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(source.has_value());
        REQUIRE(source->records.size() == 1);
        CHECK(source->records.front().sequence.value() == 0);
        REQUIRE(source->acceptedThrough.has_value());
        CHECK(source->acceptedThrough->value() == 0);
        CHECK(source->nextSequence.value() == 1);
        CHECK_FALSE(source->receiveClosed);
        REQUIRE(source->events.size() == 1);

        auto publicReceipts = owner->submitCanonical(
            canonicalBatch({tickRecord(1011, runtime::InputAction::release)}));
        REQUIRE(publicReceipts.has_value());
        REQUIRE(publicReceipts->size() == 1);
        auto afterPublicReceipt = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(afterPublicReceipt.has_value());
        REQUIRE(afterPublicReceipt->records.size() == 2);
        CHECK(afterPublicReceipt->records[1].sequence.value() == 1);
        CHECK(afterPublicReceipt->nextSequence.value() == 2);
        REQUIRE(afterPublicReceipt->acceptedThrough.has_value());

        auto secondAdvance = advanceBound(session, 1003, run, buffer);
        REQUIRE(secondAdvance.has_value());
        CHECK(secondAdvance->status == GameplayAdvanceStatus::Ongoing);
        CHECK(secondAdvance->written == 1);
        auto beforeStop = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(beforeStop.has_value());
        REQUIRE(beforeStop->events.size() == 2);
        CHECK(beforeStop->frontier == Tick{1003});
        CHECK_FALSE(beforeStop->receiveClosed);
        CHECK_FALSE(beforeStop->completed);
        auto accepted = cuexis::judgement::detail::SessionAccess::acceptedIngressThrough(*owner);
        REQUIRE(accepted.has_value());
        REQUIRE(accepted->has_value());
        CHECK(accepted->value() == *afterPublicReceipt->acceptedThrough);

        auto& bufferState = settlement::GameplaySettlementAccess::stateForTest(buffer);
        auto stop = owner->advanceStopCut(runtime::StopCut{RunKey{31, 1}, *accepted, Tick{1103}},
                                          std::span<SettlementEvent>{bufferState.slots});
        REQUIRE(stop.has_value());
        CHECK(stop->status == AdvanceStatus::completed);
        CHECK(stop->written == 1);
        REQUIRE(stop->score.has_value());
        CHECK(stop->score->score == 50);
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) == ownerAddress);

        const auto projected = settlement::GameplaySettlementAccess::project(buffer, *stop);
        CHECK(projected.status == GameplayAdvanceStatus::Completed);
        CHECK(projected.written == 1);
        auto stopEvent = buffer.at(0);
        REQUIRE(stopEvent.has_value());
        CHECK(stopEvent->tick.value == 1011);
        CHECK(stopEvent->phaseIndex == 2);
        CHECK(stopEvent->outcome == GameplayOutcome::Miss);
        CHECK(stopEvent->gradeIndex == 1);
        CHECK(buffer.at(1) == std::nullopt);

        auto afterStop = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(afterStop.has_value());
        REQUIRE(afterStop->events.size() == beforeStop->events.size() + stop->written);
        CHECK(std::equal(beforeStop->events.begin(), beforeStop->events.end(),
                         afterStop->events.begin()));
        REQUIRE(afterStop->records.size() == 2);
        CHECK(afterStop->records[1].sequence.value() == 1);
        CHECK(afterStop->nextSequence.value() == 2);
        REQUIRE(afterStop->acceptedThrough.has_value());
        CHECK(afterStop->acceptedThrough == *accepted);
        CHECK(afterStop->receiveClosed);
        CHECK(afterStop->completed);

        // Stop closes the same cursor. A later batch is refused without consuming a sequence or
        // appending a replay record, and the projection already delivered by Stop stays intact.
        auto stoppedRecords = afterStop->records.size();
        auto stoppedSequence = afterStop->nextSequence;
        auto late = owner->submitCanonical(canonicalBatch({tickRecord(1050)}));
        REQUIRE_FALSE(late.has_value());
        auto afterRejected = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(afterRejected.has_value());
        CHECK(afterRejected->records.size() == stoppedRecords);
        CHECK(afterRejected->nextSequence == stoppedSequence);
        CHECK(afterRejected->receiveClosed);
        CHECK(buffer.at(0).has_value());
        CHECK(buffer.at(1) == std::nullopt);
    }

    SECTION("the empty run completes at zero with an empty dictionary") {
        PlaybackSession session;
        const auto run = GameplayRunKey{5, 1};
        auto bufferValue = bindAndPrepare(session, emptyPrepared(), RunKey{5, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;

        CHECK(buffer.dictionary().phases.empty());
        CHECK(buffer.at(0) == std::nullopt);

        auto first = advanceBound(session, 0, run, buffer);
        REQUIRE(first.has_value());
        CHECK(first->written == 0);
        CHECK(first->status == GameplayAdvanceStatus::Completed);
        CHECK(first->processedThrough == GameplayTick{0});
        REQUIRE(first->score.has_value());
        CHECK(first->score->j == 0);
        CHECK(first->score->jMax == 0);
        CHECK(first->score->c == 0);
        CHECK(first->score->cMax == 0);
        CHECK(first->score->score == 0);
        CHECK(first->score->combo == 0);
        CHECK(first->score->maxCombo == 0);

        auto second = advanceBound(session, 0, run, buffer);
        REQUIRE(second.has_value());
        CHECK(second->status == GameplayAdvanceStatus::Completed);
        CHECK(second->written == 0);
        CHECK_FALSE(second->score.has_value());
    }

    SECTION("a phase with no selected table keeps its error and leaves grade and direction empty") {
        PlaybackSession session;
        const auto run = GameplayRunKey{6, 1};
        auto bufferValue = bindAndPrepare(session, shortHoldPrepared(), RunKey{6, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;

        //  press@850 -> advance(854) -> a late release observation 849 routes to dispatch 852.
        REQUIRE(receive(session, {tickRecord(850)}));
        auto first = advanceBound(session, 854, run, buffer);
        REQUIRE(first.has_value());
        CHECK(first->written == 2);

        REQUIRE(receive(session, {tickRecord(849, runtime::InputAction::release)}));
        auto second = advanceBound(session, 854, run, buffer);
        REQUIRE(second.has_value());
        REQUIRE(second->written == 1);
        auto event = buffer.at(0);
        REQUIRE(event.has_value());
        CHECK(event->tick.value == 852);
        CHECK(event->phaseIndex == 2);
        CHECK(event->outcome == GameplayOutcome::Miss);
        REQUIRE(event->error.has_value());
        CHECK(event->error.value() == -151);
        //  Contract: a phase with no selected table keeps the real error while the direction and
        //  the grade stay absent. This is the no-table case, not a direction case; the GP-02
        //  vectors carry the Early/Exact/Late projection.
        CHECK(event->gradeIndex == std::numeric_limits<std::uint32_t>::max());
        CHECK_FALSE(event->direction.has_value());
        CHECK(buffer.dictionary().phases[2].phase == GameplayPhase::Tail);
    }

    SECTION("a moved-from buffer reads as empty while the moved-to buffer keeps its values") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors().front());
        auto advanced = advanceBound(session, 1103, run, buffer);
        REQUIRE(advanced.has_value());
        REQUIRE(advanced->written == 3);

        auto moved = std::move(buffer);
        CHECK(moved.at(0).has_value());
        CHECK(moved.dictionary().phases.size() == 3);
        //  The moved-from buffer exposes nothing and reports an empty dictionary.
        CHECK(buffer.at(0) == std::nullopt);
        CHECK(buffer.dictionary().phases.empty());
        CHECK(buffer.dictionary().grades.empty());
        //  The facade refuses it as an empty buffer without touching the live run.
        auto rejected = advanceBound(session, 1103, run, buffer);
        REQUIRE_FALSE(rejected.has_value());
        CHECK(rejected.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(rejected.error(), "reason") == "empty_buffer");
        auto stillLive = advanceBound(session, 1103, run, moved);
        REQUIRE(stillLive.has_value());
        CHECK(stillLive->written == 0);
    }

    SECTION("the binding pre-checks refuse a wrong capacity or prepared identity") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors().front());
        auto first = advanceBound(session, 1103, run, buffer);
        REQUIRE(first.has_value());
        REQUIRE(first->written == 3);
        const auto ownedBefore = buffer.at(0);
        REQUIRE(ownedBefore.has_value());

        auto& state = settlement::GameplaySettlementAccess::stateForTest(buffer);
        const auto capacityBefore = state.capacity;
        state.capacity = capacityBefore + 1;
        auto wrongCapacity = advanceBound(session, 1103, run, buffer);
        REQUIRE_FALSE(wrongCapacity.has_value());
        CHECK(wrongCapacity.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(wrongCapacity.error(), "reason") == "capacity");
        CHECK(contextValue(wrongCapacity.error(), "fieldPath") == "/buffer");
        auto afterCapacity = buffer.at(0);
        REQUIRE(afterCapacity.has_value());
        CHECK(afterCapacity->tick.value == ownedBefore->tick.value);
        state.capacity = capacityBefore;

        const auto identityBefore = state.preparedIdentity;
        state.preparedIdentity = "prepared.other";
        auto wrongIdentity = advanceBound(session, 1103, run, buffer);
        REQUIRE_FALSE(wrongIdentity.has_value());
        CHECK(wrongIdentity.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(wrongIdentity.error(), "reason") == "prepared_identity");
        CHECK(contextValue(wrongIdentity.error(), "fieldPath") == "/buffer");
        state.preparedIdentity = identityBefore;

        //  Restoring the binding makes the same buffer usable again: the pre-checks do not damage
        //  it.
        auto recovered = advanceBound(session, 1103, run, buffer);
        REQUIRE(recovered.has_value());
        CHECK(recovered->written == 0);
        CHECK(recovered->status == GameplayAdvanceStatus::Completed);
    }

    SECTION("the dictionary copies a non-empty emission path field for field") {
        PlaybackSession session;
        auto bufferValue = bindAndPrepare(session, pathPrepared(), RunKey{8, 1});
        REQUIRE(bufferValue.has_value());
        const auto& dictionary = bufferValue->dictionary();
        REQUIRE(dictionary.phases.size() == 3);
        const auto& identity = dictionary.phases[1].requirement;
        REQUIRE(identity.emissionPath.size() == 2);
        CHECK(identity.emissionPath[0].nodeId == "node.alpha");
        CHECK(identity.emissionPath[0].repeatIndex == 0);
        CHECK(identity.emissionPath[1].nodeId == "node.beta");
        CHECK(identity.emissionPath[1].repeatIndex == 2);
        //  Every phase instance of the requirement carries the same canonical path.
        CHECK(dictionary.phases[0].requirement.emissionPath == identity.emissionPath);
        CHECK(dictionary.phases[2].requirement.emissionPath == identity.emissionPath);
        CHECK(dictionary.phases[2].requirement.requirementLocalId == "req.hold");
    }

    SECTION("the pre-checks refuse a foreign run, a foreign session and an empty buffer") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors().front());
        auto first = advanceBound(session, 1103, run, buffer);
        REQUIRE(first.has_value());
        REQUIRE(first->written == 3);
        const auto ownedBefore = buffer.at(0);
        REQUIRE(ownedBefore.has_value());

        //  A wrong run is reported at `/run` before the kernel is touched; the buffer keeps the
        //  prefix of the last successful call.
        auto wrongRun = advanceBound(session, 1103, GameplayRunKey{9, 2}, buffer);
        REQUIRE_FALSE(wrongRun.has_value());
        CHECK(wrongRun.error().code() == "session.mutation_rejected");
        CHECK(contextValue(wrongRun.error(), "reason") == "run_mismatch");
        CHECK(contextValue(wrongRun.error(), "fieldPath") == "/run");
        auto afterWrongRun = buffer.at(0);
        REQUIRE(afterWrongRun.has_value());
        CHECK(afterWrongRun->tick.value == ownedBefore->tick.value);

        //  A backwards horizon is refused by the kernel's own pre-check; the sealed prefix stays.
        auto reversed = advanceBound(session, 1000, run, buffer);
        REQUIRE_FALSE(reversed.has_value());
        CHECK(reversed.error().code() == "judgement.timebase.time_reversal");
        CHECK(contextValue(reversed.error(), "fieldPath") == "/horizon");
        auto afterReversed = buffer.at(0);
        REQUIRE(afterReversed.has_value());
        CHECK(afterReversed->tick.value == ownedBefore->tick.value);

        //  A buffer minted by another session is refused without running the kernel.
        PlaybackSession other;
        auto otherBufferValue = bindAndPrepare(other, gp02Prepared(), RunKey{9, 1});
        REQUIRE(otherBufferValue.has_value());
        auto& otherBuffer = *otherBufferValue;
        // No input reached this Hold. Its deadline is 1040 and the close threshold is 3.
        auto beforeDeadlineSeal = advanceBound(other, 1042, run, otherBuffer);
        REQUIRE(beforeDeadlineSeal.has_value());
        CHECK(beforeDeadlineSeal->written == 0);
        CHECK(beforeDeadlineSeal->status == GameplayAdvanceStatus::Ongoing);
        auto deadlineSeal = advanceBound(other, 1043, run, otherBuffer);
        REQUIRE(deadlineSeal.has_value());
        constexpr std::array phases{GameplayPhase::Head, GameplayPhase::Body, GameplayPhase::Tail};
        REQUIRE(deadlineSeal->written == phases.size());
        CHECK(deadlineSeal->status == GameplayAdvanceStatus::Completed);
        const auto checkDeadlineMisses = [&](const GameplaySettlementBuffer& sealed) {
            for (std::uint32_t i = 0; i < phases.size(); ++i) {
                const auto event = sealed.at(i);
                REQUIRE(event.has_value());
                const ExpectedEvent expected{1040,
                                             i,
                                             std::numeric_limits<std::uint32_t>::max(),
                                             GameplayOutcome::Miss,
                                             phases[i],
                                             {},
                                             {},
                                             {}};
                checkEvent(*event, expected, sealed.dictionary());
            }
            CHECK_FALSE(sealed.at(phases.size()).has_value());
        };
        checkDeadlineMisses(otherBuffer);
        //  The foreign *buffer* (minted by `session`) addressed from `other` is a session mismatch.
        auto foreignBuffer = advanceBound(other, 1103, run, buffer);
        REQUIRE_FALSE(foreignBuffer.has_value());
        CHECK(foreignBuffer.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(foreignBuffer.error(), "reason") == "session_binding");
        CHECK(contextValue(foreignBuffer.error(), "fieldPath") == "/buffer");

        //  A moved-from buffer carries no state and is refused as an empty buffer.
        auto moved = std::move(otherBuffer);
        auto emptyBuffer = advanceBound(other, 1103, run, otherBuffer);
        REQUIRE_FALSE(emptyBuffer.has_value());
        CHECK(emptyBuffer.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(emptyBuffer.error(), "reason") == "empty_buffer");
        CHECK_FALSE(otherBuffer.at(0).has_value());
        checkDeadlineMisses(moved);

        //  A session without a bound v3 run refuses both entries at `/session/state`.
        PlaybackSession unbound;
        auto unprepared = advanceBound(unbound, 0, GameplayRunKey{1, 1}, moved);
        REQUIRE_FALSE(unprepared.has_value());
        CHECK(unprepared.error().code() == "session.mutation_rejected");
        CHECK(contextValue(unprepared.error(), "reason") == "not_prepared");
        CHECK(contextValue(unprepared.error(), "fieldPath") == "/session/state");
        auto unpreparedBuffer = experimental::prepareGameplaySettlementBuffer(unbound);
        REQUIRE_FALSE(unpreparedBuffer.has_value());
        CHECK(unpreparedBuffer.error().code() == "session.mutation_rejected");
        CHECK(contextValue(unpreparedBuffer.error(), "fieldPath") == "/session/state");
    }

    SECTION("the v3 binding refuses a prepared run without a normalized score") {
        PlaybackSession session;
        auto attached =
            settlement::GameplaySettlementAccess::attach(session, unscoredPrepared(), RunKey{4, 1});
        REQUIRE_FALSE(attached.has_value());
        CHECK(attached.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(attached.error(), "reason") == "v3_score_missing");
        CHECK(contextValue(attached.error(), "fieldPath") == "/score");
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) == nullptr);
        //  A second attach after a successful one is refused instead of silently rebinding.
        PlaybackSession bound;
        REQUIRE(settlement::GameplaySettlementAccess::attach(bound, gp02Prepared(), RunKey{4, 2})
                    .has_value());
        auto again =
            settlement::GameplaySettlementAccess::attach(bound, gp02Prepared(), RunKey{4, 3});
        REQUIRE_FALSE(again.has_value());
        CHECK(again.error().code() == "playback.gameplay.invalid");
    }

    SECTION("a wrong thread is refused before the run is touched") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;

        std::string code;
        std::string path;
        std::thread worker{[&] {
            auto rejected = advanceBound(session, 1103, run, buffer);
            if (!rejected) {
                code = std::string{rejected.error().code()};
                path = contextValue(rejected.error(), "fieldPath");
            }
        }};
        worker.join();
        CHECK(code == "session.mutation_rejected");
        CHECK(path == "/session/owner");
        auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
        REQUIRE(owner != nullptr);
        auto replay = cuexis::judgement::detail::SessionAccess::replay(*owner);
        REQUIRE(replay.has_value());
        CHECK_FALSE(replay->frontier.has_value());
        CHECK(buffer.at(0) == std::nullopt);
    }

    SECTION("the shared validator refuses reentry before the kernel transaction") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        bool nestedCalled = false;
        bool nestedRejected = false;
        std::string nestedReason;
        REQUIRE(injectAdvance(session, runtime::detail::AdvanceFaultPoint::reentrantSeal, 1, [&] {
            nestedCalled = true;
            auto nested = advanceBound(session, 1103, run, buffer);
            nestedRejected = !nested.has_value();
            if (!nested) {
                nestedReason = contextValue(nested.error(), "reason");
            }
        }));

        receiveVectorInput(session, gp02Vectors().front());
        auto outer = advanceBound(session, 1103, run, buffer);
        REQUIRE(clearAdvanceInjection(session));

        CHECK(nestedCalled);
        CHECK(nestedRejected);
        CHECK(nestedReason == "reentrant");
        REQUIRE(outer.has_value());
        CHECK(outer->status == GameplayAdvanceStatus::Completed);
        CHECK(outer->written == 3);
    }

    SECTION("a kernel or Fold fault arrives as an Ok outcome without a score") {
        //  A kernel fault before the second settlement-bearing seal keeps the sealed prefix.
        {
            PlaybackSession session;
            const auto run = GameplayRunKey{25, 1};
            auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{25, 1});
            REQUIRE(bufferValue.has_value());
            auto& buffer = *bufferValue;
            REQUIRE(receive(session, {tickRecord(900)}));
            REQUIRE(injectAdvance(session, runtime::detail::AdvanceFaultPoint::beforeSeal, 2));
            auto faulted = advanceBound(session, 1103, run, buffer);
            REQUIRE(faulted.has_value());
            CHECK(faulted->status == GameplayAdvanceStatus::Faulted);
            CHECK(faulted->fault.stage == cuexis::playback::GameplayAdvanceFaultStage::Kernel);
            CHECK(faulted->fault.reason == cuexis::playback::GameplayAdvanceFaultReason::Invariant);
            CHECK(faulted->written == 1);
            CHECK(faulted->processedThrough == GameplayTick{900});
            CHECK_FALSE(faulted->score.has_value());
            auto sealed = buffer.at(0);
            REQUIRE(sealed.has_value());
            CHECK(sealed->tick.value == 900);
            CHECK(sealed->outcome == GameplayOutcome::Hit);
            CHECK(buffer.at(1) == std::nullopt);
            CHECK(buffer.dictionary().phases.size() == 3);

            //  A frozen run refuses every later call and every new buffer.
            auto later = advanceBound(session, 1103, run, buffer);
            REQUIRE_FALSE(later.has_value());
            CHECK(later.error().code() == "session.mutation_rejected");
            CHECK(contextValue(later.error(), "reason") == "faulted");
            CHECK(contextValue(later.error(), "fieldPath") == "/session/state");
            auto laterBuffer = experimental::prepareGameplaySettlementBuffer(session);
            REQUIRE_FALSE(laterBuffer.has_value());
            CHECK(laterBuffer.error().code() == "session.mutation_rejected");
        }

        //  A Fold fault after the second seal delivers the two sealed slots and no score.
        {
            PlaybackSession session;
            const auto run = GameplayRunKey{25, 2};
            auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{25, 2});
            REQUIRE(bufferValue.has_value());
            auto& buffer = *bufferValue;
            REQUIRE(receive(session, {tickRecord(900)}));
            REQUIRE(injectAdvance(session, runtime::detail::AdvanceFaultPoint::afterSealFold, 2));
            auto faulted = advanceBound(session, 1103, run, buffer);
            REQUIRE(faulted.has_value());
            CHECK(faulted->status == GameplayAdvanceStatus::Faulted);
            CHECK(faulted->fault.stage == cuexis::playback::GameplayAdvanceFaultStage::Fold);
            CHECK(faulted->written == 2);
            CHECK(faulted->processedThrough == GameplayTick{1000});
            CHECK_FALSE(faulted->score.has_value());
            auto first = buffer.at(0);
            auto second = buffer.at(1);
            REQUIRE(first.has_value());
            REQUIRE(second.has_value());
            CHECK(first->tick.value == 900);
            CHECK(second->tick.value == 1000);
            CHECK(buffer.at(2) == std::nullopt);
        }

        //  A pre-seal allocation failure is a resource fault with no sealed slot at all.
        {
            PlaybackSession session;
            const auto run = GameplayRunKey{25, 3};
            auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{25, 3});
            REQUIRE(bufferValue.has_value());
            auto& buffer = *bufferValue;
            REQUIRE(receive(session, {tickRecord(900)}));
            REQUIRE(
                injectAdvance(session, runtime::detail::AdvanceFaultPoint::allocationBeforeSeal));
            auto faulted = advanceBound(session, 1103, run, buffer);
            REQUIRE(faulted.has_value());
            CHECK(faulted->status == GameplayAdvanceStatus::Faulted);
            CHECK(faulted->fault.stage == cuexis::playback::GameplayAdvanceFaultStage::Kernel);
            CHECK(faulted->fault.reason == cuexis::playback::GameplayAdvanceFaultReason::Resource);
            CHECK(faulted->written == 0);
            CHECK_FALSE(faulted->processedThrough.has_value());
            CHECK_FALSE(faulted->score.has_value());
            CHECK(buffer.at(0) == std::nullopt);
        }
    }

    SECTION("a retained buffer keeps its values after the content is unloaded") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors()[1]);
        auto advanced = advanceBound(session, 1103, run, buffer);
        REQUIRE(advanced.has_value());
        REQUIRE(advanced->written == 3);

        //  The host takes the dictionary and the events by value before the unload.
        const GameplaySettlementDictionary ownedDictionary = buffer.dictionary();
        const auto ownedEvents = std::vector<std::optional<GameplaySettlementEvent>>{
            buffer.at(0), buffer.at(1), buffer.at(2)};
        const auto ownedScore = advanced->score;
        REQUIRE(ownedDictionary.phases.size() == 3);
        REQUIRE(ownedEvents[2].has_value());

        REQUIRE(session.unload());

        //  Content unload clears the binding but not the caller's buffer or copies.
        CHECK(buffer.at(0).has_value());
        CHECK(buffer.dictionary().phases.size() == 3);
        CHECK(ownedEvents[2]->tick.value == 1011);
        CHECK(ownedDictionary.grades == std::vector<std::string>{"break", "release"});
        REQUIRE(ownedScore.has_value());
        CHECK(ownedScore->score == 50);

        auto afterUnload = advanceBound(session, 1103, run, buffer);
        REQUIRE_FALSE(afterUnload.has_value());
        CHECK(afterUnload.error().code() == "session.mutation_rejected");
        CHECK(contextValue(afterUnload.error(), "fieldPath") == "/session/state");
        auto noBuffer = experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE_FALSE(noBuffer.has_value());
        CHECK(noBuffer.error().code() == "session.mutation_rejected");
    }

    SECTION("an ordinary session update keeps the current binding usable") {
        PlaybackSession session;
        REQUIRE(session.loadChart(kSettlementSessionChart).has_value());
        const auto run = GameplayRunKey{9, 1};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors().front());
        auto first = advanceBound(session, 1103, run, buffer);
        REQUIRE(first.has_value());

        //  `PlaybackSession::update` advances the ordinary session generation. It is not a
        //  content/run rebind and must not invalidate this buffer.
        const auto bindingGeneration =
            settlement::GameplaySettlementAccess::stateForTest(buffer).bindingGeneration;
        REQUIRE(
            session
                .update(
                    {.chartTimeMs = 250.0, .simulationDeltaTimeMs = 0.0, .timeDiscontinuityId = 1})
                .has_value());
        auto afterUpdate = advanceBound(session, 1103, run, buffer);
        REQUIRE(afterUpdate.has_value());
        CHECK(afterUpdate->status == GameplayAdvanceStatus::Completed);
        CHECK(afterUpdate->written == 0);
        CHECK(settlement::GameplaySettlementAccess::stateForTest(buffer).bindingGeneration ==
              bindingGeneration);
    }

    SECTION("an unload and equal rebind rejects a buffer from the prior binding") {
        PlaybackSession session;
        const auto run = GameplayRunKey{9, 1};
        auto firstBufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(firstBufferValue.has_value());
        auto& first = *firstBufferValue;
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) != nullptr);
        auto siblingBufferValue = experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE(siblingBufferValue.has_value());
        auto& sibling = *siblingBufferValue;
        CHECK(settlement::GameplaySettlementAccess::stateForTest(sibling).bindingGeneration ==
              settlement::GameplaySettlementAccess::stateForTest(first).bindingGeneration);
        receiveVectorInput(session, gp02Vectors()[1]);
        auto firstAdvance = advanceBound(session, 1103, run, first);
        REQUIRE(firstAdvance.has_value());
        REQUIRE(firstAdvance->written == 3);
        auto siblingAdvance = advanceBound(session, 1103, run, sibling);
        REQUIRE(siblingAdvance.has_value());
        CHECK(siblingAdvance->status == GameplayAdvanceStatus::Completed);
        CHECK(siblingAdvance->written == 0);
        const auto firstEvent0 = first.at(0);
        const auto firstEvent1 = first.at(1);
        const auto firstEvent2 = first.at(2);
        REQUIRE(firstEvent0.has_value());
        REQUIRE(firstEvent1.has_value());
        REQUIRE(firstEvent2.has_value());
        const auto firstWritten = settlement::GameplaySettlementAccess::stateForTest(first).written;
        const auto firstGeneration =
            settlement::GameplaySettlementAccess::stateForTest(first).bindingGeneration;
        const auto firstSlots = settlement::GameplaySettlementAccess::stateForTest(first).slots;

        REQUIRE(session.unload());
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) == nullptr);
        auto secondBufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 1});
        REQUIRE(secondBufferValue.has_value());
        auto& second = *secondBufferValue;
        CHECK(settlement::GameplaySettlementAccess::sessionForTest(session) != nullptr);
        auto& firstState = settlement::GameplaySettlementAccess::stateForTest(first);
        auto& secondState = settlement::GameplaySettlementAccess::stateForTest(second);
        //  The motivating case: the old and new bindings expose the same session token, run,
        //  prepared identity and capacity. Only the bind generation distinguishes them.
        CHECK(firstState.sessionToken == secondState.sessionToken);
        CHECK(firstState.run == secondState.run);
        CHECK(firstState.preparedIdentity == secondState.preparedIdentity);
        CHECK(firstState.capacity == secondState.capacity);
        CHECK(firstState.bindingGeneration != secondState.bindingGeneration);

        auto* reboundOwner = settlement::GameplaySettlementAccess::sessionForTest(session);
        REQUIRE(reboundOwner != nullptr);
        auto replayBefore = cuexis::judgement::detail::SessionAccess::replay(*reboundOwner);
        REQUIRE(replayBefore.has_value());
        const auto frontierBefore = replayBefore->frontier;
        const auto sequenceBefore = replayBefore->nextSequence;
        const auto acceptedBefore = replayBefore->acceptedThrough;
        const auto secondSlotsBefore = secondState.slots;
        const auto secondGenerationBefore = secondState.bindingGeneration;
        auto stale = advanceBound(session, 1103, run, first);
        REQUIRE_FALSE(stale.has_value());
        CHECK(stale.error().code() == "playback.gameplay.invalid");
        CHECK(contextValue(stale.error(), "reason") == "binding_generation");
        CHECK(contextValue(stale.error(), "fieldPath") == "/buffer");
        CHECK(firstState.written == firstWritten);
        auto replayAfter = cuexis::judgement::detail::SessionAccess::replay(*reboundOwner);
        REQUIRE(replayAfter.has_value());
        CHECK(replayAfter->frontier == frontierBefore);
        CHECK(first.at(0)->tick.value == firstEvent0->tick.value);
        CHECK(first.at(1)->tick.value == firstEvent1->tick.value);
        CHECK(first.at(2)->tick.value == firstEvent2->tick.value);
        CHECK(firstState.bindingGeneration == firstGeneration);
        CHECK(firstState.slots.size() == firstSlots.size());
        CHECK(std::equal(firstSlots.begin(), firstSlots.end(), firstState.slots.begin(),
                         sameSettlementEvent));
        CHECK(replayAfter->nextSequence == sequenceBefore);
        CHECK(replayAfter->acceptedThrough == acceptedBefore);
        CHECK(replayAfter->state == replayBefore->state);
        CHECK(replayAfter->fault.stage == replayBefore->fault.stage);
        CHECK(replayAfter->fault.reason == replayBefore->fault.reason);
        CHECK(replayAfter->completed == replayBefore->completed);
        CHECK(secondState.written == 0);
        CHECK(secondState.bindingGeneration == secondGenerationBefore);
        CHECK(secondState.slots.size() == secondSlotsBefore.size());
        CHECK(std::equal(secondSlotsBefore.begin(), secondSlotsBefore.end(),
                         secondState.slots.begin(), sameSettlementEvent));

        //  The new binding remains usable after the stale preflight is rejected.
        receiveVectorInput(session, gp02Vectors()[1]);
        auto fresh = advanceBound(session, 1103, run, second);
        REQUIRE(fresh.has_value());
        CHECK(fresh->written == 3);
        CHECK(fresh->status == GameplayAdvanceStatus::Completed);
    }

    SECTION("the two advanceGameplay overloads never resolve to one another") {
        using Legacy = decltype(experimental::advanceGameplay(
            std::declval<PlaybackSession&>(), std::declval<GameplayTick>(),
            std::declval<cuexis::playback::GameplayPresentationTick>(),
            std::declval<const cuexis::playback::RuntimeFrame&>()));
        STATIC_REQUIRE(std::is_same_v<Legacy, cuexis::core::Result<void>>);
        using Bound = decltype(experimental::advanceGameplay(
            std::declval<PlaybackSession&>(), std::declval<GameplayTick>(),
            std::declval<GameplayRunKey>(), std::declval<GameplaySettlementBuffer&>()));
        STATIC_REQUIRE(std::is_same_v<Bound, cuexis::core::Result<GameplayAdvanceOutcome>>);
    }

#if defined(CUEXIS_SETTLEMENT_BUFFER_ALLOCATION_PROBE)
    SECTION("the post-seal projection allocates nothing and does not throw") {
        //  Control: the probe replacement is actually installed in this executable. A deliberate
        //  allocation inside a counting scope must be counted, so the zero count below is
        //  evidence and not a silently missing replacement.
        {
            f135_probe::CountScope control;
            const std::string allocation(64, 'x');
            (void)allocation;
        }
        CHECK(f135_probe::attemptCount() > 0);

        PlaybackSession session;
        const auto run = GameplayRunKey{9, 2};
        auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{9, 2});
        REQUIRE(bufferValue.has_value());
        auto& buffer = *bufferValue;
        receiveVectorInput(session, gp02Vectors()[1]);
        //  The kernel transaction is outside the window: it allocates its draft and its Fold.
        auto advanced = advanceBound(session, 1103, run, buffer);
        REQUIRE(advanced.has_value());
        REQUIRE(advanced->written == 3);

        //  The measured window covers exactly the projection plus every buffer read; the input
        //  value is a fixed-size copy of the contract outcome, so no allocation can hide in the
        //  setup. `CountScope` must not observe a single allocation attempt.
        cuexis::judgement::AdvanceOutcome input;
        input.run = cuexis::judgement::RunKey{9, 2};
        input.written = 2;
        input.processedThrough = cuexis::judgement::Tick{950};
        input.status = cuexis::judgement::AdvanceStatus::faulted;
        input.fault = cuexis::judgement::FaultCode{cuexis::judgement::AdvanceFaultStage::kernel,
                                                   cuexis::judgement::AdvanceFaultReason::resource};
        std::size_t observed = 0;
        bool eventsMatch = true;
        GameplayAdvanceOutcome projected;
        std::size_t dictionaryPhases = 0;
        std::size_t dictionaryGrades = 0;
        {
            f135_probe::CountScope counting;
            projected = settlement::GameplaySettlementAccess::project(buffer, input);
            for (std::size_t index = 0; index < 4; ++index) {
                const auto event = buffer.at(index);
                if (!event) {
                    continue;
                }
                ++observed;
                eventsMatch = eventsMatch && event->tick.value == (index == 0 ? 900 : 1000) &&
                              event->outcome == GameplayOutcome::Hit;
            }
            const auto& dictionary = buffer.dictionary();
            dictionaryPhases = dictionary.phases.size();
            dictionaryGrades = dictionary.grades.size();
        }
        CHECK(f135_probe::attemptCount() == 0);
        CHECK(f135_probe::successCount() == 0);
        CHECK(observed == 2);
        CHECK(eventsMatch);
        CHECK(dictionaryPhases == 3);
        CHECK(dictionaryGrades == 2);
        CHECK(projected.run == run);
        CHECK(projected.written == 2);
        CHECK(projected.processedThrough == GameplayTick{950});
        CHECK(projected.status == GameplayAdvanceStatus::Faulted);
        CHECK(projected.fault.stage == cuexis::playback::GameplayAdvanceFaultStage::Kernel);
        CHECK(projected.fault.reason == cuexis::playback::GameplayAdvanceFaultReason::Resource);
        CHECK_FALSE(projected.score.has_value());
        CHECK(buffer.at(2) == std::nullopt);

        //  The same projection under a sustained out-of-memory state still completes: it neither
        //  allocates nor throws, so the sealed prefix stays deliverable.
        GameplayAdvanceOutcome underFailure;
        bool readsWorked = false;
        {
            f135_probe::FailScope failing;
            underFailure = settlement::GameplaySettlementAccess::project(buffer, input);
            readsWorked = buffer.at(0).has_value() && buffer.dictionary().phases.size() == 3;
        }
        CHECK(readsWorked);
        CHECK(underFailure.status == GameplayAdvanceStatus::Faulted);
        CHECK(underFailure.written == 2);
        CHECK(underFailure.processedThrough == GameplayTick{950});
        CHECK_FALSE(underFailure.score.has_value());
    }
#endif
}

//  T-14 S4-3 first-batch facade coverage. The fixture above binds the real runtime prepared run;
//  these cases drive only the public Stop/advance settlement entries, never the private seam.
TEST_CASE("rr_s4_3_stop_facade", "[playback][judgement][rr][settlement][s4-3]") {
    PlaybackSession session;
    const auto run = GameplayRunKey{33, 1};
    auto bufferValue = bindAndPrepare(session, gp02Prepared(), RunKey{33, 1});
    REQUIRE(bufferValue.has_value());
    auto& buffer = *bufferValue;
    auto* owner = settlement::GameplaySettlementAccess::sessionForTest(session);
    REQUIRE(owner != nullptr);

    //  A session without a bound v3 run cannot answer the Stop pre-check.
    PlaybackSession unprepared;
    auto missing = experimental::queryGameplayStopCut(unprepared);
    REQUIRE_FALSE(missing.has_value());
    CHECK(contextValue(missing.error(), "reason") == "not_prepared");

    //  The query reads the kernel cursor; a cut naming another run is refused before any seal.
    auto fresh = experimental::queryGameplayStopCut(session);
    REQUIRE(fresh.has_value());
    CHECK(fresh->run == run);
    CHECK_FALSE(fresh->acceptedThrough.has_value());
    auto wrongRun = experimental::advanceGameplayStopCut(
        session,
        cuexis::playback::GameplayStopCut{GameplayRunKey{33, 2}, std::nullopt, GameplayTick{1050}},
        buffer);
    REQUIRE_FALSE(wrongRun.has_value());
    CHECK(contextValue(wrongRun.error(), "reason") == "run_mismatch");

    //  A moved-from buffer is refused instead of starting a second settlement path.
    PlaybackSession movedSession;
    auto movedValue = bindAndPrepare(movedSession, gp02Prepared(), RunKey{34, 1});
    REQUIRE(movedValue.has_value());
    auto movedBuffer = std::move(*movedValue);
    (void)movedBuffer;
    auto empty = experimental::advanceGameplayStopCut(
        movedSession,
        cuexis::playback::GameplayStopCut{GameplayRunKey{34, 1}, std::nullopt, GameplayTick{1050}},
        *movedValue);
    REQUIRE_FALSE(empty.has_value());
    CHECK(contextValue(empty.error(), "reason") == "empty_buffer");

    //  Real ingress plus an ordinary advance gives the Stop query its true accepted cursor.
    auto batch = canonicalBatch({tickRecord(900)});
    auto receipts = cuexis::judgement::detail::receiveCanonicalBatch(*owner, batch);
    REQUIRE(receipts.has_value());
    auto advanced = advanceBound(session, 900, run, buffer);
    REQUIRE(advanced.has_value());
    auto query = experimental::queryGameplayStopCut(session);
    REQUIRE(query.has_value());
    CHECK(query->run == run);
    REQUIRE(query->acceptedThrough.has_value());
    CHECK(*query->acceptedThrough == 0);

    //  The public cut projects the same sealed prefix as the ordinary advance owner.
    auto stopped = experimental::advanceGameplayStopCut(
        session,
        cuexis::playback::GameplayStopCut{query->run, query->acceptedThrough, GameplayTick{1050}},
        buffer);
    REQUIRE(stopped.has_value());
    CHECK(stopped->status == GameplayAdvanceStatus::Completed);
    //  Press@900 opened the hold; Stop@1050 finalizes the body/tail phases it still owns, so the
    //  sealed prefix written by this call carries two facts while the earlier advance kept one.
    CHECK(stopped->written == 2);
    CHECK(stopped->processedThrough == GameplayTick{1050});
    CHECK(stopped->score.has_value());
    REQUIRE(buffer.at(0).has_value());
    REQUIRE(buffer.at(1).has_value());
    CHECK_FALSE(buffer.at(2).has_value());
}

TEST_CASE("rr_s4_3_advance_settlement_skeleton", "[playback][judgement][rr][settlement][s4-3]") {
    //  TODO(T-14): this case must run through a real realtime scheduler fixture
    //  (`beginRealtimeGameplay` + retained capacity) once the T-13/T-10 control entry exists:
    //  an immediate executed request returns a GameplaySealedSettlement, a Waiting request leaves
    //  `settlement` empty, and a wrong run/capacity/empty buffer is refused before any slot write.
    //  The type shape is frozen now so the skeleton cannot drift from the facade.
    static_assert(std::is_move_constructible_v<GameplaySettlementBuffer>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplaySealedSettlement>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplayAdvanceSettlementReply>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplayCaptureSettlementReply>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplayPauseSettlementReply>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplayResumeSettlementReply>);
    static_assert(std::is_move_constructible_v<cuexis::playback::GameplayStepSettlement>);
    SUCCEED("skeleton: realtime scheduler settlement fixture pending");
}
