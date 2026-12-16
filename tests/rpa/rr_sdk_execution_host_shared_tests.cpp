// RR-4 shared Player evidence: the execution-host access bridge must resolve to the same
// experimental Playback shared library the real Player loads. The cases exercise every entry of
// detail::ExecutionHostAccess against a real loaded session; the accompanying CTest driver checks
// both binaries' import sets and the exported internal symbols.

#include "execution_fixture.hpp"
#include "rpa_b4_fixture.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include <cuexis/playback/execution_host_access.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <utility>

using namespace cuexis;

TEST_CASE("rr_sdk_execution_host_shared_linkage", "[rpa][sdk][shared]") {
    using playback::detail::ExecutionHostAccess;

    playback::PlaybackSession session;
    auto source = playback::PlaybackSource::fromFilesystemProject(
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project");
    REQUIRE(source);
    REQUIRE(session.load(std::move(*source), playback::PlaybackMode::ChartClock));

    // Real owner state comes from the loaded production session; no proof token exists yet.
    const auto owner = ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(owner);
    CHECK(owner->sessionScope != 0);
    CHECK_FALSE(owner->fence.has_value());
    CHECK_FALSE(owner->acceptedControl.has_value());

    // Every other entry has to link against the shared library and keep the member's rejection or
    // value semantics; fabricating a fence or a proof must never authenticate one.
    CHECK_FALSE(
        ExecutionHostAccess::enterExecutionFence(session, playback::PresentationCandidateInput{}));
    CHECK_FALSE(ExecutionHostAccess::enterExecutionFence(session, playback::ControlReceipt{}));
    CHECK_FALSE(ExecutionHostAccess::commitExecutionCandidate(session, playback::PreparedPlayback{},
                                                              playback::ExecutionFence{},
                                                              playback::ControlReceipt{}));
    CHECK_FALSE(ExecutionHostAccess::releaseExecutionFence(session, playback::ExecutionFence{},
                                                           playback::ControlReceipt{}));
    CHECK_FALSE(ExecutionHostAccess::executionFence(session));
    CHECK_FALSE(ExecutionHostAccess::completeExecutionClose(session, playback::ExecutionFence{},
                                                            playback::ControlReceipt{}));
    CHECK_FALSE(
        ExecutionHostAccess::validateExecutionControlBinding(session, playback::StepRequest{}));
    CHECK_FALSE(ExecutionHostAccess::validateExecutionControlProof(session, playback::StepRequest{},
                                                                   playback::ControlReceipt{}));
    CHECK_FALSE(
        ExecutionHostAccess::validateExecutionFrameContext(session, playback::HostContext{}));
    CHECK_FALSE(ExecutionHostAccess::acceptExecutionControl(session, playback::ControlRequest{}));
    CHECK_FALSE(ExecutionHostAccess::retireExecutionStep(session, playback::StepRequest{},
                                                         playback::ControlReceipt{}));
    CHECK_FALSE(ExecutionHostAccess::pauseExecutionStep(session, playback::StepRequest{}, 0));
    CHECK_FALSE(ExecutionHostAccess::resumeExecutionStep(
        session, playback::StepRequest{}, playback::GameplayReconciliation{},
        playback::GameplayExecutionContext{}, playback::ClockObservation{}, 0, nullptr));
    CHECK_FALSE(ExecutionHostAccess::seekExecutionStep(
        session, playback::StepRequest{}, playback::ControlReceipt{}, playback::GameplayReplay{},
        playback::GameplayTick{0}, playback::GameplayReplayCut{}, {},
        playback::GameplayPresentationTick{0}, playback::RuntimeFrame{},
        playback::SchedulingProfile{}, playback::ClockMappingConfiguration{}, "rr.sdk.shared"));
    // The two table-named entries that the installed owner/step probes also consume.
    const auto effects = ExecutionHostAccess::executionStepEffects(session);
    CHECK_FALSE(effects);
    auto identityContext = playback::GameplayExecutionContext{};
    std::optional<std::uint64_t> lastAcceptedId;
    std::optional<std::uint64_t> reclaimedThrough;
    const auto retention = ExecutionHostAccess::executionAdvanceRetention(
        session, identityContext, lastAcceptedId, reclaimedThrough);
    CHECK_FALSE(retention);

    // Owner rejection is observable through the same shared-library entry.
    bool ownerRejected{};
    std::thread worker{[&] { ownerRejected = !ExecutionHostAccess::executionOwnerState(session); }};
    worker.join();
    CHECK(ownerRejected);
}

TEST_CASE("rr_sdk_execution_host_shared_owner_fence_proof", "[rpa][sdk][shared]") {
    using playback::detail::ExecutionHostAccess;
    using playback::detail::HostCoordinationAccess;

    playback::PlaybackSession fenceSession;
    auto prepared = preparedProject(fenceSession);
    presentation_renderer::TestPresentationRenderer renderer;
    auto candidate = HostCoordinationAccess::materialize(prepared, renderer.capabilities(), {},
                                                         renderer.identity().instance,
                                                         renderer.identity().generation, 1);
    REQUIRE(candidate);

    auto fence = ExecutionHostAccess::enterExecutionFence(fenceSession, *candidate);
    REQUIRE(fence);
    CHECK(fence->scope() != 0);
    CHECK(fence->generation() != 0);
    const auto activeFence = ExecutionHostAccess::executionFence(fenceSession);
    REQUIRE(activeFence);
    CHECK(*activeFence == *fence);

    // A fabricated input or a different owner cannot acquire the active fence.
    playback::PlaybackSession foreign;
    const auto foreignFence = ExecutionHostAccess::enterExecutionFence(foreign, *candidate);
    CHECK_FALSE(foreignFence);
    if (!foreignFence) {
        CHECK(foreignFence.error().code() == "host.rpa.context_stale");
    }
    CHECK_FALSE(ExecutionHostAccess::enterExecutionFence(fenceSession, *candidate));
    REQUIRE(renderer.close());

    test_support::SessionTestContent content;
    playback::PlaybackSession proofSession;
    content.load(proofSession);
    const auto owner = ExecutionHostAccess::executionOwnerState(proofSession);
    REQUIRE(owner);

    auto request = control(playback::ControlKind::close);
    request.context.sessionScope = owner->sessionScope;
    request.operationId = 1;
    request.commandOrdinal = 0;
    request.participants = {false, true, false, false};
    request.target = {};
    request.target.context = request.context;
    request.target.participantGenerations[1] = owner->generation;

    const auto decision = ExecutionHostAccess::acceptExecutionControl(proofSession, request);
    REQUIRE(decision);
    playback::ControlReceipt proof;
    proof.request = request;
    proof.decisionOrdinal = *decision;
    playback::StepRequest retirement{
        {owner->sessionScope, 1, playback::Participant::software, playback::StepPhase::retire, 0},
        request.target};
    REQUIRE(ExecutionHostAccess::validateExecutionControlProof(proofSession, retirement, proof));

    auto staleProof = proof;
    ++staleProof.decisionOrdinal;
    const auto stale =
        ExecutionHostAccess::validateExecutionControlProof(proofSession, retirement, staleProof);
    REQUIRE_FALSE(stale);
    CHECK(stale.error().code() == "host.rpa.context_stale");
}

TEST_CASE("rr_sdk_execution_host_shared_advance_retention", "[rpa][sdk][shared]") {
    using playback::detail::ExecutionHostAccess;

    test_support::SessionTestContent fixture;
    const playback::ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    test_support::rpa(fixture, mapping);

    playback::PlaybackSession session;
    fixture.load(session);
    const auto owner = ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(owner);

    const playback::GameplayExecutionContext execution{owner->sessionScope, 1, 1};
    REQUIRE(cuexis::playback::experimental::beginRealtimeGameplay(
        session, playback::SchedulingProfile{1000, 100, 64, "", true}, mapping, execution,
        "rr.sdk.shared.retention"));

    const auto readRetention = [&] {
        playback::GameplayExecutionContext context{};
        std::optional<std::uint64_t> lastAcceptedId;
        std::optional<std::uint64_t> reclaimedThrough;
        REQUIRE(ExecutionHostAccess::executionAdvanceRetention(session, context, lastAcceptedId,
                                                               reclaimedThrough));
        CHECK(context == execution);
        return std::pair{lastAcceptedId, reclaimedThrough};
    };

    const auto empty = readRetention();
    CHECK_FALSE(empty.first);
    CHECK_FALSE(empty.second);

    const playback::ClockObservation clock{"rr.sdk.shared.retention",
                                           1,
                                           1,
                                           0,
                                           1000,
                                           0,
                                           playback::ClockFramePosition{20, 1000000},
                                           playback::ClockFramePosition{20, 1000000},
                                           {},
                                           playback::ClockPlaybackState::Playing,
                                           playback::ClockQuality::Exact,
                                           false,
                                           false,
                                           false};
    auto decision = cuexis::playback::experimental::requestGameplayAdvance(
        session, {execution, 1, 0, {20}}, clock, 0);

    REQUIRE(decision);
    CHECK(decision->disposition == playback::GameplayAdvanceDisposition::Waiting);
    CHECK(decision->decisionOrdinal == 0);

    const auto accepted = readRetention();
    REQUIRE(accepted.first);
    CHECK(*accepted.first == 1);
    CHECK_FALSE(accepted.second);

    REQUIRE(cuexis::playback::experimental::acceptGameplayControl(session, execution, 1));
    const auto canceled = cuexis::playback::experimental::queryGameplayAdvance(session, 1);
    REQUIRE(canceled);
    CHECK(canceled->disposition == playback::GameplayAdvanceDisposition::CanceledNotExecuted);
    REQUIRE(cuexis::playback::experimental::retireGameplayAdvance(session, 1));

    const auto reclaimed = readRetention();
    REQUIRE(reclaimed.first);
    CHECK(*reclaimed.first == 1);
    REQUIRE(reclaimed.second);
    CHECK(*reclaimed.second == 1);
}
