// R1 source-table isolation: the ordinary build rejects the candidate prepare hook before any
// preparation result exists, while the candidate build reaches the candidate factory path.

#include "playback_session_prepare_internal.hpp"
#if !defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
#include "playback_candidate_hook_rejection.hpp"
#endif

#include <cuexis/playback/playback_source.hpp>
#if !defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_STATIC_DEFINE)
// Calling the private rejection hook needs the complete candidate type. The ordinary Playback
// library no longer leaks that header; this test TU links the test-support archive explicitly,
// so the default Playback/Player closure stays free of the candidate include root.
#include <cuexis/cxc/cxc_candidate.hpp>
#endif

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>

namespace {

auto readSource(std::string_view relativePath) -> std::string {
    const auto path =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / std::filesystem::path{std::string{relativePath}};
    std::ifstream input{path, std::ios::binary};
    INFO("source file: " << path);
    REQUIRE(input.is_open());
    return std::string(std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{});
}

auto sourceSegment(std::string_view source, std::string_view begin, std::string_view end)
    -> std::string_view {
    const auto beginPos = source.find(begin);
    INFO("source marker not found: " << begin);
    REQUIRE(beginPos != std::string_view::npos);
    const auto endPos = source.find(end, beginPos + begin.size());
    INFO("source marker not found: " << end);
    REQUIRE(endPos != std::string_view::npos);
    return source.substr(beginPos, endPos - beginPos);
}

void requireOrdered(std::string_view source, std::initializer_list<std::string_view> needles,
                    std::string_view label) {
    std::size_t cursor = 0;
    for (const auto needle : needles) {
        const auto found = source.find(needle, cursor);
        INFO(std::string{label} + ": " + std::string{needle});
        REQUIRE(found != std::string_view::npos);
        cursor = found + needle.size();
    }
}

} // namespace

TEST_CASE("rr_r1_playback_sources", "[playback][r1][isolation]") {
#if !defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    const auto missing = std::filesystem::path{"rr-r1-candidate-input-must-not-be-read"};

    const auto file = cuexis::playback::PlaybackSource::fromCxcFileEntry(missing, "entry.packed");
    REQUIRE_FALSE(file.has_value());
    CHECK(file.error().code() == "playback.candidate.disabled");

    const auto memory =
        cuexis::playback::PlaybackSource::fromCxcMemoryEntry({std::byte{0x00}}, "entry.packed");
    REQUIRE_FALSE(memory.has_value());
    CHECK(memory.error().code() == "playback.candidate.disabled");

    const auto project =
        cuexis::playback::PlaybackSource::fromFilesystemProjectEntry(missing, "entry.packed");
    REQUIRE_FALSE(project.has_value());
    CHECK(project.error().code() == "playback.candidate.disabled");

#if defined(CUEXIS_PLAYBACK_STATIC_DEFINE)
    // The private prepare hook is an implementation symbol. Static test builds can call it
    // directly; shared builds only exercise the public factory rejection above.
    cuexis::cxc::CandidateChart candidate;
    cuexis::playback::PlaybackPrepareOptions options;
    cuexis::chart::ChartLimits limits;
    cuexis::playback::prepare_detail::PrepareArtifact artifact;
    cuexis::core::Diagnostics diagnostics;
    const auto prepared = cuexis::playback::prepare_detail::prepareCandidateStage(
        candidate, false, options, false, limits, artifact, diagnostics);
    REQUIRE_FALSE(prepared.has_value());
    CHECK(prepared.error().code() == "playback.candidate.disabled");
    CHECK_FALSE(artifact.document.has_value());
    CHECK_FALSE(artifact.v4Artifact.has_value());
    CHECK_FALSE(artifact.runtimeSession);
#endif
#else
    // The candidate factories are compiled in: a missing package now fails while opening the
    // package instead of being short-circuited by the ordinary-build rejection.
    const auto missing = std::filesystem::path{"rr-r1-candidate-input-must-not-be-read"};
    const auto file = cuexis::playback::PlaybackSource::fromCxcFileEntry(missing, "entry.packed");
    REQUIRE_FALSE(file.has_value());
    CHECK(file.error().code() != "playback.candidate.disabled");
    CHECK(file.error().code() == "playback.source.cxc_invalid");
#endif

    // RR-F208: the observable PB-03 and Parameterized preflight-order tests cover error
    // precedence. This source-order gate keeps the shared prepare stages and GameplayOnly
    // boundary intact when the candidate implementation is split across R1 source tables.
    {
        const auto prepare = readSource("engine/playback/src/playback_session_prepare.cpp");
        const auto stages = readSource("engine/playback/src/playback_session_prepare_stages.cpp");

        const auto ordinary =
            sourceSegment(prepare, "auto loaded = [&] {", "auto committed = [&] {");
        requireOrdered(ordinary,
                       {
                           "resolveParametersStage(context, artifact",
                           "preflightCapabilities(*document, additionalCapabilities",
                           "compileAnimationProgram(std::move(animationProgram)",
                           "chart::ChartCompiler::compile(*document, limits)",
                           "preparePresentationStage(context, artifact, chartRuntime, diagnostics)",
                       },
                       "ordinary prepare capability/budget/presentation order");

        const auto compiled =
            sourceSegment(prepare, "if (compiledArtifact != nullptr) {",
                          "chartRuntimeStorage = std::move(lowered.artifact->runtime);");
        requireOrdered(
            compiled,
            {
                "appendCompiledCapabilities(compiled, additionalCapabilities)",
                "preflightCapabilities(chart::ChartDocument{}, additionalCapabilities",
                "chart::lowerGameplayPresentationRuntime(compiledArtifact->chart, limits)",
                "if (!gameplayOnly) {",
                "bindCompiledPresentation(compiled,",
            },
            "compiled prepare capability/lowering/GameplayOnly order");

        const auto candidateBranch =
            sourceSegment(prepare, "if (candidateSource) {",
                          "compiledAnimation = animation::AnimationProgram{};");
        requireOrdered(candidateBranch,
                       {
                           "if (!gameplayOnly &&",
                           "preflightCapabilities(chart::ChartDocument{}, additionalCapabilities",
                       },
                       "candidate GameplayOnly capability boundary");

        const auto presentationBranch =
            sourceSegment(prepare, "if (gameplayOnly) {", "auto committed = [&] {");
        requireOrdered(
            presentationBranch,
            {
                "preparePresentationStage(context, artifact, chartRuntime, diagnostics, false)",
                "} else {",
                "prepareRuntimeStage(",
                "preparePresentationStage(context, artifact, chartRuntime, diagnostics)",
            },
            "GameplayOnly presentation bypass and ordinary runtime order");

        const auto presentationStage =
            sourceSegment(stages, "auto preparePresentationStage(",
                          "artifact.presentation = std::move(*preparedPresentation);");
        requireOrdered(
            presentationStage,
            {
                "detail::preparePresentation(chartRuntime, artifact.resourceManager.get()",
                "if (preparedPresentation->has_value() && checkHostCapabilities)",
                "preflightCapabilities(*artifact.document, presentationCapabilities",
                "if (!presentationCapabilities.empty() && !capabilitiesOk)",
            },
            "presentation budget then second capability check");
    }
}
