#include "cxc_directory_internal.hpp"
#include "cxc_package_helpers.hpp"
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/cxc/cxc_gameplay_package.hpp>

#include "cxc_gameplay_metadata_internal.hpp"

#include <cstring>

namespace cuexis::cxc {
namespace {
using namespace package_internal;
using Paths = std::set<std::string, std::less<>>;
using Data = detail::CxcPackageData;
using json::Value;
using namespace gameplay_directory_internal;
constexpr std::string_view extension = "cuexis.gameplay-entry.v2";
constexpr std::string_view directoryPath = "$/project/extensions/cuexis.gameplay-entry.v2";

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
    chartLimits.maxAnimationTemplateBytes =
        std::min(chartLimits.maxAnimationTemplateBytes, limits.maxEntryBytes);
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
            if (!detail::isPortablePath(ref.source, limits.maxPathBytes, limits.maxPathDepth)) {
                addError(diagnostics,
                         core::Error{"cxc.project.invalid", "CXT import path is not portable"}
                             .withContext("path", ref.source)
                             .withContext("reason", "entry_shape"),
                         ref.fieldPath);
                return false;
            }
            if (!entry) {
                addError(diagnostics,
                         core::Error{"cxc.entry.missing", "CXT import unavailable"}
                             .withContext("path", ref.source)
                             .withContext("reason", "missing_entry"),
                         ref.fieldPath);
                return false;
            }
            if (entry->metadata.byteCount > chartLimits.maxAnimationTemplateBytes) {
                addError(diagnostics,
                         core::Error{"cxc.budget.exceeded", "CXT import exceeds its input limit"}
                             .withContext("path", ref.source)
                             .withContext("reason", "limit_exceeded"),
                         ref.fieldPath);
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
    const auto error = [&](std::string code, std::string_view path,
                           std::string field = std::string{directoryPath},
                           std::string reason = "entry_shape") {
        auto diagnostic = core::Diagnostic{core::DiagnosticSeverity::Error, std::move(code),
                                           "Invalid gameplay entry directory", std::move(field)};
        diagnostic.withContext("path", std::string{path}).withContext("reason", std::move(reason));
        static_cast<void>(diagnostics.add(std::move(diagnostic)));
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
    // Validate every directory row before inspecting any referenced file.
    for (std::size_t i = 0; i < rows->size(); ++i) {
        const auto& row = (*rows)[i];
        const auto path = stringField(row, "path");
        const auto field = std::string{directoryPath} + "/entries/" + std::to_string(i);
        const auto kind = encoding(row);
        if (!detail::isPortablePath(path, limits.maxPathBytes, limits.maxPathDepth) ||
            occupied.contains(path) || (i && stringField((*rows)[i - 1], "path") >= path) ||
            path == data.manifest.projectPath || path == "cuexis.cxc.json")
            return error("cxc.project.invalid", path, field + "/path");
        if (!kind)
            return error("cxc.project.invalid", path, field + "/encoding");
        if (auto invalid = metadataFieldError(row, *kind))
            return error("cxc.project.invalid", path, field + *invalid);
        if (*kind != GameplayEncoding::sourceJson) {
            const auto& assets = *array(*row.find("resourcePresentationClosure"), "assets");
            for (std::size_t j = 0; j < assets.size(); ++j)
                if (!detail::isPortablePath(stringField(assets[j], "logicalSource"),
                                            limits.maxPathBytes, limits.maxPathDepth))
                    return error("cxc.project.invalid", path,
                                 field + "/resourcePresentationClosure/assets/" +
                                     std::to_string(j) + "/logicalSource");
        }
    }
    bool handled = false;
    for (std::size_t i = 0; i < rows->size(); ++i) {
        const auto& row = (*rows)[i];
        const auto path = stringField(row, "path");
        const auto kind = *encoding(row);
        const auto field = std::string{directoryPath} + "/entries/" + std::to_string(i);
        const auto* entry = findZipEntry(data, path);
        if (!entry)
            return error("cxc.entry.missing", path, field + "/path", "missing_entry");
        if (stringField(row, "artifactIdentity") != entry->metadata.sha256)
            return error("cxc.entry.hash_mismatch", path, field + "/artifactIdentity",
                         "artifact_digest_mismatch");
        if (kind == GameplayEncoding::sourceJson) {
            if (!validateSource(data, path, reachable, diagnostics, limits))
                return false;
        } else {
            for (const auto& [key, limit] :
                 {std::pair{"expandedEntityCount", chart::PackedChartLimits{}.maxPackedEntities},
                  std::pair{"expandedRequirementCount",
                            chart::PackedChartLimits{}.maxPackedRequirements}})
                if (*integer(row, key) > limit)
                    return error("cxc.budget.exceeded", path, field + "/" + key, "limit_exceeded");
            const auto& assets = *array(*row.find("resourcePresentationClosure"), "assets");
            for (std::size_t j = 0; j < assets.size(); ++j)
                if (auto invalid = assetClosureError(data, assets[j]))
                    return error("cxc.project.invalid", path,
                                 field + "/resourcePresentationClosure/assets/" +
                                     std::to_string(j) + *invalid);
            const auto bytes = archiveEntryBytes(data, *entry);
            if (kind == GameplayEncoding::capsule5) {
                if (!capsuleHeader(bytes))
                    return error("cxc.project.invalid", path, field + "/encoding");
            } else {
                const auto graph = json::parse(
                    std::string_view{reinterpret_cast<const char*>(bytes.data()), bytes.size()},
                    {limits.maxEntryBytes, limits.chart.maxNestingDepth, limits.maxEntryBytes});
                if (!graph || stringField(*graph, "format") != "cuexis.gameplay-graph" ||
                    integer(*graph, "graphFormatRevision") != 2 ||
                    integer(*graph, "capsuleRevision") != 5)
                    return error("cxc.project.invalid", path, field + "/encoding");
            }
        }
        auto metadata = json::serialize(row);
        if (!metadata)
            return error("cxc.project.invalid", path, field);
        entries.push_back({std::string{path}, kind, entry->metadata.sha256, std::move(*metadata)});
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
