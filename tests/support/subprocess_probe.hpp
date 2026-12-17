#pragma once

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#if defined(_WIN32)
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;
#endif

namespace cuexis::test_support {

inline constexpr int probeTerminateExitCode = 91;
inline constexpr int probeUnavailableExitCode = 77;
inline constexpr std::string_view probeModeEnvironment = "CUEXIS_LIFECYCLE_PROBE_MODE";
inline constexpr std::string_view probeMarkerEnvironment = "CUEXIS_LIFECYCLE_PROBE_MARKER";

struct ProbeResult final {
    int exitCode{-1};
    std::string marker;
};

[[nodiscard]] inline auto processId() noexcept -> long {
#if defined(_WIN32)
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(getpid());
#endif
}

[[nodiscard]] inline auto uniqueMarkerPath(std::string_view mode) -> std::filesystem::path {
    static std::atomic<std::uint64_t> sequence{0};
    const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
    std::ostringstream name;
    name << "cuexis_probe_" << processId() << '_' << timestamp << '_' << sequence.fetch_add(1)
         << '_' << mode << ".txt";
    return std::filesystem::temp_directory_path() / name.str();
}

[[nodiscard]] inline auto readEnvironment(std::string_view name) -> std::optional<std::string> {
    const std::string key{name};
#if defined(_MSC_VER)
    char* value = nullptr;
    std::size_t size = 0;
    if (::_dupenv_s(&value, &size, key.c_str()) != 0 || value == nullptr) {
        return std::nullopt;
    }
    std::string result{value};
    std::free(value);
    return result;
#else
    const char* value = std::getenv(key.c_str());
    return value == nullptr ? std::nullopt : std::optional<std::string>{value};
#endif
}

inline void setEnvironment(std::string_view name, std::string_view value) {
    const std::string key{name};
    const std::string text{value};
#if defined(_WIN32)
    (void)_putenv_s(key.c_str(), text.c_str());
#else
    (void)::setenv(key.c_str(), text.c_str(), 1);
#endif
}

inline void unsetEnvironment(std::string_view name) {
    const std::string key{name};
#if defined(_WIN32)
    (void)_putenv_s(key.c_str(), "");
#else
    (void)::unsetenv(key.c_str());
#endif
}

class ScopedEnvironment final {
  public:
    ScopedEnvironment(std::string_view name, std::string_view value)
        : name_(name), previous_(readEnvironment(name)) {
        setEnvironment(name_, value);
    }

    ScopedEnvironment(const ScopedEnvironment&) = delete;
    auto operator=(const ScopedEnvironment&) -> ScopedEnvironment& = delete;

    ~ScopedEnvironment() {
        if (previous_.has_value()) {
            setEnvironment(name_, *previous_);
        } else {
            unsetEnvironment(name_);
        }
    }

  private:
    std::string name_;
    std::optional<std::string> previous_;
};

[[nodiscard]] inline auto normalizeProcessStatus(int status) noexcept -> int {
#if defined(_WIN32)
    return status;
#else
    if (status == -1) {
        return -1;
    }
    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }
    if (WIFSIGNALED(status)) {
        return 128 + WTERMSIG(status);
    }
    return -1;
#endif
}

#if !defined(_WIN32)
[[nodiscard]] inline auto spawnProbeAndWait(const std::string& executable,
                                            const std::string& childArgument) noexcept -> int {
    std::vector<char> executableBuffer(executable.begin(), executable.end());
    std::vector<char> argumentBuffer(childArgument.begin(), childArgument.end());
    executableBuffer.push_back('\0');
    argumentBuffer.push_back('\0');
    char* arguments[] = {executableBuffer.data(), argumentBuffer.data(), nullptr};
    pid_t child = -1;
    if (::posix_spawn(&child, executableBuffer.data(), nullptr, nullptr, arguments, environ) != 0) {
        return -1;
    }

    int status = 0;
    pid_t waited = -1;
    do {
        waited = ::waitpid(child, &status, 0);
    } while (waited == -1 && errno == EINTR);
    return waited == -1 ? -1 : normalizeProcessStatus(status);
}
#endif

[[nodiscard]] inline auto runProbe(const std::filesystem::path& executable, std::string_view mode,
                                   std::string_view hiddenTag) -> ProbeResult {
    const auto markerPath = uniqueMarkerPath(mode);
    std::error_code removeError;
    std::filesystem::remove(markerPath, removeError);

    auto executableText = executable.string();
    if (executableText.size() >= 2 && executableText.front() == '"' &&
        executableText.back() == '"') {
        executableText = executableText.substr(1, executableText.size() - 2);
    }
    const auto markerText = markerPath.string();
    const ScopedEnvironment modeEnvironment{probeModeEnvironment, mode};
    const ScopedEnvironment markerEnvironment{probeMarkerEnvironment, markerText};

    int exitCode = -1;
#if defined(_WIN32)
    const std::string tag{hiddenTag};
    const auto spawned =
        ::_spawnl(_P_WAIT, executableText.c_str(), executableText.c_str(), tag.c_str(), nullptr);
    exitCode = spawned == -1 ? -1 : static_cast<int>(spawned);
#else
    const std::string tag{hiddenTag};
    exitCode = spawnProbeAndWait(executableText, tag);
#endif

    std::ifstream markerInput{markerPath, std::ios::binary};
    std::ostringstream marker;
    marker << markerInput.rdbuf();
    markerInput.close();
    std::filesystem::remove(markerPath, removeError);
    return ProbeResult{exitCode, marker.str()};
}

inline void appendMarker(const char* path, std::string_view text) noexcept {
    if (path == nullptr || path[0] == '\0') {
        return;
    }
#if defined(_MSC_VER)
    std::FILE* marker = nullptr;
    if (fopen_s(&marker, path, "ab") != 0 || marker == nullptr) {
        return;
    }
#else
    std::FILE* marker = std::fopen(path, "ab");
    if (marker == nullptr) {
        return;
    }
#endif
    (void)std::fwrite(text.data(), sizeof(char), text.size(), marker);
    (void)std::fclose(marker);
}

inline void installTerminateProbe() noexcept {
    (void)std::set_terminate([]() noexcept { std::_Exit(probeTerminateExitCode); });
}

} // namespace cuexis::test_support
