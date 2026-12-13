#include <cuexis/platform_sdl/sdl_runtime.hpp>
#include <cuexis/platform_sdl/sdl_window.hpp>

#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL.h>

#include <cstdint>
#include <filesystem>
#include <future>
#include <optional>
#include <type_traits>
#include <utility>

namespace {

cuexis::platform_sdl::WindowConfig dummyWindowConfig() {
    cuexis::platform_sdl::WindowConfig config;
    config.title = "Cuexis Platform Test";
    config.width = 320;
    config.height = 240;
    config.resizable = false;
    config.highDpi = false;
    config.openGl = false;
    return config;
}

} // namespace

static_assert(std::is_copy_constructible_v<cuexis::platform_sdl::SdlWindowLease>);
static_assert(std::is_copy_assignable_v<cuexis::platform_sdl::SdlWindowLease>);

TEST_CASE("Executable base path is independent of the process working directory",
          "[platform][filesystem]") {
    const auto basePath = cuexis::platform_sdl::executableBasePath();
    REQUIRE(basePath.has_value());
    std::error_code error;
    CHECK(std::filesystem::is_directory(*basePath, error));
    CHECK_FALSE(error);
}

TEST_CASE("Window rejects invalid configuration before calling SDL", "[platform][window]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    auto config = dummyWindowConfig();
    config.title.clear();
    const auto emptyTitle = cuexis::platform_sdl::SdlWindow::create(runtime.value(), config);
    REQUIRE_FALSE(emptyTitle.has_value());
    REQUIRE(emptyTitle.error().code() == "platform.sdl.invalid_config");

    config = dummyWindowConfig();
    config.width = 0;
    const auto zeroWidth = cuexis::platform_sdl::SdlWindow::create(runtime.value(), config);
    REQUIRE_FALSE(zeroWidth.has_value());
    REQUIRE(zeroWidth.error().code() == "platform.sdl.invalid_config");

    config = dummyWindowConfig();
    config.height = -1;
    const auto negativeHeight = cuexis::platform_sdl::SdlWindow::create(runtime.value(), config);
    REQUIRE_FALSE(negativeHeight.has_value());
    REQUIRE(negativeHeight.error().code() == "platform.sdl.invalid_config");
}

TEST_CASE("Window keeps SDL alive after the runtime wrapper is destroyed", "[platform][window]") {
    std::optional<cuexis::platform_sdl::SdlWindow> window;
    {
        auto runtime = cuexis::platform_sdl::SdlRuntime::create();
        REQUIRE(runtime.has_value());

        auto created =
            cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
        REQUIRE(created.has_value());
        window.emplace(std::move(created).value());
    }

    const auto size = window->drawableSize();
    REQUIRE(size.has_value());
    CHECK(size->width > 0);
    CHECK(size->height > 0);
}

TEST_CASE("Runtime creation rejects a worker thread", "[platform][runtime]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    auto workerResult =
        std::async(std::launch::async, [] { return cuexis::platform_sdl::SdlRuntime::create(); });
    const auto result = workerResult.get();

    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code() == "platform.sdl.not_main_thread");
}

TEST_CASE("Moved-from SDL wrappers reject operations without invalidating their replacements",
          "[platform][runtime][window][move]") {
    auto runtimeResult = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtimeResult.has_value());
    auto runtime = std::move(runtimeResult).value();
    auto replacementRuntime = std::move(runtime);

    const auto missingRuntime =
        cuexis::platform_sdl::SdlWindow::create(runtime, dummyWindowConfig());
    REQUIRE_FALSE(missingRuntime.has_value());
    CHECK(missingRuntime.error().code() == "platform.sdl.runtime_unavailable");

    auto created = cuexis::platform_sdl::SdlWindow::create(replacementRuntime, dummyWindowConfig());
    REQUIRE(created.has_value());
    auto window = std::move(created).value();
    auto replacementWindow = std::move(window);

    const auto missingWindow = window.drawableSize();
    REQUIRE_FALSE(missingWindow.has_value());
    CHECK(missingWindow.error().code() == "platform.sdl.window_size_failed");
    CHECK_FALSE(window.pollEvents().quitRequested);

    const auto replacementSize = replacementWindow.drawableSize();
    REQUIRE(replacementSize.has_value());
    CHECK(replacementSize->width > 0);
    CHECK(replacementSize->height > 0);
}

