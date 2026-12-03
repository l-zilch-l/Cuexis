#include "cxc_directory_internal.hpp"
#include "cxc_package_helpers.hpp"
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/cxc/cxc_gameplay_package.hpp>

#include <cstring>

namespace cuexis::cxc {
namespace {
using namespace package_internal;
using Paths = std::set<std::string, std::less<>>;
using Data = detail::CxcPackageData;
using json::Value;
constexpr std::string_view extension = "cuexis.gameplay-entry.v2";
constexpr std::string_view directoryPath = "$/project/extensions/cuexis.gameplay-entry.v2";

auto stringField(const Value& row, std::string_view key) -> std::string_view {
    const auto* field = row.find(key);
    return field && field->string() ? std::string_view{*field->string()} : std::string_view{};
}
auto integer(const Value& row, std::string_view key) -> std::optional<std::uint64_t> {
    const auto* field = row.find(key);
    if (field && field->unsignedInteger())
        return *field->unsignedInteger();
    return {};
}
auto fields(const Value& value, std::initializer_list<std::string_view> names) -> bool {
    return value.object() && value.object()->size() == names.size() &&
           std::ranges::all_of(names, [&](auto key) { return value.find(key); });
}
auto digest(std::string_view s) -> bool {
    return s.size() == 64 && std::ranges::all_of(s, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}
auto encoding(const Value& row) -> std::optional<GameplayEncoding> {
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
auto array(const Value& row, std::string_view key) -> const Value::Array* {
    const auto* field = row.find(key);
    return field ? field->array() : nullptr;
}
auto strings(const Value& row, std::string_view key) -> bool {
    const auto* seq = array(row, key);
    return seq && std::ranges::all_of(*seq, [](const Value& value) {
               return value.string() && !value.string()->empty();
           });
}
auto validCapList(const Value& row, std::string_view key) -> bool {
    const auto* seq = array(row, key);
    return seq && std::ranges::all_of(*seq, [](const Value& v) {
               const auto* pair = v.array();
               return pair && pair->size() == 2 && (*pair)[0].string() && (*pair)[1].string() &&
                      !(*pair)[1].string()->empty();
           });
}
auto validAsset(const Data& data, const Value& value) -> bool {
    if (!fields(value,
                {"id", "type", "rootId", "logicalSource", "dependencies", "byteCount", "sha256"}))
        return false;
    const auto id = stringField(value, "id");
    const auto root = stringField(value, "rootId");
    const auto logical = stringField(value, "logicalSource");
    const auto lookup = data.contentPaths.find(contentKey(root, logical));
    if (lookup == data.contentPaths.end())
        return false;
    const auto* entry = findZipEntry(data, lookup->second);
    if (!entry || integer(value, "byteCount") != entry->metadata.byteCount ||
        stringField(value, "sha256") != entry->metadata.sha256)
        return false;
    const auto* deps = array(value, "dependencies");
    for (const auto& index : data.assetIndexes) {
        if (index.rootId != root)
            continue;
        for (const auto& asset : index.document.assets) {
            if (asset.id != id)
                continue;
            return asset.source == logical &&
                   integer(value, "type") == static_cast<std::uint64_t>(asset.type) && deps &&
                   std::ranges::equal(*deps, asset.dependencies,
                                      [](const Value& a, const std::string& b) {
                                          return a.string() && *a.string() == b;
                                      });
        }
    }
    return false;
}
auto validMetadata(const Data& data, const Value& row, GameplayEncoding kind) -> bool {
    const auto* playback = row.find("playback");
    if (!row.object() || stringField(row, "format") != "cuexis.gameplay-entry" ||
        integer(row, "version") != 2 || !playback || !playback->boolean() ||
        !*playback->boolean() ||
        stringField(row, "compilerProfile") != "gameplay.author.beat-us.v1")
        return false;
    if (kind == GameplayEncoding::sourceJson)
        return row.object()->size() == 8;
    if (row.object()->size() != 15 || !integer(row, "expandedEntityCount") ||
        !integer(row, "expandedRequirementCount") ||
        !digest(stringField(row, "compiledSemanticIdentity")))
        return false;
    const auto* rule = row.find("rulesetBinding");
    const auto* cap = row.find("capabilityClosure");
    const auto* res = row.find("resourcePresentationClosure");
    const auto* src = row.find("sourceOf");
    if (!rule || !fields(*rule, {"modeId", "scoreDigest"}) ||
        stringField(*rule, "modeId").empty() || !digest(stringField(*rule, "scoreDigest")) ||
        !cap || !fields(*cap, {"declared", "derived", "requiredFeatures"}) ||
        !validCapList(*cap, "declared") || !validCapList(*cap, "derived") ||
        !strings(*cap, "requiredFeatures") || !res ||
        !fields(*res, {"gameplayResources", "chartResources", "assets", "bindings"}) ||
        !strings(*res, "gameplayResources") || !array(*res, "chartResources") ||
        !array(*res, "assets") || !array(*res, "bindings") || !src ||
        !fields(*src, {"kind", "documentIds"}) || stringField(*src, "kind") != "not-packaged" ||
        !strings(*src, "documentIds"))
        return false;
    return std::ranges::all_of(*array(*res, "assets"),
                               [&](const auto& a) { return validAsset(data, a); });
}
auto capsuleHeader(std::span<const std::byte> bytes) -> bool {
    if (bytes.size() < 96 || std::memcmp(bytes.data(), "CXPK5\0\0\0", 8) != 0)
        return false;
    auto u32 = [&](size_t pos) {
        std::uint32_t n = 0;
        for (unsigned i = 0; i < 4; ++i)
            n |= std::to_integer<std::uint32_t>(bytes[pos + i]) << (8 * i);
        return n;
    };
    return u32(8) == (96U << 16 | 1U) && u32(12) == 1 && u32(16) == bytes.size() && u32(20) == 96 &&
           std::uint64_t{u32(24)} * 32 == u32(28) && u32(28) <= bytes.size() - 96 && u32(72) == 0 &&
           u32(88) == 5 && u32(92) == detail::crc32(bytes.first(92));
}
auto validateSource(Data& data, std::string_view path, Paths& reachable,
                    core::Diagnostics& diagnostics, const CxcPackageLimits& limits) -> bool {
    auto chartLimits = limits.chart;
    chartLimits.maxInputBytes = std::min(chartLimits.maxInputBytes, limits.maxEntryBytes);
    chartLimits.maxDiagnostics = std::min(chartLimits.maxDiagnostics, limits.maxDiagnostics);
    const auto* sourceEntry = findZipEntry(data, path);
    if (sourceEntry->metadata.byteCount > chartLimits.maxInputBytes) {
        addError(diagnostics, "cxc.budget.exceeded", "Chart source exceeds its input limit",
                 std::string{path}, path);
        return false;
    }
    const auto source = entryText(data, path);
    auto parsed = chart::ChartV5Loader::load(*source, chartLimits);
    const bool ok = parsed.hasValue();
    appendDiagnostics(diagnostics, std::move(parsed.diagnostics));
    if (!ok)
        return false;
    auto& chart = *parsed.document;
    std::vector<chart::ProjectDocument> imports;
    for (const auto* refs : {&chart.coreImports, &chart.animationTemplateImports}) {
        for (const auto& ref : *refs) {
            const auto* entry = findZipEntry(data, ref.source);
            if (!entry ||
                !detail::isPortablePath(ref.source, limits.maxPathBytes, limits.maxPathDepth) ||
                entry->metadata.byteCount > chartLimits.maxAnimationTemplateBytes) {
                addError(diagnostics, "cxc.entry.missing", "CXT import unavailable", ref.fieldPath,
                         ref.source);
                return false;
            }
            imports.push_back({ref.source, textFromBytes(archiveEntryBytes(data, *entry))});
        }
    }
    auto compiled = chart::compileChartV5Source(*source, imports, chartLimits);
    appendDiagnostics(diagnostics, std::move(compiled.diagnostics));
    if (!compiled.value)
        return false;
    const auto asset = [&](const chart::AssetId& id, project::AssetType type) {
        for (const auto& index : data.assetIndexes)
            for (const auto& item : index.document.assets)
                if (item.id == id.value && item.type == type)
                    return true;
        addError(diagnostics, "cxc.entry.missing", "Missing or incorrectly typed Chart asset",
                 std::string{path}, id.value);
        return false;
    };
    const auto renderable = [&](const auto& row) {
        return asset(row.mesh, project::AssetType::Mesh) &&
               asset(row.material, project::AssetType::Material);
    };
    const auto& value = *compiled.value;
    if (value.source.audio && !asset(value.source.audio->mainMusic, project::AssetType::Audio))
        return false;
    for (const auto& object : value.source.objects)
        if (object.components.renderable && !renderable(*object.components.renderable))
            return false;
    for (const auto& entity : value.generatedEntities)
        for (const auto& component : entity.components)
            if (const auto* row = std::get_if<chart::CanonicalRenderable>(&component);
                row && !renderable(*row))
                return false;
    const auto stepExists = [&](const auto& step) {
        const auto* id = std::get_if<chart::AssetId>(&step.value);
        return !id || asset(*id, project::AssetType::Material);
    };
    for (const auto& behavior : value.source.behaviors)
        if (!std::ranges::all_of(behavior.stepEvents, stepExists))
            return false;
    for (const auto& clip : value.animation.clips)
        for (const auto& track : clip.clip.stepTracks)
            if (!std::ranges::all_of(track.steps, stepExists))
                return false;
    for (const auto& material : value.importedMaterials)
        if (!asset(material.id, project::AssetType::Material))
            return false;
    const auto appendDocument = [&](chart::ProjectDocument doc) {
        if (std::ranges::find(data.projectDocuments, doc.path, &chart::ProjectDocument::path) ==
            data.projectDocuments.end())
            data.projectDocuments.push_back(std::move(doc));
    };
    for (auto& doc : imports) {
        reachable.insert(doc.path);
        appendDocument(std::move(doc));
    }
    appendDocument({std::string{path}, *source});
    return true;
}

void collectPaths(const Value& extensions, std::string_view id, Paths& paths) {
    const auto* legacy = extensions.find(id);
    if (!legacy)
        return;
    if (const auto* rows = array(*legacy, "entries"))
        for (const auto& row : *rows)
            paths.emplace(stringField(row, "path"));
}
bool inspect(Data& data, std::string_view bootstrap, Paths& reachable,
             core::Diagnostics& diagnostics, const CxcPackageLimits& limits, void* ctx) {
    auto& entries = *static_cast<std::vector<GameplayEntry>*>(ctx);
    const auto& projectLimits = limits.project;
    const auto ext = json::parse(
        data.project.extensions.canonicalText,
        {projectLimits.maxInputBytes, projectLimits.maxNestingDepth, projectLimits.maxStringBytes});
    const auto required =
        std::ranges::find(data.manifest.requiredExtensions, extension, &CxcRequiredExtension::id);
    const auto* dir = ext ? ext->find(extension) : nullptr;
    const auto error = [&](std::string code, std::string_view path) {
        addError(diagnostics, std::move(code), "Invalid gameplay entry directory",
                 std::string{directoryPath}, path);
        return false;
    };
    if (!dir && required == data.manifest.requiredExtensions.end())
        return false;
    if (!dir || required == data.manifest.requiredExtensions.end() || required->version != 2 ||
        !fields(*dir, {"entries"}))
        return error("cxc.project.invalid", extension);
    const auto* rows = array(*dir, "entries");
    if (!rows || rows->empty() || rows->size() > limits.maxEntries)
        return error("cxc.project.invalid", extension);
    Paths occupied;
    collectPaths(*ext, "cuexis.gameplay-entry.v1", occupied);
    collectPaths(*ext, "cuexis.chart-entry.v1", occupied);
    const auto manifestExt = json::parse(
        data.manifest.canonicalExtensionsJson,
        {limits.maxManifestBytes, limits.manifest.maxNestingDepth, limits.manifest.maxStringBytes});
    if (manifestExt)
        collectPaths(*manifestExt, "cuexis.chart-entry.v1", occupied);
    bool handled = false;
    for (const auto& row : *rows) {
        const auto path = stringField(row, "path");
        const auto kind = encoding(row);
        if (!detail::isPortablePath(path, limits.maxPathBytes, limits.maxPathDepth) ||
            occupied.contains(path) || (!entries.empty() && entries.back().path >= path) ||
            path == data.manifest.projectPath || path == "cuexis.cxc.json")
            return error("cxc.project.invalid", path);
        const auto* entry = findZipEntry(data, path);
        if (!entry)
            return error("cxc.entry.missing", path);
        if (stringField(row, "artifactIdentity") != entry->metadata.sha256)
            return error("cxc.entry.hash_mismatch", path);
        if (!kind || !validMetadata(data, row, *kind))
            return error("cxc.project.invalid", path);
        if (*kind == GameplayEncoding::sourceJson) {
            if (!validateSource(data, path, reachable, diagnostics, limits))
                return error("cxc.project.invalid", path);
        } else {
            if (*integer(row, "expandedEntityCount") >
                    chart::PackedChartLimits{}.maxPackedEntities ||
                *integer(row, "expandedRequirementCount") >
                    chart::PackedChartLimits{}.maxPackedRequirements)
                return error("cxc.budget.exceeded", path);
            const auto bytes = archiveEntryBytes(data, *entry);
            if (*kind == GameplayEncoding::capsule5) {
                if (!capsuleHeader(bytes))
                    return error("cxc.project.invalid", path);
            } else {
                const auto graph = json::parse(
                    std::string_view{reinterpret_cast<const char*>(bytes.data()), bytes.size()},
                    {limits.maxEntryBytes, limits.chart.maxNestingDepth, limits.maxEntryBytes});
                if (!graph || stringField(*graph, "format") != "cuexis.gameplay-graph" ||
                    integer(*graph, "graphFormatRevision") != 2 ||
                    integer(*graph, "capsuleRevision") != 5)
                    return error("cxc.project.invalid", path);
            }
        }
        auto metadata = json::serialize(row);
        if (!metadata)
            return error("cxc.project.invalid", path);
        entries.push_back({std::string{path}, *kind, entry->metadata.sha256, std::move(*metadata)});
        reachable.emplace(path);
        handled |= path == bootstrap;
    }
    return handled;
}
auto finish(CxcPackageResult result, std::vector<GameplayEntry>& entries) -> GameplayPackageResult {
    if (!result.hasValue())
        return {std::nullopt, std::move(result.diagnostics)};
    return {GameplayPackage{std::move(*result.package), std::move(entries)},
            std::move(result.diagnostics)};
}
} // namespace
auto GameplayPackage::select(std::string_view path) const -> core::Result<GameplayEntry> {
    const auto row = std::ranges::lower_bound(entries, path, {}, &GameplayEntry::path);
    if (path.empty() || row == entries.end() || row->path != path)
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Select an exact declared gameplay entry"}
                .withContext("reason", path.empty() ? "entry_required" : "entry_not_declared")
                .withContext("fieldPath", "/entry/path"));
    return *row;
}
auto loadGameplayPackage(std::vector<std::byte> bytes, const CxcPackageLimits& limits)
    -> GameplayPackageResult {
    std::vector<GameplayEntry> entries;
    return finish(detail::loadWithDirectory(std::move(bytes), limits, {inspect, &entries}),
                  entries);
}
auto loadGameplayPackageFile(const std::filesystem::path& path, const CxcPackageLimits& limits)
    -> GameplayPackageResult {
    std::vector<GameplayEntry> entries;
    return finish(detail::loadFileWithDirectory(path, limits, {inspect, &entries}), entries);
}
auto writeGameplayPackage(CxcWriteRequest request, const CxcPackageLimits& limits)
    -> CxcWriteResult {
    std::vector<GameplayEntry> entries;
    return detail::writeWithDirectory(std::move(request), limits, {inspect, &entries});
}
} // namespace cuexis::cxc
