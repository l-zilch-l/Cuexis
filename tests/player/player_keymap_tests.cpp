// rr_player_keymap / rr_player_support_rows: the formal keymap file reader, logical-pair
// validation and the release support table. The formal release table is empty, so these cases
// admit through the named test-only fixture row rr.keyboard.fixture.v1 with the same match and
// validation functions a future release row must use. The fixture row lives only in this test
// target; no production translation unit references its identifier.

#include "player_keymap.hpp"
#include "player_options.hpp"

#include <cuexis/core/diagnostic.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/json/schema.hpp>
#include <cuexis/json/value.hpp>

#include <SDL3/SDL.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using cuexis::player::PlayerContentIdentity;
using cuexis::player::PlayerJudgementAdmission;
using cuexis::player::PlayerKeyboardAssignment;
using cuexis::player::PlayerKeymap;
using cuexis::player::PlayerLogicalInputPair;
using cuexis::player::PlayerSupportRow;

const PlayerSupportRow fixtureRow{
    .id = "rr.keyboard.fixture.v1",
    .evidenceId = "t15-batch-b-fixture",
    .sourceKind = "chart",
    .encodingVersion = "5",
    .authorProfile = "rr.keyboard.fixture.author.v1",
    .gameplayVersion = "3",
    .executionProfile = "rr.keyboard.fixture.execution.v1",
    .audioBackend = "dummy",
    .clock = "chart",
    .keyboardDiscrete = true,
    .maxLogicalChannels = 7,
    .deviceConstraint = "headless",
    .latePolicyDomain = "scheduling",
    .queueCapacity = 4096,
    .resultCapacity = 4096,
    .decodeBytes = 131072,
};

const PlayerContentIdentity fixtureIdentity{
    .sourceKind = "chart",
    .encodingVersion = "5",
    .authorProfile = "rr.keyboard.fixture.author.v1",
    .gameplayVersion = "3",
    .executionProfile = "rr.keyboard.fixture.execution.v1",
    .audioBackend = "dummy",
    .clock = "chart",
};

[[nodiscard]] auto fixtureRows() -> std::span<const PlayerSupportRow> {
    static const std::array<PlayerSupportRow, 1> rows{fixtureRow};
    return rows;
}

[[nodiscard]] auto contextValue(const cuexis::core::Error& error, std::string_view key)
    -> std::string {
    for (const auto& entry : error.context()) {
        if (entry.key == key) {
            return entry.value;
        }
    }
    return {};
}

[[nodiscard]] auto testDirectory() -> std::filesystem::path {
    const auto directory = std::filesystem::path{CUEXIS_BUILD_DIR} / "player-keymap-tests";
    std::filesystem::create_directories(directory);
    return directory;
}

[[nodiscard]] auto writeTestFile(std::string_view name, std::string_view text)
    -> std::filesystem::path {
    const auto path = testDirectory() / name;
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    REQUIRE(file);
    file.write(text.data(), static_cast<std::streamsize>(text.size()));
    file.close();
    REQUIRE(std::filesystem::file_size(path) == text.size());
    return path;
}

[[nodiscard]] auto keymapJson(std::vector<std::pair<std::string, std::string>> bindings)
    -> std::string {
    std::string text = R"({"format":"cuexis.player-keymap","version":1,"bindings":[)";
    for (std::size_t index = 0; index < bindings.size(); ++index) {
        if (index != 0) {
            text += ',';
        }
        text += R"({"key":")" + bindings[index].first + R"(","domain":"domain.lane","channel":")" +
                bindings[index].second + R"("})";
    }
    text += "]}";
    return text;
}

[[nodiscard]] auto pairs(std::initializer_list<std::string> channels)
    -> std::vector<PlayerLogicalInputPair> {
    std::vector<PlayerLogicalInputPair> result;
    result.reserve(channels.size());
    for (const auto& channel : channels) {
        result.push_back(PlayerLogicalInputPair{.domain = "domain.lane", .channel = channel});
    }
    return result;
}

