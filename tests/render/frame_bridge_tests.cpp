// Experimental OpenGL frame bridge: owning prepare with framings, target/identity validation and
// borrowed-framebuffer drawing. A missing SDL video device is a skip; any later fixture setup
// failure is a test failure.

#include "../support/subprocess_probe.hpp"
#include "frame_layout_test_support.hpp"
#include "lifecycle_probe_entry.hpp"
#include "presentation_fixture.hpp"
#include <cuexis/playback/frame_layout_access.hpp>
#include <cuexis/playback/prepared_presentation_access.hpp>
#include <cuexis_internal/gl_delete_probe.hpp>
#include <cuexis_internal/gpu_storage_observer.hpp>
#include <cuexis_internal/pixel_probe.hpp>

#include <cuexis/platform_sdl/sdl_runtime.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/render/render_scene.hpp>
#include <cuexis/render_opengl/experimental/frame_layout.hpp>
#include <cuexis/render_opengl/open_gl_backend.hpp>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_video.h>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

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
    std::string code;
};

auto createGlFixture() -> GlFixtureCreation {
    clearVideoDriverOverride();
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    if (!runtime) {
        const bool videoUnavailable = runtime.error().code() == "platform.sdl.init_failed";
        return {nullptr, "sdl_video", std::string{runtime.error().message()}, videoUnavailable,
                std::string{runtime.error().code()}};
    }
    auto configuration = cuexis::render_opengl::configureOpenGlContext(*runtime);
    if (!configuration) {
        return {nullptr, "opengl_context", std::string{configuration.error().message()}, false,
                std::string{configuration.error().code()}};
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
        return {nullptr, "opengl_window", std::string{window.error().message()}, false,
                std::string{window.error().code()}};
    }
    auto backend = cuexis::render_opengl::OpenGlBackend::create(*window, std::move(*configuration));
    if (!backend) {
        return {nullptr, "opengl_backend", std::string{backend.error().message()}, false,
                std::string{backend.error().code()}};
    }
    return {std::make_unique<GlFixture>(
                GlFixture{std::move(*runtime), std::move(*window), std::move(*backend)}),
            {},
            {},
            false,
            {}};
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
    constexpr cuexis::render::Color startupColor{0.06F, 0.06F, 0.08F, 1.F};
    REQUIRE(backend.presentStartupClear(startupColor, 320, 240));
    CHECK_FALSE(backend.present());
    CHECK_FALSE(backend.hasActivePresentation());
    const auto invalidClear = backend.presentStartupClear({-1.F, 0.F, 0.F, 1.F}, 320, 240);
    REQUIRE_FALSE(invalidClear);
    CHECK(invalidClear.error().code() == "render.opengl.invalid_frame");

    cuexis::playback::PlaybackSession session;
    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project");
    REQUIRE(source.has_value());
    auto prepared =
        session.prepareLoad(std::move(*source), cuexis::playback::PlaybackMode::ChartClock);
    REQUIRE(prepared.has_value());
    auto input = cuexis::playback::detail::PreparedPresentationAccess::build(
        *prepared, backend.capabilities(), {}, backend.identity().instance,
        backend.identity().generation, 1);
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
    const auto pendingClear = backend.presentStartupClear(startupColor, 320, 240);
    REQUIRE_FALSE(pendingClear);
    CHECK(pendingClear.error().code() == "render.opengl.startup_already_active");
    REQUIRE(backend.accepts(*gpu).has_value());
    backend.activate(std::move(*gpu));
    const auto activeClear = backend.presentStartupClear(startupColor, 320, 240);
    REQUIRE_FALSE(activeClear);
    CHECK(activeClear.error().code() == "render.opengl.startup_already_active");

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

namespace {

namespace gl_support = cuexis::render_opengl::test_support;
using cuexis::playback::experimental::LaidOutFrame;
using cuexis::presentation_renderer::summaryDigest;
using cuexis::render_opengl::detail::BorrowedProbeHooks;
using cuexis::render_opengl::detail::BorrowedProbePhase;
using cuexis::render_opengl::detail::OpenGlDiagnosticsAccess;

struct BorrowedProbeTrace final {
    struct Visit final {
        BorrowedProbePhase phase;
        const LaidOutFrame* frame;
        gl_support::Framebuffer fbo;
        std::array<std::int32_t, 2> pixel;
        std::array<std::int32_t, 4> viewport;
    };
    std::vector<Visit> visits;
    std::optional<BorrowedProbePhase> failure;

    auto hooks() -> BorrowedProbeHooks {
        return {this,
                [](void* context, BorrowedProbePhase phase, const LaidOutFrame& frame,
                   std::uint32_t name,
                   std::array<std::int32_t, 2> pixel) -> cuexis::core::Result<void> {
                    auto& trace = *static_cast<BorrowedProbeTrace*>(context);
                    const bool reading = phase == BorrowedProbePhase::ReadOmitted ||
                                         phase == BorrowedProbePhase::ReadEmpty;
                    const auto fbo = gl_support::currentProbeAttachments(reading);
                    CHECK(fbo.name == name);
                    CHECK(fbo.color != 0);
                    CHECK(fbo.depth != 0);
                    trace.visits.push_back(
                        {phase, &frame, fbo, pixel, gl_support::captureSentinelState().viewport});
                    if (phase == trace.failure) {
                        return cuexis::core::unexpected(cuexis::core::Error{
                            "test.borrowed_probe.failure", "Injected second probe failure"});
                    }
                    return {};
                }};
    }
};

constexpr std::array probePhases{BorrowedProbePhase::DrawOmitted, BorrowedProbePhase::ReadOmitted,
                                 BorrowedProbePhase::DrawEmpty, BorrowedProbePhase::ReadEmpty};
constexpr gl_support::Pixel cyan{0, 255, 255, 255};
constexpr gl_support::Pixel magenta{255, 0, 255, 255};

void checkBorrowedVisits(const BorrowedProbeTrace& trace, std::size_t expectedVisits,
                         const LaidOutFrame& frame) {
    REQUIRE(trace.visits.size() == expectedVisits);
    const auto& fbo = trace.visits.front().fbo;
    for (std::size_t i = 0; i < trace.visits.size(); ++i) {
        const auto& visit = trace.visits[i];
        CHECK(visit.phase == probePhases[i]);
        CHECK(visit.frame == &frame);
        CHECK(visit.fbo.name == fbo.name);
        CHECK(visit.fbo.color == fbo.color);
        CHECK(visit.fbo.depth == fbo.depth);
        CHECK(visit.pixel == std::array<std::int32_t, 2>{4, 4});
        if (visit.phase == BorrowedProbePhase::DrawOmitted ||
            visit.phase == BorrowedProbePhase::DrawEmpty) {
            CHECK(visit.viewport == std::array<std::int32_t, 4>{2, 2, 4, 4});
        }
    }
    CHECK(gl_support::probeObjectsReleased(fbo));
}

} // namespace

TEST_CASE("rr_borrowed_gl_owner_probe", "[render][opengl][frame-layout][borrowed-probe]") {
    auto creation = createGlFixture();
    if (!creation.fixture) {
        const auto detail = creation.stage + ": " + creation.code + " / " + creation.error;
        if (creation.code == "render.opengl.version_unsupported" ||
            creation.code == "render.opengl.profile_unsupported" ||
            (creation.videoUnavailable && creation.error == "No available video device")) {
            SKIP("OpenGL owner probe unverified: " << detail);
        }
        FAIL(detail);
    }
    auto& fixture = *creation.fixture;
    auto& backend = fixture.backend;
    std::printf("GL owner probe context: %s\n", gl_support::contextSummary().c_str());

    cuexis::playback::PlaybackSession session;
    auto source = cuexis::playback::PlaybackSource::fromChartText(R"({
        "format":"cuexis.chart","version":3,"chartId":"01a00000-0000-7abc-8def-000000000f43",
        "metadata":{},"timing":{"offsetMs":0,"defaultBpm":120,"tempoEvents":[],"stops":[]},
        "camera":{"type":"perspective","fovY":60,"near":0.1,"far":1000},
        "templates":[],"behaviors":[],"objects":[],"requiredExtensions":[],"extensions":{}
    })");
    REQUIRE(source.has_value());
    auto prepared =
        session.prepareLoad(std::move(*source), cuexis::playback::PlaybackMode::ChartClock);
    REQUIRE(prepared.has_value());
    auto input = cuexis::playback::detail::PreparedPresentationAccess::build(
        *prepared, backend.capabilities(), {}, backend.identity().instance,
        backend.identity().generation, 1);
    REQUIRE(input.has_value());
    const std::array framings{FrameFraming{AspectRatio{1, 1}, 1.0}};
    REQUIRE(cuexis::playback::detail::FrameLayoutAccess::attachFramings(*prepared, framings));
    auto gpu = cuexis::render_opengl::experimental::prepareLaidOutOwned(backend, *input, framings);
    REQUIRE(gpu.has_value());
    REQUIRE(backend.accepts(*gpu));
    REQUIRE(session.commit(std::move(*prepared)));
    backend.activate(std::move(*gpu));
    REQUIRE(OpenGlDiagnosticsAccess::setPixelReadback(backend, true));

    std::size_t extractions{};
    const auto extract = [&](const FrameTarget& target, gl_support::Pixel color) -> LaidOutFrame {
        ++extractions;
        auto result = cuexis::playback::experimental::extractLaidOutFrame(session, target);
        REQUIRE(result.has_value());
        REQUIRE(result->has_value());
        auto frame = std::move(**result);
        REQUIRE(frame.snapshot().objects.empty());
        // The fixture owns a mutable frame. Override the materializer's fixed clear color.
        auto& snapshot = const_cast<cuexis::playback::FrameSnapshot&>(frame.snapshot());
        snapshot.clearRed = static_cast<float>(color[0]) / 255.0F;
        snapshot.clearGreen = static_cast<float>(color[1]) / 255.0F;
        snapshot.clearBlue = static_cast<float>(color[2]) / 255.0F;
        snapshot.clearAlpha = static_cast<float>(color[3]) / 255.0F;
        return frame;
    };
    const auto drawable = fixture.window.drawableSize();
    REQUIRE(drawable.has_value());
    REQUIRE(drawable->width >= 8);
    REQUIRE(drawable->height >= 8);
    const auto width = static_cast<std::uint32_t>(drawable->width);
    const auto height = static_cast<std::uint32_t>(drawable->height);
    // Anchor the formal leg to the same absolute GL rectangle on the native drawable.
    const FrameTarget windowTarget{{width, height}, {1, height - 6, 6, 4}, FrameRotation::Deg0};
    constexpr FrameTarget pixelTarget{{8, 8}, {1, 2, 6, 4}, FrameRotation::Deg0};
    const auto submit = [&](const LaidOutFrame& frame) {
        auto summary =
            cuexis::render_opengl::experimental::submitLaidOut(backend, frame, windowTarget);
        if (!summary) {
            INFO(summary.error().code() << " / " << summary.error().message());
            REQUIRE(summary.has_value());
        }
        return summaryDigest(*summary);
    };
    const auto requireNoPresent = [&] {
        CHECK_FALSE(OpenGlDiagnosticsAccess::hasPendingPresent(backend));
        const auto result = backend.present();
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().code() == "presentation.renderer.frame.not_submitted");
    };
    const auto sentinelFrame = extract(windowTarget, magenta);
    submit(sentinelFrame);
    const auto sentinel = backend.lastPixelProbe();
    REQUIRE(sentinel.rgba == magenta);
    CHECK_FALSE(sentinel.presentationDrawn);
    REQUIRE(OpenGlDiagnosticsAccess::hasPendingPresent(backend));

    GlObjectPool objects;
    const auto cleanDraw = gl_support::captureSentinelState();
    const auto cleanRead = gl_support::captureReadbackState();
    auto dirtyDraw = gl_support::makeSentinelState();
    const auto drawFbo = objects.completeColorDepthFramebuffer(16, 16);
    const auto readFbo = objects.completeColorDepthFramebuffer(16, 16);
    dirtyDraw.framebuffer = drawFbo.name;
    dirtyDraw.renderbuffer = drawFbo.depth;
    gl_support::createSentinelObjects(objects, dirtyDraw);
    gl_support::setSentinelState(dirtyDraw);
    auto dirtyRead = cleanRead;
    dirtyRead.framebuffer = static_cast<std::int32_t>(readFbo.name);
    dirtyRead.readBuffer = static_cast<std::int32_t>(gl_support::noAttachment);
    dirtyRead.packBuffer = static_cast<std::int32_t>(objects.buffer());
    dirtyRead.pack = {8, 7, 2, 1};
    gl_support::setReadbackState(dirtyRead);
    const auto expectedDraw = gl_support::captureSentinelState();
    const auto checkRestored = [&] {
        CHECK(gl_support::captureSentinelState() == expectedDraw);
        CHECK(gl_support::captureReadbackState() == dirtyRead);
        const auto probe = backend.lastPixelProbe();
        CHECK(probe.rgba == sentinel.rgba);
        CHECK(probe.presentationDrawn == sentinel.presentationDrawn);
    };
    const auto restoreClean = [&] {
        gl_support::setSentinelState(cleanDraw);
        gl_support::setReadbackState(cleanRead);
    };
    const auto setDirty = [&] {
        gl_support::setSentinelState(dirtyDraw);
        gl_support::setReadbackState(dirtyRead);
    };
    const auto probe = [&](const LaidOutFrame& frame, BorrowedProbeTrace& trace) {
        const auto hooks = trace.hooks();
        return OpenGlDiagnosticsAccess::probeBorrowedFramePair(backend, frame,
                                                               frame.layout().target, &hooks);
    };
    const auto checkPair = [&](const auto& pair) {
        if (!pair) {
            INFO(pair.error().code() << " / " << pair.error().message());
            REQUIRE(pair.has_value());
        }
        CHECK(pair->omitted.rgba == cyan);
        CHECK(pair->empty.rgba == cyan);
        CHECK(summaryDigest(pair->omitted.summary) == summaryDigest(pair->empty.summary));
    };

    const auto exactFrame = extract(pixelTarget, cyan);
    BorrowedProbeTrace exactTrace;
    auto exactPair = [&] {
        auto* nativeWindow = SDL_GL_GetCurrentWindow();
        const auto context = SDL_GL_GetCurrentContext();
        REQUIRE(nativeWindow != nullptr);
        REQUIRE(context != nullptr);
        // Keep the sole window and restore its context before pool cleanup on a failed assertion.
        struct RestoreContext final {
            SDL_Window* window;
            SDL_GLContext context;
            ~RestoreContext() {
                if (SDL_GL_GetCurrentContext() != context) {
                    static_cast<void>(SDL_GL_MakeCurrent(window, context));
                }
            }
        } restore{nativeWindow, context};
        const bool detached = SDL_GL_MakeCurrent(nativeWindow, nullptr);
        INFO(SDL_GetError());
        REQUIRE(detached);
        REQUIRE(SDL_GL_GetCurrentContext() == nullptr);
        const cuexis::render_opengl::experimental::BorrowedGlFramebuffer borrowedFbo{
            drawFbo.name, pixelTarget.extent};
        const auto rejected = cuexis::render_opengl::experimental::submitLaidOut(
            backend, exactFrame, pixelTarget, nullptr, &borrowedFbo);
        REQUIRE_FALSE(rejected.has_value());
        CHECK(rejected.error().code() == "render.opengl.context_current_failed");
        auto pair = probe(exactFrame, exactTrace);
        CHECK(SDL_GL_GetCurrentContext() == context);
        return pair;
    }();
    checkPair(exactPair);
    checkBorrowedVisits(exactTrace, 4, exactFrame);
    checkRestored();
    CHECK(OpenGlDiagnosticsAccess::hasPendingPresent(backend));
    restoreClean();
    REQUIRE(backend.present());
    requireNoPresent();
    std::puts(
        "GL private probe reactivated window context; public borrowing rejected detached context");
    std::puts("GL 8x8 host=(1,2,6,4) content=(2,2,4,4) pixel=(4,4) "
              "omitted=0,255,255,255 empty=0,255,255,255");

    setDirty();
    const auto beforeExtraction = extractions;
    const auto frame = extract(windowTarget, cyan);
    BorrowedProbeTrace trace;
    auto result = probe(frame, trace);
    checkPair(result);
    auto borrowed = std::optional{std::move(*result)};
    checkBorrowedVisits(trace, 4, frame);
    checkRestored();
    requireNoPresent();

    SECTION("formal commit and disabled-hook control") {
        restoreClean();
        const LaidOutFrame& formalFrame = frame;
        CHECK(&formalFrame == trace.visits[0].frame);
        CHECK(&formalFrame == trace.visits[2].frame);
        const auto formalDigest = submit(formalFrame);
        const auto formal = backend.lastPixelProbe();
        CHECK(formal.rgba == cyan);
        CHECK(formalDigest == summaryDigest(borrowed->omitted.summary));
        CHECK(formalDigest == summaryDigest(borrowed->empty.summary));
        CHECK(extractions - beforeExtraction == 1);
        REQUIRE(OpenGlDiagnosticsAccess::hasPendingPresent(backend));
        REQUIRE(backend.present());
        requireNoPresent();

        const auto reference = extract(windowTarget, cyan);
        const auto referenceDigest = submit(reference);
        const auto referenceProbe = backend.lastPixelProbe();
        CHECK(referenceDigest == formalDigest);
        CHECK(referenceProbe.rgba == formal.rgba);
        CHECK(referenceProbe.presentationDrawn == formal.presentationDrawn);
        REQUIRE(backend.present());
        requireNoPresent();
        std::printf("GL borrowed-omitted=%p borrowed-empty=%p formal=%p extractions=1 "
                    "formal-and-disabled-hook digest=%llu rgba=0,255,255,255 one-present-each\n",
                    static_cast<const void*>(trace.visits[0].frame),
                    static_cast<const void*>(trace.visits[2].frame),
                    static_cast<const void*>(&formalFrame),
                    static_cast<unsigned long long>(formalDigest));
    }

    const auto checkFailure = [&](BorrowedProbePhase phase, const char* stage, std::size_t visits) {
        borrowed.reset(); // Each attempt owns its result, including the absence of a pair.
        const auto next = extract(windowTarget, cyan);
        BorrowedProbeTrace failureTrace;
        failureTrace.failure = phase;
        const auto result = probe(next, failureTrace);
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().code() == "test.borrowed_probe.failure");
        CHECK(result.error().message() == "Injected second probe failure");
        CHECK(std::ranges::any_of(result.error().context(), [&](const auto& context) {
            return context.key == "probe_stage" && context.value == stage;
        }));
        CHECK_FALSE(borrowed.has_value());
        checkBorrowedVisits(failureTrace, visits, next);
        checkRestored();
        requireNoPresent();
        restoreClean();
        std::printf("GL %s cause preserved visits=%zu no-pair no-present state-restored "
                    "FBO-and-attachments-released\n",
                    stage, visits);
    };
    SECTION("independent second draw failure") {
        checkFailure(BorrowedProbePhase::DrawEmpty, "draw_empty", 3);
    }
    SECTION("independent second readback failure") {
        checkFailure(BorrowedProbePhase::ReadEmpty, "read_empty", 4);
    }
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

