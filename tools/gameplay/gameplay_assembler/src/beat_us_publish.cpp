#include "beat_us_internal.hpp"
#include "publish_fs_internal.hpp"
#include <algorithm>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/json/gameplay_author.hpp>
#include <cuexis/tools/asset_publish.hpp>
#include <cuexis_internal/sha256.hpp>
#include <iostream>

namespace cuexis::tools {
namespace {
namespace gp = gameplay_packed;
using json::Value;
using Bytes = std::vector<std::byte>;
struct Reject {
    core::Error error;
};
template <typename T> auto take(core::Result<T> result) -> T {
    if (!result)
        throw Reject{std::move(result.error())};
    if constexpr (!std::is_void_v<T>)
        return std::move(*result);
}
void require(bool ok, std::string_view message) {
    if (!ok)
        throw Reject{core::Error{"playback.gameplay.invalid", std::string{message}}};
}
Bytes bytes(std::string_view text) {
    auto view = std::as_bytes(std::span{text});
    return {view.begin(), view.end()};
}
std::string_view text(std::span<const std::byte> data) {
    return {reinterpret_cast<const char*>(data.data()), data.size()};
}
auto authoredNormalization(std::string_view sourceText, const chart::ChartLimits& limits)
    -> std::string {
    const auto authored = chart::ChartV5Loader::load(sourceText, limits);
    if (!authored.hasValue()) {
        for (const auto& diagnostic : authored.diagnostics.items()) {
            if (diagnostic.severity() == core::DiagnosticSeverity::Error) {
                throw Reject{core::Error{std::string{diagnostic.code()},
                                        std::string{diagnostic.message()}}
                                 .withContext("fieldPath", std::string{diagnostic.fieldPath()})};
            }
        }
    }
    require(authored.hasValue() && authored.document->gameplay.graphFields,
            "Chart v5 gameplay common could not be loaded");
    return authored.document->gameplay.graphFields->common.normalizationProfileToken;
}
auto assets(const cxc::CxcPackage& package) {
    std::vector<gp::CompiledAssetInput> result;
    for (const auto& index : package.assetIndexes()) {
        const auto& roots = package.project().assetRoots;
        auto root = std::ranges::find(roots, index.rootId, &project::AssetRoot::id);
        require(root != roots.end(), "Asset index root is missing");
        for (const auto& row : index.document.assets) {
            auto data = package.entryBytes(root->path + "/" + row.source);
            require(data.has_value(), "Asset bytes missing from snapshot");
            result.push_back({row.id, static_cast<gp::ResourceAssetType>(row.type), root->id,
                              row.source, row.dependencies, data->size(),
                              core::detail::sha256(*data)});
        }
    }
    return result;
}
void publishCxc(const cxc::CxcPackage& base, const std::filesystem::path& output,
                std::vector<cxc::CxcWriteEntry> files, const Value::Array& rows) {
    cxc::CxcWriteRequest request;
    request.entries = std::move(files);
    request.requiredExtensions = base.manifest().requiredExtensions;
    request.extensionsJson = base.manifest().canonicalExtensionsJson;
    for (const auto& entry : base.entries()) {
        if (entry.path == "cuexis.cxc.json")
            continue;
        const auto data = base.entryBytes(entry.path).value();
        if (entry.path != base.manifest().projectPath) {
            request.entries.push_back({entry.path, {data.begin(), data.end()}});
            continue;
        }
        project::ProjectLimits limits;
        auto projectValue = take(json::parse(
            text(data), {limits.maxInputBytes, limits.maxNestingDepth, limits.maxStringBytes}));
        auto& entries = *projectValue.find("extensions")
                             ->find("cuexis.gameplay-entry.v2")
                             ->find("entries")
                             ->array();
        entries.insert(entries.end(), rows.begin(), rows.end());
        std::ranges::sort(entries, {}, [](const Value& row) -> const std::string& {
            return *row.find("path")->string();
        });
        request.entries.push_back({entry.path, bytes(take(json::serialize(projectValue)))});
    }
    auto built = cxc::writeGameplayPackage(std::move(request));
    if (!built.hasValue()) {
        for (const auto& diagnostic : built.diagnostics.items())
            std::cerr << diagnostic.code() << ": " << diagnostic.message() << '\n';
        require(false, "Compiled CXC validation failed");
    }
    const auto target = std::filesystem::absolute(output);
    auto lock = take(PublicationLock::acquire(target.parent_path() / publicationLockName));
    const auto temporary = detail::uniqueSibling(target, "staging");
    struct Cleanup {
        std::filesystem::path path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    };
    take(detail::writeFileExclusive(temporary, *built.bytes));
    Cleanup cleanup{temporary};
    auto reloaded = cxc::loadGameplayPackageFile(temporary);
    require(reloaded.package && std::ranges::equal(reloaded.package->package.bytes(), *built.bytes),
            "CXC staging read-back failed");
    take(detail::replaceAtomically(temporary, target));
    take(detail::syncDirectory(target.parent_path()));
}
} // namespace
auto publishBeatUs(const cxc::GameplayPackage& base, const cxc::GameplayEntry& source,
                   const std::filesystem::path& output, bool filesystem, bool capsule,
                   std::optional<gp::GraphReaderLimits> graph) -> core::Result<void> try {
    const auto sourceText = text(base.package.entryBytes(source.path).value());
    gp::CompiledArtifactLimits limits{};
    gp::CompiledDecodeContext context{};
    context.identities.session.normalizationProfileToken =
        authoredNormalization(sourceText, limits.chart);
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    auto inputs = assets(base.package);
    auto product = take(gp::compilePreparedArtifact(
        sourceText, {context, base.package.projectDocuments(), inputs, {}}, limits));
    context.expectedCompiledDigest = product.compiledDigest;
    Value::Array rows;
    std::vector<cxc::CxcWriteEntry> files;
    const auto add = [&](std::string path, bool isGraph, Bytes data,
                         const gp::CompiledCapsule& decoded) {
        require(path.size() <= cxc::CxcPackageLimits{}.maxPathBytes,
                "Output path exceeds CXC limit");
        rows.push_back(take(compiledDirectoryRow(decoded, limits, path, isGraph, data)));
        files.push_back({std::move(path), std::move(data)});
    };
    if (capsule) {
        auto data = take(gp::encodeCompiledCapsule(product, limits));
        auto decoded = take(gameplay_packed_read::decodeCompiledCapsule(data, context, limits));
        add(source.path + ".capsule.5", false, std::move(data), decoded);
    }
    if (graph) {
        auto json = take(gp::encodeCompiledGraph(
            product, {graph->maxBytes, graph->maxStringBytes, graph->maxRowAtoms, true}, limits));
        auto decoded =
            take(gameplay_packed_read::decodeCompiledGraph(json, context, *graph, limits));
        add(source.path + ".graph.2", true, bytes(json), decoded);
    }
    auto directory = take(json::serialize(Value{Value::Object{{"entries", Value{rows}}}}));
    if (filesystem) {
        GenerationPublishRequest request;
        request.root = output;
        request.generationId = core::detail::sha256Hex(bytes(directory));
        for (auto& file : files)
            request.entries.push_back({file.path, std::move(file.bytes)});
        request.entries.push_back({"cuexis.gameplay-entry.v2.json", bytes(directory)});
        take(publishAndAdoptGeneration(request));
    } else
        publishCxc(base.package, output, std::move(files), rows);
    std::cout << directory << '\n';
    return {};
} catch (Reject& r) {
    return core::unexpected(std::move(r.error));
} catch (const std::exception& e) {
    return core::unexpected(core::Error{"playback.gameplay.invalid", e.what()});
}
} // namespace cuexis::tools
