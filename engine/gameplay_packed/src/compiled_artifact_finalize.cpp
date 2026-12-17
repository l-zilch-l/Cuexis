#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>

#include "compiled_profile_validation.hpp"
#include "compiled_sections.hpp"
#include "compiled_static_identity.hpp"
#include <cuexis/chart/canonical_semantic_chart.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis/judgement/identity_bytes.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis_internal/sha256.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace cuexis::gameplay_packed::detail {
namespace {

using cuexis::judgement::CanonicalGameplayRows;
using judgement::IdentityByteWriter;
using judgement::PreparedIdentityDeclarations;
#include "compiled_identity_components.inc"

[[nodiscard]] auto invalid(std::string_view code, std::string_view message, std::string_view path,
                           std::string_view reason = {}) -> core::Result<CompiledCapsule> {
    auto error = core::Error{std::string{code}, std::string{message}}.withContext(
        "fieldPath", std::string{path});
    if (!reason.empty())
        error.withContext("reason", std::string{reason});
    return core::unexpected(std::move(error));
}

[[nodiscard]] auto profileMismatch(std::string_view path, const std::string& expected,
                                   const std::string& actual) -> core::Result<CompiledCapsule> {
    return core::unexpected(
        core::Error{"judgement.execution.relation_invalid", "Host profile token mismatch"}
            .withContext("reason", "token_mismatch")
            .withContext("fieldPath", std::string{path})
            .withContext("expected", expected)
            .withContext("actual", actual));
}

[[nodiscard]] auto expectedCounts(const CanonicalGameplayRows& rows)
    -> std::array<std::uint32_t, 10> {
    return {static_cast<std::uint32_t>(rows.gpr0.size()),
            static_cast<std::uint32_t>(rows.gpd0Patterns.size()),
            static_cast<std::uint32_t>(rows.gpd0Measures.size()),
            static_cast<std::uint32_t>(rows.gpd0JudgementDomains.size()),
            static_cast<std::uint32_t>(rows.gpd0MergedDeclarations.size()),
            static_cast<std::uint32_t>(rows.grc0Resources.size()),
            static_cast<std::uint32_t>(rows.grc0Relations.size()),
            static_cast<std::uint32_t>(rows.grc0SolverProfiles.size()),
            static_cast<std::uint32_t>(rows.grc0FactBindings.size()),
            static_cast<std::uint32_t>(rows.grc0Claims.size())};
}

auto compiledDigest(const CompiledArtifactRows& rows, const CompiledArtifactLimits& limits,
                    const judgement::runtime::PrepareGameplayLimits& prepareLimits)
    -> core::Result<Digest> {
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& row : rows.owners)
        owners.push_back(row.entity);
    auto sections = encodeArtifactPayloads(rows.presentation, rows.resources, rows.timing,
                                           rows.gameplay.requirements, rows.gameplay.beatKeys,
                                           rows.gameplay.normalizedScore, limits, prepareLimits);
    if (!sections)
        return core::unexpected(sections.error());
    return compiled_detail::compiledArtifactDigest(rows.chart, rows.gameplay.rows, owners,
                                                   *sections, limits.packed);
}

