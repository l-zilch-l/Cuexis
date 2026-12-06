#pragma once

//  Private migration loss plumbing shared by chart_migrator.cpp and its tests.
//  Not installed: Charts, paths and reason tokens follow the P5 loss contract.

#include <cuexis/chart/chart_writer.hpp>
#include <cuexis/core/diagnostic.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::chart::detail {

struct MergedMigrationLoss final {
    ChartWriteLoss loss;
    bool fromConversion{false};
    bool fromWriter{false};
};

[[nodiscard]] inline auto escapeLossSegment(std::string_view segment) -> std::string {
    std::string escaped;
    escaped.reserve(segment.size());
    for (const char character : segment) {
        if (character == '~') {
            escaped += "~0";
        } else if (character == '/') {
            escaped += "~1";
        } else {
            escaped.push_back(character);
        }
    }
    return escaped;
}

[[nodiscard]] inline auto lossFieldPath(const ChartWriteLoss& loss) -> std::string {
    if (loss.field.empty()) {
        return loss.objectOrPath;
    }
    return loss.objectOrPath + "/" + escapeLossSegment(loss.field);
}

[[nodiscard]] inline auto lossKindToken(ChartWriteLossKind kind) -> std::string_view {
    switch (kind) {
    case ChartWriteLossKind::TargetUnrepresentable:
        return "target_unrepresentable";
    case ChartWriteLossKind::WriterNotFaithful:
        return "writer_not_faithful";
    }
    return "writer_not_faithful";
}

[[nodiscard]] inline auto sameLoss(const ChartWriteLoss& left, const ChartWriteLoss& right)
    -> bool {
    return left.objectOrPath == right.objectOrPath && left.field == right.field &&
           left.kind == right.kind && left.detail == right.detail;
}

// Sorts by the P5 identity tuple, folds exact duplicates while recording both stages, then emits
// the diagnostics order (full locator, kind value, detail bytes) required by the contract.
[[nodiscard]] inline auto mergeMigrationLosses(std::vector<ChartWriteLoss> conversion,
                                               std::vector<ChartWriteLoss> writer)
    -> std::vector<MergedMigrationLoss> {
    std::vector<MergedMigrationLoss> merged;
    merged.reserve(conversion.size() + writer.size());
    for (auto& loss : conversion) {
        merged.push_back(MergedMigrationLoss{std::move(loss), true, false});
    }
    for (auto& loss : writer) {
        merged.push_back(MergedMigrationLoss{std::move(loss), false, true});
    }
    std::sort(merged.begin(), merged.end(),
              [](const MergedMigrationLoss& left, const MergedMigrationLoss& right) {
                  if (left.loss.objectOrPath != right.loss.objectOrPath) {
                      return left.loss.objectOrPath < right.loss.objectOrPath;
                  }
                  if (left.loss.field != right.loss.field) {
                      return left.loss.field < right.loss.field;
                  }
                  if (left.loss.kind != right.loss.kind) {
                      return left.loss.kind < right.loss.kind;
                  }
                  return left.loss.detail < right.loss.detail;
              });
    std::vector<MergedMigrationLoss> folded;
    folded.reserve(merged.size());
    for (auto& entry : merged) {
        if (!folded.empty() && sameLoss(folded.back().loss, entry.loss)) {
            folded.back().fromConversion = folded.back().fromConversion || entry.fromConversion;
            folded.back().fromWriter = folded.back().fromWriter || entry.fromWriter;
            continue;
        }
        folded.push_back(std::move(entry));
    }
    std::sort(folded.begin(), folded.end(),
              [](const MergedMigrationLoss& left, const MergedMigrationLoss& right) {
                  const auto leftPath = lossFieldPath(left.loss);
                  const auto rightPath = lossFieldPath(right.loss);
                  if (leftPath != rightPath) {
                      return leftPath < rightPath;
                  }
                  if (left.loss.kind != right.loss.kind) {
                      return left.loss.kind < right.loss.kind;
                  }
                  return left.loss.detail < right.loss.detail;
              });
    return folded;
}

[[nodiscard]] inline auto migrationLossSource(const MergedMigrationLoss& loss) -> std::string {
    if (loss.fromConversion && loss.fromWriter) {
        return "conversion,writer";
    }
    return loss.fromConversion ? "conversion" : "writer";
}

inline void addMigrationLossDiagnostics(core::Diagnostics& diagnostics,
                                        const std::vector<MergedMigrationLoss>& losses) {
    for (const auto& entry : losses) {
        core::Diagnostic diagnostic{core::DiagnosticSeverity::Error, "chart.migration.data_loss",
                                    "Migration would discard authoring data",
                                    lossFieldPath(entry.loss)};
        diagnostic.withContext("kind", std::string{lossKindToken(entry.loss.kind)});
        diagnostic.withContext("detail", entry.loss.detail);
        diagnostic.withContext("source", migrationLossSource(entry));
        diagnostics.add(std::move(diagnostic));
    }
}

} // namespace cuexis::chart::detail
