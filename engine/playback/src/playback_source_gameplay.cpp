#include "playback_source_internal.hpp"

#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/playback_source.hpp>

#include "playback_source_state.hpp"

#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/compiled_source_access.hpp>
#include <cuexis/playback/source_credential_access.hpp>

#include "gameplay_selected_entry_internal.hpp"
#include <cuexis/cxc/cxc_candidate.hpp>

#include <limits>
#endif

#include <cuexis/assets/asset_database.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/chart/detail/chart_dispatch_internal.hpp>
#include <cuexis/content/content_provider.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/cxc/cxc_package.hpp>
#include <cuexis/filesystem/secure_file.hpp>
#include <cuexis/project/asset_index_reader.hpp>
#include <cuexis/project/project_loader.hpp>
#include <cuexis_internal/portable_path.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <map>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include "gameplay_entry_internal.hpp"
#include "gameplay_internal.hpp"
#include <cuexis/json/parse.hpp>
#include <cuexis_internal/sha256.hpp>
#endif

namespace cuexis::playback {

#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto detail::CompiledSourceAccess::fromArtifact(std::string sourceId, std::string entryPath,
                                                gameplay_packed::CompiledCapsule artifact,
                                                std::vector<PlaybackAssetDescriptor> assets,
                                                std::shared_ptr<content::IContentProvider> provider,
                                                GameplayPrepareIntent intent,
                                                std::optional<GameplayConfiguration> configuration)
    -> core::Result<PlaybackSource> try {
    if (intent != GameplayPrepareIntent::Presentation &&
        intent != GameplayPrepareIntent::GameplayOnly)
        return core::unexpected(core::Error{"playback.gameplay.invalid", "Unknown prepare intent"});
    if (!isPortableSourceId(sourceId) || !isPortableProjectPath(entryPath)) {
        return core::unexpected(
            core::Error{"playback.source.invalid", "Compiled entry locator invalid"});
    }
    std::optional<assets::AssetDatabase> database;
    if (!assets.empty()) {
        auto converted = convertTypedAssets(assets);
        if (!converted) {
            return core::unexpected(std::move(converted.error()));
        }
        database.emplace(std::move(*converted));
    }
    std::map<std::string_view, const PlaybackAssetDescriptor*> descriptorsById;
    for (const auto& descriptor : assets) {
        descriptorsById.emplace(descriptor.id, &descriptor);
    }
    // Keep the exact bytes that were checked. A mutable provider must not be read again
    // during candidate prepare.
    std::vector<content::MemoryContentEntry> verified;
    verified.reserve(artifact.resources.assets.size());
    for (const auto& asset : artifact.resources.assets) {
        const auto found = descriptorsById.find(asset.id);
        const auto bytesMismatch = [&] {
            return core::Error{"playback.source.compiled_asset_bytes_mismatch",
                               "Provider bytes differ from the compiled entry"}
                .withContext("assetId", asset.id);
        };
        const auto descriptorMismatch = [&] {
            return core::Error{"playback.source.compiled_asset_descriptor_mismatch",
                               "Asset descriptor differs from the compiled entry"}
                .withContext("assetId", asset.id);
        };
        if (found == descriptorsById.end() || !provider) {
            return core::unexpected(descriptorMismatch());
        }
        constexpr std::array types{PlaybackAssetType::Mesh, PlaybackAssetType::Material,
                                   PlaybackAssetType::Texture, PlaybackAssetType::Audio,
                                   PlaybackAssetType::Shader};
        const auto type = static_cast<std::size_t>(asset.type);
        const auto& descriptor = *found->second;
        auto dependencies = descriptor.dependencies;
        std::sort(dependencies.begin(), dependencies.end());
        if (type >= types.size() || descriptor.type != types[type] ||
            descriptor.rootId != asset.rootId || descriptor.logicalSource != asset.logicalSource ||
            dependencies != asset.dependencies) {
            return core::unexpected(descriptorMismatch());
        }
        if (asset.byteCount > (std::numeric_limits<std::size_t>::max)()) {
            return core::unexpected(bytesMismatch());
        }
        auto blob = provider->readBlob(
            {asset.rootId, asset.logicalSource, static_cast<std::size_t>(asset.byteCount)});
        if (!blob) {
            return core::unexpected(std::move(blob.error()));
        }
        if (blob->bytes.size() != asset.byteCount ||
            core::detail::sha256(blob->span()) != asset.sha256) {
            return core::unexpected(bytesMismatch());
        }
        verified.push_back(
            {asset.rootId, asset.logicalSource, std::move(blob->bytes), blob->revision});
    }
    auto snapshot = content::MemoryContentProvider::create(std::move(verified));
    if (!snapshot) {
        return core::unexpected(std::move(snapshot.error()));
    }
    auto state = std::make_unique<PlaybackSource::State>();
    state->sourceId = std::move(sourceId);
    state->entryChartPath = std::move(entryPath);
    state->database = std::move(database);
    state->provider = std::move(*snapshot);
    state->compiledArtifact.emplace(std::move(artifact));
    if (configuration)
        state->compiledConfiguration = std::move(*configuration);
    state->gameplayIntent = intent;
    return PlaybackSource{std::move(state)};
} catch (...) {
    return core::unexpected(sourceAllocationFailure("compiled_artifact"));
}
#endif

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
namespace {
auto selectGameplayMetadata(std::string_view extensions, std::string_view entryPath,
                            GameplayConfigurationDecodeBudget budget) -> core::Result<std::string> {
    if (!budget.testOnly || !budget.maxBytes || !budget.maxDepth || !budget.maxStringBytes ||
        !budget.maxValues || !budget.maxContainerElements)
        return core::unexpected(core::Error{"capability.budget_insufficient",
                                            "Explicit extension metadata budgets required"}
                                    .withContext("category", "budget_exceeded")
                                    .withContext("severity", "error")
                                    .withContext("faulted", "false"));
    auto parsed =
        json::parseBounded(extensions, {{budget.maxBytes, budget.maxDepth, budget.maxStringBytes},
                                        budget.maxValues,
                                        budget.maxContainerElements});
    if (!parsed) {
        const auto code = parsed.error().code();
        const bool exceeded = code == "json.parse.size_limit" || code == "json.parse.depth_limit" ||
                              code == "json.parse.string_limit" ||
                              code == "json.parse.value_limit" ||
                              code == "json.parse.element_limit";
        return core::unexpected(
            core::Error{exceeded ? "capability.budget_insufficient" : "playback.gameplay.invalid",
                        "Gameplay extension JSON invalid"}
                .withContext("sourceCode", std::string{code})
                .withContext("category", exceeded ? "budget_exceeded" : "invalid_relation")
                .withContext("severity", "error")
                .withContext("faulted", "false"));
    }
    const auto* extension = parsed->find("cuexis.gameplay-entry.v1");
    if (!extension)
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay extension missing"});
    const auto* entries = extension->find("entries");
    if (!extension->object() || extension->object()->size() != 1 || !entries || !entries->array() ||
        entries->array()->empty())
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay entry directory invalid"});
    const json::Value* selected = nullptr;
    std::set<std::string> paths;
    for (const auto& entry : *entries->array()) {
        const auto* path = entry.find("path");
        if (!path || !path->string() || !paths.insert(*path->string()).second)
            return core::unexpected(core::Error{"playback.gameplay.invalid",
                                                "Gameplay entry path missing or duplicated"});
        auto text = json::serialize(entry);
        if (!text)
            return core::unexpected(std::move(text.error()));
        auto validated = detail::parseGameplayEntryMetadata(*text, budget);
        if (!validated)
            return core::unexpected(std::move(validated.error()));
        if (*path->string() == entryPath)
            selected = &entry;
    }
    if (!selected)
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Requested Gameplay entry path mismatch"});
    return json::serialize(*selected);
}
auto descriptors(const assets::AssetDatabase* database) -> std::vector<PlaybackAssetDescriptor> {
    std::vector<PlaybackAssetDescriptor> result;
    if (!database)
        return result;
    for (const auto& id : database->ids()) {
        const auto* record = database->find(id);
        PlaybackAssetType type;
        switch (record->type) {
        case assets::AssetType::Mesh:
            type = PlaybackAssetType::Mesh;
            break;
        case assets::AssetType::Material:
            type = PlaybackAssetType::Material;
            break;
        case assets::AssetType::Texture:
            type = PlaybackAssetType::Texture;
            break;
        case assets::AssetType::Audio:
            type = PlaybackAssetType::Audio;
            break;
        case assets::AssetType::Shader:
            type = PlaybackAssetType::Shader;
            break;
        default:
            throw std::invalid_argument{"Unknown asset type"};
        }
        PlaybackAssetDescriptor value{
            record->id.value, type, std::string{database->rootIdOf(id)}, record->source, {}};
        for (const auto& dependency : record->dependencies)
            value.dependencies.push_back(dependency.value);
        result.push_back(std::move(value));
    }
    return result;
}
auto cxcGameplaySource(const cxc::CxcPackage& package, std::string_view entryPath,
                       const GameplayConfiguration& configuration,
                       GameplayConfigurationDecodeBudget metadataBudget,
                       GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    auto metadata = selectGameplayMetadata(package.project().extensions.canonicalText, entryPath,
                                           metadataBudget);
    if (!metadata)
        return core::unexpected(std::move(metadata.error()));
    auto bytes = package.entryBytes(entryPath);
    if (!bytes)
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay entry bytes missing"});
    auto database = convertCxcAssets(package);
    if (!database)
        return core::unexpected(std::move(database.error()));
    return PlaybackSource::fromGameplayEntry(package.project().projectId, std::move(*metadata),
                                             {bytes->begin(), bytes->end()}, configuration,
                                             metadataBudget, graphBudget, descriptors(&*database),
                                             package.contentProvider(), intent);
}
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
auto cxcGameplaySource(const cxc::GameplayPackage& selectedPackage, std::string_view entryPath,
                       const GameplayConfiguration& configuration,
                       GameplayConfigurationDecodeBudget metadataBudget,
                       GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    const auto& package = selectedPackage.package;
    if (selectedPackage.entries.empty())
        return cxcGameplaySource(package, entryPath, configuration, metadataBudget, graphBudget,
                                 intent);
    auto entry = selectedPackage.select(entryPath);
    if (!entry)
        return core::unexpected(std::move(entry.error()));
    const auto bytes = package.entryBytes(entry->path);
    if (!bytes)
        return core::unexpected(selected_entry_internal::invalid("/entry/path", "missing_entry"));
    auto database = convertCxcAssets(package);
    if (!database)
        return core::unexpected(std::move(database.error()));
    return selected_entry_internal::fromSelected(
        package.project().projectId, *entry, *bytes, package.projectDocuments(), configuration,
        metadataBudget, graphBudget, descriptors(&*database), package.contentProvider(), intent);
}
#endif

} // namespace