[[nodiscard]] auto validatePresentation(const CompiledArtifactRows& rows)
    -> std::optional<std::string> {
    if (rows.presentation.scene.entities.size() != rows.chart.entities.size()) {
        return "SCN1 entity flag count differs from the canonical chart entities";
    }
    for (std::size_t i = 0; i < rows.presentation.scene.framings.size(); ++i) {
        const auto& framing = rows.presentation.scene.framings[i];
        if (framing.width == 0 || framing.height == 0 || !std::isfinite(framing.verticalScale) ||
            framing.verticalScale <= 0.0) {
            return "SCN1 framing is invalid at index " + std::to_string(i);
        }
    }
    std::set<std::string_view> definitionIds;
    for (std::size_t i = 0; i < rows.presentation.behavior.definitions.size(); ++i) {
        const auto& definition = rows.presentation.behavior.definitions[i];
        if (definition.id.empty() || !definitionIds.insert(definition.id).second ||
            (i > 0 && !(rows.presentation.behavior.definitions[i - 1].id < definition.id))) {
            return "BHV1 definition ids are empty, duplicated, or unsorted";
        }
        if (definition.kind != 2) {
            return "BHV1 definition kind is not event v2";
        }
    }
    for (std::size_t i = 0; i < rows.presentation.behavior.bindings.size(); ++i) {
        const auto& binding = rows.presentation.behavior.bindings[i];
        if (binding.owner >= rows.chart.entities.size() ||
            binding.definition >= rows.presentation.behavior.definitions.size()) {
            return "BHV1 owner or definition ordinal is dangling";
        }
        if (i > 0 && !(rows.presentation.behavior.bindings[i - 1].owner < binding.owner)) {
            return "BHV1 bindings are not strictly sorted by owner";
        }
    }
    for (std::size_t i = 0; i < rows.presentation.animation.objects.size(); ++i) {
        const auto& object = rows.presentation.animation.objects[i];
        if (object.owner >= rows.chart.entities.size()) {
            return "ANI1 object owner is dangling";
        }
        if (i > 0 && !(rows.presentation.animation.objects[i - 1].owner < object.owner)) {
            return "ANI1 object programs are not strictly sorted by owner";
        }
        for (const auto& layer : object.layers) {
            for (const auto& group : layer.groups) {
                for (const auto& instance : group.instances) {
                    if (instance.clip >= rows.presentation.animation.clips.size()) {
                        return "ANI1 instance clip ordinal is dangling";
                    }
                }
            }
        }
    }
    for (std::size_t i = 0; i < rows.resources.uses.size(); ++i) {
        const auto& use = rows.resources.uses[i];
        if (use.assetId.empty() || static_cast<std::uint8_t>(use.use) > 4) {
            return "RES1 use is empty or outside the v5/v3 enum";
        }
        if (i > 0) {
            const auto& previous = rows.resources.uses[i - 1];
            if (!(std::tie(previous.assetId, previous.use) < std::tie(use.assetId, use.use))) {
                return "RES1 uses are not strictly sorted by (assetId,use)";
            }
        }
    }
    std::set<std::string_view> assetIds;
    for (std::size_t i = 0; i < rows.resources.assets.size(); ++i) {
        const auto& asset = rows.resources.assets[i];
        if (asset.id.empty() || !assetIds.insert(asset.id).second ||
            (i > 0 && !(rows.resources.assets[i - 1].id < asset.id))) {
            return "RES1 asset ids are empty, duplicated, or unsorted";
        }
        for (std::size_t j = 0; j < asset.dependencies.size(); ++j) {
            if (j > 0 && !(asset.dependencies[j - 1] < asset.dependencies[j])) {
                return "RES1 asset dependencies are not strictly sorted";
            }
        }
    }
    for (const auto& use : rows.resources.uses) {
        if (!assetIds.contains(use.assetId)) {
            return "RES1 use names an asset outside the asset table";
        }
    }
    return std::nullopt;
}

