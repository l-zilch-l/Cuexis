// rr_player_startup: startup syntax and help behavior for the candidate window Player. The
// process-level window/exit-code matrix is registered by T-15 in this target as well; these pure
// cases prove that every syntax decision is made before a window exists.

#include "player_options.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace {

[[nodiscard]] auto parse(std::vector<std::string> arguments)
    -> cuexis::core::Result<cuexis::player::PlayerOptions> {
    arguments.insert(arguments.begin(), std::string{"cuexis_player"});
    std::vector<char*> pointers;
    pointers.reserve(arguments.size());
    for (auto& argument : arguments)
        pointers.push_back(argument.data());
    return cuexis::player::parsePlayerOptions(static_cast<int>(pointers.size()), pointers.data());
}

} // namespace

TEST_CASE("rr_player_startup", "[player][rr][startup][cli]") {
    using cuexis::player::parsePlayerOptions;
    (void)&parsePlayerOptions;

    SECTION("help text names every startup option and is not a parser argument") {
        const auto usage = cuexis::player::playerUsageText();
        CHECK_FALSE(usage.empty());
        CHECK(usage.find("--chart") != std::string_view::npos);
        CHECK(usage.find("--aspect") != std::string_view::npos);
        CHECK(usage.find("--rotate") != std::string_view::npos);
        CHECK(usage.find("--keymap") != std::string_view::npos);
        CHECK(usage.find("--judge") != std::string_view::npos);
        CHECK(usage.find("--help") != std::string_view::npos);
        // main() answers --help before parsePlayerOptions, so the parser sees it as unknown.
        const auto help = parse({"--help"});
        REQUIRE_FALSE(help);
        CHECK(help.error().code() == "player.arguments.unknown");
    }

    SECTION("aspect accepts auto and a reduced W:H ratio only with a source") {
        auto autoAspect = parse({"--chart", "main.chart.json", "--aspect", "auto"});
        REQUIRE(autoAspect);
        REQUIRE(autoAspect->aspect.has_value());
        CHECK(autoAspect->aspect->automatic);

        auto ratio = parse({"--project", "project", "--aspect", "42:18"});
        REQUIRE(ratio);
        REQUIRE(ratio->aspect.has_value());
        CHECK(ratio->aspect->width == 7);
        CHECK(ratio->aspect->height == 3);

        const auto missingSource = parse({"--aspect", "auto"});
        REQUIRE_FALSE(missingSource);
        CHECK(missingSource.error().code() == "player.arguments.unknown");

        for (const auto& bad : {"1:0", "0:1", "abc", "1:2:3", "12345678901:1", "1:2147483648"}) {
            const auto result = parse({"--chart", "main.chart.json", "--aspect", bad});
            INFO(bad);
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "player.arguments.unknown");
        }

        const auto duplicate =
            parse({"--chart", "main.chart.json", "--aspect", "auto", "--aspect", "1:1"});
        REQUIRE_FALSE(duplicate);
        CHECK(duplicate.error().code() == "player.arguments.unknown");
    }

    SECTION("rotate accepts the four quarter turns and needs no source") {
        for (const auto& [text, degrees] :
             {std::pair{"0", std::uint16_t{0}}, std::pair{"90", std::uint16_t{90}},
              std::pair{"180", std::uint16_t{180}}, std::pair{"270", std::uint16_t{270}}}) {
            const auto result = parse({"--rotate", text});
            INFO(text);
            REQUIRE(result);
            CHECK(result->rotationDegrees == degrees);
        }
        for (const auto& bad : {"45", "-90", "90 ", "270x", ""}) {
            const auto result = parse({"--rotate", bad});
            INFO(bad);
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "player.arguments.unknown");
        }
        const auto duplicate = parse({"--rotate", "0", "--rotate", "90"});
        REQUIRE_FALSE(duplicate);
        CHECK(duplicate.error().code() == "player.arguments.unknown");
    }

    SECTION("judge requires one source and rejects value spellings or duplicates") {
        const auto noSource = parse({"--judge"});
        REQUIRE_FALSE(noSource);
        CHECK(noSource.error().code() == "player.arguments.source_required");

        auto judged = parse({"--chart", "main.chart.json", "--judge"});
        REQUIRE(judged);
        CHECK(judged->judge);

        for (const auto& bad : {"--judge=true", "--judge=false"}) {
            const auto result = parse({"--chart", "main.chart.json", bad});
            INFO(bad);
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "player.arguments.unknown");
        }
        const auto duplicate = parse({"--chart", "main.chart.json", "--judge", "--judge"});
        REQUIRE_FALSE(duplicate);
        CHECK(duplicate.error().code() == "player.arguments.unknown");
    }

    SECTION("keymap is a single path accepted only with judge") {
        const auto withoutJudge = parse({"--chart", "main.chart.json", "--keymap", "keys.json"});
        REQUIRE_FALSE(withoutJudge);
        CHECK(withoutJudge.error().code() == "player.arguments.unknown");

        auto keymapped = parse({"--chart", "main.chart.json", "--judge", "--keymap", "keys.json"});
        REQUIRE(keymapped);
        REQUIRE(keymapped->keymapPath.has_value());
        CHECK(keymapped->keymapPath->generic_string() == "keys.json");

        const auto duplicate =
            parse({"--chart", "main.chart.json", "--judge", "--keymap", "a", "--keymap", "b"});
        REQUIRE_FALSE(duplicate);
        CHECK(duplicate.error().code() == "player.arguments.unknown");
    }

    SECTION("entry is a single relative project or CXC value") {
        auto entry = parse({"--project", "project", "--entry", "charts/main.json"});
        REQUIRE(entry);
        REQUIRE(entry->entryPath.has_value());
        CHECK(*entry->entryPath == "charts/main.json");

        auto cxcEntry = parse({"--cxc", "package.cxc", "--entry", "charts/main.json"});
        REQUIRE(cxcEntry);
        REQUIRE(cxcEntry->entryPath.has_value());

        const auto chartEntry =
            parse({"--chart", "main.chart.json", "--entry", "charts/main.json"});
        REQUIRE_FALSE(chartEntry);
        CHECK(chartEntry.error().code() == "player.arguments.unknown");

        const auto absolute = parse({"--project", "project", "--entry", "C:/charts/main.json"});
        REQUIRE_FALSE(absolute);
        CHECK(absolute.error().code() == "player.arguments.unknown");

        const auto duplicate = parse({"--project", "project", "--entry", "a", "--entry", "b"});
        REQUIRE_FALSE(duplicate);
        CHECK(duplicate.error().code() == "player.arguments.unknown");
    }

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    SECTION("frame stats is refused on the execution test line instead of being ignored") {
        // RR-F418: the execution test line owns its own host diagnostics and exports no
        // FrameDiagnostics artifacts, so accepting the option there silently dropped it. The
        // combination is refused before any window or device exists.
        const auto rejected = parse({"--execution-test-only", "--frame-stats", "out/stats"});
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "player.arguments.unknown");
        CHECK(rejected.error().message() ==
              "The frame stats option is unavailable for execution test mode");

        // The same observation option stays valid for normal playback.
        auto normal = parse({"--chart", "main.chart.json", "--frame-stats", "out/stats"});
        REQUIRE(normal);
        REQUIRE(normal->frameStatsPrefix.has_value());
        CHECK(normal->frameStatsPrefix->generic_string() == "out/stats");

        // A plain execution request without the observation option still reaches the gameplay
        // admission check, so the new refusal is scoped to the option combination.
        const auto executionOnly = parse({"--execution-test-only"});
        REQUIRE_FALSE(executionOnly);
        CHECK(executionOnly.error().code() == "player.arguments.unknown");
        CHECK(executionOnly.error().message().find("Gameplay requires") != std::string::npos);
    }

    SECTION("aspect is refused on the execution test line while rotate stays accepted") {
        // The execution host does not consume a framing selection request yet, so an accepted
        // startup aspect would be silently dropped (the same class of defect as RR-F418). The
        // rotation travels in the physical target and stays accepted.
        const auto rejected =
            parse({"--chart", "main.chart.json", "--execution-test-only", "--aspect", "auto"});
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "player.arguments.unknown");
        CHECK(rejected.error().message() ==
              "The aspect option is unavailable for execution test mode");

        const auto rotated =
            parse({"--chart", "main.chart.json", "--execution-test-only", "--rotate", "90"});
        REQUIRE_FALSE(rotated);
        CHECK(rotated.error().code() == "player.arguments.unknown");
        // Rejected by the gameplay admission rule, not by the rotation itself.
        CHECK(rotated.error().message().find("Gameplay requires") != std::string::npos);
    }
#endif
}