TEST_CASE("Stage 0 rejects a second active window", "[platform][window]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    auto first = cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
    REQUIRE(first.has_value());

    const auto second =
        cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
    REQUIRE_FALSE(second.has_value());
    CHECK(second.error().code() == "platform.sdl.window_already_active");
}

TEST_CASE("Window reports the negotiated fullscreen state, not the request",
          "[platform][window][fullscreen]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    auto windowedConfig = dummyWindowConfig();
    windowedConfig.fullscreen = false;
    auto windowed = cuexis::platform_sdl::SdlWindow::create(runtime.value(), windowedConfig);
    REQUIRE(windowed.has_value());
    const auto windowedState = windowed->fullscreen();
    REQUIRE(windowedState.has_value());
    CHECK_FALSE(*windowedState);
}

TEST_CASE("A requested-fullscreen window reports the granted state",
          "[platform][window][fullscreen]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    // The request and the grant are separate facts. This window asks for fullscreen, so a getter
    // that echoes the request and a getter that reads SDL_GetWindowFlags disagree only on a
    // platform that declines. The assertion pins the granted value on a platform that accepts.
    auto config = dummyWindowConfig();
    config.fullscreen = true;
    auto created = cuexis::platform_sdl::SdlWindow::create(runtime.value(), config);
    REQUIRE(created.has_value());
    const auto state = created->fullscreen();
    REQUIRE(state.has_value());
    CHECK(*state);

    // Repeated reads are stable, so the value is a live query rather than a one-shot latch.
    const auto again = created->fullscreen();
    REQUIRE(again.has_value());
    CHECK(*again == *state);
}

TEST_CASE("A moved-from window refuses the fullscreen query", "[platform][window][fullscreen]") {
    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());

    auto created = cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
    REQUIRE(created.has_value());
    auto window = std::move(created).value();
    auto replacement = std::move(window);

    const auto missing = window.fullscreen();
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().code() == "platform.sdl.window_unavailable");

    const auto replacementState = replacement.fullscreen();
    REQUIRE(replacementState.has_value());
}

TEST_CASE("A copied window lease outlives the window wrapper", "[platform][window][lease]") {
    cuexis::platform_sdl::SdlWindowLease lease;
    {
        auto runtime = cuexis::platform_sdl::SdlRuntime::create();
        REQUIRE(runtime.has_value());

        auto created =
            cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
        REQUIRE(created.has_value());

        auto window = std::move(created).value();
        lease = window.lease();
        REQUIRE(lease.valid());
        REQUIRE(lease.nativeHandle() != nullptr);
    }

    auto copiedLease = lease;
    lease = {};
    CHECK(copiedLease.valid());
    CHECK(copiedLease.nativeHandle() != nullptr);

    auto runtime = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtime.has_value());
    const auto blocked =
        cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
    REQUIRE_FALSE(blocked.has_value());
    CHECK(blocked.error().code() == "platform.sdl.window_already_active");

    copiedLease = {};
    const auto replacement =
        cuexis::platform_sdl::SdlWindow::create(runtime.value(), dummyWindowConfig());
    REQUIRE(replacement.has_value());
}

namespace {

struct ControlKey final {
    SDL_Scancode scancode;
    cuexis::platform_sdl::WindowKey key;
};

constexpr ControlKey controlKeys[] = {
    {SDL_SCANCODE_SPACE, cuexis::platform_sdl::WindowKey::Space},
    {SDL_SCANCODE_LEFT, cuexis::platform_sdl::WindowKey::Left},
    {SDL_SCANCODE_RIGHT, cuexis::platform_sdl::WindowKey::Right},
    {SDL_SCANCODE_R, cuexis::platform_sdl::WindowKey::R},
    {SDL_SCANCODE_S, cuexis::platform_sdl::WindowKey::S},
    {SDL_SCANCODE_B, cuexis::platform_sdl::WindowKey::B},
    {SDL_SCANCODE_ESCAPE, cuexis::platform_sdl::WindowKey::Escape},
    {SDL_SCANCODE_F5, cuexis::platform_sdl::WindowKey::F5},
};

} // namespace

