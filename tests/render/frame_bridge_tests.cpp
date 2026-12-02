// Experimental OpenGL frame bridge: owning prepare with framings, target/identity validation and
// borrowed-framebuffer drawing. A missing SDL video device is a skip; any later fixture setup
// failure is a test failure.

#include "../support/subprocess_probe.hpp"
#include "frame_layout_test_support.hpp"
#include "lifecycle_probe_entry.hpp"
#include "presentation_fixture.hpp"
#include <cuexis/playback/frame_layout_access.hpp>

#include <cuexis/platform_sdl/sdl_runtime.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/render_opengl/experimental/frame_layout.hpp>
#include <cuexis/render_opengl/open_gl_backend.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using cuexis::playback::experimental::AspectRatio;
using cuexis::playback::experimental::FrameFraming;
using cuexis::playback::experimental::FrameRotation;
using cuexis::playback::experimental::FrameTarget;
using cuexis::playback::experimental::PixelRect;
using cuexis::render_opengl::test_support::GlObjectPool;

constexpr std::string_view videoUnavailableMarker{"video-unavailable: platform.sdl.init_failed\n"};

void clearVideoDriverOverride() {
#if defined(_WIN32)
    _putenv_s("SDL_VIDEODRIVER", "");
#else
    unsetenv("SDL_VIDEODRIVER");
#endif
}

struct GlFixture final {
    cuexis::platform_sdl::SdlRuntime runtime;
    cuexis::platform_sdl::SdlWindow window;
    cuexis::render_opengl::OpenGlBackend backend;
};

struct GlFixtureCreation final {
    std::unique_ptr<GlFixture> fixture;
    std::string stage;
    std::string error;
    bool videoUnavailable{};
};

auto createGlFixture() -> GlFixtureCreation {
    clearVideoDriverOverride();
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    if (!runtime) {
        const bool videoUnavailable = runtime.error().code() == "platform.sdl.init_failed";
        return {nullptr, "sdl_video", std::string{runtime.error().message()}, videoUnavailable};
    }
    auto configuration = cuexis::render_opengl::configureOpenGlContext(*runtime);
    if (!configuration) {
        return {nullptr, "opengl_context", std::string{configuration.error().message()}, false};
    }
    cuexis::platform_sdl::WindowConfig windowConfig;
    windowConfig.title = "Cuexis frame bridge probe";
    windowConfig.width = 320;
    windowConfig.height = 240;
    windowConfig.resizable = false;
    windowConfig.highDpi = false;
    windowConfig.openGl = true;
    auto window = cuexis::platform_sdl::SdlWindow::create(*runtime, windowConfig);
    if (!window) {
        return {nullptr, "opengl_window", std::string{window.error().message()}, false};
    }
    auto backend = cuexis::render_opengl::OpenGlBackend::create(*window, std::move(*configuration));
    if (!backend) {
        return {nullptr, "opengl_backend", std::string{backend.error().message()}, false};
    }
    return {std::make_unique<GlFixture>(
                GlFixture{std::move(*runtime), std::move(*window), std::move(*backend)}),
            {},
            {},
            false};
}

[[noreturn]] void rejectGlFixture(const GlFixtureCreation& creation) {
    const std::string detail =
        "OpenGL fixture unavailable at " + creation.stage + ": " + creation.error;
    if (creation.videoUnavailable) {
        SKIP(detail);
    }
    FAIL(detail);
}

auto requireGlFixture() -> std::unique_ptr<GlFixture> {
    auto creation = createGlFixture();
    if (!creation.fixture) {
        rejectGlFixture(creation);
    }
    return std::move(creation.fixture);
}

[[nodiscard]] auto failedLifecycleProbe(std::string_view markerPath, std::string_view stage,
                                        std::string_view detail) -> int {
    const std::string marker =
        "setup-failed " + std::string{stage} + ": " + std::string{detail} + "\n";
    cuexis::test_support::appendMarker(std::string{markerPath}.c_str(), marker);
    return 2;
}

