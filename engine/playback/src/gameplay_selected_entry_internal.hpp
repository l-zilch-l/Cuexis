#pragma once

// Build-only adapter for an exact v2 directory selection. Reader and Source share the same
// admission, metadata projection and owning Playback handoff.
#include "playback_source_internal.hpp"

#include <cuexis/chart/candidate_lowering.hpp>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis/cxc/gameplay_metadata.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/playback/compiled_source_access.hpp>
#include <cuexis/project/project_loader.hpp>
#include <cuexis/world/property.hpp>
#include <cuexis_internal/sha256.hpp>

#include <charconv>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <tuple>

namespace cuexis::playback::selected_entry_internal {
namespace gp = gameplay_packed;
namespace metadata = cxc::gameplay_directory_internal;
using V = json::Value;
using A = V::Array;
using O = V::Object;

struct Rejection final {
    core::Error error;
};
inline auto invalid(std::string path, std::string reason = "closure_mismatch") -> core::Error {
    return core::Error{"playback.gameplay.invalid", "Gameplay entry metadata mismatch"}
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", std::move(path));
}
inline void require(bool ok, std::string_view path) {
    if (!ok)
        throw Rejection{invalid(std::string{path}, "entry_shape")};
}
template <class T> auto checked(core::Result<T> result) -> T {
    if (!result)
        throw Rejection{std::move(result.error())};
    return std::move(*result);
}
inline auto number(auto value) -> V {
    return V{static_cast<std::uint64_t>(value)};
}
inline auto list(const auto& values, auto project) -> V {
    A rows;
    rows.reserve(values.size());
    for (const auto& value : values)
        rows.push_back(project(value));
    return V{std::move(rows)};
}
inline auto strings(const auto& values) -> V {
    return list(values, [](const auto& s) { return V{s}; });
}
inline auto digest(std::string_view text) -> gp::Digest {
    require(metadata::digest(text), "/entry/compiledSemanticIdentity");
    gp::Digest result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto pair = text.substr(i * 2, 2);
        const auto parsed = std::from_chars(pair.data(), pair.data() + 2, result[i], 16);
        require(parsed.ec == std::errc{} && parsed.ptr == pair.data() + 2,
                "/entry/compiledSemanticIdentity");
    }
    return result;
}
inline auto parse(std::string_view text, GameplayConfigurationDecodeBudget budget) -> V {
    const auto exceeded = [](std::string sourceCode) {
        return core::Error{"capability.budget_insufficient", "Explicit metadata budget exceeded"}
            .withContext("reason", "limit_exceeded")
            .withContext("fieldPath", "/entry/budget")
            .withContext("sourceCode", std::move(sourceCode));
    };
    if (!budget.testOnly || !budget.maxBytes || !budget.maxDepth || !budget.maxStringBytes ||
        !budget.maxValues || !budget.maxContainerElements)
        throw Rejection{exceeded("metadata.budget_required")};
    auto parsed =
        json::parseBounded(text, {{budget.maxBytes, budget.maxDepth, budget.maxStringBytes},
                                  budget.maxValues,
                                  budget.maxContainerElements});
    if (!parsed) {
        const auto code = parsed.error().code();
        if (code == "json.parse.size_limit" || code == "json.parse.depth_limit" ||
            code == "json.parse.string_limit" || code == "json.parse.value_limit" ||
            code == "json.parse.element_limit")
            throw Rejection{exceeded(std::string{code})};
        throw Rejection{std::move(parsed.error())};
    }
    return std::move(*parsed);
}
inline auto limits() -> gp::CompiledArtifactLimits {
    const cxc::CxcPackageLimits ceiling{};
    gp::CompiledArtifactLimits result{};
    result.resources = {
        std::min<std::uint64_t>(ceiling.maxEntryBytes, ceiling.manifest.maxEntryBytes),
        std::min<std::uint64_t>(ceiling.maxPackageBytes, ceiling.manifest.maxListedBytes),
        ceiling.maxDependencyDepth,
        ceiling.assetIndex.maxAssets,
        ceiling.assetIndex.maxDependenciesPerAsset,
        ceiling.assetIndex.maxAssetIdBytes,
        std::min(ceiling.maxPathBytes, ceiling.assetIndex.maxPortablePathBytes)};
    result.maxPropertyWritesPerFrame = world::maxPropertyWritesPerFrame;
    return result;
}
inline auto admission(const GameplayConfiguration& c) -> gp::CompiledDecodeContext {
    gp::CompiledDecodeContext result{};
    result.identities = {
        {c.engine[0], c.engine[1], c.engine[2], c.engine[3], c.engine[4], c.engine[5]},
        {c.rulesetInterfaceProjection, c.rulesetModuleOrder, c.rulesetBuild},
        {c.session[0], c.session[1], c.session[2], c.session[3]}};
    for (const auto& item : checked(gameplayCapabilities()))
        result.capabilities.recognisedCapabilityIds.push_back(item.id);
    result.capabilities.enabledCapabilityIds = c.enabledCapabilities;
    return result;
}

