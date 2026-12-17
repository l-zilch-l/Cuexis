#pragma once

// Command-line options for the reference Player. This file has no SDL or OpenGL types.

#include <cuexis/core/result.hpp>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cuexis::player {

// Names the clock for the startup Load, mirroring playback::PlaybackMode without depending on
// the Playback headers.
enum class PlayerClockOption : std::uint8_t {
    Chart = 1,
    Host = 2,
    Audio = 3,
};

// The startup frame request. `automatic` selects the largest declared aspect available for the
// current drawable, otherwise the reduced W:H ratio is the unrotated author ratio. The ratio is
// reduced at parse time so equal spellings compare equal without floating point.
struct PlayerAspectOption final {
    bool automatic{false};
    std::uint32_t width{0};
    std::uint32_t height{0};
    friend auto operator==(const PlayerAspectOption&, const PlayerAspectOption&) -> bool = default;
};

struct PlayerOptions final {
    bool smokeTest{};
    bool audioSmokeTest{};
    bool executionTestOnly{};
    bool debugAxes{};
    bool showFps{};
    // Formal judgement request. The window Player only carries the request here; the release
    // support table decides whether this build has a verified row.
    bool judge{};
    std::optional<std::string> executionTailDeadline;
    std::optional<std::filesystem::path> chartPath;
    std::optional<std::filesystem::path> projectPath;
    std::optional<std::filesystem::path> cxcPath;
    // Validated relative entry path for a project/CXC source. Selection itself belongs to the
    // content reader path; this field only records the parsed startup request.
    std::optional<std::string> entryPath;
    std::optional<std::filesystem::path> keymapPath;
    std::optional<PlayerAspectOption> aspect;
    // Startup rotation in degrees; only 0/90/180/270 are accepted, omitted is 0. The separate flag
    // records that the option was spelled so a repeated `--rotate 0` is still a duplicate.
    std::uint16_t rotationDegrees{0};
    bool rotationSpecified{false};
    std::optional<std::string> candidateEntry;
    std::optional<std::filesystem::path> gameplayConfiguration;
    std::optional<std::filesystem::path> gameplayPacked;
    std::optional<std::string> gameplayBudget, gameplayHStep, gameplayTStep;
    std::vector<std::string> gameplayKeys;
    // The clock the startup Load names. Switching between content with and without an audio track
    // is an explicit choice, so it is named here instead of probed from a failed load. Kept as a
    // plain enum so this header stays free of Playback types.
    std::optional<PlayerClockOption> clock;
    std::optional<std::filesystem::path> frameStatsPrefix;
    std::optional<std::filesystem::path> shaderCacheDirectory;
};

// The complete startup syntax, printed for --help on stdout and after a mixed --help invocation.
[[nodiscard]] auto playerUsageText() -> std::string_view;

[[nodiscard]] auto parsePlayerOptions(int argumentCount, char** arguments)
    -> core::Result<PlayerOptions>;

} // namespace cuexis::player
