#pragma once

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <variant>

namespace cuexis::gameplay_packed::detail {

inline constexpr std::size_t gph0NormalizationIndex = 4;
inline constexpr std::string_view gph0NormalizationPath = "/GPH0/normalizationProfileToken";
inline constexpr std::string_view gph0ExecutionPath = "/GPH0/executionProfile";

[[nodiscard]] inline auto validateCompiledProfileTokens(const judgement::GraphRow& gph0,
                                                        std::string_view code)
    -> core::Result<void> {
    const auto validToken = [](const judgement::GraphAtom& atom) {
        const auto* text = std::get_if<std::string>(&atom);
        return text && !text->empty();
    };
    const auto invalidToken = [code](std::string_view path, std::string_view message) {
        return core::unexpected(core::Error{std::string{code}, std::string{message}}
                                    .withContext("reason", "scalar_invalid")
                                    .withContext("fieldPath", std::string{path}));
    };
    if (gph0.size() <= gph0NormalizationIndex || !validToken(gph0[gph0NormalizationIndex]))
        return invalidToken(gph0NormalizationPath,
                            "GPH0 normalization profile must be a nonempty string");
    if (!validToken(gph0.back()))
        return invalidToken(gph0ExecutionPath, "GPH0 execution profile must be a nonempty string");
    return {};
}

} // namespace cuexis::gameplay_packed::detail