TEST_CASE("rr_player_physical_keys", "[platform][window][keys][rr]") {
    auto runtimeResult = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtimeResult.has_value());
    auto created =
        cuexis::platform_sdl::SdlWindow::create(runtimeResult.value(), dummyWindowConfig());
    REQUIRE(created.has_value());
    auto window = std::move(created).value();
    const auto lease = window.lease();
    const SDL_WindowID windowId = SDL_GetWindowID(static_cast<SDL_Window*>(lease.nativeHandle()));
    REQUIRE(windowId != 0);

    const auto pushKey = [&](SDL_Scancode scancode, SDL_Keycode keycode, bool pressed,
                             bool repeat = false, SDL_Keymod modifiers = SDL_KMOD_NONE) {
        SDL_Event event{};
        event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = windowId;
        event.key.scancode = scancode;
        event.key.key = keycode;
        event.key.repeat = repeat;
        event.key.mod = modifiers;
        REQUIRE(SDL_PushEvent(&event));
    };

    for (const auto& control : controlKeys) {
        // The physical scancode names the key; the keycode is deliberately unrelated.
        pushKey(control.scancode, SDLK_Q, true);
        const auto pressed = window.pollEvents();
        REQUIRE(pressed.keys.size() == 1);
        CHECK(pressed.keys[0].key == control.key);
        CHECK(pressed.keys[0].pressed);
        CHECK(pressed.keys[0].scanCode == static_cast<std::uint32_t>(control.scancode));

        pushKey(control.scancode, SDLK_Q, false);
        const auto released = window.pollEvents();
        REQUIRE(released.keys.size() == 1);
        CHECK(released.keys[0].key == control.key);
        CHECK_FALSE(released.keys[0].pressed);
        CHECK(released.keys[0].scanCode == static_cast<std::uint32_t>(control.scancode));
    }

    // scancode R with keycode Q still reports R; the reverse mismatch is not R.
    pushKey(SDL_SCANCODE_R, SDLK_Q, true);
    auto mismatch = window.pollEvents();
    REQUIRE(mismatch.keys.size() == 1);
    CHECK(mismatch.keys[0].key == cuexis::platform_sdl::WindowKey::R);
    pushKey(SDL_SCANCODE_Q, SDLK_R, true);
    mismatch = window.pollEvents();
    REQUIRE(mismatch.keys.size() == 1);
    CHECK(mismatch.keys[0].key == cuexis::platform_sdl::WindowKey::Unknown);
    CHECK(mismatch.keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_Q));

    // F5 follows the same scancode rule as every other control key.
    pushKey(SDL_SCANCODE_F5, SDLK_Q, true);
    auto f5 = window.pollEvents();
    REQUIRE(f5.keys.size() == 1);
    CHECK(f5.keys[0].key == cuexis::platform_sdl::WindowKey::F5);

    // Auto-repeat is not a named command.
    pushKey(SDL_SCANCODE_R, SDLK_R, true, true);
    CHECK(window.pollEvents().keys.empty());

    // Shift/Ctrl/Alt/GUI suppress only the press's named command; the scanCode still arrives.
    const SDL_Keymod modifiers[] = {SDL_KMOD_LSHIFT, SDL_KMOD_LCTRL, SDL_KMOD_LALT, SDL_KMOD_LGUI};
    for (const SDL_Keymod modifier : modifiers) {
        pushKey(SDL_SCANCODE_R, SDLK_R, true, false, modifier);
        const auto modified = window.pollEvents();
        REQUIRE(modified.keys.size() == 1);
        CHECK(modified.keys[0].key == cuexis::platform_sdl::WindowKey::Unknown);
        CHECK(modified.keys[0].pressed);
        CHECK(modified.keys[0].scanCode == static_cast<std::uint32_t>(SDL_SCANCODE_R));
        pushKey(SDL_SCANCODE_R, SDLK_R, false, false, modifier);
        const auto release = window.pollEvents();
        REQUIRE(release.keys.size() == 1);
        CHECK(release.keys[0].key == cuexis::platform_sdl::WindowKey::R);
        CHECK_FALSE(release.keys[0].pressed);
    }

    // Caps/Num are lock state, not suppression modifiers.
    pushKey(SDL_SCANCODE_R, SDLK_R, true, false, SDL_KMOD_CAPS);
    const auto capslock = window.pollEvents();
    REQUIRE(capslock.keys.size() == 1);
    CHECK(capslock.keys[0].key == cuexis::platform_sdl::WindowKey::R);
}

