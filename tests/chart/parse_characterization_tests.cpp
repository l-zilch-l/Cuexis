#include <cuexis/chart/animation_template_loader.hpp>
#include <cuexis/chart/canonical_chart_loader.hpp>
#include <cuexis/chart/chart_loader.hpp>
#include <cuexis/chart/chart_v4_loader.hpp>
#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/chart/detail/chart_dispatch_internal.hpp>
#include <cuexis/chart/detail/chart_v4_resolver_internal.hpp>

#include "parse_probe_internal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

[[nodiscard]] auto readFile(const std::filesystem::path& path) -> std::string {
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        throw std::runtime_error{"Could not open characterization fixture: " + path.string()};
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

[[nodiscard]] auto readSource(std::string_view relativePath) -> std::string {
    return readFile(std::filesystem::path{CUEXIS_SOURCE_DIR} / relativePath);
}

[[nodiscard]] auto functionBody(const std::string& source, std::string_view functionName)
    -> std::string_view {
    const auto functionStart = source.find(functionName);
    if (functionStart == std::string::npos) {
        return {};
    }
    const auto openBrace = source.find('{', functionStart);
    if (openBrace == std::string::npos) {
        return {};
    }
    std::size_t depth = 0;
    for (std::size_t index = openBrace; index < source.size(); ++index) {
        if (source[index] == '{') {
            ++depth;
        } else if (source[index] == '}' && --depth == 0) {
            return std::string_view{source}.substr(openBrace + 1U, index - openBrace - 1U);
        }
    }
    return {};
}

[[nodiscard]] auto countOccurrences(std::string_view text, std::string_view needle) -> std::size_t {
    std::size_t count = 0;
    for (std::size_t offset = text.find(needle); offset != std::string_view::npos;
         offset = text.find(needle, offset + needle.size())) {
        ++count;
    }
    return count;
}

[[nodiscard]] auto diagnosticsFingerprint(const cuexis::core::Diagnostics& diagnostics)
    -> std::string {
    std::ostringstream output;
    for (const auto& diagnostic : diagnostics.items()) {
        output << static_cast<int>(diagnostic.severity()) << '|' << diagnostic.code() << '|'
               << diagnostic.fieldPath() << '|' << diagnostic.message();
        for (const auto& context : diagnostic.context()) {
            output << '|' << context.key << '=' << context.value;
        }
        output << '\n';
    }
    return output.str();
}

constexpr std::string_view invalidCanonicalChart = R"json({
  "format":"cuexis.chart",
  "version":"one",
  "chartId":"not-a-uuid",
  "metadata":{},
  "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
  "templates":[],"behaviors":[],"objects":[],
  "requiredExtensions":[],"extensions":{},"futureCoreField":true
})json";

} // namespace

TEST_CASE("ChartLoader routing parses canonical charts once",
          "[chart][parse][characterization][count]") {
    const auto source = readSource("engine/chart/src/chart_loader.cpp");
    const auto body = functionBody(source, "ChartLoader::load");
    REQUIRE_FALSE(body.empty());

    // Canonical routing consumes the already-parsed value.
    CHECK(countOccurrences(body, "json::parse(") == 1U);
    CHECK(body.find("detail::loadCanonicalValue(*parsed, limits)") != std::string_view::npos);
    CHECK(body.find("CanonicalChartLoader::load(jsonText, limits)") == std::string_view::npos);
}