#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto detail::SourceCredentialAccess::resolveCxcFileCandidate(
    const std::filesystem::path& locator, std::string_view entryPath,
    const GameplayConfiguration* gameplayConfiguration,
    GameplayConfigurationDecodeBudget metadataBudget, GameplayGraphDecodeBudget graphBudget,
    GameplayPrepareIntent intent, bool admitPackedCandidateFallback)
    -> core::Result<detail::CandidateCxcFileResolution> try {
    const auto buildOrdinaryCandidate =
        [&locator](cxc::CxcPackage package,
                   std::string requestedEntry) -> core::Result<detail::CandidateCxcFileResolution> {
        if (requestedEntry.empty()) {
            auto converted = convertCxcPackage(std::move(package));
            if (!converted)
                return core::unexpected(std::move(converted.error()));
            auto state = std::make_unique<PlaybackSource::State>();
            state->sourceId = std::move(converted->sourceId);
            state->entryChartPath = std::move(converted->entryChartPath);
            state->credentialCarrier = detail::SourceCarrierKind::Cxc;
            state->credentialLocator = locator.generic_string();
            state->credentialEntryPath = state->entryChartPath;
            state->projectDocuments = std::move(converted->projectDocuments);
            state->database = std::move(converted->database);
            state->provider = std::move(converted->provider);
            state->cxcPackageIdentity = converted->packageIdentity;
            detail::CandidateCxcFileResolution resolution;
            resolution.entryPath = state->entryChartPath;
            resolution.source.emplace(PlaybackSource{std::move(state)});
            return resolution;
        }
        auto candidate = cxc::validateCandidateChartEntry(package, requestedEntry);
        if (!candidate.hasValue()) {
            // An explicit --entry may name the ordinary bootstrap rather than a candidate
            // extension row. The existing package reader remains the authority for that path.
            auto ordinary = convertCxcPackage(package, requestedEntry);
            if (ordinary) {
                auto state = std::make_unique<PlaybackSource::State>();
                state->sourceId = std::move(ordinary->sourceId);
                state->entryChartPath = std::move(ordinary->entryChartPath);
                state->credentialCarrier = detail::SourceCarrierKind::Cxc;
                state->credentialLocator = locator.generic_string();
                state->credentialEntryPath = state->entryChartPath;
                state->projectDocuments = std::move(ordinary->projectDocuments);
                state->database = std::move(ordinary->database);
                state->provider = std::move(ordinary->provider);
                state->cxcPackageIdentity = ordinary->packageIdentity;
                detail::CandidateCxcFileResolution resolution;
                resolution.entryPath = state->entryChartPath;
                resolution.source.emplace(PlaybackSource{std::move(state)});
                return resolution;
            }
            return core::unexpected(firstDiagnosticError("playback.candidate.invalid",
                                                         "Candidate Packed entry is invalid",
                                                         candidate.diagnostics));
        }
        auto converted = convertCxcPackage(std::move(package));
        if (!converted)
            return core::unexpected(std::move(converted.error()));
        auto state = std::make_unique<PlaybackSource::State>();
        state->sourceId = std::move(converted->sourceId);
        state->entryChartPath = std::move(converted->entryChartPath);
        state->credentialCarrier = detail::SourceCarrierKind::Cxc;
        state->credentialLocator = locator.generic_string();
        state->credentialEntryPath = state->entryChartPath;
        state->projectDocuments = std::move(converted->projectDocuments);
        state->database = std::move(converted->database);
        state->provider = std::move(converted->provider);
        state->cxcPackageIdentity = converted->packageIdentity;
        state->candidate = std::move(*candidate.candidate);
        detail::CandidateCxcFileResolution resolution;
        resolution.entryPath = state->entryChartPath;
        resolution.source.emplace(PlaybackSource{std::move(state)});
        return resolution;
    };

    if (gameplayConfiguration == nullptr) {
        auto loaded = cxc::loadGameplayPackageFile(locator);
        if (!loaded.package || loaded.diagnostics.hasErrors()) {
            return core::unexpected(firstDiagnosticError("playback.source.cxc_invalid",
                                                         "CXC package loading produced errors",
                                                         loaded.diagnostics));
        }
        // The gameplay-directory loader also accepts ordinary CXC packages. A non-empty directory
        // is therefore the successor discriminator: never let it fall back to the old bootstrap.
        if (!loaded.package->entries.empty()) {
            if (entryPath.empty()) {
                return core::unexpected(core::Error{
                    "playback.gameplay.invalid", "A v2 gameplay package requires an explicit entry"}
                                            .withContext("reason", "entry_required")
                                            .withContext("fieldPath", "/entry/path"));
            }
            auto selected = loaded.package->select(entryPath);
            if (!selected) {
                return core::unexpected(core::Error{
                    "playback.gameplay.invalid", "The requested v2 gameplay entry is not declared"}
                                            .withContext("reason", "entry_not_declared")
                                            .withContext("fieldPath", "/entry/path"));
            }
            detail::CandidateCxcFileResolution resolution;
            resolution.entryPath = selected->path;
            resolution.sourceJsonEntry = selected->encoding == cxc::GameplayEncoding::sourceJson;
            if (resolution.sourceJsonEntry) {
                return resolution;
            }
            return core::unexpected(
                core::Error{"playback.gameplay.invalid",
                            "Compiled v2 gameplay needs its prepared source configuration"}
                    .withContext("reason", "prepared_source_required")
                    .withContext("fieldPath", "/entry/encoding"));
        }
        return buildOrdinaryCandidate(std::move(loaded.package->package), std::string{entryPath});
    }

    auto loaded = cxc::loadGameplayPackageFile(locator);
    if (!loaded.package || loaded.diagnostics.hasErrors()) {
        return core::unexpected(firstDiagnosticError("playback.source.cxc_invalid",
                                                     "CXC package loading produced errors",
                                                     loaded.diagnostics));
    }

    detail::CandidateCxcFileResolution resolution;
    auto selected = loaded.package->select(entryPath);
    if (!selected) {
        if (!admitPackedCandidateFallback || !loaded.package->entries.empty())
            return core::unexpected(std::move(selected.error()));
        // --gameplay-packed keeps the ordinary candidate fallback only for legacy packages whose
        // gameplay directory is absent. A present v2 directory never falls back to old metadata.
        return buildOrdinaryCandidate(std::move(loaded.package->package), std::string{entryPath});
    }

    resolution.entryPath = selected->path;
    resolution.sourceJsonEntry = selected->encoding == cxc::GameplayEncoding::sourceJson;
    if (resolution.sourceJsonEntry) {
        // A selected source-json successor is never a packed candidate fallback, even when the
        // execution line supplied --gameplay-packed. The caller retains the stable Player error.
        return resolution;
    }

    resolution.compiledGameplayEntry = true;
    auto source = cxcGameplaySource(*loaded.package, selected->path, *gameplayConfiguration,
                                    metadataBudget, graphBudget, intent);
    if (!source)
        return core::unexpected(std::move(source.error()));
    source->state_->cxcPackageIdentity = loaded.package->package.identity().sha256;
    resolution.source.emplace(std::move(*source));
    return resolution;
} catch (const std::bad_alloc&) {
    return core::unexpected(sourceAllocationFailure("cxc_gameplay_file"));
} catch (const std::exception& exception) {
    return core::unexpected(sourceFailure("cxc_gameplay_file", &exception));
} catch (...) {
    return core::unexpected(sourceAllocationFailure("cxc_gameplay_file"));
}
#endif

