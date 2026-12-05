#pragma once

#include <cuexis/chart/animation_template_document.hpp>
#include <cuexis/chart/chart_document.hpp>
#include <cuexis/chart/chart_v4_document.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/core/result.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace cuexis::chart {

// A single known difference between the in-memory document and the bytes a Writer can emit.
// objectOrPath locates the parent item (`$` or a `$`-rooted slash path); field is the single
// unescaped UTF-8 leaf key. Consumers compose the full locator with the standard `~0`/`~1`
// escaping. `detail` is one of the stable ASCII reason tokens listed in the Writer contract.
enum class ChartWriteLossKind : std::uint8_t { TargetUnrepresentable = 1, WriterNotFaithful = 2 };

struct ChartWriteLoss final {
    std::string objectOrPath;
    std::string field;
    ChartWriteLossKind kind;
    std::string detail;
};

struct ChartWriteResult final {
    std::uint32_t targetVersion;
    std::string text;
    std::vector<ChartWriteLoss> losses;
};

class ChartWriter final {
  public:
    // Transitional unchecked entry. It is kept only for the remaining internal callers that the
    // chart migration work has not migrated yet; it fails rather than dropping a known loss.
    [[nodiscard]] static auto write(const ChartDocument& document) -> core::Result<std::string>;

    [[nodiscard]] static auto writeCanonicalJson(std::string_view jsonText,
                                                 const ChartLimits& limits = {})
        -> core::Result<std::string>;

    [[nodiscard]] static auto writeV4(const ChartV4SourceDocument& document,
                                      const ChartLimits& limits = {}) -> core::Result<std::string>;

    [[nodiscard]] static auto writeAnimationTemplate(const AnimationTemplateDocument& document,
                                                     const ChartLimits& limits = {})
        -> core::Result<std::string>;

    // Checked v3 write: the returned text is readable by ChartLoader under the same limits.
    // Known representable loss is reported in `losses`; unreadable output, an unknown fidelity
    // difference or a budget overrun fails without text.
    [[nodiscard]] static auto write(const ChartDocument& document, std::uint32_t targetVersion,
                                    const ChartLimits& limits = {})
        -> core::Result<ChartWriteResult>;

    // Checked v4 write: edits the retained v4 source DOM from the typed document, then re-reads it
    // with ChartV4Loader under the same limits. Only a v4 source targeting v4 is accepted.
    [[nodiscard]] static auto write(const ChartV4SourceDocument& document,
                                    std::uint32_t targetVersion, const ChartLimits& limits = {})
        -> core::Result<ChartWriteResult>;
};

} // namespace cuexis::chart