namespace {

using cuexis::render_opengl::test_only::GlDeleteProbe;

enum class UploadSlot { Active, Pending, Retired };

// Each upload has a separate Playback owner. Once this scope exits only the actual backend
// resource set can keep the observed CPU resource alive, even if presentation_ is leaked.
auto uploadForRelease(cuexis::render_opengl::OpenGlBackend& backend, UploadSlot slot)
    -> std::weak_ptr<const cuexis::playback::PortableResource> {
    cuexis::playback::PlaybackSession session;
    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets/projects/stage3_project");
    REQUIRE(source.has_value());
    auto prepared =
        session.prepareLoad(std::move(*source), cuexis::playback::PlaybackMode::ChartClock);
    REQUIRE(prepared.has_value());
    const auto* manifest = prepared->presentationManifest();
    REQUIRE(manifest != nullptr);
    REQUIRE_FALSE(manifest->entries.empty());
    const auto resource =
        prepared->acquirePresentationResource(manifest->entries.front().reference);
    REQUIRE(resource.has_value());

    // Use the concrete candidate: the interface candidate detaches on destruction and
    // releaseWithoutCurrentContext correctly refuses to invalidate a live interface lease.
    auto gpu = backend.preparePresentation(*prepared, {.enableDebugPass = true});
    REQUIRE(gpu.has_value());
    REQUIRE(gpu->valid());
    if (slot == UploadSlot::Active) {
        REQUIRE(session.commit(std::move(*prepared)).has_value());
        backend.activatePresentation(std::move(*gpu));
        REQUIRE(backend.hasActivePresentation());
        REQUIRE(backend.resize(320, 240).has_value());
        const auto frame = session.extractFrame({320, 240});
        REQUIRE(frame.has_value());
        cuexis::render::RenderScene scene;
        REQUIRE(scene.addDebugLine({0.F, 0.F, 0.F}, {1.F, 0.F, 0.F}, {1.F, 0.F, 0.F, 1.F}));
        const auto draw = backend.submit(*frame, &scene);
        REQUIRE(draw.has_value());
        REQUIRE(draw->debugCommandCount == 1);
        REQUIRE(backend.present().has_value());
    } else if (slot == UploadSlot::Retired) {
        backend.discardPresentation(std::move(*gpu));
        REQUIRE_FALSE(gpu->valid());
    }
    return *resource;
}

} // namespace

