#pragma once

#include <cuexis/chart/animation_template_document.hpp>
#include <cuexis/json/reader.hpp>

#include <optional>

namespace cuexis::chart::detail {

[[nodiscard]] auto readTemplateApplication(const json::Reader& reader,
                                           core::Diagnostics& diagnostics)
    -> std::optional<AnimationTemplateApplication>;

void validateTemplateApplicationClip(const AnimationTemplateApplication& application,
                                     const AnimationClip& clip, core::Diagnostics& diagnostics);

} // namespace cuexis::chart::detail
