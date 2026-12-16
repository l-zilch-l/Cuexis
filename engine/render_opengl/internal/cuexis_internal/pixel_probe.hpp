#pragma once

#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/render_opengl/open_gl_backend.hpp>

#include <array>
#include <cstdint>

namespace cuexis::render_opengl::detail {

struct BorrowedFrameProbe final {
    OpenGlDrawSummary summary;
    std::array<std::uint8_t, 4> rgba{};
};

struct BorrowedFrameProbePair final {
    BorrowedFrameProbe omitted;
    BorrowedFrameProbe empty;
};

// Source-only observation of the actual draw/read phases for the GL owner test. A failure
// terminates the phase while its state-restoring guard is active.
enum class BorrowedProbePhase { DrawOmitted, ReadOmitted, DrawEmpty, ReadEmpty };

struct BorrowedProbeHooks final {
    using VisitFn = core::Result<void> (*)(void*, BorrowedProbePhase,
                                           const playback::experimental::LaidOutFrame&,
                                           std::uint32_t, std::array<std::int32_t, 2>);
    void* object{};
    VisitFn visit{};
};
// Owner-thread diagnostics only. Ordinary rendering never requests synchronous pixel readback.
struct OpenGlDiagnosticsAccess final {
    // Exercise the context-unavailable cleanup path without relying on a driver failure.
    [[nodiscard]] static auto releaseWithoutCurrentContext(OpenGlBackend&) noexcept -> bool;
    static auto setPixelReadback(OpenGlBackend&, bool enabled) -> core::Result<void>;
    [[nodiscard]] static auto hasPendingPresent(const OpenGlBackend&) noexcept -> bool;
    [[nodiscard]] static auto probeBorrowedFramePair(OpenGlBackend&,
                                                     const playback::experimental::LaidOutFrame&,
                                                     const playback::experimental::FrameTarget&,
                                                     const BorrowedProbeHooks* hooks = nullptr)
        -> core::Result<BorrowedFrameProbePair>;
};
} // namespace cuexis::render_opengl::detail
