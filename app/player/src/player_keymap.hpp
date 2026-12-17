#pragma once

// Formal keymap file reading, logical-pair validation, and the release support table used to
// admit a judgement request. The file contract is the named token table below; SDL scancodes are
// only the internal translation the surface already produces. This header stays free of SDL,
// Playback and JSON types.
//
// The formal support table is empty until a release gate measures and registers a row
// (render-player-writer.md, "正式判定规则来源"). Tests inject the named fixture row
// rr.keyboard.fixture.v1 through the same match and validation functions; that row lives only in
// the test target and no CLI option can reveal it.

#include <cuexis/core/error.hpp>
#include <cuexis/core/result.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace cuexis::player {

// One physical key token of the v1 keymap table and the SDL scancode value the surface reports.
struct PlayerKeyToken final {
    std::string_view token;
    std::uint32_t scanCode;
};

// The complete, case-sensitive v1 token table exactly in the contract's group order, not in
// scancode order: KeyA..KeyZ, Digit0..Digit9, punctuation, Space/Enter/Tab/Backspace/Escape,
// arrows, F1..F12. The 8+ channel default assignment walks this sequence.
[[nodiscard]] auto playerKeyTokens() -> std::span<const PlayerKeyToken>;

// Exact token lookup. Unknown tokens (wrong case, unsupported keys) return nullopt.
[[nodiscard]] auto playerKeyScanCode(std::string_view token) -> std::optional<std::uint32_t>;

// The eight control keys that may be parsed but must never be bound to a logical pair.
[[nodiscard]] auto playerReservedKeyToken(std::string_view token) noexcept -> bool;

// Upper bound of the keymap file in bytes.
inline constexpr std::size_t playerKeymapMaxBytes = 65536;

// One logical (domain, channel) pair of the prepared content keyboard input contract.
struct PlayerLogicalInputPair final {
    std::string domain;
    std::string channel;
    friend auto operator==(const PlayerLogicalInputPair&, const PlayerLogicalInputPair&)
        -> bool = default;
};

// Sorts by the ASCII byte order of domain then channel and removes duplicates.
[[nodiscard]] auto sortedPlayerLogicalInputPairs(std::vector<PlayerLogicalInputPair> pairs)
    -> std::vector<PlayerLogicalInputPair>;

// One binding line of a keymap file, in file order.
struct PlayerKeymapBinding final {
    std::string key;
    std::string domain;
    std::string channel;
};

struct PlayerKeymap final {
    // File order is significant for the conflict and first-unknown diagnostics.
    std::vector<PlayerKeymapBinding> bindings;
};

// Reads and shape-validates one keymap file. Read failure or the byte bound report
// player.judge.keymap_unreadable; shape, version, field and token errors report
// player.judge.keymap_invalid. No content admission happens here.
[[nodiscard]] auto readPlayerKeymapFile(const std::filesystem::path& path)
    -> core::Result<PlayerKeymap>;

// Same validation over already-read text. Used by the file reader and by tests.
[[nodiscard]] auto parsePlayerKeymap(std::string_view text) -> core::Result<PlayerKeymap>;

// One resolved physical binding. The pair is what the prepared content declares.
struct PlayerKeyboardBinding final {
    std::uint32_t scanCode;
    std::string domain;
    std::string channel;
};

struct PlayerKeyboardAssignment final {
    // Sorted by scanCode so a trace stays stable across file order and default assignment.
    std::vector<PlayerKeyboardBinding> bindings;
    // True when the assignment came from a keymap file rather than the default token order.
    bool explicitFile{false};
};

// Validates one keymap against the required prepared logical pairs and the effective capacity.
// Order (render-player-writer.md:282): resolved content capability and capacity, then file-order
// reserved keys and duplicate physical key or logical pair (player.judge.binding_conflict), then
// the first unknown pair, then the first missing pair (player.judge.keymap_invalid).
[[nodiscard]] auto validatePlayerKeymap(const PlayerKeymap& keymap,
                                        std::span<const PlayerLogicalInputPair> requiredPairs,
                                        std::size_t effectiveCapacity)
    -> core::Result<PlayerKeyboardAssignment>;