auto PlaybackSource::fromCxcFileGameplayEntry(const std::filesystem::path& locator,
                                              std::string entryPath,
                                              const GameplayConfiguration& configuration,
                                              GameplayConfigurationDecodeBudget metadataBudget,
                                              GameplayGraphDecodeBudget graphBudget,
                                              GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> try {
    auto loaded = cxc::loadGameplayPackageFile(locator);
    if (!loaded.package || loaded.diagnostics.hasErrors())
        return core::unexpected(firstDiagnosticError("playback.source.cxc_invalid",
                                                     "CXC package loading produced errors",
                                                     loaded.diagnostics));
    auto source = cxcGameplaySource(*loaded.package, entryPath, configuration, metadataBudget,
                                    graphBudget, intent);
    if (source)
        source->state_->cxcPackageIdentity = loaded.package->package.identity().sha256;
    return source;
} catch (...) {
    return core::unexpected(sourceAllocationFailure("cxc_gameplay_file"));
}

auto PlaybackSource::fromCxcMemoryGameplayEntry(std::vector<std::byte> bytes, std::string entryPath,
                                                const GameplayConfiguration& configuration,
                                                GameplayConfigurationDecodeBudget metadataBudget,
                                                GameplayGraphDecodeBudget graphBudget,
                                                GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> try {
    auto loaded = cxc::loadGameplayPackage(std::move(bytes));
    if (!loaded.package || loaded.diagnostics.hasErrors())
        return core::unexpected(firstDiagnosticError("playback.source.cxc_invalid",
                                                     "CXC package loading produced errors",
                                                     loaded.diagnostics));
    auto source = cxcGameplaySource(*loaded.package, entryPath, configuration, metadataBudget,
                                    graphBudget, intent);
    if (source)
        source->state_->cxcPackageIdentity = loaded.package->package.identity().sha256;
    return source;
} catch (...) {
    return core::unexpected(sourceAllocationFailure("cxc_gameplay_memory"));
}

auto PlaybackSource::fromFilesystemGameplayEntry(const std::filesystem::path& locator,
                                                 std::string entryPath,
                                                 const GameplayConfiguration& configuration,
                                                 GameplayConfigurationDecodeBudget metadataBudget,
                                                 GameplayGraphDecodeBudget graphBudget,
                                                 GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> try {
    auto project = project::ProjectLoader::load(locator);
    if (!project.hasValue())
        return core::unexpected(firstDiagnosticError("playback.source.project_invalid",
                                                     "Project loading produced errors",
                                                     project.diagnostics));
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    using namespace selected_entry_internal;
    try {
        auto selected = projectSelection(project.project->config.extensions.canonicalText,
                                         entryPath, metadataBudget);
        if (selected) {
            auto text = checked(readTextFile(project.project->projectRoot / selected->path,
                                             project.project->projectRoot,
                                             cxc::CxcPackageLimits{}.maxEntryBytes,
                                             "playback.candidate", "selected gameplay entry"));
            auto context = projectContext(*project.project, text, selected->encoding);
            return fromSelected(project.project->config.projectId, *selected,
                                std::as_bytes(std::span{text}), context.documents, configuration,
                                metadataBudget, graphBudget, std::move(context.assets),
                                std::move(context.provider), intent);
        }
    } catch (Rejection& rejected) {
        return core::unexpected(std::move(rejected.error));
    }
#endif
    auto metadata = selectGameplayMetadata(project.project->config.extensions.canonicalText,
                                           entryPath, metadataBudget);
    if (!metadata)
        return core::unexpected(std::move(metadata.error()));
    if (!isPortableProjectPath(entryPath))
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay entry path invalid"});
    auto base = fromFilesystemProject(locator);
    if (!base)
        return core::unexpected(std::move(base.error()));
    auto bytes = filesystem::readBoundedFile(
        project.project->projectRoot / entryPath,
        {.root = project.project->projectRoot,
         .maxBytes = maxCandidateEntryBytes,
         .errors = {.rootUnavailable = "playback.candidate.root_unavailable",
                    .rootChanged = "playback.candidate.root_changed",
                    .openFailed = "playback.candidate.open_failed",
                    .outsideRoot = "playback.candidate.outside_root",
                    .notRegular = "playback.candidate.not_regular",
                    .tooLarge = "playback.candidate.too_large",
                    .readFailed = "playback.candidate.read_failed",
                    .changedDuringRead = "playback.candidate.changed_during_read"}});
    if (!bytes)
        return core::unexpected(std::move(bytes.error()));
    return fromGameplayEntry(
        base->state_->sourceId, std::move(*metadata), std::move(bytes->bytes), configuration,
        metadataBudget, graphBudget,
        descriptors(base->state_->database ? &*base->state_->database : nullptr),
        base->state_->provider, intent);
} catch (...) {
    return core::unexpected(sourceAllocationFailure("filesystem_gameplay_entry"));
}

auto PlaybackSource::fromGameplayEntry(
    std::string sourceId, std::string metadataJson, std::vector<std::byte> entryBytes,
    const GameplayConfiguration& configuration, GameplayConfigurationDecodeBudget metadataBudget,
    GameplayGraphDecodeBudget graphBudget, std::vector<PlaybackAssetDescriptor> assets,
    std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> try {
    auto metadata = detail::parseGameplayEntryMetadata(metadataJson, metadataBudget);
    if (!metadata)
        return core::unexpected(std::move(metadata.error()));
    const auto* path = metadata->find("path")->string();
    if (!path || !isPortableProjectPath(*path))
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Invalid Gameplay entry path"}
                .withContext("category", "invalid_relation")
                .withContext("severity", "error")
                .withContext("faulted", "false"));
    if (*metadata->find("artifactIdentity")->string() != core::detail::sha256Hex(entryBytes))
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay artifact hash mismatch"}
                .withContext("category", "identity_closure_incomplete")
                .withContext("severity", "error")
                .withContext("faulted", "false"));
    const auto& kind = *metadata->find("entryKind")->string();
    const auto& encoding = *metadata->find("encoding")->string();
    const auto revision = detail::packedGameplayRevision(entryBytes);
    std::optional<std::string_view> expectedCompiledSemanticIdentity;
    if (kind == "packed-chart" && (revision == 4 || encoding == "capsule.4")) {
        if (revision != 4 || encoding != "capsule.4")
            return core::unexpected(core::Error{"playback.gameplay.invalid",
                                                "Gameplay metadata encoding/Header mismatch"}
                                        .withContext("category", "identity_closure_incomplete")
                                        .withContext("severity", "error")
                                        .withContext("faulted", "false")
                                        .withContext("fieldPath", "metadata.encoding"));
        expectedCompiledSemanticIdentity = *metadata->find("compiledSemanticIdentity")->string();
    }
    auto source = fromGameplayEncoded(
        std::move(sourceId), *path, entryBytes, configuration, assets, std::move(provider), intent,
        kind == "gameplay-graph" ? std::optional{graphBudget} : std::nullopt,
        expectedCompiledSemanticIdentity);
    if (!source)
        return core::unexpected(std::move(source.error()));
    auto expected = detail::gameplayEntryMetadata(source->state_->gameplayContent, configuration,
                                                  *path, kind, entryBytes, assets);
    if (!expected)
        return core::unexpected(std::move(expected.error()));
    if (*metadata != *expected)
        return core::unexpected(
            core::Error{"playback.gameplay.invalid", "Gameplay metadata closure mismatch"}
                .withContext("category", "identity_closure_incomplete")
                .withContext("severity", "error")
                .withContext("faulted", "false"));
    return source;
} catch (...) {
    return core::unexpected(sourceAllocationFailure("gameplay_entry"));
}

auto PlaybackSource::fromGameplayEncoded(
    std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
    const GameplayConfiguration& configuration, std::vector<PlaybackAssetDescriptor> assets,
    std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent,
    std::optional<GameplayGraphDecodeBudget> graphBudget,
    std::optional<std::string_view> expectedCompiledSemanticIdentity)
    -> core::Result<PlaybackSource> try {
    if (intent != GameplayPrepareIntent::Presentation &&
        intent != GameplayPrepareIntent::GameplayOnly)
        return core::unexpected(core::Error{"playback.gameplay.invalid", "Unknown prepare intent"});
    if (!isPortableSourceId(sourceId))
        return core::unexpected(core::Error{"playback.source.id_invalid", "Invalid source ID"});
    if (!isPortableProjectPath(entryPath))
        return core::unexpected(
            core::Error{"playback.source.entry_path_invalid", "Invalid Gameplay entry path"});
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    if (!graphBudget && detail::packedGameplayRevision(bytes) == 5) {
        auto capsule =
            detail::readPlaybackCapsule(bytes, configuration, expectedCompiledSemanticIdentity);
        if (!capsule)
            return core::unexpected(std::move(capsule.error()));
        auto source = detail::CompiledSourceAccess::fromArtifact(
            std::move(sourceId), std::move(entryPath), std::move(*capsule), std::move(assets),
            std::move(provider), intent, configuration);
        if (!source)
            return source;
        return source;
    }
#endif
    if (!provider)
        return core::unexpected(
            core::Error{"playback.source.provider_missing", "Gameplay provider missing"});
    std::optional<assets::AssetDatabase> database;
    if (!assets.empty()) {
        auto converted = convertTypedAssets(assets);
        if (!converted)
            return core::unexpected(translatePresentationAssetError(std::move(converted.error())));
        database = std::move(*converted);
    }
    auto content = graphBudget ? GameplayContent::fromGraph(
                                     {reinterpret_cast<const char*>(bytes.data()), bytes.size()},
                                     configuration, *graphBudget)
                               : detail::gameplayContentFromPacked(
                                     bytes, configuration, expectedCompiledSemanticIdentity);
    if (!content)
        return core::unexpected(std::move(content.error()));
    const auto* typed = detail::GameplayAccess::content(*content);
    auto identity = chart::packed::semanticIdentity(typed->capsule.chart);
    if (!identity)
        return core::unexpected(std::move(identity.error()));
    auto state = std::make_unique<State>();
    state->sourceId = std::move(sourceId);
    state->entryChartPath = entryPath;
    state->database = std::move(database);
    state->provider = std::move(provider);
    cxc::CandidateChart candidate;
    candidate.entry.path = std::move(entryPath);
    candidate.entry.kind = "chart";
    candidate.entry.encoding = graphBudget ? "gameplay-graph" : "packed-chart";
    candidate.entry.playback = true;
    candidate.entry.compilerProfile = "gameplay.author.t4-k4.v1";
    candidate.bytes = std::move(bytes);
    candidate.semantic = typed->capsule.chart;
    candidate.semanticIdentity = *identity;
    state->candidate = std::move(candidate);
    state->gameplayContent = std::move(*content);
    state->gameplayIntent = intent;
    return PlaybackSource{std::move(state)};
} catch (...) {
    return core::unexpected(sourceAllocationFailure("gameplay_packed"));
}

auto PlaybackSource::fromGameplayPacked(std::string sourceId, std::string entryPath,
                                        std::vector<std::byte> bytes,
                                        const GameplayConfiguration& configuration,
                                        std::vector<PlaybackAssetDescriptor> assets,
                                        std::shared_ptr<content::IContentProvider> provider,
                                        GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    return fromGameplayEncoded(std::move(sourceId), std::move(entryPath), std::move(bytes),
                               configuration, std::move(assets), std::move(provider), intent,
                               std::nullopt);
}
auto PlaybackSource::fromGameplayGraph(std::string sourceId, std::string entryPath,
                                       std::vector<std::byte> bytes,
                                       const GameplayConfiguration& configuration,
                                       GameplayGraphDecodeBudget budget,
                                       std::vector<PlaybackAssetDescriptor> assets,
                                       std::shared_ptr<content::IContentProvider> provider,
                                       GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    return fromGameplayEncoded(std::move(sourceId), std::move(entryPath), std::move(bytes),
                               configuration, std::move(assets), std::move(provider), intent,
                               budget);
}

// Experimental facade entries. Each one forwards the same-version candidate factory; the old
// static members above keep their declarations, symbols and behavior during the compatibility
// window.
namespace experimental {
auto fromCxcFileGameplayEntry(const std::filesystem::path& locator, std::string entryPath,
                              const GameplayConfiguration& configuration,
                              GameplayConfigurationDecodeBudget configurationBudget,
                              GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    return PlaybackSource::fromCxcFileGameplayEntry(locator, std::move(entryPath), configuration,
                                                    configurationBudget, graphBudget, intent);
}
auto fromCxcMemoryGameplayEntry(std::vector<std::byte> packageBytes, std::string entryPath,
                                const GameplayConfiguration& configuration,
                                GameplayConfigurationDecodeBudget configurationBudget,
                                GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent)
    -> core::Result<PlaybackSource> {
    return PlaybackSource::fromCxcMemoryGameplayEntry(std::move(packageBytes), std::move(entryPath),
                                                      configuration, configurationBudget,
                                                      graphBudget, intent);
}
auto fromFilesystemGameplayEntry(const std::filesystem::path& locator, std::string entryPath,
                                 const GameplayConfiguration& configuration,
                                 GameplayConfigurationDecodeBudget configurationBudget,
                                 GameplayGraphDecodeBudget graphBudget,
                                 GameplayPrepareIntent intent) -> core::Result<PlaybackSource> {
    return PlaybackSource::fromFilesystemGameplayEntry(locator, std::move(entryPath), configuration,
                                                       configurationBudget, graphBudget, intent);
}
auto fromGameplayEntry(std::string sourceId, std::string metadataJson,
                       std::vector<std::byte> entryBytes,
                       const GameplayConfiguration& configuration,
                       GameplayConfigurationDecodeBudget metadataBudget,
                       GameplayGraphDecodeBudget graphBudget,
                       std::vector<PlaybackAssetDescriptor> assets,
                       std::shared_ptr<content::IContentProvider> provider,
                       GameplayPrepareIntent intent) -> core::Result<PlaybackSource> {
    return PlaybackSource::fromGameplayEntry(
        std::move(sourceId), std::move(metadataJson), std::move(entryBytes), configuration,
        metadataBudget, graphBudget, std::move(assets), std::move(provider), intent);
}
auto fromGameplayPacked(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                        const GameplayConfiguration& configuration,
                        std::vector<PlaybackAssetDescriptor> assets,
                        std::shared_ptr<content::IContentProvider> provider,
                        GameplayPrepareIntent intent) -> core::Result<PlaybackSource> {
    return PlaybackSource::fromGameplayPacked(std::move(sourceId), std::move(entryPath),
                                              std::move(bytes), configuration, std::move(assets),
                                              std::move(provider), intent);
}
auto fromGameplayGraph(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                       const GameplayConfiguration& configuration, GameplayGraphDecodeBudget budget,
                       std::vector<PlaybackAssetDescriptor> assets,
                       std::shared_ptr<content::IContentProvider> provider,
                       GameplayPrepareIntent intent) -> core::Result<PlaybackSource> {
    return PlaybackSource::fromGameplayGraph(std::move(sourceId), std::move(entryPath),
                                             std::move(bytes), configuration, budget,
                                             std::move(assets), std::move(provider), intent);
}
} // namespace experimental

#endif

} // namespace cuexis::playback