TEST_CASE("Chart v4 and CXC preparation use the shared parse layering",
          "[chart][cxc][parse][characterization][count]") {
    const auto loaderSource = readSource("engine/chart/src/chart_v4_loader.cpp");
    const auto loaderBody = functionBody(loaderSource, "ChartV4Loader::load");
    const auto projectionSource = readSource("engine/chart/src/chart_v4_loader_projection.cpp");
    const auto projectionBody = functionBody(projectionSource, "makeLegacyProjection");
    REQUIRE_FALSE(loaderBody.empty());
    REQUIRE_FALSE(projectionBody.empty());
    CHECK(countOccurrences(loaderBody, "json::parse(") == 1U);
    CHECK(projectionBody.find("detail::loadCanonicalValue(source, limits)") !=
          std::string_view::npos);
    CHECK(projectionBody.find("json::serialize(source)") == std::string_view::npos);

    const auto canonicalSource = readSource("engine/chart/src/canonical_chart_loader.cpp");
    const auto canonicalBody = functionBody(canonicalSource, "detail::loadCanonicalValue");
    REQUIRE_FALSE(canonicalBody.empty());
    CHECK(countOccurrences(canonicalBody, "json::parse(") == 0U);

    const auto resolverSource = readSource("engine/chart/src/chart_v4_resolver.cpp");
    const auto resolverBody = functionBody(resolverSource, "ChartV4Resolver::resolve");
    const auto patchingSource = readSource("engine/chart/src/chart_v4_resolver_patching.cpp");
    const auto concreteBody = functionBody(patchingSource, "makeConcreteChart");
    REQUIRE_FALSE(resolverBody.empty());
    REQUIRE_FALSE(concreteBody.empty());
    CHECK(countOccurrences(resolverBody, "json::parse(") == 1U);
    CHECK(concreteBody.find("detail::loadCanonicalValue(source, limits)") !=
          std::string_view::npos);
    CHECK(concreteBody.find("json::serialize(source)") == std::string_view::npos);

    const auto writerSource = readSource("engine/chart/src/chart_writer.cpp");
    const auto writerBody = functionBody(writerSource, "writeV4Checked");
    REQUIRE_FALSE(writerBody.empty());
    CHECK(countOccurrences(writerBody, "json::parse(") == 1U);
    CHECK(writerSource.find("ChartWriter::writeV4") == std::string::npos);

    const auto cxcSource = readSource("engine/cxc/src/cxc_package.cpp");
    CHECK(cxcSource.find("isV4Chart") == std::string::npos);
    CHECK(cxcSource.find("loadChartForPlayback(chartText, chartLimits)") != std::string::npos);
    CHECK(cxcSource.find("ChartV4Loader::load(chartText, chartLimits)") == std::string::npos);
}

TEST_CASE("ChartLoader diagnostics are stable across routed and direct entry points",
          "[chart][parse][characterization][diagnostics]") {
    const auto routed = cuexis::chart::ChartLoader::load(invalidCanonicalChart);
    const auto direct = cuexis::chart::CanonicalChartLoader::load(invalidCanonicalChart);
    const auto repeated = cuexis::chart::ChartLoader::load(invalidCanonicalChart);
    REQUIRE_FALSE(routed.hasValue());
    REQUIRE_FALSE(direct.hasValue());
    REQUIRE_FALSE(repeated.hasValue());

    const auto directFingerprint = diagnosticsFingerprint(direct.diagnostics);
    CHECK(diagnosticsFingerprint(routed.diagnostics) == directFingerprint);
    CHECK(diagnosticsFingerprint(repeated.diagnostics) == directFingerprint);
    REQUIRE(direct.diagnostics.size() >= 2U);
    CHECK(direct.diagnostics.items().front().fieldPath() == "$/chartId");
    CHECK(direct.diagnostics.items().back().fieldPath() == "$/version");
}

TEST_CASE("Chart v4 and CXT canonical source bytes remain writer-parity baselines",
          "[chart][cxt][parse][characterization][canonical]") {
    const auto chartText =
        readSource("tests/fixtures/chart_format_update/valid/chart_v4_static_migration.json");
    const auto chart = cuexis::chart::ChartV4Loader::load(chartText);
    REQUIRE(chart.hasValue());
    REQUIRE(chart.document.has_value());
    const auto chartWritten = cuexis::chart::ChartWriter::write(*chart.document, 4);
    REQUIRE(chartWritten.has_value());
    REQUIRE(chartWritten->losses.empty());
    const auto& chartBytes = chartWritten->text;
    const auto chartCanonicalized = cuexis::chart::ChartWriter::writeCanonicalJson(
        chart.document->canonicalSource.canonicalText);
    REQUIRE(chartCanonicalized.has_value());
    CHECK(chartBytes == *chartCanonicalized);

    auto spacedChart = std::string{"\n  "} + chartText + "\n";
    const auto spaced = cuexis::chart::ChartV4Loader::load(spacedChart);
    REQUIRE(spaced.hasValue());
    REQUIRE(spaced.document.has_value());
    CHECK(spaced.document->canonicalSource.canonicalText ==
          chart.document->canonicalSource.canonicalText);

    const auto cxtText =
        readSource("tests/fixtures/chart_format_update/valid/templates/move-y.cxt");
    const auto cxt = cuexis::chart::AnimationTemplateLoader::load(cxtText);
    REQUIRE(cxt.hasValue());
    REQUIRE(cxt.document.has_value());
    const auto cxtBytes = cuexis::chart::ChartWriter::writeAnimationTemplate(*cxt.document);
    REQUIRE(cxtBytes.has_value());
    const auto cxtCanonicalized =
        cuexis::chart::ChartWriter::writeCanonicalJson(cxt.document->canonicalSource.canonicalText);
    REQUIRE(cxtCanonicalized.has_value());
    CHECK(*cxtBytes == *cxtCanonicalized);
}