TEST_CASE("OpenGL drops CPU ownership when its context cannot be made current",
          "[render][opengl][lifecycle]") {
    const auto fixture = requireGlFixture();
    auto& backend = fixture->backend;
#if defined(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    using cuexis::render_opengl::test_only::GpuStorage;
    const auto baseCount = GpuStorage::count;
    const auto baseBytes = GpuStorage::bytes;
#endif
    const auto active = uploadForRelease(backend, UploadSlot::Active);
    // Preparing another candidate drains retired, so exercise the two reachable pairs separately.
    std::weak_ptr<const cuexis::playback::PortableResource> second;
    SECTION("active and pending") {
        second = uploadForRelease(backend, UploadSlot::Pending);
    }
    SECTION("active and retired") {
        second = uploadForRelease(backend, UploadSlot::Retired);
    }
    REQUIRE(active.use_count() == 1);
    REQUIRE(second.use_count() == 1);
#if defined(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    // Two mesh VBO/EBO pairs, two textures and one submitted debug VBO.
    REQUIRE(GpuStorage::count == baseCount + 7);
    const auto liveBytes = GpuStorage::bytes;
    REQUIRE(liveBytes > baseBytes);
#endif

    auto* window = SDL_GL_GetCurrentWindow();
    const auto owner = SDL_GL_GetCurrentContext();
    REQUIRE(window != nullptr);
    REQUIRE(owner != nullptr);
    const std::unique_ptr<std::remove_pointer_t<SDL_GLContext>, decltype(&SDL_GL_DestroyContext)>
        foreign{SDL_GL_CreateContext(window), &SDL_GL_DestroyContext};
    REQUIRE(foreign != nullptr);
    REQUIRE(foreign.get() != owner);
    REQUIRE(SDL_GL_GetCurrentContext() == foreign.get());

    const GlDeleteProbe deletes;
    const auto wrongThread =
        std::async(std::launch::async, [&backend] { return backend.close(); }).get();
    REQUIRE_FALSE(wrongThread.has_value());
    CHECK(wrongThread.error().code() == "render.opengl.not_main_thread");
    REQUIRE(backend.hasActivePresentation());
    REQUIRE_FALSE(active.expired());
    REQUIRE_FALSE(second.expired());
    REQUIRE(deletes.total() == 0);
#if defined(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    CHECK(GpuStorage::count == baseCount + 7);
    CHECK(GpuStorage::bytes == liveBytes);
#endif
    REQUIRE(OpenGlDiagnosticsAccess::releaseWithoutCurrentContext(backend));
    CHECK_FALSE(backend.hasActivePresentation());
    CHECK(active.expired());
    CHECK(second.expired());
    CHECK(SDL_GL_GetCurrentContext() == foreign.get());
    CHECK(deletes.total() == 0);
#if defined(CUEXIS_ALLOCATION_LIFETIME_OBSERVER)
    CHECK(GpuStorage::count == baseCount);
    CHECK(GpuStorage::bytes == baseBytes);
#endif
    CHECK_FALSE(OpenGlDiagnosticsAccess::releaseWithoutCurrentContext(backend));
    CHECK(backend.close().has_value());
    CHECK(backend.close().has_value());
    CHECK(SDL_GL_GetCurrentContext() == foreign.get());
    CHECK(deletes.total() == 0);
}

TEST_CASE("OpenGL owner close deletes the uploaded objects exactly once",
          "[render][opengl][lifecycle]") {
    const auto fixture = requireGlFixture();
    auto& backend = fixture->backend;
    const auto active = uploadForRelease(backend, UploadSlot::Active);
    REQUIRE_FALSE(active.expired());
    const GlDeleteProbe deletes;
    REQUIRE(backend.close().has_value());
    CHECK(active.expired());
    CHECK(deletes.programs == 2); // Presentation and debug pipelines.
    CHECK(deletes.arrays == 2);
    CHECK(deletes.buffers == 3); // Mesh vertices, indices and debug vertices.
    CHECK(deletes.textures == 1);
    const auto deleted = deletes.total();
    REQUIRE(backend.close().has_value());
    CHECK(deletes.total() == deleted);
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