[[nodiscard]] auto runLifecycleProbe(std::string_view mode, std::string_view markerPath) -> int {
    auto creation = createGlFixture();
    if (!creation.fixture) {
        if (creation.videoUnavailable) {
            cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                               videoUnavailableMarker);
            return cuexis::test_support::probeUnavailableExitCode;
        }
        return failedLifecycleProbe(markerPath, creation.stage, creation.error);
    }
    auto fixture = std::move(creation.fixture);
    auto& backend = fixture->backend;
    cuexis::playback::PlaybackSession session;
    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" / "stage3_project");
    if (!source) {
        return failedLifecycleProbe(markerPath, "playback_source", source.error().code());
    }
    auto prepared =
        session.prepareLoad(std::move(*source), cuexis::playback::PlaybackMode::ChartClock);
    if (!prepared) {
        return failedLifecycleProbe(markerPath, "prepare_project", prepared.error().code());
    }

    auto initial = backend.prepare(*prepared);
    if (!initial) {
        return failedLifecycleProbe(markerPath, "prepare_candidate", initial.error().code());
    }
    auto candidate =
        std::make_unique<cuexis::presentation_renderer::PreparedPresentation>(std::move(*initial));
    cuexis::test_support::appendMarker(std::string{markerPath}.c_str(), "candidate-ready\n");

    if (mode == "destruct-foreign") {
        cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                           "before destruct-foreign\n");
        std::thread worker{[&candidate, markerPath]() {
            cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                               "worker-start destruct\n");
            cuexis::test_support::installTerminateProbe();
            candidate.reset();
            cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                               "worker-returned destruct\n");
        }};
        worker.join();
        return failedLifecycleProbe(markerPath, "destruct-foreign",
                                    "worker returned without terminating");
    }

    if (mode == "move-assign-foreign") {
        cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                           "before move-assign-foreign\n");
        std::thread worker{[&candidate, markerPath]() {
            cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                               "worker-start move\n");
            cuexis::test_support::installTerminateProbe();
            *candidate = cuexis::presentation_renderer::PreparedPresentation{};
            cuexis::test_support::appendMarker(std::string{markerPath}.c_str(),
                                               "worker-returned move\n");
        }};
        worker.join();
        return failedLifecycleProbe(markerPath, "move-assign-foreign",
                                    "worker returned without terminating");
    }

    if (mode == "owner-control") {
        candidate.reset();
        auto afterDestruct = backend.prepare(*prepared);
        if (!afterDestruct) {
            return failedLifecycleProbe(markerPath, "owner_destruct_prepare_again",
                                        afterDestruct.error().code());
        }
        backend.discard(std::move(*afterDestruct));

        auto beforeMove = backend.prepare(*prepared);
        if (!beforeMove) {
            return failedLifecycleProbe(markerPath, "owner_move_prepare",
                                        beforeMove.error().code());
        }
        auto moved = std::move(*beforeMove);
        moved = cuexis::presentation_renderer::PreparedPresentation{};
        if (moved.valid()) {
            return failedLifecycleProbe(markerPath, "owner_move_assign",
                                        "detach did not clear the candidate");
        }
        auto afterMove = backend.prepare(*prepared);
        if (!afterMove) {
            return failedLifecycleProbe(markerPath, "owner_move_prepare_again",
                                        afterMove.error().code());
        }
        backend.discard(std::move(*afterMove));
        cuexis::test_support::appendMarker(std::string{markerPath}.c_str(), "owner-complete\n");
        return 0;
    }

    return failedLifecycleProbe(markerPath, "mode", mode);
}

} // namespace

namespace cuexis::test_support {

auto runRenderOpenGlLifecycleProbe(std::string_view mode, std::string_view markerPath) -> int {
    return runLifecycleProbe(mode, markerPath);
}

} // namespace cuexis::test_support