TEST_CASE("Shared Chart dispatch preserves legacy and v4 routing",
          "[chart][parse][characterization][dispatch]") {
    const auto v4Text =
        readSource("tests/fixtures/chart_format_update/valid/chart_v4_static_migration.json");
    const auto v4 = cuexis::chart::detail::loadChartForPlayback(v4Text);
    REQUIRE(v4.hasValue());
    CHECK(v4.isV4);
    CHECK_FALSE(v4.legacyDocument.has_value());
    REQUIRE(v4.v4Document.has_value());
    CHECK(v4.v4Document->legacyProjection.version == 4U);
    CHECK_FALSE(v4.legacyCanonicalText.has_value());

    const auto legacyText =
        readSource("tests/fixtures/chart_format_update/valid/chart_v3_static_migration.json");
    const auto legacy = cuexis::chart::detail::loadChartForPlayback(legacyText);
    REQUIRE(legacy.hasValue());
    CHECK_FALSE(legacy.isV4);
    REQUIRE(legacy.legacyDocument.has_value());
    CHECK_FALSE(legacy.v4Document.has_value());
    CHECK(legacy.legacyDocument->version == 3U);
    CHECK_FALSE(cuexis::chart::detail::loadV4IfPresent(legacyText).has_value());

    // The dispatch hands back the identity bytes of the document it parsed, and those must be the
    // exact bytes the text entry point produces for the same source.
    REQUIRE(legacy.legacyCanonicalText.has_value());
    const auto writerBytes = cuexis::chart::ChartWriter::writeCanonicalJson(legacyText);
    REQUIRE(writerBytes.has_value());
    CHECK(*legacy.legacyCanonicalText == *writerBytes);
}

TEST_CASE("Chart parse probe records one parse per reused v4 prepare chain",
          "[chart][parse][characterization][count]") {
    const auto legacyText =
        readSource("tests/fixtures/chart_format_update/valid/chart_v3_static_migration.json");
    const auto v4Text =
        readSource("tests/fixtures/chart_format_update/valid/chart_v4_static_migration.json");

    cuexis::json::detail::ScopedParseCounter counter;
    CHECK(cuexis::chart::ChartLoader::load(legacyText).hasValue());
    CHECK(counter.count() == 1U);

    counter.reset();
    CHECK(cuexis::chart::ChartV4Loader::load(v4Text).hasValue());
    CHECK(counter.count() == 1U);

    counter.reset();
    auto dispatched = cuexis::chart::detail::loadChartForPlayback(v4Text);
    REQUIRE(dispatched.hasValue());
    REQUIRE(dispatched.v4Document.has_value());
    REQUIRE(dispatched.v4Input);
    const auto resolved =
        cuexis::chart::detail::resolveV4Parsed(*dispatched.v4Document, *dispatched.v4Input);
    REQUIRE(resolved.hasValue());
    CHECK(counter.count() == 1U);
}

TEST_CASE("Behavior candidate identity path uses the checked v4 Writer",
          "[chart][parse][characterization][identity]") {
    const auto source = readSource("engine/chart/src/behavior_candidate.cpp");
    const auto identityBody = functionBody(source, "compileBehaviorCandidate");
    REQUIRE_FALSE(identityBody.empty());
    CHECK(identityBody.find("ChartWriter::writeV4") == std::string_view::npos);
    CHECK(identityBody.find("ChartWriter::write(*loaded.document, 4, limits)") !=
          std::string_view::npos);
    CHECK(identityBody.find("detail::identityLossError(written.losses.front())") !=
          std::string_view::npos);
}