// This cursor only projects already validated canonical GPH0 atoms. It does not decode a second
// author model or interpret an untrusted wire stream.
struct GlobalProjection final {
    std::span<const judgement::GraphAtom> row;
    std::size_t position{};
    auto next() -> const judgement::GraphAtom& {
        require(position < row.size(), "/GPH0");
        return row[position++];
    }
    void skip(std::size_t n) {
        require(n <= row.size() - position, "/GPH0");
        position += n;
    }
    auto integer() -> std::uint64_t {
        const auto& atom = next();
        if (const auto* n = std::get_if<std::uint64_t>(&atom))
            return *n;
        if (const auto* n = std::get_if<std::int64_t>(&atom); n && *n >= 0)
            return static_cast<std::uint64_t>(*n);
        throw Rejection{invalid("/GPH0", "entry_shape")};
    }
    auto count() -> std::size_t {
        const auto n = integer();
        require(n <= row.size() - position, "/GPH0");
        return static_cast<std::size_t>(n);
    }
    auto boolean() -> bool {
        const auto* value = std::get_if<bool>(&next());
        require(value != nullptr, "/GPH0");
        return *value;
    }
    auto text() -> std::string {
        const auto* value = std::get_if<std::string>(&next());
        require(value != nullptr, "/GPH0");
        return *value;
    }
    auto reference(std::uint8_t kind) -> std::string {
        const auto* value = std::get_if<judgement::GraphReference>(&next());
        require(value && value->kind == kind, "/GPH0");
        return value->token;
    }
    auto references(std::uint8_t kind) -> V {
        A values;
        for (auto n = count(); n; --n)
            values.emplace_back(reference(kind));
        return V{std::move(values)};
    }
    auto texts() -> V {
        A values;
        for (auto n = count(); n; --n)
            values.emplace_back(text());
        return V{std::move(values)};
    }
    auto capabilities() -> V {
        A values;
        for (auto n = count(); n; --n) {
            // Capability structural projection: subdomain byte 0, u32 LE length, UTF-8 ID.
            auto encoded = reference(13);
            require(encoded.starts_with("cxgp2:") && encoded.size() >= 16, "/GPH0/capabilities");
            const auto hex = std::string_view{encoded}.substr(6);
            require(hex.size() % 2 == 0, "/GPH0/capabilities");
            std::vector<std::uint8_t> bytes(hex.size() / 2);
            for (std::size_t i = 0; i < bytes.size(); ++i) {
                const auto pair = hex.substr(i * 2, 2);
                const auto parsed = std::from_chars(pair.data(), pair.data() + 2, bytes[i], 16);
                require(parsed.ec == std::errc{} && parsed.ptr == pair.data() + 2,
                        "/GPH0/capabilities");
            }
            require(bytes[0] == 0, "/GPH0/capabilities");
            const auto size = std::uint32_t{bytes[1]} | (std::uint32_t{bytes[2]} << 8) |
                              (std::uint32_t{bytes[3]} << 16) | (std::uint32_t{bytes[4]} << 24);
            require(size == bytes.size() - 5, "/GPH0/capabilities");
            std::string id{reinterpret_cast<const char*>(bytes.data() + 5), size};
            auto revision = boolean() ? text() : std::string{};
            values.emplace_back(A{V{std::move(id)}, V{std::move(revision)}});
        }
        return V{std::move(values)};
    }
};
struct GlobalMetadata final {
    std::string mode, normalization, coordinator, execution, compiler;
    V declared, derived, features, resources, documents;
};
inline auto globalMetadata(const gp::CompiledCapsule& capsule) -> GlobalMetadata {
    GlobalProjection input{capsule.rows.gph0};
    GlobalMetadata result;
    input.skip(2); // gameplay version and graph revision
    result.mode = input.text();
    input.skip(1);
    result.normalization = input.text();
    input.skip(1);
    result.coordinator = input.text();
    input.skip(3); // policy projection, resolver, close token
    input.skip(1); // timebase projection
    input.skip(6); // profile ID, unit, tick-scale rational, origin rational
    if (input.boolean())
        input.skip(2); // optional initial tempo rational
    for (auto n = input.count(); n; --n)
        input.skip(4); // tempo start rational and duration rational
    for (auto n = input.count(); n; --n)
        input.skip(6); // stop start/end/duration rationals
    input.skip(1);     // timebase profile projection
    if (input.boolean())
        input.skip(1); // optional late policy enum
    for (unsigned i = 0; i < 4; ++i)
        if (input.integer() == 2)
            input.skip(1);                  // measured late parameter
    static_cast<void>(input.references(7)); // declared features
    result.declared = input.capabilities();
    static_cast<void>(input.references(7)); // closure contributions
    static_cast<void>(input.capabilities());
    result.features = input.references(7);
    result.derived = input.capabilities();
    result.resources = input.references(10);
    result.documents = input.texts();
    result.compiler = input.text();
    input.skip(10); // canonical table counts, validated by Reader/Source
    result.execution = input.text();
    require(input.position == input.row.size(), "/GPH0");
    return result;
}
inline auto binding(const gp::CompiledCapsule& capsule, const gp::PreparedBindingRow& b,
                    const chart::CandidateRuntimeMetadata& lowered) -> V {
    const auto& id = capsule.owners.at(b.requirement).requirement;
    const auto& target = capsule.chart.entities.at(b.target).identity;
    const auto object = std::ranges::find(lowered.objects, target,
                                          &chart::CandidateRuntimeObjectMetadata::identity);
    require(object != lowered.objects.end(), "/entry/resourcePresentationClosure/bindings");
    return V{O{{"bindingId", V{b.id}},
               {"source", V{O{{"chartEntryId", V{id.chartEntryId}},
                              {"invocationId", V{id.invocationId}},
                              {"moduleId", V{id.moduleId}},
                              {"exportId", V{id.exportId}},
                              {"requirementLocalId", V{id.requirementLocalId}},
                              {"emissionPath", list(id.emissionPath,
                                                    [](const auto& step) {
                                                        return V{O{
                                                            {"nodeId", V{step.nodeId}},
                                                            {"repeatIndex",
                                                             V{std::to_string(step.repeatIndex)}}}};
                                                    })}}}},
               {"phase", V{std::array{"tap", "head", "body", "tail"}.at(b.phase)}},
               {"outcome", V{std::array{"hit", "miss"}.at(b.outcome)}},
               {"timing", V{std::array{"any", "early", "exact", "late"}.at(b.timing)}},
               {"target", V{object->executionId}},
               {"visible", V{b.visible}},
               {"start", V{b.start}},
               {"end", b.end ? V{*b.end} : V{}},
               {"aggregation", V{std::array{"any", "all", "groupCommit"}.at(b.aggregation)}},
               {"groupMembers", strings(b.groupMembers)}}};
}
inline auto projection(const gp::CompiledCapsule& capsule, const GlobalMetadata& global,
                       const cxc::GameplayEntry& entry, const gp::CompiledArtifactLimits& budget)
    -> V {
    const auto* score = capsule.gameplay.records().normalizedScore;
    require(score && score->mode.id == global.mode, "/entry/rulesetBinding/modeId");
    const auto scoreBytes = checked(gp::detail::encodeScorePayload(*score, budget));
    V bindings{A{}};
    if (!capsule.resources.bindings.empty()) {
        auto lowered = chart::lowerGameplayPresentationRuntime(capsule.chart, budget.chart);
        if (!lowered.hasValue())
            throw Rejection{firstDiagnosticError("playback.gameplay.invalid",
                                                 "Binding target lowering failed",
                                                 lowered.diagnostics)};
        bindings = list(capsule.resources.bindings, [&](const auto& b) {
            return binding(capsule, b, lowered.artifact->metadata);
        });
    }
    const bool graph = entry.encoding == cxc::GameplayEncoding::graph2;
    return V{O{{"format", V{"cuexis.gameplay-entry"}},
               {"version", number(2)},
               {"path", V{entry.path}},
               {"playback", V{true}},
               {"encoding", V{graph ? "graph.2" : "capsule.5"}},
               {"entryKind", V{graph ? "gameplay-graph" : "packed-chart"}},
               {"compilerProfile", V{global.compiler}},
               {"artifactIdentity", V{entry.artifactIdentity}},
               {"expandedEntityCount", number(capsule.chart.entities.size())},
               {"expandedRequirementCount", number(capsule.rows.gpr0.size())},
               {"compiledSemanticIdentity", V{core::detail::sha256Hex(capsule.compiledDigest)}},
               {"capabilityClosure", V{O{{"declared", global.declared},
                                         {"derived", global.derived},
                                         {"requiredFeatures", global.features}}}},
               {"rulesetBinding", V{O{{"modeId", V{score->mode.id}},
                                      {"scoreDigest", V{core::detail::sha256Hex(scoreBytes)}}}}},
               {"resourcePresentationClosure",
                V{O{{"gameplayResources", global.resources},
                    {"chartResources",
                     list(capsule.resources.uses,
                          [](const auto& use) { return V{A{V{use.assetId}, number(use.use)}}; })},
                    {"assets", list(capsule.resources.assets,
                                    [](const auto& asset) {
                                        return V{O{
                                            {"id", V{asset.id}},
                                            {"type", number(asset.type)},
                                            {"rootId", V{asset.rootId}},
                                            {"logicalSource", V{asset.logicalSource}},
                                            {"dependencies", strings(asset.dependencies)},
                                            {"byteCount", number(asset.byteCount)},
                                            {"sha256", V{core::detail::sha256Hex(asset.sha256)}}}};
                                    })},
                    {"bindings", std::move(bindings)}}}},
               {"sourceOf", V{O{{"kind", V{"not-packaged"}}, {"documentIds", global.documents}}}}}};
}
inline auto difference(const V& actual, const V& expected, std::string path)
    -> std::optional<std::string> {
    if (actual.object() && expected.object()) {
        for (const auto& [key, value] : *expected.object()) {
            const auto* field = actual.find(key);
            if (!field)
                return path + "/" + key;
            if (auto error = difference(*field, value, path + "/" + key))
                return error;
        }
        if (actual.object()->size() != expected.object()->size())
            return path;
        return {};
    }
    if (actual.array() && expected.array()) {
        if (actual.array()->size() != expected.array()->size())
            return path;
        for (std::size_t i = 0; i < actual.array()->size(); ++i)
            if (auto error = difference((*actual.array())[i], (*expected.array())[i],
                                        path + "/" + std::to_string(i)))
                return error;
        return {};
    }
    // JSON parsing uses unsigned storage for nonnegative integer literals.
    if (actual.unsignedInteger() && expected.signedInteger() && *expected.signedInteger() >= 0 &&
        *actual.unsignedInteger() == static_cast<std::uint64_t>(*expected.signedInteger()))
        return {};
    return actual == expected ? std::nullopt : std::optional{std::move(path)};
}
inline auto assetInputs(std::span<const PlaybackAssetDescriptor> assets,
                        const std::shared_ptr<content::IContentProvider>& provider)
    -> std::vector<gp::CompiledAssetInput> {
    const auto budget = limits().resources;
    require(assets.size() <= budget.maxAssets, "/assets");
    std::vector<gp::CompiledAssetInput> result;
    std::uint64_t total{};
    for (const auto& asset : assets) {
        require(provider != nullptr, "/assets");
        auto blob = checked(provider->readBlob(
            {asset.rootId, asset.logicalSource, static_cast<std::size_t>(budget.maxEntryBytes)}));
        require(blob.bytes.size() <= budget.maxListedBytes - total, "/assets");
        total += blob.bytes.size();
        result.push_back({asset.id, static_cast<gp::ResourceAssetType>(asset.type), asset.rootId,
                          asset.logicalSource, asset.dependencies, blob.bytes.size(),
                          core::detail::sha256(blob.span())});
    }
    return result;
}
inline auto projectSelection(std::string_view extensions, std::string_view entryPath,
                             GameplayConfigurationDecodeBudget budget)
    -> std::optional<cxc::GameplayEntry> {
    const auto root = parse(extensions, budget);
    const auto* directory = root.find("cuexis.gameplay-entry.v2");
    if (!directory)
        return {};
    require(metadata::fields(*directory, {"entries"}), "/entry");
    const auto* entries = metadata::array(*directory, "entries");
    require(entries && !entries->empty() && entries->size() <= cxc::CxcPackageLimits{}.maxEntries,
            "/entry");
    std::string previous;
    std::optional<cxc::GameplayEntry> selected;
    std::set<std::string_view> occupied;
    for (const auto key : {"cuexis.gameplay-entry.v1", "cuexis.chart-entry.v1"})
        if (const auto* legacy = root.find(key))
            if (const auto* rows = metadata::array(*legacy, "entries"))
                for (const auto& row : *rows)
                    occupied.insert(metadata::stringField(row, "path"));
    for (const auto& row : *entries) {
        const auto kind = metadata::encoding(row);
        require(kind.has_value(), "/entry/encoding");
        if (auto path = metadata::metadataFieldError(row, *kind))
            throw Rejection{invalid("/entry" + *path, "entry_shape")};
        const auto path = metadata::stringField(row, "path");
        require(isPortableProjectPath(path) && (previous.empty() || previous < path) &&
                    !occupied.contains(path) && path != project::projectFileName &&
                    path != "cuexis.cxc.json",
                "/entry/path");
        previous = path;
        if (*kind != cxc::GameplayEncoding::sourceJson) {
            const auto chartLimits = chart::PackedChartLimits{};
            require(*metadata::integer(row, "expandedEntityCount") <=
                            chartLimits.maxPackedEntities &&
                        *metadata::integer(row, "expandedRequirementCount") <=
                            chartLimits.maxPackedRequirements,
                    "/entry");
        }
        if (path == entryPath)
            selected =
                cxc::GameplayEntry{std::string{path}, *kind,
                                   std::string{metadata::stringField(row, "artifactIdentity")},
                                   checked(json::serialize(row))};
    }
    if (!selected)
        throw Rejection{
            invalid("/entry/path", entryPath.empty() ? "entry_required" : "entry_not_declared")};
    return selected;
}
struct ProjectContext final {
    std::vector<PlaybackAssetDescriptor> assets;
    std::shared_ptr<content::IContentProvider> provider;
    std::vector<chart::ProjectDocument> documents;
};
inline auto projectContext(const project::PreparedProject& project, std::string_view selectedText,
                           cxc::GameplayEncoding encoding) -> ProjectContext {
    ProjectContext result;
    std::vector<content::MemoryContentEntry> contents;
    const auto budget = limits().resources;
    std::uint64_t total{};
    for (const auto& root : project.assetRoots) {
        const auto indexText = checked(readTextFile(root.assetIndexFile, root.absolutePath,
                                                    project::AssetIndexLimits{}.maxInputBytes,
                                                    "playback.asset_index", "asset index"));
        auto index = project::AssetIndexReader::read(indexText);
        if (!index.hasValue())
            throw Rejection{firstDiagnosticError("playback.source.asset_index_invalid",
                                                 "Asset index loading produced errors",
                                                 index.diagnostics)};
        require(index.document->assets.size() <= budget.maxAssets - result.assets.size(),
                "/assets");
        for (const auto& asset : index.document->assets) {
            require(isPortableProjectPath(asset.source), "/assets/source");
            const auto text = checked(readTextFile(
                root.absolutePath / asset.source, root.absolutePath,
                static_cast<std::size_t>(budget.maxEntryBytes), "playback.asset", "asset"));
            require(text.size() <= budget.maxListedBytes - total, "/assets");
            total += text.size();
            const auto bytes = std::as_bytes(std::span{text});
            contents.push_back({root.declaration.id, asset.source, {bytes.begin(), bytes.end()}});
            result.assets.push_back({asset.id, static_cast<PlaybackAssetType>(asset.type),
                                     root.declaration.id, asset.source, asset.dependencies});
        }
    }
    // Validate index relations before compiling a source or accepting any compiled content.
    if (!result.assets.empty())
        static_cast<void>(checked(convertTypedAssets(result.assets)));
    result.provider = checked(content::MemoryContentProvider::create(std::move(contents)));
    if (encoding == cxc::GameplayEncoding::sourceJson) {
        auto source = chart::ChartV5Loader::load(selectedText, limits().chart);
        if (!source.hasValue())
            throw Rejection{firstDiagnosticError("playback.gameplay.invalid",
                                                 "Chart source invalid", source.diagnostics)};
        std::set<std::string_view> seen;
        for (const auto* imports :
             {&source.document->coreImports, &source.document->animationTemplateImports})
            for (const auto& ref : *imports) {
                require(isPortableProjectPath(ref.source), ref.fieldPath);
                if (!seen.insert(ref.source).second)
                    continue;
                auto text = checked(readTextFile(
                    project.projectRoot / ref.source, project.projectRoot,
                    limits().chart.maxAnimationTemplateBytes, "playback.cxt", "CXT document"));
                result.documents.push_back({ref.source, std::move(text)});
            }
    }
    return result;
}
inline auto
fromSelected(std::string sourceId, const cxc::GameplayEntry& entry,
             std::span<const std::byte> bytes, std::span<const chart::ProjectDocument> documents,
             const GameplayConfiguration& configuration,
             GameplayConfigurationDecodeBudget metadataBudget,
             GameplayGraphDecodeBudget graphBudget, std::vector<PlaybackAssetDescriptor> assets,
             std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> try {
    auto metadataValue = parse(entry.canonicalMetadata, metadataBudget);
    if (auto field = metadata::metadataFieldError(metadataValue, entry.encoding))
        return core::unexpected(invalid("/entry" + *field, "entry_shape"));
    require(metadata::stringField(metadataValue, "path") == entry.path &&
                metadata::encoding(metadataValue) == entry.encoding,
            "/entry/path");
    if (core::detail::sha256Hex(bytes) != entry.artifactIdentity)
        return core::unexpected(invalid("/entry/artifactIdentity", "artifact_digest_mismatch"));
    auto context = admission(configuration);
    const auto budget = limits();
    if (entry.encoding != cxc::GameplayEncoding::sourceJson)
        context.expectedCompiledDigest =
            digest(metadata::stringField(metadataValue, "compiledSemanticIdentity"));
    const auto text = std::string_view{reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    auto artifact = [&]() -> core::Result<gp::CompiledCapsule> {
        switch (entry.encoding) {
        case cxc::GameplayEncoding::sourceJson: {
            const auto inputs = assetInputs(assets, provider);
            return gp::compilePreparedArtifact(text, {context, documents, inputs, {}}, budget);
        }
        case cxc::GameplayEncoding::capsule5:
            return gameplay_packed_read::decodeCompiledCapsule(bytes, context, budget);
        case cxc::GameplayEncoding::graph2:
            return gameplay_packed_read::decodeCompiledGraph(
                text, context,
                {graphBudget.maxBytes, graphBudget.maxDepth, graphBudget.maxStringBytes,
                 graphBudget.maxValues, graphBudget.maxContainerElements, graphBudget.maxRowAtoms,
                 graphBudget.maxRowDecodedStringBytes, configuration.testOnly},
                budget);
        }
        return core::unexpected(invalid("/entry/encoding", "entry_shape"));
    }();
    if (!artifact) {
        auto error = std::move(artifact.error());
        if (context.expectedCompiledDigest && (error.code() == "packed.identity.mismatch" ||
                                               error.code() == "graph.identity.mismatch"))
            error.withContext("reason", "compiled_digest_mismatch");
        return core::unexpected(std::move(error));
    }
    const auto global = globalMetadata(*artifact);
    for (const auto& [host, content, path] :
         {std::tuple{std::string_view{configuration.session[2]},
                     std::string_view{global.normalization}, "/GPH0/normalizationProfileToken"},
          std::tuple{std::string_view{configuration.engine[4]}, std::string_view{global.execution},
                     "/GPH0/executionProfile"},
          std::tuple{std::string_view{"coordinator.policy.greedy_v1"},
                     std::string_view{global.coordinator}, "/GPH0/coordinatorPolicyToken"}})
        if (host != content)
            return core::unexpected(
                core::Error{"judgement.execution.relation_invalid", "Host profile token mismatch"}
                    .withContext("reason", "token_mismatch")
                    .withContext("fieldPath", path)
                    .withContext("expected", std::string{content})
                    .withContext("actual", std::string{host}));
    if (entry.encoding != cxc::GameplayEncoding::sourceJson) {
        const auto expected = projection(*artifact, global, entry, budget);
        if (auto field = difference(metadataValue, expected, "/entry"))
            return core::unexpected(invalid(std::move(*field)));
    }
    return detail::CompiledSourceAccess::fromArtifact(
        std::move(sourceId), entry.path, std::move(*artifact), std::move(assets),
        std::move(provider), intent,
        entry.encoding == cxc::GameplayEncoding::sourceJson
            ? std::optional<GameplayConfiguration>{}
            : std::optional<GameplayConfiguration>{configuration});
} catch (Rejection& rejected) {
    return core::unexpected(std::move(rejected.error));
} catch (...) {
    return core::unexpected(sourceAllocationFailure("selected_gameplay_entry"));
}
} // namespace cuexis::playback::selected_entry_internal
