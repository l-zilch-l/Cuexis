#include "player_keymap.hpp"

#include <cuexis/json/parse.hpp>
#include <cuexis/json/value.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::player {
namespace {

// The SDL3 scancode values of the v1 token table, listed in the contract's token order (letters,
// Digit0..Digit9, punctuation, Space/Enter/Tab/Backspace/Escape, arrows, F1..F12), not in
// scancode order. The keymap file contract never names these numbers; the surface reports them and
// the tests cross-check every entry against the SDL3 constants of the same build. The 8+ channel
// default assignment walks this list, so it has to stay exactly the contract table order.
constexpr std::array<PlayerKeyToken, 68> keyTokens{{
    {"KeyA", 4},          {"KeyB", 5},       {"KeyC", 6},       {"KeyD", 7},    {"KeyE", 8},
    {"KeyF", 9},          {"KeyG", 10},      {"KeyH", 11},      {"KeyI", 12},   {"KeyJ", 13},
    {"KeyK", 14},         {"KeyL", 15},      {"KeyM", 16},      {"KeyN", 17},   {"KeyO", 18},
    {"KeyP", 19},         {"KeyQ", 20},      {"KeyR", 21},      {"KeyS", 22},   {"KeyT", 23},
    {"KeyU", 24},         {"KeyV", 25},      {"KeyW", 26},      {"KeyX", 27},   {"KeyY", 28},
    {"KeyZ", 29},         {"Digit0", 39},    {"Digit1", 30},    {"Digit2", 31}, {"Digit3", 32},
    {"Digit4", 33},       {"Digit5", 34},    {"Digit6", 35},    {"Digit7", 36}, {"Digit8", 37},
    {"Digit9", 38},       {"Backquote", 53}, {"Minus", 45},     {"Equal", 46},  {"BracketLeft", 47},
    {"BracketRight", 48}, {"Backslash", 49}, {"Semicolon", 51}, {"Quote", 52},  {"Comma", 54},
    {"Period", 55},       {"Slash", 56},     {"Space", 44},     {"Enter", 40},  {"Tab", 43},
    {"Backspace", 42},    {"Escape", 41},    {"Left", 80},      {"Right", 79},  {"Up", 82},
    {"Down", 81},         {"F1", 58},        {"F2", 59},        {"F3", 60},     {"F4", 61},
    {"F5", 62},           {"F6", 63},        {"F7", 64},        {"F8", 65},     {"F9", 66},
    {"F10", 67},          {"F11", 68},       {"F12", 69},
}};

[[nodiscard]] auto keymapInvalid(std::string message) -> core::Error {
    return core::Error{"player.judge.keymap_invalid", std::move(message)};
}

[[nodiscard]] auto keymapUnreadable(std::string message) -> core::Error {
    return core::Error{"player.judge.keymap_unreadable", std::move(message)};
}

std::size_t countIfReserved() {
    std::size_t count = 0;
    for (const auto& token : keyTokens) {
        if (playerReservedKeyToken(token.token)) {
            ++count;
        }
    }
    return count;
}

[[nodiscard]] auto exactInteger(const json::Value& value, std::int64_t expected) noexcept -> bool {
    if (const auto* signedValue = value.signedInteger(); signedValue != nullptr) {
        return *signedValue == expected;
    }
    if (const auto* unsignedValue = value.unsignedInteger(); unsignedValue != nullptr) {
        return *unsignedValue == static_cast<std::uint64_t>(expected);
    }
    return false;
}

// Token and pair identity validation shared by the file reader and the assignment builder.
[[nodiscard]] auto validDomainOrChannel(std::string_view text) noexcept -> bool {
    if (text.empty() || text.size() > 64) {
        return false;
    }
    const auto isAlpha = [](unsigned char character) {
        return (character >= 'A' && character <= 'Z') || (character >= 'a' && character <= 'z');
    };
    const auto isDigit = [](unsigned char character) {
        return character >= '0' && character <= '9';
    };
    if (!isAlpha(static_cast<unsigned char>(text.front())) && text.front() != '_') {
        return false;
    }
    for (const char character : text.substr(1)) {
        if (!isAlpha(static_cast<unsigned char>(character)) &&
            !isDigit(static_cast<unsigned char>(character)) && character != '_' &&
            character != '.' && character != '-') {
            return false;
        }
    }
    return true;
}

[[nodiscard]] auto pairKey(const PlayerLogicalInputPair& pair) -> std::string {
    return pair.domain + '\u0000' + pair.channel;
}

[[nodiscard]] auto asString(const json::Value& value) -> const std::string* {
    return value.string();
}

[[nodiscard]] auto objectField(const json::Value::Object& object, std::string_view key)
    -> const json::Value* {
    const auto found = object.find(key);
    return found == object.end() ? nullptr : &found->second;
}

[[nodiscard]] auto hasOnlyFields(const json::Value::Object& object,
                                 std::span<const std::string_view> allowed) -> bool {
    for (const auto& [key, value] : object) {
        (void)value;
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] auto jsonPathElement(std::size_t index) -> std::string {
    return "$.bindings[" + std::to_string(index) + "]";
}

[[nodiscard]] auto readShapeValidatedKeymap(const json::Value& root) -> core::Result<PlayerKeymap> {
    const auto* object = root.object();
    if (object == nullptr) {
        return core::unexpected(
            keymapInvalid("The keymap root must be a JSON object").withContext("json_path", "$"));
    }
    constexpr std::array<std::string_view, 3> rootFields{"format", "version", "bindings"};
    if (!hasOnlyFields(*object, rootFields)) {
        return core::unexpected(
            keymapInvalid("The keymap root has an unknown field").withContext("json_path", "$"));
    }
    const auto* format = objectField(*object, "format");
    const auto* version = objectField(*object, "version");
    const auto* bindings = objectField(*object, "bindings");
    if (format == nullptr || version == nullptr || bindings == nullptr) {
        return core::unexpected(
            keymapInvalid("The keymap root is missing a required field")
                .withContext("json_path", "$")
                .withContext("detail", "format, version and bindings are all required"));
    }
    const auto* formatText = asString(*format);
    if (formatText == nullptr || *formatText != "cuexis.player-keymap") {
        return core::unexpected(keymapInvalid("The keymap format field is not recognized")
                                    .withContext("json_path", "$.format"));
    }
    // The version must be an exact JSON integer token: 1.0, "1" or 1e0 are not the same value.
    if (!exactInteger(*version, 1)) {
        return core::unexpected(keymapInvalid("The keymap version must be the integer 1")
                                    .withContext("json_path", "$.version"));
    }
    const auto* array = bindings->array();
    if (array == nullptr) {
        return core::unexpected(keymapInvalid("The keymap bindings field must be an array")
                                    .withContext("json_path", "$.bindings"));
    }
    if (array->empty() || array->size() > keyTokens.size()) {
        return core::unexpected(keymapInvalid("The keymap bindings array size is outside 1..68")
                                    .withContext("json_path", "$.bindings")
                                    .withContext("size", std::to_string(array->size())));
    }
    constexpr std::array<std::string_view, 3> bindingFields{"key", "domain", "channel"};
    PlayerKeymap keymap;
    keymap.bindings.reserve(array->size());
    for (std::size_t index = 0; index < array->size(); ++index) {
        const auto& entry = (*array)[index];
        const auto path = jsonPathElement(index);
        const auto* bindingObject = entry.object();
        if (bindingObject == nullptr) {
            return core::unexpected(keymapInvalid("A keymap binding must be a JSON object")
                                        .withContext("json_path", path));
        }
        if (!hasOnlyFields(*bindingObject, bindingFields)) {
            return core::unexpected(keymapInvalid("A keymap binding has an unknown field")
                                        .withContext("json_path", path));
        }
        const auto* key = objectField(*bindingObject, "key");
        const auto* domain = objectField(*bindingObject, "domain");
        const auto* channel = objectField(*bindingObject, "channel");
        if (key == nullptr || domain == nullptr || channel == nullptr) {
            return core::unexpected(
                keymapInvalid("A keymap binding is missing a required field")
                    .withContext("json_path", path)
                    .withContext("detail", "key, domain and channel are all required"));
        }
        const auto* keyText = asString(*key);
        const auto* domainText = asString(*domain);
        const auto* channelText = asString(*channel);
        if (keyText == nullptr || domainText == nullptr || channelText == nullptr) {
            return core::unexpected(keymapInvalid("A keymap binding field must be a string")
                                        .withContext("json_path", path));
        }
        if (playerKeyScanCode(*keyText) == std::nullopt) {
            return core::unexpected(keymapInvalid("The keymap key token is not in the v1 table")
                                        .withContext("json_path", path + ".key")
                                        .withContext("key", *keyText));
        }
        if (!validDomainOrChannel(*domainText)) {
            return core::unexpected(keymapInvalid("The keymap domain is not a valid token")
                                        .withContext("json_path", path + ".domain"));
        }
        if (!validDomainOrChannel(*channelText)) {
            return core::unexpected(keymapInvalid("The keymap channel is not a valid token")
                                        .withContext("json_path", path + ".channel"));
        }
        keymap.bindings.push_back(
            PlayerKeymapBinding{.key = *keyText, .domain = *domainText, .channel = *channelText});
    }
    return keymap;
}

} // namespace

auto playerKeyTokens() -> std::span<const PlayerKeyToken> {
    return keyTokens;
}

auto playerKeyScanCode(std::string_view token) -> std::optional<std::uint32_t> {
    for (const auto& entry : keyTokens) {
        if (entry.token == token) {
            return entry.scanCode;
        }
    }
    return std::nullopt;
}

auto playerReservedKeyToken(std::string_view token) noexcept -> bool {
    return token == "KeyR" || token == "KeyS" || token == "KeyB" || token == "Space" ||
           token == "Left" || token == "Right" || token == "Escape" || token == "F5";
}

auto sortedPlayerLogicalInputPairs(std::vector<PlayerLogicalInputPair> pairs)
    -> std::vector<PlayerLogicalInputPair> {
    std::sort(pairs.begin(), pairs.end(),
              [](const PlayerLogicalInputPair& left, const PlayerLogicalInputPair& right) {
                  if (left.domain != right.domain) {
                      return left.domain < right.domain;
                  }
                  return left.channel < right.channel;
              });
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    return pairs;
}

auto parsePlayerKeymap(std::string_view text) -> core::Result<PlayerKeymap> {
    auto parsed = json::parse(text, {playerKeymapMaxBytes, 8, 8U * 1024U});
    if (!parsed) {
        return core::unexpected(keymapInvalid("The keymap JSON could not be parsed")
                                    .withContext("cause", std::string{parsed.error().code()})
                                    .withContext("detail", std::string{parsed.error().message()}));
    }
    return readShapeValidatedKeymap(*parsed);
}

auto readPlayerKeymapFile(const std::filesystem::path& path) -> core::Result<PlayerKeymap> {
    std::ifstream file{path, std::ios::binary | std::ios::ate};
    if (!file) {
        return core::unexpected(keymapUnreadable("The keymap file could not be opened")
                                    .withContext("path", path.string()));
    }
    const auto size = file.tellg();
    if (size < 0) {
        return core::unexpected(keymapUnreadable("The keymap file size could not be read")
                                    .withContext("path", path.string()));
    }
    if (static_cast<std::uintmax_t>(size) > playerKeymapMaxBytes) {
        return core::unexpected(keymapUnreadable("The keymap file exceeds 65536 bytes")
                                    .withContext("path", path.string())
                                    .withContext("bytes", std::to_string(size)));
    }
    std::string text(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.good()) {
        return core::unexpected(keymapUnreadable("The keymap file could not be read")
                                    .withContext("path", path.string()));
    }
    auto parsed = parsePlayerKeymap(text);
    if (!parsed) {
        return core::unexpected(std::move(parsed.error()).withContext("path", path.string()));
    }
    return parsed;
}

auto validatePlayerKeymap(const PlayerKeymap& keymap,
                          std::span<const PlayerLogicalInputPair> requiredPairs,
                          std::size_t effectiveCapacity) -> core::Result<PlayerKeyboardAssignment> {
    if (requiredPairs.size() > effectiveCapacity) {
        return core::unexpected(
            core::Error{"player.judge.profile_unsupported",
                        "The prepared content exceeds the row logical channel capacity"}
                .withContext("required_channels", std::to_string(requiredPairs.size()))
                .withContext("capacity", std::to_string(effectiveCapacity)));
    }
    std::set<std::string> required;
    for (const auto& pair : requiredPairs) {
        required.insert(pairKey(pair));
    }
    // File order: reserved tokens first, then duplicate physical keys and duplicate pairs.
    std::set<std::uint32_t> usedScanCodes;
    std::set<std::string> usedPairs;
    for (std::size_t index = 0; index < keymap.bindings.size(); ++index) {
        const auto& binding = keymap.bindings[index];
        if (playerReservedKeyToken(binding.key)) {
            return core::unexpected(
                core::Error{"player.judge.binding_conflict",
                            "A reserved control key cannot be bound to a logical pair"}
                    .withContext("key", binding.key)
                    .withContext("domain", binding.domain)
                    .withContext("channel", binding.channel));
        }
        const auto scanCode = playerKeyScanCode(binding.key);
        if (!scanCode.has_value()) {
            return core::unexpected(keymapInvalid("The keymap key token is not in the v1 table")
                                        .withContext("key", binding.key));
        }
        if (!usedScanCodes.insert(*scanCode).second) {
            return core::unexpected(core::Error{"player.judge.binding_conflict",
                                                "A physical key is bound more than once"}
                                        .withContext("key", binding.key)
                                        .withContext("scan_code", std::to_string(*scanCode)));
        }
        const PlayerLogicalInputPair pair{.domain = binding.domain, .channel = binding.channel};
        if (!usedPairs.insert(pairKey(pair)).second) {
            return core::unexpected(core::Error{"player.judge.binding_conflict",
                                                "A logical pair is bound more than once"}
                                        .withContext("key", binding.key)
                                        .withContext("domain", binding.domain)
                                        .withContext("channel", binding.channel));
        }
    }
    // First binding whose logical pair the prepared content never declares.
    for (std::size_t index = 0; index < keymap.bindings.size(); ++index) {
        const auto& binding = keymap.bindings[index];
        const PlayerLogicalInputPair pair{.domain = binding.domain, .channel = binding.channel};
        if (required.contains(pairKey(pair))) {
            continue;
        }
        return core::unexpected(keymapInvalid("The keymap binds a logical pair the content lacks")
                                    .withContext("json_path", jsonPathElement(index))
                                    .withContext("domain", binding.domain)
                                    .withContext("channel", binding.channel));
    }
    // First required pair (sorted order) the file omits.
    for (const auto& pair : requiredPairs) {
        if (usedPairs.contains(pairKey(pair))) {
            continue;
        }
        return core::unexpected(keymapInvalid("The keymap does not cover a required logical pair")
                                    .withContext("missing_pair", pair.domain + "/" + pair.channel)
                                    .withContext("domain", pair.domain)
                                    .withContext("channel", pair.channel));
    }
    PlayerKeyboardAssignment assignment;
    assignment.explicitFile = true;
    assignment.bindings.reserve(keymap.bindings.size());
    for (const auto& binding : keymap.bindings) {
        assignment.bindings.push_back(PlayerKeyboardBinding{
            .scanCode = *playerKeyScanCode(binding.key),
            .domain = binding.domain,
            .channel = binding.channel,
        });
    }
    std::sort(assignment.bindings.begin(), assignment.bindings.end(),
              [](const PlayerKeyboardBinding& left, const PlayerKeyboardBinding& right) {
                  return left.scanCode < right.scanCode;
              });
    return assignment;
}

auto defaultPlayerKeyboardAssignment(std::span<const PlayerLogicalInputPair> requiredPairs)
    -> core::Result<PlayerKeyboardAssignment> {
    if (requiredPairs.empty()) {
        // Content without keyboard logical pairs needs no physical binding at all.
        return PlayerKeyboardAssignment{};
    }
    static constexpr std::array<std::string_view, 4> fourPrefix{"KeyD", "KeyF", "KeyJ", "KeyK"};
    static constexpr std::array<std::string_view, 6> sixPrefix{"KeyA", "KeyD", "KeyF",
                                                               "KeyJ", "KeyK", "KeyL"};
    static constexpr std::array<std::string_view, 7> sevenPrefix{"KeyA", "KeyD", "KeyF", "KeyG",
                                                                 "KeyJ", "KeyK", "KeyL"};
    std::vector<std::string_view> tokens;
    if (requiredPairs.size() <= fourPrefix.size()) {
        tokens.assign(fourPrefix.begin(),
                      fourPrefix.begin() + static_cast<std::ptrdiff_t>(requiredPairs.size()));
    } else if (requiredPairs.size() <= sixPrefix.size()) {
        tokens.assign(sixPrefix.begin(),
                      sixPrefix.begin() + static_cast<std::ptrdiff_t>(requiredPairs.size()));
    } else if (requiredPairs.size() == sevenPrefix.size()) {
        tokens.assign(sevenPrefix.begin(), sevenPrefix.end());
    } else {
        for (const auto& entry : keyTokens) {
            if (playerReservedKeyToken(entry.token)) {
                continue;
            }
            tokens.push_back(entry.token);
        }
    }
    if (tokens.empty() || requiredPairs.size() > tokens.size()) {
        return core::unexpected(
            core::Error{"player.judge.profile_unsupported",
                        "The prepared content exceeds the assignable key capacity"}
                .withContext("required_channels", std::to_string(requiredPairs.size())));
    }
    PlayerKeyboardAssignment assignment;
    for (std::size_t index = 0; index < requiredPairs.size(); ++index) {
        assignment.bindings.push_back(PlayerKeyboardBinding{
            .scanCode = *playerKeyScanCode(tokens[index]),
            .domain = requiredPairs[index].domain,
            .channel = requiredPairs[index].channel,
        });
    }
    // The contract fixes which channel gets which token, not the vector order; keep the documented
    // scanCode order of PlayerKeyboardAssignment for traces and for parity with the file path.
    std::sort(assignment.bindings.begin(), assignment.bindings.end(),
              [](const PlayerKeyboardBinding& left, const PlayerKeyboardBinding& right) {
                  return left.scanCode < right.scanCode;
              });
    return assignment;
}

auto formalPlayerSupportRows() -> std::span<const PlayerSupportRow> {
    // No release row has been measured and registered yet; the release table stays empty until a
    // release gate supplies verified identity, capacity and clock/device evidence.
    static const std::array<PlayerSupportRow, 0> rows{};
    return rows;
}

auto matchPlayerSupportRow(const PlayerContentIdentity& identity,
                           std::span<const PlayerSupportRow> rows) noexcept
    -> const PlayerSupportRow* {
    for (const auto& row : rows) {
        if (row.sourceKind == identity.sourceKind &&
            row.encodingVersion == identity.encodingVersion &&
            row.authorProfile == identity.authorProfile &&
            row.gameplayVersion == identity.gameplayVersion &&
            row.executionProfile == identity.executionProfile &&
            row.audioBackend == identity.audioBackend && row.clock == identity.clock) {
            return &row;
        }
    }
    return nullptr;
}

auto playerKeymapEffectiveCapacity(const PlayerSupportRow& row) noexcept -> std::size_t {
    const auto available = keyTokens.size() - countIfReserved();
    return std::min(row.maxLogicalChannels, available);
}

namespace {

[[nodiscard]] auto identityContext(const PlayerContentIdentity& identity,
                                   std::span<const PlayerSupportRow> rows) -> core::Error {
    return core::Error{"player.judge.profile_unsupported",
                       "No release support row matches the prepared content"}
        .withContext("source_kind", identity.sourceKind)
        .withContext("encoding_version", identity.encodingVersion)
        .withContext("author_profile", identity.authorProfile)
        .withContext("gameplay_version", identity.gameplayVersion)
        .withContext("execution_profile", identity.executionProfile)
        .withContext("audio_backend", identity.audioBackend)
        .withContext("clock", identity.clock)
        .withContext("rows", std::to_string(rows.size()));
}

// The contract orders required pairs by the ASCII byte order of domain and channel.
[[nodiscard]] auto orderedRequiredPairs(std::span<const PlayerLogicalInputPair> pairs)
    -> std::vector<PlayerLogicalInputPair> {
    return sortedPlayerLogicalInputPairs(
        std::vector<PlayerLogicalInputPair>(pairs.begin(), pairs.end()));
}

[[nodiscard]] auto capacityError(std::size_t required, std::size_t capacity) -> core::Error {
    return core::Error{"player.judge.profile_unsupported",
                       "The prepared content exceeds the row logical channel capacity"}
        .withContext("required_channels", std::to_string(required))
        .withContext("capacity", std::to_string(capacity));
}

[[nodiscard]] auto admitWithRow(const PlayerContentIdentity& identity,
                                std::span<const PlayerLogicalInputPair> orderedPairs,
                                const std::optional<PlayerKeymap>& keymap,
                                std::span<const PlayerSupportRow> rows)
    -> core::Result<PlayerJudgementAdmission> {
    // Content capability and capacity are checked before any file-order binding decision.
    const auto* row = matchPlayerSupportRow(identity, rows);
    if (row == nullptr) {
        return core::unexpected(identityContext(identity, rows));
    }
    if (!row->keyboardDiscrete) {
        return core::unexpected(
            core::Error{"player.judge.profile_unsupported",
                        "The support row does not accept keyboard discrete input semantics"}
                .withContext("support_row", row->id));
    }
    const auto capacity = playerKeymapEffectiveCapacity(*row);
    if (keymap.has_value()) {
        auto assignment = validatePlayerKeymap(*keymap, orderedPairs, capacity);
        if (!assignment) {
            return core::unexpected(std::move(assignment.error()));
        }
        return PlayerJudgementAdmission{.supportRowId = row->id,
                                        .keyboard = std::move(*assignment)};
    }
    if (orderedPairs.size() > capacity) {
        return core::unexpected(capacityError(orderedPairs.size(), capacity));
    }
    auto assignment = defaultPlayerKeyboardAssignment(orderedPairs);
    if (!assignment) {
        return core::unexpected(std::move(assignment.error()));
    }
    return PlayerJudgementAdmission{.supportRowId = row->id, .keyboard = std::move(*assignment)};
}

} // namespace

auto admitParsedKeymap(const PlayerContentIdentity& identity,
                       std::span<const PlayerLogicalInputPair> requiredPairs,
                       const PlayerKeymap& keymap, std::span<const PlayerSupportRow> rows)
    -> core::Result<PlayerJudgementAdmission> {
    const auto ordered = orderedRequiredPairs(requiredPairs);
    return admitWithRow(identity, ordered, keymap, rows);
}

auto admitPlayerJudgement(const PlayerContentIdentity& identity,
                          std::span<const PlayerLogicalInputPair> requiredPairs,
                          const std::optional<std::filesystem::path>& keymapPath,
                          std::span<const PlayerSupportRow> rows)
    -> core::Result<PlayerJudgementAdmission> {
    // Validation order: the keymap file first (read/shape), then the prepared content capability
    // and capacity, then the file-order binding checks, the unknown pairs and the missing pairs.
    std::optional<PlayerKeymap> keymap;
    if (keymapPath.has_value()) {
        auto read = readPlayerKeymapFile(*keymapPath);
        if (!read) {
            return core::unexpected(std::move(read.error()));
        }
        keymap = std::move(*read);
    }
    const auto ordered = orderedRequiredPairs(requiredPairs);
    return admitWithRow(identity, ordered, keymap, rows);
}

} // namespace cuexis::player