[[nodiscard]] auto validateGameplay(const CompiledArtifactRows& rows,
                                    const std::array<std::uint32_t, 10>& counts)
    -> core::Result<void> {
    const auto gameplayError = [](std::string message) {
        return core::unexpected(
            core::Error{"packed.requirements.invalid", std::move(message)}.withContext("fieldPath",
                                                                                       "/GPH0"));
    };
    const auto& gph0 = rows.gameplay.rows.gph0;
    if (gph0.size() < 11) {
        return gameplayError("GPH0 row is too short to carry ten counts and the execution profile");
    }
    const auto countBase = gph0.size() - 11;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        const auto& atom = gph0[countBase + i];
        if (!std::holds_alternative<std::uint64_t>(atom) ||
            std::get<std::uint64_t>(atom) != counts[i]) {
            return gameplayError("GPH0 count " + std::to_string(i) +
                                 " differs from canonical row size");
        }
    }
    if (auto profiles = validateCompiledProfileTokens(gph0, "packed.requirements.invalid");
        !profiles) {
        return profiles;
    }
    if (rows.gameplay.requirements.size() != counts[0] ||
        rows.gameplay.beatKeys.size() != counts[0] || rows.owners.size() != counts[0]) {
        return gameplayError("GPR0 and runtime requirement/beat-key/owner tables are not parallel");
    }
    for (std::size_t i = 0; i < rows.gameplay.resources.size(); ++i) {
        const auto& indices = rows.gameplay.resources[i].requirementIndices;
        for (std::size_t j = 0; j < indices.size(); ++j) {
            if (indices[j] >= counts[0]) {
                return gameplayError("PreparedResource requirement index is dangling");
            }
            if (j > 0 && !(indices[j - 1] < indices[j])) {
                return gameplayError(
                    "PreparedResource requirement indices are not strictly sorted");
            }
        }
    }
    for (std::size_t i = 0; i < rows.gameplay.rows.grc0Relations.size(); ++i) {
        const auto& relation = rows.gameplay.rows.grc0Relations[i];
        if (relation.size() < 2 || !std::holds_alternative<std::uint64_t>(relation[1]) ||
            std::get<std::uint64_t>(relation[1]) >= counts[5]) {
            return gameplayError("GRC0 relation resource ordinal is dangling");
        }
    }
    return {};
}

[[nodiscard]] auto sameDigest(const Digest& left, const std::array<std::uint8_t, 32>& right)
    -> bool {
    return std::equal(left.begin(), left.end(), right.begin());
}

} // namespace