TEST_CASE("rr_frame_layout_gl_bridge", "[render][opengl][frame-layout][bridge]") {
    const auto fixture = requireGlFixture();
    auto& backend = fixture->backend;

    cuexis::playback::PlaybackSession session;
    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project");
    REQUIRE(source.has_value());
    auto prepared =
        session.prepareLoad(std::move(*source), cuexis::playback::PlaybackMode::ChartClock);
    REQUIRE(prepared.has_value());
    auto input = prepared->materializePresentation(
        backend.capabilities(), {}, backend.identity().instance, backend.identity().generation, 1);
    REQUIRE(input.has_value());

    const std::array<FrameFraming, 2> table{FrameFraming{AspectRatio{7, 3}, 1.0},
                                            FrameFraming{AspectRatio{9, 16}, 2.0}};
    REQUIRE(
        cuexis::playback::detail::FrameLayoutAccess::attachFramings(*prepared, table).has_value());
    REQUIRE(session.commit(std::move(*prepared)).has_value());

    // A non-empty table requires the declared host extension.
    auto withoutCapability = *input;
    withoutCapability.capabilities.hostExtensionIds.clear();
    auto rejected =
        cuexis::render_opengl::experimental::prepareLaidOutOwned(backend, withoutCapability, table);
    REQUIRE_FALSE(rejected.has_value());
    CHECK(rejected.error().code() == "playback.presentation.layout.unsupported");

    const FrameTarget target{
        .extent = {256, 160}, .host = PixelRect{8, 8, 240, 144}, .rotation = FrameRotation::Deg0};
    auto laidOut = cuexis::playback::experimental::extractLaidOutFrame(session, target);
    REQUIRE(laidOut.has_value());
    REQUIRE(laidOut->has_value());

    auto gpu = cuexis::render_opengl::experimental::prepareLaidOutOwned(backend, *input, table);
    REQUIRE(gpu.has_value());
    REQUIRE(backend.accepts(*gpu).has_value());
    backend.activate(std::move(*gpu));

    GlObjectPool objects;
    const auto borrowedFramebuffer =
        objects.completeColorDepthFramebuffer(target.extent.width, target.extent.height);
    REQUIRE(cuexis::render_opengl::test_support::framebufferComplete());
    cuexis::render_opengl::test_support::bindFramebuffer(borrowedFramebuffer.name);
    cuexis::render_opengl::test_support::clearFramebuffer(borrowedFramebuffer.name, 0, 0.0F, 1.0F,
                                                          0.0F);
    cuexis::render_opengl::test_support::setDrawBufferNone();
    const auto routesBefore = cuexis::render_opengl::test_support::drawRoutes();
    cuexis::render_opengl::test_support::bindFramebuffer(0);

    const auto borrowed = cuexis::render_opengl::experimental::BorrowedGlFramebuffer{
        borrowedFramebuffer.name, target.extent};
    // A target changed after extraction is rejected before any clear or draw.
    auto changed = target;
    changed.host.x = 9;
    auto mismatch = cuexis::render_opengl::experimental::submitLaidOut(backend, **laidOut, changed,
                                                                       nullptr, &borrowed);
    REQUIRE_FALSE(mismatch.has_value());
    CHECK(mismatch.error().code() == "render.opengl.presentation.target_mismatch");
    cuexis::render_opengl::test_support::bindFramebuffer(borrowedFramebuffer.name);
    const auto untouched =
        cuexis::render_opengl::test_support::readPixel(borrowedFramebuffer.name, 0, 2, 2);
    CHECK(untouched[1] == 255);
    CHECK(untouched[0] == 0);
    cuexis::render_opengl::test_support::bindFramebuffer(0);
    CHECK(backend.hasActivePresentation());

    auto drawn = cuexis::render_opengl::experimental::submitLaidOut(backend, **laidOut, target,
                                                                    nullptr, &borrowed);
    if (!drawn) {
        std::fprintf(stderr, "borrowed submit error: %s / %s\n",
                     std::string{drawn.error().code()}.c_str(),
                     std::string{drawn.error().message()}.c_str());
    }
    REQUIRE(drawn.has_value());
    // Borrowed success never arms the window present.
    CHECK_FALSE(backend.present().has_value());

    cuexis::render_opengl::test_support::bindFramebuffer(borrowedFramebuffer.name);
    const auto margin =
        cuexis::render_opengl::test_support::readPixel(borrowedFramebuffer.name, 0, 2, 2);
    CHECK(margin == untouched);
    const std::uint32_t contentX = target.host.x + (**laidOut).layout().content.x;
    const std::uint32_t contentY = target.host.y + (**laidOut).layout().content.y;
    const std::uint32_t glCenterX = contentX + (**laidOut).layout().content.width / 2;
    const std::uint32_t glCenterY =
        target.extent.height - (contentY + (**laidOut).layout().content.height / 2);
    const auto content = cuexis::render_opengl::test_support::readPixel(
        borrowedFramebuffer.name, 0, static_cast<std::int32_t>(glCenterX),
        static_cast<std::int32_t>(glCenterY));
    CHECK(content[3] == 255);
    CHECK_FALSE(content == untouched); // the content area was cleared/drawn, the margin was not
    const auto routesAfter = cuexis::render_opengl::test_support::drawRoutes();
    CHECK(routesAfter == routesBefore);
    cuexis::render_opengl::test_support::bindFramebuffer(0);
}