// Default assignment without a keymap file: 1-4 channels take D/F/J/K prefixes, 5-6 take
// A/D/F/J/K/L, 7 takes A/D/F/G/J/K/L and 8+ walk the contract token table top-down, skipping
// reserved keys.
[[nodiscard]] auto
defaultPlayerKeyboardAssignment(std::span<const PlayerLogicalInputPair> requiredPairs)
    -> core::Result<PlayerKeyboardAssignment>;

// One row of the release support table. Only a row whose measured identity fields match the
// prepared content may admit a judgement request.
struct PlayerSupportRow final {
    std::string id;
    std::string evidenceId;
    // Source kind and encoding version of the prepared content ("chart", "compiled-capsule", ...).
    std::string sourceKind;
    std::string encodingVersion;
    std::string authorProfile;
    std::string gameplayVersion;
    std::string executionProfile;
    std::string audioBackend;
    std::string clock;
    // The row only carries keyboard discrete Press/Release, never axes or other source classes.
    bool keyboardDiscrete{true};
    // Measured logical channel capacity; the effective capacity is the smaller of this value and
    // the number of non-reserved tokens in the keymap table.
    std::size_t maxLogicalChannels{};
    // Remaining row facts are recorded as evidence identifiers, not interpreted here.
    std::string deviceConstraint;
    std::string latePolicyDomain;
    std::uint64_t queueCapacity{};
    std::uint64_t resultCapacity{};
    std::uint64_t decodeBytes{};
};

// The identity fields a row is matched against, taken from already validated content metadata.
struct PlayerContentIdentity final {
    std::string sourceKind;
    std::string encodingVersion;
    std::string authorProfile;
    std::string gameplayVersion;
    std::string executionProfile;
    std::string audioBackend;
    std::string clock;
    friend auto operator==(const PlayerContentIdentity&, const PlayerContentIdentity&)
        -> bool = default;
};

// The rows compiled into the release. Empty until a release gate registers a verified row. The
// named fixture row rr.keyboard.fixture.v1 is declared by the test target only, so its identifier
// and the injection path cannot enter a production build.
[[nodiscard]] auto formalPlayerSupportRows() -> std::span<const PlayerSupportRow>;

// Exact match on every identity field. Null when no row applies to this content.
[[nodiscard]] auto matchPlayerSupportRow(const PlayerContentIdentity& identity,
                                         std::span<const PlayerSupportRow> rows) noexcept
    -> const PlayerSupportRow*;

// The number of tokens that may still serve a logical pair after the reserved keys are excluded.
[[nodiscard]] auto playerKeymapEffectiveCapacity(const PlayerSupportRow& row) noexcept
    -> std::size_t;

// A successfully admitted judgement request: the matched row and the physical assignment.
struct PlayerJudgementAdmission final {
    std::string supportRowId;
    PlayerKeyboardAssignment keyboard;
};

// The single admission function for the 4/6/7-channel fixtures and for a future formal row.
// Without a keymap path the default assignment validates against the same row capacity. Errors:
// player.judge.keymap_unreadable, player.judge.keymap_invalid, player.judge.binding_conflict,
// player.judge.profile_unsupported (missing row, non-keyboard input semantic, capacity).
[[nodiscard]] auto admitPlayerJudgement(const PlayerContentIdentity& identity,
                                        std::span<const PlayerLogicalInputPair> requiredPairs,
                                        const std::optional<std::filesystem::path>& keymapPath,
                                        std::span<const PlayerSupportRow> rows)
    -> core::Result<PlayerJudgementAdmission>;

// Convenience overload used directly by tests: admits from an already-parsed keymap value.
[[nodiscard]] auto admitParsedKeymap(const PlayerContentIdentity& identity,
                                     std::span<const PlayerLogicalInputPair> requiredPairs,
                                     const PlayerKeymap& keymap,
                                     std::span<const PlayerSupportRow> rows)
    -> core::Result<PlayerJudgementAdmission>;

} // namespace cuexis::player
