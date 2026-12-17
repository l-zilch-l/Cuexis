#include "player_options.hpp"

#include <numeric>
#include <string>
#include <string_view>

namespace cuexis::player {
namespace {

[[nodiscard]] auto requirePathArgument(int& index, int argumentCount, char** arguments,
                                       std::string_view code, std::string_view message)
    -> core::Result<std::filesystem::path> {
    if (++index >= argumentCount || std::string_view{arguments[index]}.empty() ||
        std::string_view{arguments[index]}.starts_with("--")) {
        return core::unexpected(core::Error{std::string{code}, std::string{message}});
    }
    return std::filesystem::path{arguments[index]};
}

[[nodiscard]] auto unknownArgument(std::string message) -> core::Error {
    return core::Error{"player.arguments.unknown", std::move(message)};
}

// Parses one --rotate argv value. Only the four exact quarter turns are accepted; the contract
// rejects values with signs, whitespace, or extra characters instead of normalizing them.
[[nodiscard]] auto parseRotation(std::string_view value) -> core::Result<std::uint16_t> {
    if (value == "0")
        return std::uint16_t{0};
    if (value == "90")
        return std::uint16_t{90};
    if (value == "180")
        return std::uint16_t{180};
    if (value == "270")
        return std::uint16_t{270};
    return core::unexpected(unknownArgument("The rotate option accepts 0, 90, 180 or 270"));
}

// Parses one --aspect argv value: `auto` or an unrotated W:H ratio. Each segment is 1-10 ASCII
// decimal digits, the value is in 1..2147483647, leading zeros are accepted, and the stored ratio
// is reduced. The syntax is validated here, before any window exists.
[[nodiscard]] auto parseAspect(std::string_view value) -> core::Result<PlayerAspectOption> {
    if (value == "auto") {
        PlayerAspectOption option{};
        option.automatic = true;
        return option;
    }
    const auto separator = value.find(':');
    if (separator == std::string_view::npos ||
        value.find(':', separator + 1) != std::string_view::npos)
        return core::unexpected(unknownArgument("The aspect option accepts auto or W:H"));
    const auto widthText = value.substr(0, separator);
    const auto heightText = value.substr(separator + 1);
    const auto decimal = [](std::string_view text) {
        return text.size() >= 1 && text.size() <= 10 &&
               text.find_first_not_of("0123456789") == std::string_view::npos;
    };
    if (!decimal(widthText) || !decimal(heightText))
        return core::unexpected(unknownArgument("The aspect ratio must be two decimal numbers"));
    const auto parseSegment = [](std::string_view text) -> std::uint64_t {
        std::uint64_t valueOut = 0;
        for (const char digit : text)
            valueOut = valueOut * 10 + static_cast<std::uint64_t>(digit - '0');
        return valueOut;
    };
    const auto width = parseSegment(widthText);
    const auto height = parseSegment(heightText);
    if (width < 1 || width > 2147483647U || height < 1 || height > 2147483647U)
        return core::unexpected(unknownArgument("The aspect ratio is outside 1..2147483647"));
    const auto divisor = std::gcd(width, height);
    PlayerAspectOption option{};
    option.width = static_cast<std::uint32_t>(width / divisor);
    option.height = static_cast<std::uint32_t>(height / divisor);
    return option;
}

} // namespace

auto playerUsageText() -> std::string_view {
    return "usage: cuexis_player [--chart PATH | --project PATH [--entry PATH] | --cxc PATH "
           "[--entry PATH]]\n"
           "                     [--judge [--keymap PATH]]\n"
           "                     [--aspect auto|W:H] [--rotate 0|90|180|270]\n"
           "                     [--mode chart|host|audio] [--show-fps] [--debug-axes]\n"
           "                     [--smoke-test | --audio-smoke-test]\n"
           "                     [--frame-stats PATH] [--shader-cache-dir PATH]\n"
           "                     [--help]\n"
           "\n"
           "  --chart PATH        play one chart source\n"
           "  --project PATH      open a project directory or cuexis.project.json\n"
           "  --cxc PATH          open a CXC package\n"
           "  --entry PATH        relative entry path for a project or CXC source\n"
           "  --judge             request the formal judgement path (release table required)\n"
           "  --keymap PATH       judgement keymap file; only valid with --judge\n"
           "  --aspect auto|W:H   startup frame aspect; auto picks the largest declared ratio\n"
           "  --rotate 0|90|180|270  startup rotation in quarter turns\n"
           "  --frame-stats PATH  export frame diagnostics; normal playback only\n"
           "  --help              print this text and exit 0\n";
}

auto parsePlayerOptions(int argumentCount, char** arguments) -> core::Result<PlayerOptions> {
    PlayerOptions options;
    for (int index = 1; index < argumentCount; ++index) {
        const std::string_view argument{arguments[index]};
        if (argument == "--gameplay-packed") {
            auto path =
                requirePathArgument(index, argumentCount, arguments, "player.arguments.unknown",
                                    "Gameplay Packed option requires a path");
            if (!path)
                return core::unexpected(std::move(path.error()));
            if (options.gameplayPacked)
                return core::unexpected(
                    core::Error{"player.arguments.unknown", "Duplicate Gameplay Packed option"});
            options.gameplayPacked = std::move(*path);
            continue;
        }
        if (argument == "--show-fps") {
            options.showFps = true;
            continue;
        }
        if (argument == "--debug-axes") {
            options.debugAxes = true;
            continue;
        }
        if (argument == "--execution-test-only") {
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            if (options.executionTestOnly)
                return core::unexpected(core::Error{"player.arguments.unknown",
                                                    "Duplicate execution test-only option"});
            options.executionTestOnly = true;
            continue;
#else
            return core::unexpected(core::Error{"player.candidate.disabled",
                                                "Execution requires the candidate SDK flavor"});
#endif
        }
        if (argument == "--smoke-test") {
            options.smokeTest = true;
            continue;
        }
        if (argument == "--audio-smoke-test") {
            options.audioSmokeTest = true;
            continue;
        }
        if (argument == "--judge") {
            if (options.judge)
                return core::unexpected(
                    unknownArgument("The judge option may only be provided once"));
            options.judge = true;
            continue;
        }
        if (argument == "--rotate") {
            if (options.rotationSpecified)
                return core::unexpected(
                    unknownArgument("The rotate option may only be provided once"));
            if (++index >= argumentCount || std::string_view{arguments[index]}.empty() ||
                std::string_view{arguments[index]}.starts_with("--"))
                return core::unexpected(unknownArgument("The rotate option requires a value"));
            auto rotation = parseRotation(arguments[index]);
            if (!rotation)
                return core::unexpected(std::move(rotation.error()));
            options.rotationDegrees = *rotation;
            options.rotationSpecified = true;
            continue;
        }
        if (argument == "--aspect") {
            if (options.aspect.has_value())
                return core::unexpected(
                    unknownArgument("The aspect option may only be provided once"));
            if (++index >= argumentCount || std::string_view{arguments[index]}.empty() ||
                std::string_view{arguments[index]}.starts_with("--"))
                return core::unexpected(unknownArgument("The aspect option requires a value"));
            auto aspect = parseAspect(arguments[index]);
            if (!aspect)
                return core::unexpected(std::move(aspect.error()));
            options.aspect = *aspect;
            continue;
        }
        if (argument == "--keymap") {
            if (options.keymapPath.has_value())
                return core::unexpected(
                    unknownArgument("The keymap option may only be provided once"));
            auto path =
                requirePathArgument(index, argumentCount, arguments, "player.arguments.unknown",
                                    "The keymap option requires a path");
            if (!path)
                return core::unexpected(std::move(path.error()));
            options.keymapPath = std::move(*path);
            continue;
        }
        if (argument == "--entry") {
            if (options.entryPath.has_value())
                return core::unexpected(
                    unknownArgument("The entry option may only be provided once"));
            if (options.chartPath.has_value())
                return core::unexpected(
                    unknownArgument("The entry option is not available for --chart"));
            auto path =
                requirePathArgument(index, argumentCount, arguments, "player.arguments.unknown",
                                    "The entry option requires a path");
            if (!path)
                return core::unexpected(std::move(path.error()));
            if (path->is_absolute())
                return core::unexpected(
                    unknownArgument("The entry option requires a relative path"));
            for (const auto& component : *path) {
                if (component == "..")
                    return core::unexpected(
                        unknownArgument("The entry option must stay inside the source root"));
            }
            options.entryPath = path->generic_string();
            continue;
        }
        if (argument == "--mode") {
            if (options.clock.has_value()) {
                return core::unexpected(core::Error{"player.arguments.duplicate_mode",
                                                    "The mode option may only be provided once"});
            }
            if (++index >= argumentCount || std::string_view{arguments[index]}.empty() ||
                std::string_view{arguments[index]}.starts_with("--")) {
                return core::unexpected(core::Error{"player.arguments.mode_value_missing",
                                                    "The mode option requires a value"});
            }
            const std::string_view value{arguments[index]};
            if (value == "chart") {
                options.clock = PlayerClockOption::Chart;
            } else if (value == "host") {
                options.clock = PlayerClockOption::Host;
            } else if (value == "audio") {
                options.clock = PlayerClockOption::Audio;
            } else {
                return core::unexpected(core::Error{"player.arguments.mode_unknown",
                                                    "The mode option accepts chart, host, or audio"}
                                            .withContext("value", std::string{value}));
            }
            continue;
        }
        if (argument == "--gameplay-configuration" || argument == "--gameplay-config-budget" ||
            argument == "--gameplay-h-step" || argument == "--gameplay-presentation-step" ||
            argument == "--gameplay-key" || argument == "--execution-tail-input-deadline") {
#if !defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
            return core::unexpected(core::Error{"player.candidate.disabled",
                                                "Gameplay requires the candidate SDK flavor"});
#else
            auto value =
                requirePathArgument(index, argumentCount, arguments, "player.arguments.unknown",
                                    "Gameplay option requires a value");
            if (!value)
                return core::unexpected(std::move(value.error()));
            const auto text = value->generic_string();
            if (argument == "--gameplay-key") {
                options.gameplayKeys.push_back(text);
            } else if (argument == "--gameplay-configuration") {
                if (options.gameplayConfiguration)
                    return core::unexpected(
                        core::Error{"player.arguments.unknown", "Duplicate Gameplay option"});
                options.gameplayConfiguration = *value;
            } else {
                auto& field = argument == "--execution-tail-input-deadline"
                                  ? options.executionTailDeadline
                              : argument == "--gameplay-config-budget" ? options.gameplayBudget
                              : argument == "--gameplay-h-step"        ? options.gameplayHStep
                                                                       : options.gameplayTStep;
                if (field)
                    return core::unexpected(
                        core::Error{"player.arguments.unknown", "Duplicate Gameplay option"});
                field = text;
            }
            continue;
#endif
        }
        if (argument == "--candidate-entry") {
#ifndef CUEXIS_EXPERIMENTAL_BUILD
            return core::unexpected(core::Error{"player.candidate.disabled",
                                                "Candidate entry requires an experimental build"});
#else
            if (options.candidateEntry) {
                return core::unexpected(core::Error{"player.arguments.duplicate_candidate_entry",
                                                    "Candidate entry may only be provided once"});
            }
            auto path = requirePathArgument(index, argumentCount, arguments,
                                            "player.arguments.candidate_entry_missing",
                                            "Candidate entry requires a relative entry path");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.candidateEntry = path->generic_string();
            continue;
#endif
        }
        if (argument == "--cxc") {
            if (options.cxcPath) {
                return core::unexpected(core::Error{"player.arguments.duplicate_cxc",
                                                    "CXC locator may only be provided once"});
            }
            auto path = requirePathArgument(index, argumentCount, arguments,
                                            "player.arguments.cxc_path_missing",
                                            "CXC requires a package path");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.cxcPath = std::move(*path);
            continue;
        }
        if (argument == "--chart") {
            if (options.chartPath.has_value()) {
                return core::unexpected(core::Error{"player.arguments.duplicate_chart",
                                                    "The chart option may only be provided once"});
            }
            auto path = requirePathArgument(index, argumentCount, arguments,
                                            "player.arguments.chart_path_missing",
                                            "The chart option requires a path");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.chartPath = std::move(*path);
            continue;
        }
        if (argument == "--project") {
            if (options.projectPath.has_value()) {
                return core::unexpected(
                    core::Error{"player.arguments.duplicate_project",
                                "The project option may only be provided once"});
            }
            auto path = requirePathArgument(index, argumentCount, arguments,
                                            "player.arguments.project_path_missing",
                                            "The project option requires a directory or "
                                            "cuexis.project.json path");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.projectPath = std::move(*path);
            continue;
        }
        if (argument == "--shader-cache-dir") {
            if (options.shaderCacheDirectory.has_value()) {
                return core::unexpected(
                    core::Error{"player.arguments.duplicate_shader_cache_dir",
                                "The shader cache directory option may only be provided once"});
            }
            auto path = requirePathArgument(index, argumentCount, arguments,
                                            "player.arguments.shader_cache_dir_missing",
                                            "The shader cache directory option requires a path");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.shaderCacheDirectory = std::move(*path);
            continue;
        }
        if (argument == "--frame-stats") {
            if (options.frameStatsPrefix.has_value()) {
                return core::unexpected(
                    core::Error{"player.arguments.duplicate_frame_stats",
                                "The frame stats option may only be provided once"});
            }
            auto path = requirePathArgument(
                index, argumentCount, arguments, "player.arguments.frame_stats_path_missing",
                "The frame stats option requires an artifact path prefix");
            if (!path) {
                return core::unexpected(std::move(path.error()));
            }
            options.frameStatsPrefix = std::move(*path);
            continue;
        }

        return core::unexpected(
            core::Error{"player.arguments.unknown", "Unknown command-line argument"}.withContext(
                "argument", std::string{argument}));
    }
    const bool hasSource = options.chartPath.has_value() || options.projectPath.has_value() ||
                           options.cxcPath.has_value();
    if (options.judge && !hasSource)
        return core::unexpected(core::Error{"player.arguments.source_required",
                                            "Formal judgement requires exactly one source"});
    if (options.keymapPath && !options.judge)
        return core::unexpected(
            unknownArgument("The keymap option is only available with --judge"));
    if (options.aspect && !hasSource)
        return core::unexpected(unknownArgument("The aspect option requires a source"));
    if (options.entryPath && !options.projectPath && !options.cxcPath)
        return core::unexpected(
            unknownArgument("The entry option requires a project or CXC source"));
    if (options.chartPath.has_value() && options.projectPath.has_value()) {
        return core::unexpected(
            core::Error{"player.arguments.project_chart_conflict",
                        "The project and chart options are mutually exclusive"});
    }
    if (options.cxcPath && (options.chartPath || options.projectPath)) {
        return core::unexpected(core::Error{"player.arguments.source_conflict",
                                            "CXC, project and chart locators are exclusive"});
    }
    if (options.candidateEntry && (!options.projectPath && !options.cxcPath)) {
        return core::unexpected(core::Error{"player.arguments.candidate_source_required",
                                            "Candidate entry requires project or CXC locator"});
    }
    // The execution test line owns its own host diagnostics and exports no FrameDiagnostics
    // artifacts, so accepting --frame-stats there would silently ignore the request (RR-F418).
    // Its host also cannot consume a framing selection request yet, so a startup aspect request is
    // refused instead of being silently dropped; the startup rotation is carried by the physical
    // target and is therefore accepted.
    if (options.executionTestOnly && options.frameStatsPrefix) {
        return core::unexpected(
            unknownArgument("The frame stats option is unavailable for execution test mode"));
    }
    if (options.executionTestOnly && options.aspect) {
        return core::unexpected(
            unknownArgument("The aspect option is unavailable for execution test mode"));
    }
    const bool gameplay = options.gameplayConfiguration || options.gameplayBudget ||
                          options.gameplayHStep || options.gameplayTStep ||
                          !options.gameplayKeys.empty();
    if ((gameplay || options.executionTestOnly) &&
        (!options.candidateEntry || !options.gameplayConfiguration || !options.gameplayBudget ||
         (!options.executionTestOnly && (!options.gameplayHStep || !options.gameplayTStep))))
        return core::unexpected(
            core::Error{"player.arguments.unknown",
                        "Gameplay requires explicit entry, configuration, budget and H/T steps"});
    if (gameplay && (options.smokeTest || options.audioSmokeTest))
        return core::unexpected(core::Error{"player.arguments.unknown",
                                            "Legacy smoke clock is unavailable for Gameplay"});
    if (options.executionTestOnly && (options.gameplayHStep || options.gameplayTStep))
        return core::unexpected(core::Error{
            "player.arguments.unknown", "Execution derives real Tick positions from its clock"});
    if (options.executionTailDeadline && !options.executionTestOnly)
        return core::unexpected(
            core::Error{"player.arguments.unknown", "Tail options require execution test mode"});
    if (options.gameplayPacked && !options.executionTestOnly)
        return core::unexpected(core::Error{
            "player.arguments.unknown", "Separate Gameplay Packed requires execution test mode"});
    if (options.smokeTest && options.audioSmokeTest) {
        return core::unexpected(core::Error{"player.arguments.smoke_test_conflict",
                                            "Smoke test modes are mutually exclusive"});
    }
    return options;
}

} // namespace cuexis::player
