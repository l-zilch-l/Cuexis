#pragma once

// SDL3 window ownership and lease types.
// SdlWindow owns the window; SdlWindowLease keeps the window and SDL runtime alive.
// Every operation must run on the associated SDL main thread.
// Video backends use nativeHandle() without exposing SDL types.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <cuexis/core/result.hpp>

namespace cuexis::platform_sdl {

namespace detail {
struct WindowState;
}

class SdlRuntime;

struct WindowConfig final {
    std::string title{"Cuexis Player"};
    int width{1280};
    int height{720};
    bool resizable{true};
    bool highDpi{true};
    bool openGl{true};
    bool fullscreen{false};
};

// The keys a window reports by name. The mapping from a named key to an application action belongs
// to the application, not to this module.
enum class WindowKey : std::uint8_t {
    Unknown = 0,
    Space,
    Left,
    Right,
    R,
    S,
    B,
    Escape,
    // Formal-judgement reload key. Appended so every existing value keeps its number.
    F5 = 8,
};

// True when the physical scancode is one of the eight reserved control keys above. The Player
// surface uses this to keep those keys out of the gameplay transition stream, including when a
// held modifier made the named key Unknown. The SDL mapping stays in this module; callers only
// compare the scanCode value the window events already carry.
[[nodiscard]] bool reservedControlKeyScanCode(std::uint32_t scanCode) noexcept;

struct WindowKeyEvent final {
    WindowKey key{WindowKey::Unknown};
    bool pressed{false};
    std::uint32_t scanCode{0};
    std::uint64_t timestampNs{0};
};

struct WindowEvents final {
    bool quitRequested{false};
    bool focusLost{false};
    // Key transitions observed since the previous call, in arrival order. Auto-repeat is not
    // reported, so one press yields exactly one event.
    std::vector<WindowKeyEvent> keys;
};

struct DrawableSize final {
    int width{0};
    int height{0};
};

// Keeps both the native window and its SDL video runtime alive for a backend.
//
// Thread contract: every operation on a non-empty lease, including copy/move construction,
// copy/move assignment, queries, and destruction, must run on the associated runtime owner
// thread (the SDL main thread). Releasing the final lease can destroy both the native window and
// its SDL runtime, so the final release has the same requirement. A default or moved-from lease
// is empty and has no thread affinity until assigned a live lease. Debug builds assert
// owner-thread operations. Independently, releasing the final window-state reference from a
// non-owner thread calls std::terminate in every build, including Release. Destruction and
// copy/move assignment can perform that final release and must remain on the owner thread.
class SdlWindowLease final {
  public:
    SdlWindowLease() noexcept = default;
    ~SdlWindowLease();

    SdlWindowLease(const SdlWindowLease& other);
    SdlWindowLease& operator=(const SdlWindowLease& other);
    SdlWindowLease(SdlWindowLease&& other) noexcept;
    SdlWindowLease& operator=(SdlWindowLease&& other) noexcept;

    [[nodiscard]] bool valid() const noexcept;
    [[nodiscard]] void* nativeHandle() const noexcept;

  private:
    friend class SdlWindow;

    explicit SdlWindowLease(std::shared_ptr<detail::WindowState> state) noexcept;

    std::shared_ptr<detail::WindowState> state_;
};

// Owns the public handle to an SDL window.
//
// Thread contract: create() and every operation on a non-empty window, including move
// construction, move assignment, and destruction, must run on the associated runtime owner
// thread (the SDL main thread). A moved-from window is empty and has no thread affinity until it
// receives another window. Debug builds assert owner-thread operations. Independently, releasing
// the final window-state reference from a non-owner thread calls std::terminate in every build,
// including Release. Destruction and move assignment can perform that final release and must
// remain on the owner thread.
class SdlWindow final {
  public:
    [[nodiscard]] static core::Result<SdlWindow> create(SdlRuntime& runtime,
                                                        const WindowConfig& config = {});

    ~SdlWindow();

    SdlWindow(const SdlWindow&) = delete;
    SdlWindow& operator=(const SdlWindow&) = delete;
    SdlWindow(SdlWindow&& other) noexcept;
    SdlWindow& operator=(SdlWindow&& other) noexcept;

    [[nodiscard]] WindowEvents pollEvents();
    [[nodiscard]] core::Result<DrawableSize> drawableSize() const;
    [[nodiscard]] core::Result<void> setMinimized(bool minimized);
    [[nodiscard]] core::Result<bool> minimized() const;
    // Reads the negotiated window flags. This reports what the platform actually granted, not the
    // fullscreen value the window was requested with.
    [[nodiscard]] core::Result<bool> fullscreen() const;
    [[nodiscard]] SdlWindowLease lease() const;

  private:
    explicit SdlWindow(std::shared_ptr<detail::WindowState> state) noexcept;

    std::shared_ptr<detail::WindowState> state_;
};

} // namespace cuexis::platform_sdl