TEST_CASE("rr_frame_capabilities_initialization", "[render][opengl][capabilities]") {
    const auto fixture = requireGlFixture();
    auto& backend = fixture->backend;
    // Before the owner's first query nothing is initialized. A worker running before that point
    // reports the uninitialized set; it must not be read as a device without any capability.
    const auto beforeInit =
        std::async(std::launch::async, [&backend] {
            return cuexis::playback::PresentationCapabilities{backend.capabilities()};
        }).get();
    CHECK_FALSE(beforeInit.opaquePass);
    CHECK(beforeInit.hostExtensionIds.empty());

    // The owner's first query is the only one that makes the context current and publishes it.
    const auto ownerSet = cuexis::playback::PresentationCapabilities{backend.capabilities()};
    REQUIRE(ownerSet.opaquePass);
    CHECK(ownerSet.version == 2);
    REQUIRE_FALSE(ownerSet.hostExtensionIds.empty());

    // A published cache is an ordinary read: the same initialized set is visible from any thread.
    const auto afterInit =
        std::async(std::launch::async, [&backend] {
            return cuexis::playback::PresentationCapabilities{backend.capabilities()};
        }).get();
    CHECK(afterInit.opaquePass == ownerSet.opaquePass);
    CHECK(afterInit.version == ownerSet.version);
    CHECK(afterInit.maxTextureDimension == ownerSet.maxTextureDimension);
    CHECK(afterInit.hostExtensionIds == ownerSet.hostExtensionIds);
}

TEST_CASE("rr_frame_lifecycle_after_close", "[render][opengl][lifecycle]") {
    const auto fixture = requireGlFixture();
    auto& backend = fixture->backend;
    REQUIRE(backend.close().has_value());
    const auto closedGeneration = backend.identity().generation;

    // A closed backend released its window and context. Rebuild must fail instead of reporting a
    // recovery that cannot present, and it must not advance the renderer generation.
    const auto rebuilt = backend.rebuild();
    REQUIRE_FALSE(rebuilt.has_value());
    CHECK(rebuilt.error().code() == "render.opengl.backend_unavailable");
    CHECK(backend.identity().generation == closedGeneration);
    // Resize follows the same closed rule.
    const auto resized = backend.resize(64, 64);
    REQUIRE_FALSE(resized.has_value());
    CHECK(resized.error().code() == "render.opengl.backend_unavailable");

    // Neither control path can continue the session on the closed backend.
    CHECK_FALSE(backend.present().has_value());
    CHECK_FALSE(backend.submit(cuexis::playback::FrameSnapshot{}, nullptr).has_value());
}

TEST_CASE("F427 OpenGL candidate detach terminates off owner and permits owner control",
          "[render][opengl][lifecycle][subprocess]") {
    const std::filesystem::path probe{CUEXIS_RENDER_OPENGL_TEST_BINARY};
    constexpr std::string_view childArgument{"--render-opengl-lifecycle-probe-child"};

    const auto destructForeign =
        cuexis::test_support::runProbe(probe, "destruct-foreign", childArgument);
    if (destructForeign.exitCode == cuexis::test_support::probeUnavailableExitCode) {
        INFO("exit=" << destructForeign.exitCode << " marker:\n" << destructForeign.marker);
        REQUIRE(destructForeign.marker == videoUnavailableMarker);
        SKIP("OpenGL lifecycle probe unavailable: " << destructForeign.marker);
    }
    {
        INFO("exit=" << destructForeign.exitCode << " marker:\n" << destructForeign.marker);
        CHECK(destructForeign.exitCode == cuexis::test_support::probeTerminateExitCode);
        CHECK(destructForeign.marker ==
              "candidate-ready\nbefore destruct-foreign\nworker-start destruct\n");
    }

    const auto moveForeign =
        cuexis::test_support::runProbe(probe, "move-assign-foreign", childArgument);
    {
        INFO("exit=" << moveForeign.exitCode << " marker:\n" << moveForeign.marker);
        CHECK(moveForeign.exitCode == cuexis::test_support::probeTerminateExitCode);
        CHECK(moveForeign.marker ==
              "candidate-ready\nbefore move-assign-foreign\nworker-start move\n");
    }

    const auto ownerControl = cuexis::test_support::runProbe(probe, "owner-control", childArgument);
    {
        INFO("marker:\n" << ownerControl.marker);
        CHECK(ownerControl.exitCode == 0);
        CHECK(ownerControl.marker == "candidate-ready\nowner-complete\n");
    }
}
