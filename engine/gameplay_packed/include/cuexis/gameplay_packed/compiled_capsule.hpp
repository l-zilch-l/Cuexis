#pragma once

#include <cuexis/chart/chart_document.hpp>
#include <cuexis/chart/compiled_chart_timing.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/gameplay_packed/compiled_graph_limits.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>

#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>
#include <cuexis/judgement/compiled_gameplay_context.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/judgement/prepared_gameplay_records.hpp>
#include <cuexis/judgement/prepared_identity.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::gameplay_packed {

struct CompiledResourceLimits final {
    std::uint64_t maxEntryBytes{};
    std::uint64_t maxListedBytes{};
    std::size_t maxDependencyDepth{};
    std::size_t maxAssets{};
    std::size_t maxDependenciesPerAsset{};
    std::size_t maxAssetIdBytes{};
    std::size_t maxPortablePathBytes{};
};

struct CompiledArtifactLimits final {
    chart::PackedChartLimits packed;
    chart::ChartLimits chart;
    CompiledResourceLimits resources;
    std::size_t maxPropertyWritesPerFrame{};
};

struct CompiledDecodeContext final {
    judgement::CompileCapabilityContext capabilities;
    judgement::ContentProfileLimits contentLimits;
    judgement::PreparedIdentityDeclarations identities;
    judgement::runtime::PrepareGameplayLimits prepareLimits;
    std::optional<Digest> expectedCompiledDigest;
};

// Move-only, built-once owning result. The Reader and Source both produce this exact value; no
// field borrows source JSON, provider bytes, a DOM, or an archive.
struct CompiledCapsule final {
    chart::CanonicalSemanticChart chart;
    PresentationRows presentation;
    chart::CompiledChartTiming timing;
    judgement::runtime::PreparedGameplay gameplay;
    judgement::CanonicalGameplayRows rows;
    std::vector<judgement::CompiledBeatKeys> beatKeys;
    std::vector<RequirementOwner> owners;
    std::vector<std::string> sourceCapabilityRequirements;
    ResourceRows resources;
    Digest compiledDigest{};

    CompiledCapsule(chart::CanonicalSemanticChart chartValue, PresentationRows presentationValue,
                    chart::CompiledChartTiming timingValue,
                    judgement::runtime::PreparedGameplay gameplayValue,
                    judgement::CanonicalGameplayRows rowValues,
                    std::vector<judgement::CompiledBeatKeys> beatKeyValues,
                    std::vector<RequirementOwner> ownerValues,
                    std::vector<std::string> sourceCapabilities, ResourceRows resourceValues,
                    Digest digest) noexcept
        : chart(std::move(chartValue)), presentation(std::move(presentationValue)),
          timing(std::move(timingValue)), gameplay(std::move(gameplayValue)),
          rows(std::move(rowValues)), beatKeys(std::move(beatKeyValues)),
          owners(std::move(ownerValues)),
          sourceCapabilityRequirements(std::move(sourceCapabilities)),
          resources(std::move(resourceValues)), compiledDigest(digest) {}

    CompiledCapsule(const CompiledCapsule&) = delete;
    auto operator=(const CompiledCapsule&) -> CompiledCapsule& = delete;
    CompiledCapsule(CompiledCapsule&&) noexcept = default;
    auto operator=(CompiledCapsule&&) noexcept -> CompiledCapsule& = default;
    ~CompiledCapsule() noexcept = default;
};

} // namespace cuexis::gameplay_packed

namespace cuexis::gameplay_packed_read {

[[nodiscard]] auto
decodeCompiledCapsule(std::span<const std::byte> bytes,
                      const cuexis::gameplay_packed::CompiledDecodeContext& context,
                      cuexis::gameplay_packed::CompiledArtifactLimits limits)
    -> core::Result<cuexis::gameplay_packed::CompiledCapsule>;

[[nodiscard]] auto
decodeCompiledGraph(std::string_view text,
                    const cuexis::gameplay_packed::CompiledDecodeContext& context,
                    cuexis::gameplay_packed::GraphReaderLimits graphLimits,
                    cuexis::gameplay_packed::CompiledArtifactLimits limits)
    -> core::Result<cuexis::gameplay_packed::CompiledCapsule>;

} // namespace cuexis::gameplay_packed_read