// The v1 token order written out from the contract table (render-player-writer.md, "物理键 token
// 表（v1）"): KeyA..KeyZ, Digit0..Digit9, the punctuation row, Space/Enter/Tab/Backspace/Escape,
// arrows, F1..F12. Writing the expectation from the contract instead of mirroring
// playerKeyTokens() keeps a production table reorder visible to these tests.
[[nodiscard]] auto contractTokenOrder() -> std::span<const std::string_view> {
    static constexpr std::array<std::string_view, 68> tokens{
        "KeyA",      "KeyB",      "KeyC",   "KeyD",   "KeyE",        "KeyF",         "KeyG",
        "KeyH",      "KeyI",      "KeyJ",   "KeyK",   "KeyL",        "KeyM",         "KeyN",
        "KeyO",      "KeyP",      "KeyQ",   "KeyR",   "KeyS",        "KeyT",         "KeyU",
        "KeyV",      "KeyW",      "KeyX",   "KeyY",   "KeyZ",        "Digit0",       "Digit1",
        "Digit2",    "Digit3",    "Digit4", "Digit5", "Digit6",      "Digit7",       "Digit8",
        "Digit9",    "Backquote", "Minus",  "Equal",  "BracketLeft", "BracketRight", "Backslash",
        "Semicolon", "Quote",     "Comma",  "Period", "Slash",       "Space",        "Enter",
        "Tab",       "Backspace", "Escape", "Left",   "Right",       "Up",           "Down",
        "F1",        "F2",        "F3",     "F4",     "F5",          "F6",           "F7",
        "F8",        "F9",        "F10",    "F11",    "F12"};
    return tokens;
}

// The eight reserved control keys, also written out from the contract instead of calling the
// production predicate, so the skipped-token expectation does not mirror the implementation.
[[nodiscard]] auto contractReservedToken(std::string_view token) -> bool {
    return token == "KeyR" || token == "KeyS" || token == "KeyB" || token == "Space" ||
           token == "Left" || token == "Right" || token == "Escape" || token == "F5";
}

[[nodiscard]] auto expectedDefaultToken(std::size_t index, std::size_t count) -> std::string {
    static constexpr std::array<std::string_view, 4> four{"KeyD", "KeyF", "KeyJ", "KeyK"};
    static constexpr std::array<std::string_view, 6> six{"KeyA", "KeyD", "KeyF",
                                                         "KeyJ", "KeyK", "KeyL"};
    static constexpr std::array<std::string_view, 7> seven{"KeyA", "KeyD", "KeyF", "KeyG",
                                                           "KeyJ", "KeyK", "KeyL"};
    if (count <= four.size()) {
        return std::string{four[index]};
    }
    if (count <= six.size()) {
        return std::string{six[index]};
    }
    if (count == seven.size()) {
        return std::string{seven[index]};
    }
    std::size_t seen = 0;
    for (const auto token : contractTokenOrder()) {
        if (contractReservedToken(token)) {
            continue;
        }
        if (seen++ == index) {
            return std::string{token};
        }
    }
    return {};
}

// Ordered channel pairs for the 8+ channel default assignment. The zero-padded names keep the
// ASCII sort of sortedPlayerLogicalInputPairs equal to the insertion order.
[[nodiscard]] auto contractChannelPairs(std::size_t count) -> std::vector<PlayerLogicalInputPair> {
    std::vector<PlayerLogicalInputPair> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        std::string channel = "lane.";
        channel.push_back(static_cast<char>('0' + (index / 10)));
        channel.push_back(static_cast<char>('0' + (index % 10)));
        result.push_back(
            PlayerLogicalInputPair{.domain = "domain.lane", .channel = std::move(channel)});
    }
    return cuexis::player::sortedPlayerLogicalInputPairs(std::move(result));
}

[[nodiscard]] auto fixtureChannelPairs(std::size_t count) -> std::vector<PlayerLogicalInputPair> {
    static constexpr std::array<std::string_view, 8> channels{
        "lane.one",  "lane.two", "lane.three", "lane.four",
        "lane.five", "lane.six", "lane.seven", "lane.eight"};
    std::vector<PlayerLogicalInputPair> result;
    for (std::size_t index = 0; index < count; ++index) {
        result.push_back(PlayerLogicalInputPair{.domain = "domain.lane",
                                                .channel = std::string{channels[index]}});
    }
    return cuexis::player::sortedPlayerLogicalInputPairs(std::move(result));
}

} // namespace

