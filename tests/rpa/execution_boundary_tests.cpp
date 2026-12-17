#include <cuexis/playback/execution_host_access.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/prepared_presentation_access.hpp>
#include <cuexis/presentation_renderer/presentation_renderer.hpp>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <memory>
#include <thread>

using namespace cuexis;
using namespace playback;

TEST_CASE("Public execution candidates reject foreign owners and opaque fences",
          "[rpa][boundary][public]") {
    PlaybackSession session;
    PlaybackSession foreign;
    presentation_renderer::TestPresentationRenderer renderer;
    auto source = PlaybackSource::fromFilesystemProject(std::filesystem::path{CUEXIS_SOURCE_DIR} /
                                                        "assets/projects/stage3_project");
    REQUIRE(source);
    auto prepared = session.prepareLoad(std::move(*source), PlaybackMode::ChartClock);
    REQUIRE(prepared);
    auto candidate = cuexis::playback::detail::PreparedPresentationAccess::build(
        *prepared, renderer.capabilities(), {}, renderer.identity().instance,
        renderer.identity().generation, 1);
    REQUIRE(candidate);
    REQUIRE_FALSE(
        cuexis::playback::detail::ExecutionHostAccess::enterExecutionFence(foreign, *candidate));
    const auto before = cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(before);
    auto fence =
        cuexis::playback::detail::ExecutionHostAccess::enterExecutionFence(session, *candidate);
    REQUIRE(fence);
    REQUIRE_FALSE(session.update({}));
    auto proof = std::make_unique<ControlReceipt>();
    REQUIRE_FALSE(cuexis::playback::detail::ExecutionHostAccess::releaseExecutionFence(
        session, ExecutionFence{}, *proof));
    REQUIRE_FALSE(cuexis::playback::detail::ExecutionHostAccess::releaseExecutionFence(
        session, *fence, *proof));
    auto after = cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(after);
    CHECK(after->generation == before->generation);
    CHECK(after->fence == *fence);
    // Owner-bound SDK calls reject foreign threads without publishing a different state.
    bool ownerRejected{};
    std::thread worker{[&] {
        ownerRejected =
            !cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session);
    }};
    worker.join();
    CHECK(ownerRejected);
    REQUIRE(renderer.close());
}

TEST_CASE("Public execution proof predicates reject out of range participants",
          "[rpa][boundary][public]") {
    auto proof = std::make_unique<ControlReceipt>();
    CHECK(confirmedExecutionStep(*proof, static_cast<Participant>(255), StepPhase::prepare) ==
          nullptr);
    CHECK(confirmedExecutionStep(*proof, Participant::software, static_cast<StepPhase>(255)) ==
          nullptr);
    PlaybackSession session;
    auto before = cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(before);
    REQUIRE_FALSE(
        cuexis::playback::detail::ExecutionHostAccess::pauseExecutionStep(session, {}, 0));
    REQUIRE_FALSE(
        cuexis::playback::detail::ExecutionHostAccess::retireExecutionStep(session, {}, *proof));
    auto after = cuexis::playback::detail::ExecutionHostAccess::executionOwnerState(session);
    REQUIRE(after);
    CHECK(after->generation == before->generation);
    CHECK_FALSE(after->acceptedControl);
    CHECK_FALSE(after->fence);
}
