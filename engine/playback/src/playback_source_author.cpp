// Candidate-only author-source attachment. The source entry is validated once by the real
// candidate author loader. The same returned document supplies the normalized framing projection,
// while runtime source state retains only that compact projection.

#include "frame_layout_internal.hpp"
#include "playback_source_state.hpp"
#include <cuexis/playback/author_source_access.hpp>

#include <cstddef>
#include <numeric>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::playback::detail {
namespace {

using experimental::FrameFraming;

[[nodiscard]] auto invalidNormalizedFraming(std::size_t index, std::string_view reason)
    -> core::Error {
    return core::Error{"playback.presentation.layout.invalid_framing",
                       "A normalized author framing is outside its accepted domain"}
        .withContext("index", std::to_string(index))
        .withContext("reason", std::string{reason});
}

[[nodiscard]] auto authorDiagnosticError(std::string code, std::string message,
                                         const core::Diagnostics& diagnostics) -> core::Error {
    auto error = core::Error{std::move(code), std::move(message)};
    if (!diagnostics.empty()) {
        const auto& first = diagnostics.items().front();
        error.withContext("diagnostic_code", std::string{first.code()})
            .withContext("field_path", std::string{first.fieldPath()});
        for (const auto& item : first.context()) {
            error.withContext(item.key, item.value);
        }
    }
    return error;
}

[[nodiscard]] auto normalizedFramings(const chart::ChartV5SourceDocument& document)
    -> core::Result<std::vector<FrameFraming>> {
    if (document.framings.size() != document.normalizedFramings.size()) {
        return core::unexpected(
            core::Error{"playback.presentation.layout.invalid_framing",
                        "Author framing source and normalized projections have different sizes"});
    }

    std::vector<FrameFraming> result;
    result.reserve(document.normalizedFramings.size());
    for (std::size_t index = 0; index < document.normalizedFramings.size(); ++index) {
        const auto& source = document.framings[index];
        const auto& normalized = document.normalizedFramings[index];
        if (source.width == 0 || source.height == 0 || normalized.width == 0 ||
            normalized.height == 0) {
            return core::unexpected(invalidNormalizedFraming(index, "non_positive_aspect"));
        }
        const auto divisor = std::gcd(source.width, source.height);
        if (normalized.width != source.width / divisor ||
            normalized.height != source.height / divisor) {
            return core::unexpected(invalidNormalizedFraming(index, "not_reduced"));
        }
        if (normalized.verticalScale != source.verticalScale.value_or(1.0)) {
            return core::unexpected(invalidNormalizedFraming(index, "scale_default_mismatch"));
        }
        result.push_back(FrameFraming{
            experimental::AspectRatio{normalized.width, normalized.height},
            normalized.verticalScale,
        });
    }
    if (auto valid = validatePreparedFramings(result); !valid) {
        return core::unexpected(std::move(valid.error()));
    }
    return result;
}

} // namespace

auto AuthorSourceAccess::loadAndAttachFramings(PlaybackSource& source)
    -> core::Result<AuthorSourceArtifact> {
    if (!source.state_) {
        return core::unexpected(
            core::Error{"playback.source.author_invalid", "PlaybackSource is empty"});
    }
    const auto* entry = source.state_->entryChart();
    if (entry == nullptr) {
        return core::unexpected(core::Error{"playback.source.author_invalid",
                                            "PlaybackSource entry Chart is unavailable"});
    }

    auto loaded = chart::ChartV5Loader::load(entry->utf8Text, chart::ChartLimits{});
    if (!loaded.hasValue()) {
        return core::unexpected(authorDiagnosticError(
            "playback.source.author_invalid", "PlaybackSource is not a validated Chart v5 source",
            loaded.diagnostics));
    }

    auto frames = normalizedFramings(*loaded.document);
    if (!frames) {
        return core::unexpected(std::move(frames.error()));
    }

    AuthorSourceArtifact artifact{
        std::move(*loaded.document),
        std::move(*frames),
    };
    source.state_->authorFramingAttachment = AuthorFramingAttachment{artifact.framings};
    return artifact;
}

auto AuthorSourceAccess::transferFramings(std::vector<experimental::FrameFraming>& destination,
                                          PlaybackSource& source) -> core::Result<void> {
    if (!source.state_) {
        return core::unexpected(
            core::Error{"playback.source.author_invalid", "PlaybackSource is empty"});
    }
    if (!source.state_->authorFramingAttachment) {
        return {};
    }

    auto& attachment = *source.state_->authorFramingAttachment;
    if (auto valid = validatePreparedFramings(attachment.framings); !valid) {
        return core::unexpected(std::move(valid.error()));
    }
    destination = std::move(attachment.framings);
    return {};
}

} // namespace cuexis::playback::detail