TEST_CASE("rr_player_keymap", "[player][rr][keymap][judge]") {
    using cuexis::player::formalPlayerSupportRows;
    using cuexis::player::parsePlayerKeymap;
    using cuexis::player::playerKeyScanCode;
    using cuexis::player::playerKeyTokens;
    using cuexis::player::playerReservedKeyToken;
    using cuexis::player::readPlayerKeymapFile;

    SECTION("the v1 token table has 68 entries that match the SDL3 scancode constants") {
        REQUIRE(playerKeyTokens().size() == 68);
        static constexpr std::array<std::string_view, 26> letters{
            "KeyA", "KeyB", "KeyC", "KeyD", "KeyE", "KeyF", "KeyG", "KeyH", "KeyI",
            "KeyJ", "KeyK", "KeyL", "KeyM", "KeyN", "KeyO", "KeyP", "KeyQ", "KeyR",
            "KeyS", "KeyT", "KeyU", "KeyV", "KeyW", "KeyX", "KeyY", "KeyZ"};
        for (std::size_t index = 0; index < letters.size(); ++index) {
            CHECK(*playerKeyScanCode(letters[index]) ==
                  static_cast<std::uint32_t>(SDL_SCANCODE_A + static_cast<int>(index)));
        }
        for (int digit = 1; digit <= 9; ++digit) {
            const auto token = "Digit" + std::to_string(digit);
            CHECK(*playerKeyScanCode(token) ==
                  static_cast<std::uint32_t>(SDL_SCANCODE_1 + digit - 1));
        }
        CHECK(*playerKeyScanCode("Digit0") == static_cast<std::uint32_t>(SDL_SCANCODE_0));
        const std::array<std::pair<std::string_view, SDL_Scancode>, 11> punctuation{{
            {"Backquote", SDL_SCANCODE_GRAVE},
            {"Minus", SDL_SCANCODE_MINUS},
            {"Equal", SDL_SCANCODE_EQUALS},
            {"BracketLeft", SDL_SCANCODE_LEFTBRACKET},
            {"BracketRight", SDL_SCANCODE_RIGHTBRACKET},
            {"Backslash", SDL_SCANCODE_BACKSLASH},
            {"Semicolon", SDL_SCANCODE_SEMICOLON},
            {"Quote", SDL_SCANCODE_APOSTROPHE},
            {"Comma", SDL_SCANCODE_COMMA},
            {"Period", SDL_SCANCODE_PERIOD},
            {"Slash", SDL_SCANCODE_SLASH},
        }};
        for (const auto& [token, scancode] : punctuation) {
            CHECK(*playerKeyScanCode(token) == static_cast<std::uint32_t>(scancode));
        }
        const std::array<std::pair<std::string_view, SDL_Scancode>, 5> named{{
            {"Space", SDL_SCANCODE_SPACE},
            {"Enter", SDL_SCANCODE_RETURN},
            {"Tab", SDL_SCANCODE_TAB},
            {"Backspace", SDL_SCANCODE_BACKSPACE},
            {"Escape", SDL_SCANCODE_ESCAPE},
        }};
        for (const auto& [token, scancode] : named) {
            CHECK(*playerKeyScanCode(token) == static_cast<std::uint32_t>(scancode));
        }
        const std::array<std::pair<std::string_view, SDL_Scancode>, 4> arrows{{
            {"Left", SDL_SCANCODE_LEFT},
            {"Right", SDL_SCANCODE_RIGHT},
            {"Up", SDL_SCANCODE_UP},
            {"Down", SDL_SCANCODE_DOWN},
        }};
        for (const auto& [token, scancode] : arrows) {
            CHECK(*playerKeyScanCode(token) == static_cast<std::uint32_t>(scancode));
        }
        for (int function = 1; function <= 12; ++function) {
            const auto token = "F" + std::to_string(function);
            CHECK(*playerKeyScanCode(token) ==
                  static_cast<std::uint32_t>(SDL_SCANCODE_F1 + function - 1));
        }
        CHECK_FALSE(playerKeyScanCode("KeyAA").has_value());
        CHECK_FALSE(playerKeyScanCode("keya").has_value());
        // Exactly the eight control keys are reserved and every reserved token parses.
        std::size_t reserved = 0;
        for (const auto& token : playerKeyTokens()) {
            if (playerReservedKeyToken(token.token)) {
                ++reserved;
            }
        }
        CHECK(reserved == 8);
        for (const auto token :
             {"KeyR", "KeyS", "KeyB", "Space", "Left", "Right", "Escape", "F5"}) {
            CHECK(playerReservedKeyToken(token));
            CHECK(playerKeyScanCode(token).has_value());
        }
        CHECK_FALSE(playerReservedKeyToken("KeyA"));
        CHECK_FALSE(playerReservedKeyToken("F6"));
    }

    SECTION("bounded read rejects unreadable, oversize and malformed files") {
        const auto missing = testDirectory() / "does-not-exist.json";
        std::filesystem::remove(missing);
        const auto unreadable = readPlayerKeymapFile(missing);
        REQUIRE_FALSE(unreadable);
        CHECK(unreadable.error().code() == "player.judge.keymap_unreadable");
        CHECK(contextValue(unreadable.error(), "path") == missing.string());

        const auto oversized = writeTestFile("oversized.json", std::string(65537, ' '));
        const auto oversizeRead = readPlayerKeymapFile(oversized);
        REQUIRE_FALSE(oversizeRead);
        CHECK(oversizeRead.error().code() == "player.judge.keymap_unreadable");

        const auto broken = readPlayerKeymapFile(writeTestFile("broken.json", "{"));
        REQUIRE_FALSE(broken);
        CHECK(broken.error().code() == "player.judge.keymap_invalid");

        const auto duplicateKeys = writeTestFile(
            "duplicate-keys.json",
            R"({"format":"cuexis.player-keymap","version":1,"version":1,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})");
        const auto duplicateResult = readPlayerKeymapFile(duplicateKeys);
        REQUIRE_FALSE(duplicateResult);
        CHECK(duplicateResult.error().code() == "player.judge.keymap_invalid");

        const auto unknownField = writeTestFile(
            "unknown-field.json",
            R"({"format":"cuexis.player-keymap","version":1,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}],"extra":1})");
        REQUIRE_FALSE(readPlayerKeymapFile(unknownField));

        const auto missingField = writeTestFile(
            "missing-field.json",
            R"({"format":"cuexis.player-keymap","version":1,"bindings":[{"key":"KeyD","domain":"d"}]})");
        REQUIRE_FALSE(readPlayerKeymapFile(missingField));

        for (
            const auto& text : {
                R"({"format":"cuexis.player-keymap","version":2,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":"1","bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":1.0,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})",
                R"({"format":"other","version":1,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":1,"bindings":[]})",
                R"({"format":"cuexis.player-keymap","version":1,"bindings":[{"key":"KeyAA","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":1,"bindings":[{"key":"KeyD","domain":"1bad","channel":"c"}]})",
            }) {
            const auto path = writeTestFile("invalid.json", text);
            const auto result = readPlayerKeymapFile(path);
            REQUIRE_FALSE(result);
            CHECK(result.error().code() == "player.judge.keymap_invalid");
        }

        // Exactly 68 entries is the schema maximum and is accepted by the reader shape.
        std::vector<std::pair<std::string, std::string>> allTokens;
        for (const auto& token : playerKeyTokens()) {
            allTokens.emplace_back(std::string{token.token}, "pair");
        }
        auto sixtyEight = parsePlayerKeymap(keymapJson(std::move(allTokens)));
        REQUIRE(sixtyEight);
        CHECK(sixtyEight->bindings.size() == 68);
    }

    SECTION("file-order reserved keys and duplicate bindings are conflicts") {
        const auto required = pairs({"lane.one", "lane.two"});
        const auto requiredSorted = cuexis::player::sortedPlayerLogicalInputPairs(required);

        const auto reserved =
            parsePlayerKeymap(keymapJson({{"KeyR", "lane.one"}, {"KeyD", "lane.two"}}));
        REQUIRE(reserved);
        const auto reservedResult =
            cuexis::player::validatePlayerKeymap(*reserved, requiredSorted, 60);
        REQUIRE_FALSE(reservedResult);
        CHECK(reservedResult.error().code() == "player.judge.binding_conflict");
        CHECK(contextValue(reservedResult.error(), "key") == "KeyR");

        const auto duplicateKey =
            parsePlayerKeymap(keymapJson({{"KeyD", "lane.one"}, {"KeyD", "lane.two"}}));
        REQUIRE(duplicateKey);
        const auto duplicateKeyResult =
            cuexis::player::validatePlayerKeymap(*duplicateKey, requiredSorted, 60);
        REQUIRE_FALSE(duplicateKeyResult);
        CHECK(duplicateKeyResult.error().code() == "player.judge.binding_conflict");

        const auto duplicatePair =
            parsePlayerKeymap(keymapJson({{"KeyD", "lane.one"}, {"KeyF", "lane.one"}}));
        REQUIRE(duplicatePair);
        const auto duplicatePairResult =
            cuexis::player::validatePlayerKeymap(*duplicatePair, requiredSorted, 60);
        REQUIRE_FALSE(duplicatePairResult);
        CHECK(duplicatePairResult.error().code() == "player.judge.binding_conflict");
    }

    SECTION("unknown pair precedes the missing pair and both report the keymap code") {
        const auto required =
            cuexis::player::sortedPlayerLogicalInputPairs(pairs({"lane.one", "lane.two"}));
        const auto unknown =
            parsePlayerKeymap(keymapJson({{"KeyD", "lane.one"}, {"KeyF", "lane.three"}}));
        REQUIRE(unknown);
        const auto unknownResult = cuexis::player::validatePlayerKeymap(*unknown, required, 60);
        REQUIRE_FALSE(unknownResult);
        CHECK(unknownResult.error().code() == "player.judge.keymap_invalid");
        CHECK(contextValue(unknownResult.error(), "json_path") == "$.bindings[1]");
        CHECK(contextValue(unknownResult.error(), "channel") == "lane.three");

        const auto missing = parsePlayerKeymap(keymapJson({{"KeyD", "lane.one"}}));
        REQUIRE(missing);
        const auto missingResult = cuexis::player::validatePlayerKeymap(*missing, required, 60);
        REQUIRE_FALSE(missingResult);
        CHECK(missingResult.error().code() == "player.judge.keymap_invalid");
        CHECK(contextValue(missingResult.error(), "missing_pair") == "domain.lane/lane.two");

        // The unknown binding comes first in file order, so it wins over the missing pair.
        const auto both =
            parsePlayerKeymap(keymapJson({{"KeyF", "lane.three"}, {"KeyD", "lane.one"}}));
        REQUIRE(both);
        const auto bothResult = cuexis::player::validatePlayerKeymap(*both, required, 60);
        REQUIRE_FALSE(bothResult);
        CHECK(contextValue(bothResult.error(), "json_path") == "$.bindings[0]");
    }

    SECTION("default assignment follows the 4/6/7-channel prefixes and the token table") {
        for (const auto count : {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U}) {
            const auto required = fixtureChannelPairs(count);
            REQUIRE(required.size() == count);
            const auto assignment = cuexis::player::defaultPlayerKeyboardAssignment(required);
            REQUIRE(assignment);
            REQUIRE(assignment->bindings.size() == count);
            for (std::size_t index = 0; index < count; ++index) {
                const auto token = expectedDefaultToken(index, count);
                REQUIRE(!token.empty());
                CHECK(assignment->bindings[index].scanCode ==
                      *cuexis::player::playerKeyScanCode(token));
            }
            // The assignment is stable by scancode, not by pair order.
            CHECK(std::is_sorted(assignment->bindings.begin(), assignment->bindings.end(),
                                 [](const auto& left, const auto& right) {
                                     return left.scanCode < right.scanCode;
                                 }));
        }
        const auto four = cuexis::player::defaultPlayerKeyboardAssignment(fixtureChannelPairs(4));
        REQUIRE(four);
        CHECK((*four).bindings[0].scanCode == *cuexis::player::playerKeyScanCode("KeyD"));
        CHECK((*four).bindings[3].scanCode == *cuexis::player::playerKeyScanCode("KeyK"));
        const auto seven = cuexis::player::defaultPlayerKeyboardAssignment(fixtureChannelPairs(7));
        REQUIRE(seven);
        CHECK((*seven).bindings[3].scanCode == *cuexis::player::playerKeyScanCode("KeyG"));
        // No reserved control key is ever assigned by the default path.
        for (const auto& binding : (*seven).bindings) {
            for (const auto& token : playerKeyTokens()) {
                if (token.scanCode == binding.scanCode) {
                    CHECK_FALSE(playerReservedKeyToken(token.token));
                }
            }
        }
    }

    SECTION("the token table and the 8+ default assignment follow the contract order") {
        const auto contract = contractTokenOrder();
        REQUIRE(contract.size() == 68);
        REQUIRE(playerKeyTokens().size() == contract.size());
        for (std::size_t index = 0; index < contract.size(); ++index) {
            CHECK(playerKeyTokens()[index].token == contract[index]);
        }
        // The contract's 27th token is Digit0; a scancode-ordered table put Digit1 there.
        CHECK(contract[26] == "Digit0");

        std::vector<std::string_view> assignable;
        for (const auto token : contract) {
            if (!contractReservedToken(token)) {
                assignable.push_back(token);
            }
        }
        REQUIRE(assignable.size() == 60);
        CHECK(assignable.back() == "F12");
        // 23 non-reserved letters come first, so channel 24 is Digit0 and channel 27 is Digit3;
        // a scancode-ordered table started the digit group with Digit1 and diverged from here.
        REQUIRE(assignable[23] == "Digit0");
        REQUIRE(assignable[26] == "Digit3");

        for (const auto count : {std::size_t{27}, std::size_t{60}}) {
            const auto required = contractChannelPairs(count);
            REQUIRE(required.size() == count);
            const auto assignment = cuexis::player::defaultPlayerKeyboardAssignment(required);
            REQUIRE(assignment);
            REQUIRE(assignment->bindings.size() == count);
            for (std::size_t index = 0; index < count; ++index) {
                const auto expectedScanCode = *cuexis::player::playerKeyScanCode(assignable[index]);
                const auto found =
                    std::find_if(assignment->bindings.begin(), assignment->bindings.end(),
                                 [&](const auto& binding) {
                                     return binding.domain == required[index].domain &&
                                            binding.channel == required[index].channel;
                                 });
                REQUIRE(found != assignment->bindings.end());
                CHECK(found->scanCode == expectedScanCode);
            }
            // The assignment vector keeps the documented scanCode order.
            CHECK(std::is_sorted(assignment->bindings.begin(), assignment->bindings.end(),
                                 [](const auto& left, const auto& right) {
                                     return left.scanCode < right.scanCode;
                                 }));
        }

        // The table offers 60 assignable keys; 61 channels exceed that capacity.
        const auto overCapacity =
            cuexis::player::defaultPlayerKeyboardAssignment(contractChannelPairs(61));
        REQUIRE_FALSE(overCapacity);
        CHECK(overCapacity.error().code() == "player.judge.profile_unsupported");
    }

    SECTION("the schema file and the bounded reader agree on a valid keymap") {
        const auto schemaPath = std::filesystem::path{CUEXIS_SOURCE_DIR} / "schemas" / "candidate" /
                                "cuexis.player-keymap.v1.schema.json";
        REQUIRE(std::filesystem::exists(schemaPath));
        std::ifstream schemaFile{schemaPath, std::ios::binary | std::ios::ate};
        REQUIRE(schemaFile);
        std::string schemaText(static_cast<std::size_t>(schemaFile.tellg()), '\0');
        schemaFile.seekg(0);
        schemaFile.read(schemaText.data(), static_cast<std::streamsize>(schemaText.size()));
        auto schema = cuexis::json::parse(schemaText, {65536, 16, 8192});
        REQUIRE(schema);

        const auto validText = keymapJson({{"KeyD", "lane.one"}, {"KeyF", "lane.two"}});
        auto instance = cuexis::json::parse(validText, {65536, 8, 8192});
        REQUIRE(instance);
        cuexis::core::Diagnostics diagnostics;
        REQUIRE(cuexis::json::validateAgainstSchema(*instance, *schema, diagnostics));
        CHECK(diagnostics.items().empty());
        CHECK(cuexis::player::parsePlayerKeymap(validText).has_value());

        // The schema rejects the same version and token shapes the reader rejects; reserved-key
        // conflicts are a logical-pair rule and intentionally stay outside the schema.
        for (
            const auto& invalidText : {
                R"({"format":"cuexis.player-keymap","version":2,"bindings":[{"key":"KeyD","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":1,"bindings":[{"key":"KeyAA","domain":"d","channel":"c"}]})",
                R"({"format":"cuexis.player-keymap","version":1,"bindings":[]})",
            }) {
            auto invalidInstance = cuexis::json::parse(invalidText, {65536, 8, 8192});
            REQUIRE(invalidInstance);
            cuexis::core::Diagnostics invalidDiagnostics;
            REQUIRE(
                cuexis::json::validateAgainstSchema(*invalidInstance, *schema, invalidDiagnostics));
            CHECK_FALSE(invalidDiagnostics.items().empty());
            CHECK_FALSE(cuexis::player::parsePlayerKeymap(invalidText).has_value());
        }
        // A reserved control key is shape-valid and parses; only content admission rejects it.
        const auto reservedText = keymapJson({{"KeyR", "lane.one"}});
        auto reservedInstance = cuexis::json::parse(reservedText, {65536, 8, 8192});
        REQUIRE(reservedInstance);
        cuexis::core::Diagnostics reservedDiagnostics;
        REQUIRE(
            cuexis::json::validateAgainstSchema(*reservedInstance, *schema, reservedDiagnostics));
        CHECK(reservedDiagnostics.items().empty());
        CHECK(cuexis::player::parsePlayerKeymap(reservedText).has_value());
    }

    SECTION("4, 6 and 7 channels share one admission path through the fixture row") {
        // The formal release table is empty; the fixture row is the only row here.
        CHECK(formalPlayerSupportRows().empty());
        for (const auto& row : formalPlayerSupportRows()) {
            CHECK(row.id != "rr.keyboard.fixture.v1");
        }
        REQUIRE(fixtureRows().size() == 1);
        CHECK(fixtureRows().front().id == "rr.keyboard.fixture.v1");
        CHECK(cuexis::player::playerKeymapEffectiveCapacity(fixtureRows().front()) == 7);

        for (const auto count : {4U, 6U, 7U}) {
            const auto required = fixtureChannelPairs(count);
            std::vector<std::pair<std::string, std::string>> bindings;
            for (std::size_t index = 0; index < count; ++index) {
                bindings.emplace_back(expectedDefaultToken(index, count), required[index].channel);
            }
            const auto path = writeTestFile("fixture-" + std::to_string(count) + ".json",
                                            keymapJson(std::move(bindings)));
            const auto admission = cuexis::player::admitPlayerJudgement(fixtureIdentity, required,
                                                                        path, fixtureRows());
            REQUIRE(admission);
            CHECK(admission->supportRowId == "rr.keyboard.fixture.v1");
            REQUIRE(admission->keyboard.bindings.size() == count);
            CHECK(admission->keyboard.explicitFile);
            for (std::size_t index = 0; index < count; ++index) {
                CHECK(admission->keyboard.bindings[index].scanCode ==
                      *cuexis::player::playerKeyScanCode(expectedDefaultToken(index, count)));
            }
        }
    }
}