auto finalizeCompiledArtifact(CompiledArtifactRows&& rows, const CompiledDecodeContext& context,
                              CompiledArtifactLimits limits, std::optional<Digest> carrierDigest)
    -> core::Result<CompiledCapsule> {
    try {
        const auto counts = expectedCounts(rows.gameplay.rows);
        if (auto gameplay = validateGameplay(rows, counts); !gameplay) {
            return core::unexpected(std::move(gameplay.error()));
        }
        if (const auto problem = validatePresentation(rows)) {
            return invalid("packed.requirements.invalid", *problem, "/presentation");
        }
        const auto rowsBindings = std::span<const PreparedBindingRow>{rows.resources.bindings};
        std::vector<std::uint8_t> renderable(rows.chart.entities.size(), 0);
        for (std::size_t i = 0; i < rows.chart.entities.size(); ++i) {
            renderable[i] =
                std::ranges::any_of(rows.chart.entities[i].components,
                                    [](const auto& component) {
                                        return std::holds_alternative<chart::CanonicalRenderable>(
                                            component);
                                    })
                    ? 1
                    : 0;
        }
        if (rows.bindingSources.size() != rows.gameplay.requirements.size()) {
            return invalid("packed.requirements.invalid",
                           "binding source table is not parallel to GPR0", "/GPR0");
        }
        if (const auto binding =
                validatePreparedBindings(rowsBindings, rows.bindingSources, renderable);
            !binding) {
            return core::unexpected(binding.error());
        }
        {
            //  L221 caller obligation: the requirement binding-ref union equals the GRC0
            //  FactBinding IDs. The source adapter and both Readers supply the two tables from
            //  their own typed rows; the finalizer only compares them.
            std::set<std::string> demanded;
            for (const auto& source : rows.bindingSources) {
                demanded.insert(source.bindingRefs.begin(), source.bindingRefs.end());
            }
            std::set<std::string> declared(rows.factBindingIds.begin(), rows.factBindingIds.end());
            if (declared.size() != rows.factBindingIds.size() ||
                !std::is_sorted(rows.factBindingIds.begin(), rows.factBindingIds.end())) {
                return invalid("packed.requirements.invalid",
                               "GRC0 FactBinding IDs are duplicated or unsorted",
                               "/GRC0/factBindings");
            }
            if (demanded != declared) {
                return invalid("packed.requirements.invalid",
                               "requirement bindingRefs union differs from GRC0 FactBinding IDs",
                               "/GRC0/factBindings");
            }
        }

        auto basis = judgement::runtime::deriveScoreBasis(
            rows.gameplay.requirements, rows.gameplay.latePolicy, rows.gameplay.normalizedScore);
        if (!basis)
            return core::unexpected(basis.error());
        const auto declared = rows.gameplay.normalizedScore.basis;
        if (basis->jMax != declared.jMax || basis->cMax != declared.cMax)
            return invalid("packed.requirements.invalid", "score basis mismatch", "/JPR1/score");
        auto computed = compiledDigest(rows, limits, context.prepareLimits);
        if (!computed)
            return core::unexpected(computed.error());
        const auto digest = *computed;
        if (carrierDigest && !sameDigest(*carrierDigest, digest)) {
            return invalid("packed.identity.mismatch",
                           "compiled digest differs from carrier digest",
                           "/header/semanticIdentity", "compiled_digest_mismatch");
        }
        if (context.expectedCompiledDigest &&
            !sameDigest(*context.expectedCompiledDigest, digest)) {
            return invalid("packed.identity.mismatch",
                           "compiled digest differs from expected digest", "/semanticIdentity",
                           "compiled_digest_mismatch");
        }

        const auto& gph0 = rows.gameplay.rows.gph0;
        const auto& normalizationProfile = std::get<std::string>(gph0[gph0NormalizationIndex]);
        const auto& hostNormalization = context.identities.session.normalizationProfileToken;
        if (hostNormalization != normalizationProfile) {
            return profileMismatch(gph0NormalizationPath, normalizationProfile, hostNormalization);
        }
        const auto& executionProfile = std::get<std::string>(gph0.back());
        const auto& hostExecution = context.identities.engine.executionProfileToken;
        if (hostExecution && *hostExecution != executionProfile) {
            return profileMismatch(gph0ExecutionPath, executionProfile, *hostExecution);
        }

        const judgement::runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1,
                                                            judgement::Tick{0}};
        const auto contentIdentity = core::detail::sha256Hex(digest);
        judgement::IdentityByteWriter identity{"cuexis.judgement.identity.prepared.beat-us.v1"};
        writePreparedPrefix(identity, context.identities);
        identity.writeText(contentIdentity);
        writePreparedSession(identity, context.identities);
        const auto preparedIdentity = core::detail::sha256Hex(identity.take());
        const judgement::runtime::CompiledGameplayView view{
            timebase,
            rows.gameplay.latePolicy,
            context.identities,
            contentIdentity,
            preparedIdentity,
            executionProfile,
            nullptr,
            &rows.gameplay.normalizedScore,
            std::span<const judgement::runtime::PreparedRequirement>{rows.gameplay.requirements},
            std::span<const judgement::runtime::PreparedResource>{rows.gameplay.resources},
            std::span<const judgement::runtime::PreparedTimerKey>{rows.gameplay.timers}};
        auto prepared = judgement::runtime::prepareCompiledGameplay(view, context.prepareLimits);
        if (!prepared) {
            return core::unexpected(prepared.error());
        }

        return CompiledCapsule{std::move(rows.chart),         std::move(rows.presentation),
                               std::move(rows.timing),        std::move(*prepared),
                               std::move(rows.gameplay.rows), std::move(rows.gameplay.beatKeys),
                               std::move(rows.owners),        {},
                               std::move(rows.resources),     digest};
    } catch (const std::exception&) {
        return invalid("packed.requirements.invalid", "unable to finalize owning artifact", "/");
    }
}

} // namespace cuexis::gameplay_packed::detail
