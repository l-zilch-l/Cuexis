#pragma once

#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/json/value.hpp>

#include <string>

namespace cuexis::chart::detail {

// Canonicalizes an already-parsed v4 source value without reparsing its serialized text.
[[nodiscard]] auto writeV4Value(json::Value value, const ChartLimits& limits = {})
    -> core::Result<std::string>;

// Canonicalizes an already-parsed source value in the legacy normal form: the same bytes
// ChartWriter::writeCanonicalJson produces for the text this value was parsed from.
[[nodiscard]] auto writeCanonicalValue(json::Value value, const ChartLimits& limits = {})
    -> core::Result<std::string>;

// Composes the contract-form full locator of a known write loss (`objectOrPath` + escaped field).
[[nodiscard]] inline auto writerLossLocator(const ChartWriteLoss& loss) -> std::string {
    std::string locator = loss.objectOrPath;
    locator.push_back('/');
    for (const char character : loss.field) {
        if (character == '~') {
            locator += "~0";
        } else if (character == '/') {
            locator += "~1";
        } else {
            locator.push_back(character);
        }
    }
    return locator;
}

// Failure used by callers that hash Writer bytes into an identity: bytes with a known loss must
// never become an identity. Reports the first loss locator, kind and detail; no identity bytes are
// produced. Code: `chart.writer.identity_loss`.
[[nodiscard]] inline auto identityLossError(const ChartWriteLoss& loss) -> core::Error {
    const char* kind = loss.kind == ChartWriteLossKind::TargetUnrepresentable
                           ? "target_unrepresentable"
                           : "writer_not_faithful";
    return core::Error{"chart.writer.identity_loss",
                       "Chart identity path would discard authoring data"}
        .withContext("path", writerLossLocator(loss))
        .withContext("kind", kind)
        .withContext("detail", loss.detail);
}

// Checkpoints of the checked-write pipeline, in execution order. They exist so tests can observe
// and disturb the pipeline; production calls always pass no hooks.
enum class WriterCheckpoint { BeforeEncode, BeforeSerialize, BeforeCompare };

struct WriterTestHooks final {
    void* context{};
    void (*afterEncode)(void*, json::Value&) = nullptr;
    void (*checkpoint)(void*, WriterCheckpoint) = nullptr;
};

#if defined(CUEXIS_CHART_WRITER_TEST_ACCESS)
// Test-only access to the same checked-write implementation. It is compiled into cuexis_chart
// only when the test suite is enabled, is not installed, and is not added to any shared export
// list.
struct WriterTestAccess final {
    [[nodiscard]] static auto write(const ChartDocument& document, std::uint32_t targetVersion,
                                    const ChartLimits& limits, const WriterTestHooks& hooks)
        -> core::Result<ChartWriteResult>;
    [[nodiscard]] static auto write(const ChartV4SourceDocument& document,
                                    std::uint32_t targetVersion, const ChartLimits& limits,
                                    const WriterTestHooks& hooks) -> core::Result<ChartWriteResult>;
};
#endif

} // namespace cuexis::chart::detail