TEST_CASE("rr_player_support_rows", "[player][rr][keymap][judge][support]") {
    using cuexis::player::admitParsedKeymap;
    using cuexis::player::admitPlayerJudgement;
    using cuexis::player::formalPlayerSupportRows;

    SECTION("the release table is empty and the fixture identity has no release row") {
        CHECK(formalPlayerSupportRows().empty());
        const auto admission = admitPlayerJudgement(fixtureIdentity, fixtureChannelPairs(4),
                                                    std::nullopt, formalPlayerSupportRows());
        REQUIRE_FALSE(admission);
        CHECK(admission.error().code() == "player.judge.profile_unsupported");
        CHECK(contextValue(admission.error(), "source_kind") == "chart");
        CHECK(contextValue(admission.error(), "author_profile") == "rr.keyboard.fixture.author.v1");
        CHECK(contextValue(admission.error(), "rows") == "0");
    }

    SECTION("row match requires every identity field") {
        auto identity = fixtureIdentity;
        identity.executionProfile = "rr.keyboard.fixture.execution.other";
        const auto admission =
            admitPlayerJudgement(identity, fixtureChannelPairs(4), std::nullopt, fixtureRows());
        REQUIRE_FALSE(admission);
        CHECK(admission.error().code() == "player.judge.profile_unsupported");
    }

    SECTION("a row without keyboard discrete semantics rejects the request") {
        auto row = fixtureRow;
        row.keyboardDiscrete = false;
        const std::array<PlayerSupportRow, 1> rows{row};
        const auto admission =
            admitPlayerJudgement(fixtureIdentity, fixtureChannelPairs(4), std::nullopt, rows);
        REQUIRE_FALSE(admission);
        CHECK(admission.error().code() == "player.judge.profile_unsupported");
        CHECK(contextValue(admission.error(), "support_row") == "rr.keyboard.fixture.v1");
    }

    SECTION("capacity is the smaller of the row channels and the non-reserved tokens") {
        // The fixture row has 7 measured channels; an 8-pair content exceeds it.
        const auto overCapacity = admitPlayerJudgement(fixtureIdentity, fixtureChannelPairs(8),
                                                       std::nullopt, fixtureRows());
        REQUIRE_FALSE(overCapacity);
        CHECK(overCapacity.error().code() == "player.judge.profile_unsupported");
        CHECK(contextValue(overCapacity.error(), "required_channels") == "8");
        CHECK(contextValue(overCapacity.error(), "capacity") == "7");

        // A row claiming more channels than the 60 non-reserved tokens still caps at 60.
        auto wideRow = fixtureRow;
        wideRow.maxLogicalChannels = 128;
        const std::array<PlayerSupportRow, 1> rows{wideRow};
        CHECK(cuexis::player::playerKeymapEffectiveCapacity(wideRow) == 60);

        // The default assignment for the fixture row's full 7 channels succeeds.
        const auto seven = admitPlayerJudgement(fixtureIdentity, fixtureChannelPairs(7),
                                                std::nullopt, fixtureRows());
        REQUIRE(seven);
        CHECK(seven->keyboard.bindings.size() == 7);
        CHECK_FALSE(seven->keyboard.explicitFile);
    }

    SECTION("capacity is checked before file-order binding checks") {
        // The keymap binds eight pairs with eight distinct, non-reserved keys: the file itself is
        // conflict free, so only the row capacity can reject it.
        const auto required = fixtureChannelPairs(8);
        std::vector<std::pair<std::string, std::string>> bindings;
        for (std::size_t index = 0; index < required.size(); ++index) {
            bindings.emplace_back(expectedDefaultToken(index, 8), required[index].channel);
        }
        auto keymap = cuexis::player::parsePlayerKeymap(keymapJson(std::move(bindings)));
        REQUIRE(keymap);
        const auto admission = admitParsedKeymap(fixtureIdentity, required, *keymap, fixtureRows());
        REQUIRE_FALSE(admission);
        CHECK(admission.error().code() == "player.judge.profile_unsupported");
        CHECK(contextValue(admission.error(), "capacity") == "7");
    }

    SECTION("the fixture row is not exposed through the formal table or the CLI") {
        // The row lives in this test translation unit only; the production table never carries
        // its identifier and no production source references it. This is the unit-level side of
        // the release-build exclusion proof (the batch evidence records the source-level check).
        for (const auto& row : formalPlayerSupportRows()) {
            CHECK(row.id != "rr.keyboard.fixture.v1");
            CHECK(row.evidenceId != "t15-batch-b-fixture");
        }
        CHECK(fixtureRows().front().id == "rr.keyboard.fixture.v1");
        // --keymap is only accepted with --judge, and neither option can name a support row.
        CHECK(cuexis::player::playerUsageText().find("--keymap") != std::string_view::npos);
        CHECK(cuexis::player::playerUsageText().find("rr.keyboard.fixture.v1") ==
              std::string_view::npos);
    }
}
