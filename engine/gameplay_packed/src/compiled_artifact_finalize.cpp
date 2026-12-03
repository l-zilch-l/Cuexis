#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>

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

[[nodiscard]] auto invalid(std::string_view code, std::string_view message, std::string_view path)
    -> core::Result<CompiledCapsule> {
    return core::unexpected(core::Error{std::string{code}, std::string{message}}.withContext(
        "fieldPath", std::string{path}));
}

void appendU32(std::vector<std::byte>& out, std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        out.push_back(static_cast<std::byte>((value >> shift) & 0xFFU));
    }
}

void appendU64(std::vector<std::byte>& out, std::uint64_t value) {
    for (unsigned shift = 0; shift < 64; shift += 8) {
        out.push_back(static_cast<std::byte>((value >> shift) & 0xFFU));
    }
}

void appendText(std::vector<std::byte>& out, std::string_view value) {
    appendU32(out, static_cast<std::uint32_t>(value.size()));
    const auto bytes = std::as_bytes(std::span{value.data(), value.size()});
    out.insert(out.end(), bytes.begin(), bytes.end());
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
    auto semantic =
        compiled_detail::staticIdentityInput(rows.chart, rows.gameplay.rows, owners, limits.packed);
    if (!semantic)
        return core::unexpected(semantic.error());
    if (!std::ranges::is_sorted(semantic->sourceDocumentIds) ||
        std::ranges::adjacent_find(semantic->sourceDocumentIds) !=
            semantic->sourceDocumentIds.end())
        return core::unexpected(
            core::Error{"packed.requirements.invalid", "unordered source documents"});
    core::detail::Sha256 hash;
    const auto rawText = [&](std::string_view text) {
        hash.update(std::as_bytes(std::span{text}));
    };
    rawText("cuexis.compiled-gameplay.v3\n");
    hash.update(semantic->staticGraph);
    auto frame = [&](std::string_view tag,
                     const core::Result<std::vector<std::byte>>& payload) -> core::Result<void> {
        if (!payload)
            return core::unexpected(payload.error());
        rawText(tag);
        std::vector<std::byte> length;
        appendU64(length, payload->size());
        hash.update(length);
        hash.update(*payload);
        return {};
    };
    auto sections = encodeArtifactPayloads(rows.presentation, rows.resources, rows.timing,
                                           rows.gameplay.requirements, rows.gameplay.beatKeys,
                                           rows.gameplay.normalizedScore, limits, prepareLimits);
    if (!sections)
        return core::unexpected(sections.error());
    for (const auto& section : *sections) {
        rawText(section.tag);
        std::vector<std::byte> length;
        appendU64(length, section.bytes.size());
        hash.update(length);
        hash.update(section.bytes);
    }
    std::vector<std::byte> provenance;
    appendText(provenance, semantic->compilerProfile);
    appendU32(provenance, static_cast<uint32_t>(semantic->sourceDocumentIds.size()));
    for (const auto& id : semantic->sourceDocumentIds)
        appendText(provenance, id);
    if (auto result = frame("SRC1", std::move(provenance)); !result)
        return core::unexpected(result.error());
    return hash.finish();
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
    -> std::optional<std::string> {
    const auto& gph0 = rows.gameplay.rows.gph0;
    if (gph0.size() < 11) {
        return "GPH0 row is too short to carry ten counts and the execution profile";
    }
    const auto countBase = gph0.size() - 11;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        const auto& atom = gph0[countBase + i];
        if (!std::holds_alternative<std::uint64_t>(atom) ||
            std::get<std::uint64_t>(atom) != counts[i]) {
            return "GPH0 count " + std::to_string(i) + " differs from canonical row size";
        }
    }
    if (!std::holds_alternative<std::string>(gph0.back())) {
        return "GPH0 execution profile atom is not a string";
    }
    if (rows.gameplay.requirements.size() != counts[0] ||
        rows.gameplay.beatKeys.size() != counts[0] || rows.owners.size() != counts[0]) {
        return "GPR0 and runtime requirement/beat-key/owner tables are not parallel";
    }
    for (std::size_t i = 0; i < rows.gameplay.resources.size(); ++i) {
        const auto& indices = rows.gameplay.resources[i].requirementIndices;
        for (std::size_t j = 0; j < indices.size(); ++j) {
            if (indices[j] >= counts[0]) {
                return "PreparedResource requirement index is dangling";
            }
            if (j > 0 && !(indices[j - 1] < indices[j])) {
                return "PreparedResource requirement indices are not strictly sorted";
            }
        }
    }
    for (std::size_t i = 0; i < rows.gameplay.rows.grc0Relations.size(); ++i) {
        const auto& relation = rows.gameplay.rows.grc0Relations[i];
        if (relation.size() < 2 || !std::holds_alternative<std::uint64_t>(relation[1]) ||
            std::get<std::uint64_t>(relation[1]) >= counts[5]) {
            return "GRC0 relation resource ordinal is dangling";
        }
    }
    return std::nullopt;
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
        if (const auto problem = validateGameplay(rows, counts)) {
            return invalid("packed.requirements.invalid", *problem, "/GPH0");
        }
        if (const auto problem = validatePresentation(rows)) {
            return invalid("packed.requirements.invalid", *problem, "/presentation");
        }
        const auto rowsBindings = std::span<const PreparedBindingRow>{rows.resources.bindings};
        std::vector<PreparedBindingSource> bindingSources(rows.gameplay.requirements.size());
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
        if (const auto binding = validatePreparedBindings(rowsBindings, bindingSources, renderable);
            !binding) {
            return core::unexpected(binding.error());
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
                           "/header/semanticIdentity");
        }
        if (context.expectedCompiledDigest &&
            !sameDigest(*context.expectedCompiledDigest, digest)) {
            return invalid("packed.identity.mismatch",
                           "compiled digest differs from expected digest", "/semanticIdentity");
        }

        const judgement::runtime::PreparedTimebase timebase{"engine.tick.us.v1", 1, 1,
                                                            judgement::Tick{0}};
        const auto contentIdentity = core::detail::sha256Hex(digest);
        judgement::IdentityByteWriter identity{"cuexis.judgement.identity.prepared.beat-us.v1"};
        writePreparedPrefix(identity, context.identities);
        identity.writeText(contentIdentity);
        writePreparedSession(identity, context.identities);
        const auto preparedIdentity = core::detail::sha256Hex(identity.take());
        const auto& executionProfile = std::get<std::string>(rows.gameplay.rows.gph0.back());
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
