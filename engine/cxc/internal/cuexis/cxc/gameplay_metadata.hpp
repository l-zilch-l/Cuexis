#pragma once

#include <cuexis/json/value.hpp>

#include <cuexis/cxc/cxc_gameplay_package.hpp>

#include <algorithm>
#include <charconv>
#include <limits>
#include <string>

namespace cuexis::cxc::gameplay_directory_internal {
using json::Value;

inline auto stringField(const Value& row, std::string_view key) -> std::string_view {
    const auto* field = row.find(key);
    return field && field->string() ? std::string_view{*field->string()} : std::string_view{};
}

inline auto integer(const Value& row, std::string_view key) -> std::optional<std::uint64_t> {
    const auto* field = row.find(key);
    if (field && field->unsignedInteger())
        return *field->unsignedInteger();
    return {};
}

inline auto fields(const Value& value, std::initializer_list<std::string_view> names) -> bool {
    return value.object() && value.object()->size() == names.size() &&
           std::ranges::all_of(names, [&](auto key) { return value.find(key); });
}

inline auto digest(std::string_view value) -> bool {
    return value.size() == 64 && std::ranges::all_of(value, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

inline auto encoding(const Value& row) -> std::optional<GameplayEncoding> {
    const auto kind = stringField(row, "entryKind");
    const auto token = stringField(row, "encoding");
    if (kind == "chart" && token == "source-json")
        return GameplayEncoding::sourceJson;
    if (kind == "packed-chart" && token == "capsule.5")
        return GameplayEncoding::capsule5;
    if (kind == "gameplay-graph" && token == "graph.2")
        return GameplayEncoding::graph2;
    return {};
}

inline auto array(const Value& row, std::string_view key) -> const Value::Array* {
    const auto* field = row.find(key);
    return field ? field->array() : nullptr;
}

inline auto strings(const Value& row, std::string_view key) -> bool {
    const auto* seq = array(row, key);
    return seq && std::ranges::all_of(*seq, [](const Value& value) {
               return value.string() && !value.string()->empty();
           });
}

inline auto signedInteger(const Value& value) -> bool {
    return value.signedInteger() ||
           (value.unsignedInteger() &&
            *value.unsignedInteger() <=
                static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)()));
}

//  Canonical u64 decimal string (author profile and CompiledCapsule metadata encoding):
//  digits only, no leading zeros except "0", at most 20 characters, value fits uint64 and
//  round-trips through to_string. The v2 entry metadata uses this encoding; a JSON number is
//  not accepted here.
inline auto canonicalU64(const Value& value) -> bool {
    const auto* text = value.string();
    if (text == nullptr || text->empty() || text->size() > 20) {
        return false;
    }
    for (const auto character : *text) {
        if (character < '0' || character > '9') {
            return false;
        }
    }
    if (text->size() > 1 && (*text)[0] == '0') {
        return false;
    }
    std::uint64_t parsed{};
    const auto result = std::from_chars(text->data(), text->data() + text->size(), parsed);
    return result.ec == std::errc{} && result.ptr == text->data() + text->size() &&
           std::to_string(parsed) == *text;
}

inline auto token(const Value& row, std::string_view key,
                  std::initializer_list<std::string_view> tokens) -> bool {
    return std::ranges::find(tokens, stringField(row, key)) != tokens.end();
}

// An engaged empty string identifies the row itself; other errors are relative field paths.
inline auto bindingFieldError(const Value& row) -> std::optional<std::string> {
    if (!fields(row, {"bindingId", "source", "phase", "outcome", "timing", "target", "visible",
                      "start", "end", "aggregation", "groupMembers"}))
        return "";
    for (const auto key : {"bindingId", "target"})
        if (stringField(row, key).empty())
            return "/" + std::string{key};
    const auto& source = *row.find("source");
    if (!fields(source, {"chartEntryId", "invocationId", "moduleId", "exportId",
                         "requirementLocalId", "emissionPath"}))
        return "/source";
    for (const auto key :
         {"chartEntryId", "invocationId", "moduleId", "exportId", "requirementLocalId"})
        if (stringField(source, key).empty())
            return "/source/" + std::string{key};
    const auto* steps = array(source, "emissionPath");
    if (!steps)
        return "/source/emissionPath";
    for (std::size_t i = 0; i < steps->size(); ++i) {
        const auto& step = (*steps)[i];
        const auto prefix = "/source/emissionPath/" + std::to_string(i);
        if (!fields(step, {"nodeId", "repeatIndex"}))
            return prefix;
        if (stringField(step, "nodeId").empty())
            return prefix + "/nodeId";
        if (!canonicalU64(*step.find("repeatIndex"))) {
            return prefix + "/repeatIndex";
        }
    }
    if (!token(row, "phase", {"tap", "head", "body", "tail"}))
        return "/phase";
    if (!token(row, "outcome", {"hit", "miss"}))
        return "/outcome";
    if (!token(row, "timing", {"any", "early", "exact", "late"}))
        return "/timing";
    if (!row.find("visible")->boolean())
        return "/visible";
    if (!signedInteger(*row.find("start")))
        return "/start";
    if (!row.find("end")->isNull() && !signedInteger(*row.find("end")))
        return "/end";
    if (!token(row, "aggregation", {"any", "all", "groupCommit"}))
        return "/aggregation";
    if (!strings(row, "groupMembers"))
        return "/groupMembers";
    return {};
}

inline auto validCapList(const Value& row, std::string_view key) -> bool {
    const auto* seq = array(row, key);
    return seq && std::ranges::all_of(*seq, [](const Value& value) {
               const auto* pair = value.array();
               return pair && pair->size() == 2 && (*pair)[0].string() &&
                      !(*pair)[0].string()->empty() && (*pair)[1].string();
           });
}

inline auto assetFieldError(const Value& row) -> std::optional<std::string> {
    if (!fields(row,
                {"id", "type", "rootId", "logicalSource", "dependencies", "byteCount", "sha256"}))
        return "";
    for (const auto key : {"id", "rootId", "logicalSource"})
        if (stringField(row, key).empty())
            return "/" + std::string{key};
    if (!integer(row, "type") || *integer(row, "type") > 4)
        return "/type";
    if (!strings(row, "dependencies"))
        return "/dependencies";
    if (!integer(row, "byteCount"))
        return "/byteCount";
    if (!digest(stringField(row, "sha256")))
        return "/sha256";
    return {};
}

inline auto metadataFieldError(const Value& row, GameplayEncoding kind)
    -> std::optional<std::string> {
    if (!row.object() || stringField(row, "format") != "cuexis.gameplay-entry")
        return "/format";
    if (integer(row, "version") != 2)
        return "/version";
    const auto* playback = row.find("playback");
    if (!playback || !playback->boolean() || !*playback->boolean())
        return "/playback";
    if (stringField(row, "compilerProfile") != "gameplay.author.beat-us.v1")
        return "/compilerProfile";
    if (!digest(stringField(row, "artifactIdentity")))
        return "/artifactIdentity";
    if (kind == GameplayEncoding::sourceJson)
        return row.object()->size() == 8 ? std::nullopt : std::optional<std::string>{""};
    if (row.object()->size() != 15)
        return "";
    for (const auto key : {"expandedEntityCount", "expandedRequirementCount"})
        if (!integer(row, key))
            return "/" + std::string{key};
    if (!digest(stringField(row, "compiledSemanticIdentity")))
        return "/compiledSemanticIdentity";
    const auto* rule = row.find("rulesetBinding");
    if (!rule || !fields(*rule, {"modeId", "scoreDigest"}))
        return "/rulesetBinding";
    if (stringField(*rule, "modeId").empty())
        return "/rulesetBinding/modeId";
    if (!digest(stringField(*rule, "scoreDigest")))
        return "/rulesetBinding/scoreDigest";
    const auto* cap = row.find("capabilityClosure");
    if (!cap || !fields(*cap, {"declared", "derived", "requiredFeatures"}))
        return "/capabilityClosure";
    for (const auto key : {"declared", "derived"})
        if (!validCapList(*cap, key))
            return "/capabilityClosure/" + std::string{key};
    if (!strings(*cap, "requiredFeatures"))
        return "/capabilityClosure/requiredFeatures";
    const auto* res = row.find("resourcePresentationClosure");
    if (!res || !fields(*res, {"gameplayResources", "chartResources", "assets", "bindings"}))
        return "/resourcePresentationClosure";
    if (!strings(*res, "gameplayResources"))
        return "/resourcePresentationClosure/gameplayResources";
    for (const auto key : {"chartResources", "assets", "bindings"})
        if (!array(*res, key))
            return "/resourcePresentationClosure/" + std::string{key};
    const auto& uses = *array(*res, "chartResources");
    for (std::size_t i = 0; i < uses.size(); ++i) {
        const auto* pair = uses[i].array();
        if (!pair || pair->size() != 2 || !(*pair)[0].string() || (*pair)[0].string()->empty() ||
            !(*pair)[1].unsignedInteger() || *(*pair)[1].unsignedInteger() > 4)
            return "/resourcePresentationClosure/chartResources/" + std::to_string(i);
    }
    const auto& assets = *array(*res, "assets");
    for (std::size_t i = 0; i < assets.size(); ++i)
        if (auto field = assetFieldError(assets[i]))
            return "/resourcePresentationClosure/assets/" + std::to_string(i) + *field;
    const auto& bindings = *array(*res, "bindings");
    for (std::size_t i = 0; i < bindings.size(); ++i)
        if (auto field = bindingFieldError(bindings[i]))
            return "/resourcePresentationClosure/bindings/" + std::to_string(i) + *field;
    const auto* src = row.find("sourceOf");
    if (!src || !fields(*src, {"kind", "documentIds"}))
        return "/sourceOf";
    if (stringField(*src, "kind") != "not-packaged")
        return "/sourceOf/kind";
    if (!strings(*src, "documentIds"))
        return "/sourceOf/documentIds";
    return {};
}
} // namespace cuexis::cxc::gameplay_directory_internal