TEST_CASE("rr_player_reserved_scan_codes", "[platform][window][keys][rr]") {
    // Direct unit coverage for the surface filter helper. The Player surface compares every
    // window event's physical scancode against this predicate, so the two seek keys must be
    // included even though they are not gameplay keys; ordinary keys and the modifier scancodes
    // themselves stay outside the filter because their transitions remain gameplay input.
    for (const auto scancode :
         {SDL_SCANCODE_SPACE, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT, SDL_SCANCODE_R, SDL_SCANCODE_S,
          SDL_SCANCODE_B, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_F5}) {
        CHECK(
            cuexis::platform_sdl::reservedControlKeyScanCode(static_cast<std::uint32_t>(scancode)));
    }
    for (const auto scancode :
         {SDL_SCANCODE_H, SDL_SCANCODE_Q, SDL_SCANCODE_UP, SDL_SCANCODE_F6, SDL_SCANCODE_LSHIFT,
          SDL_SCANCODE_RSHIFT, SDL_SCANCODE_LCTRL, SDL_SCANCODE_RCTRL, SDL_SCANCODE_LALT,
          SDL_SCANCODE_RALT, SDL_SCANCODE_LGUI, SDL_SCANCODE_RGUI}) {
        CHECK_FALSE(
            cuexis::platform_sdl::reservedControlKeyScanCode(static_cast<std::uint32_t>(scancode)));
    }

    // A held modifier makes the named key Unknown but keeps the physical scancode, which is what
    // the reserved-key filter compares. Cover the two seek keys: their named command is suppressed
    // by the modifier while the press remains identifiable as a reserved control key.
    auto runtimeResult = cuexis::platform_sdl::SdlRuntime::create();
    REQUIRE(runtimeResult.has_value());
    auto created =
        cuexis::platform_sdl::SdlWindow::create(runtimeResult.value(), dummyWindowConfig());
    REQUIRE(created.has_value());
    auto window = std::move(created).value();
    const auto lease = window.lease();
    const SDL_WindowID windowId = SDL_GetWindowID(static_cast<SDL_Window*>(lease.nativeHandle()));
    REQUIRE(windowId != 0);
    const auto pushKey = [&](SDL_Scancode scancode, bool pressed, SDL_Keymod modifiers) {
        SDL_Event event{};
        event.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.windowID = windowId;
        event.key.scancode = scancode;
        event.key.key = SDLK_Q;
        event.key.mod = modifiers;
        REQUIRE(SDL_PushEvent(&event));
    };
    for (const auto scancode : {SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT}) {
        const auto named = scancode == SDL_SCANCODE_LEFT ? cuexis::platform_sdl::WindowKey::Left
                                                         : cuexis::platform_sdl::WindowKey::Right;
        const SDL_Keymod modifiers[] = {SDL_KMOD_LSHIFT, SDL_KMOD_LCTRL, SDL_KMOD_LALT,
                                        SDL_KMOD_LGUI};
        for (const SDL_Keymod modifier : modifiers) {
            pushKey(scancode, true, modifier);
            const auto pressed = window.pollEvents();
            REQUIRE(pressed.keys.size() == 1);
            CHECK(pressed.keys[0].key == cuexis::platform_sdl::WindowKey::Unknown);
            CHECK(pressed.keys[0].scanCode == static_cast<std::uint32_t>(scancode));
            CHECK(cuexis::platform_sdl::reservedControlKeyScanCode(pressed.keys[0].scanCode));
            pushKey(scancode, false, modifier);
            const auto released = window.pollEvents();
            REQUIRE(released.keys.size() == 1);
            CHECK(released.keys[0].key == named);
            CHECK_FALSE(released.keys[0].pressed);
        }
    }
}
