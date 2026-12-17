#include "cxt_v2_animation_adapter.hpp"

#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/json/parse.hpp>

#include "animation_template_reader_internal.hpp"
#include "chart_limits_internal.hpp"
#include "chart_project_path_internal.hpp"
#include "chart_v4_animation_reader_internal.hpp"
#include "chart_v4_common_reader_internal.hpp"
#include "diagnostic_limit.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace cuexis::chart {
namespace {

[[nodiscard]] auto consume(std::size_t& used, std::size_t count, std::size_t limit) -> bool {
    if (used > limit || count > limit - used) {
        return false;
    }
    used += count;
    return true;
}

void importError(core::Diagnostics& diagnostics, const AnimationTemplateImport& import,
                 std::string code, std::string message, std::string path) {
    diagnostics.add(core::Diagnostic{core::DiagnosticSeverity::Error, std::move(code),
                                     std::move(message), std::move(path)}
                        .withContext("source", import.source)
                        .withContext("import_id", import.id));
}

[[nodiscard]] auto readModuleShape(const json::Reader& root, const AnimationTemplateImport& import,
                                   const ChartLimits& limits, core::Diagnostics& diagnostics)
    -> bool {
    using namespace std::string_view_literals;
    constexpr std::array fields{
        "format"sv,     "version"sv,    "moduleId"sv,           "moduleKind"sv,
        "metadata"sv,   "parameters"sv, "prototypes"sv,         "patterns"sv,
        "animations"sv, "exports"sv,    "requiredExtensions"sv, "extensions"sv};
    root.rejectUnknownFields(fields);
    const auto format = root.requiredField("format");
    const auto version = root.requiredField("version");
    if (!format || format->readString() != "cuexis.animation-template") {
        detail::addV4Error(diagnostics, "cxt.format.unsupported", "Expected CXT format",
                           "$/format");
        return false;
    }
    if (!version || version->readInt64() != 2) {
        detail::addV4Error(diagnostics, "cxt.version.unsupported", "Expected CXT version 2",
                           "$/version");
        return false;
    }
    const auto kind = root.requiredField("moduleKind");
    if (!kind || kind->readString() != "animation") {
        detail::addV4Error(diagnostics, "cxt.v2.module_kind_unsupported",
                           "Animation import requires an animation module", "$/moduleKind");
        return false;
    }
    if (const auto idReader = root.requiredField("moduleId")) {
        const auto id = detail::readPortableStableId(*idReader, limits, diagnostics, "Module ID");
        if (id && *id != import.id) {
            detail::addV4Error(diagnostics, "cxt.template.id_mismatch",
                               "CXT module ID does not match the Chart import", "$/moduleId");
        }
    }
    if (const auto metadata = root.requiredField("metadata")) {
        static_cast<void>(metadata->readObject());
    }
    for (const auto field : {"parameters"sv, "prototypes"sv, "patterns"sv}) {
        if (const auto reader = root.requiredField(field)) {
            if (const auto* values = reader->readArray(); values && !values->empty()) {
                detail::addV4Error(diagnostics, "cxt.v2.module_shape_invalid",
                                   "Animation modules require an empty array here",
                                   std::string{reader->fieldPath()});
            }
        }
    }
    if (const auto required = root.requiredField("requiredExtensions")) {
        if (const auto* values = required->readArray(); values && !values->empty()) {
            detail::addV4Error(diagnostics, "cxt.v2.extension_unsupported",
                               "CXT2 required extensions are unsupported", "$/requiredExtensions");
        }
    }
    if (const auto extensions = root.requiredField("extensions")) {
        if (const auto* values = extensions->readObject(); values && !values->empty()) {
            detail::addV4Error(diagnostics, "cxt.v2.extension_unsupported",
                               "CXT2 extension data is unsupported", "$/extensions");
        }
    }
    return !diagnostics.hasErrors();
}

[[nodiscard]] auto readExport(const json::Reader& root, const ChartLimits& limits,
                              core::Diagnostics& diagnostics) -> std::optional<std::string> {
    using namespace std::string_view_literals;
    constexpr std::array fields{"kind"sv, "id"sv};
    if (const auto exports = root.requiredField("exports")) {
        const auto* values = exports->readArray();
        if (values && values->size() == 1) {
            if (const auto item = exports->element(0); item && item->readObject()) {
                item->rejectUnknownFields(fields);
                const auto kind = item->requiredField("kind");
                const auto idReader = item->requiredField("id");
                if (kind && kind->readString() == "animation" && idReader) {
                    auto id =
                        detail::readPortableStableId(*idReader, limits, diagnostics, "Export ID");
                    if (id) {
                        return id;
                    }
                }
            }
        }
    }
    detail::addV4Error(diagnostics, "cxt.v2.exports_invalid",
                       "Expected exactly one animation export with a valid ID", "$/exports");
    return std::nullopt;
}

void readDefinitions(const json::Reader& root, const AnimationTemplateImport& import,
                     std::string_view exportId, OpaqueJson canonicalSource,
                     const ChartLimits& limits, detail::AnimationSourceBudget& budget,
                     core::Diagnostics& diagnostics, ChartV5AnimationImports& output) {
    using namespace std::string_view_literals;
    constexpr std::array fields{"id"sv, "application"sv, "clip"sv};
    const auto definitions = root.requiredField("animations");
    const auto* items = definitions ? definitions->readArray() : nullptr;
    if (!items) {
        return;
    }
    if (!budget.consumeClips(items->size(), limits)) {
        detail::addV4Error(diagnostics, "chart.animation.generated_limit",
                           "Cumulative animation clip count exceeds the configured limit",
                           "$/animations");
        return;
    }
    std::set<std::string, std::less<>> ids;
    std::optional<AnimationTemplateDocument> exported;
    for (std::size_t index = 0; index < items->size() && !diagnostics.limitReached(); ++index) {
        const auto item = definitions->element(index);
        if (!item || !item->readObject()) {
            continue;
        }
        item->rejectUnknownFields(fields);
        const auto idReader = item->requiredField("id");
        const auto applicationReader = item->requiredField("application");
        const auto clipReader = item->requiredField("clip");
        if (!idReader || !applicationReader || !clipReader) {
            continue;
        }
        const auto id =
            detail::readPortableStableId(*idReader, limits, diagnostics, "Animation ID");
        if (!id) {
            continue;
        }
        const bool uniqueId = ids.emplace(*id).second;
        if (!uniqueId) {
            detail::addV4Error(diagnostics, "cxt.v2.id_duplicate", "Animation ID is duplicated",
                               std::string{idReader->fieldPath()});
        }
        if (!budget.preflightClip(*clipReader, limits)) {
            detail::addV4Error(diagnostics, "chart.animation.generated_limit",
                               "Animation track or segment count exceeds the configured limit",
                               std::string{clipReader->fieldPath()});
            return;
        }
        if (clipReader->value().find("id")) {
            detail::addV4Error(diagnostics, "chart.animation.clip_invalid",
                               "CXT2 animation clips do not declare their own ID",
                               std::string{clipReader->fieldPath()} + "/id");
            continue;
        }
        const auto application = detail::readTemplateApplication(*applicationReader, diagnostics);
        auto clip = detail::readAnimationClip(*clipReader, limits, diagnostics, false, import.id,
                                              detail::AnimationAuthorSyntax::v5);
        if (!application || !clip) {
            continue;
        }
        detail::validateTemplateApplicationClip(*application, *clip, diagnostics);
        for (const auto& track : clip->stepTracks) {
            for (const auto& step : track.steps) {
                if (const auto* idValue = std::get_if<AssetId>(&step.value)) {
                    output.materials.push_back(
                        {*idValue, import.source, step.fieldPath + "/value"});
                }
            }
        }
        if (uniqueId && *id == exportId) {
            exported = AnimationTemplateDocument{import.id,
                                                 std::nullopt,
                                                 *application,
                                                 std::move(*clip),
                                                 {},
                                                 {},
                                                 std::move(canonicalSource)};
        }
    }
    if (!ids.contains(exportId)) {
        detail::addV4Error(diagnostics, "cxt.v2.exports_invalid",
                           "Animation export ID is undefined", "$/exports/0/id");
    }
    if (exported && !diagnostics.hasErrors()) {
        output.templates.push_back(
            ChartV5AnimationImportDocument{import.id, import.source, std::move(*exported)});
    }
}

void readModule(const ProjectDocument& document, const AnimationTemplateImport& import,
                const ChartLimits& limits, detail::AnimationSourceBudget& budget,
                core::Diagnostics& diagnostics, ChartV5AnimationImports& output) {
    const auto byteLimit = std::min(limits.maxInputBytes, limits.maxAnimationTemplateBytes);
    if (document.utf8Text.size() > byteLimit) {
        importError(diagnostics, import, "cxt.budget.exceeded",
                    "Animation template exceeds the byte limit", import.fieldPath + "/source");
        return;
    }
    auto parsed =
        json::parse(document.utf8Text,
                    json::ParseLimits{byteLimit, limits.maxNestingDepth, limits.maxStringBytes});
    if (!parsed) {
        const auto& error = parsed.error();
        auto diagnostic =
            core::Diagnostic{core::DiagnosticSeverity::Error, std::string{error.code()},
                             std::string{error.message()}, "$"};
        for (const auto& item : error.context()) {
            diagnostic.withContext(item.key, item.value);
        }
        diagnostics.add(std::move(diagnostic)
                            .withContext("source", import.source)
                            .withContext("import_id", import.id));
        return;
    }
    auto local = detail::makeDiagnostics(limits);
    const json::Reader root{*parsed, local};
    if (root.readObject() && readModuleShape(root, import, limits, local)) {
        if (const auto exportId = readExport(root, limits, local)) {
            auto canonical = json::serialize(*parsed);
            if (!canonical) {
                detail::addV4Error(local, "cxt.v2.parse_error", "CXT module serialization failed",
                                   "$");
            } else {
                readDefinitions(root, import, *exportId, OpaqueJson{std::move(*canonical)}, limits,
                                budget, local, output);
            }
        }
    }
    for (auto item : local.items()) {
        diagnostics.add(std::move(item)
                            .withContext("source", import.source)
                            .withContext("import_id", import.id));
    }
}

} // namespace

namespace detail {

auto AnimationSourceBudget::consumeClips(std::size_t count, const ChartLimits& limits) -> bool {
    return consume(clips, count, limits.maxAnimationClips);
}

auto AnimationSourceBudget::consumeTypedClip(const AnimationClip& clip, const ChartLimits& limits)
    -> bool {
    const auto consumeTracks = [&](const auto& values, auto elementCount) {
        return consume(tracks, values.size(), limits.maxAnimationTracks) &&
               std::ranges::all_of(values, [&](const auto& track) {
                   return consume(segmentsAndSteps, elementCount(track),
                                  limits.maxAnimationSegmentsAndSteps);
               });
    };
    return consumeTracks(clip.tracks, [](const auto& track) { return track.segments.size(); }) &&
           consumeTracks(clip.stepTracks, [](const auto& track) { return track.steps.size(); });
}

auto AnimationSourceBudget::preflightClip(const json::Reader& clip, const ChartLimits& limits)
    -> bool {
    const auto* curves = clip.value().find("tracks");
    const auto* steps = clip.value().find("stepTracks");
    const auto* curveTracks = curves ? curves->array() : nullptr;
    const auto* stepTracks = steps ? steps->array() : nullptr;
    const auto curveCount = curveTracks ? curveTracks->size() : 0;
    const auto stepCount = stepTracks ? stepTracks->size() : 0;
    if (curveCount > limits.maxAnimationTracksPerClip ||
        stepCount > limits.maxAnimationTracksPerClip - curveCount) {
        return false;
    }
    const auto consumeTracks = [&](const json::Value::Array* values, std::string_view key) {
        return !values ||
               (consume(tracks, values->size(), limits.maxAnimationTracks) &&
                std::ranges::all_of(*values, [&](const json::Value& track) {
                    const auto* elements = track.find(key);
                    const auto* array = elements ? elements->array() : nullptr;
                    return !array || (array->size() <= limits.maxAnimationSegmentsOrStepsPerTrack &&
                                      consume(segmentsAndSteps, array->size(),
                                              limits.maxAnimationSegmentsAndSteps));
                }));
    };
    return consumeTracks(curveTracks, "segments") && consumeTracks(stepTracks, "steps");
}

} // namespace detail

auto resolveChartV5AnimationImports(const ChartV5SourceDocument& source,
                                    std::span<const ProjectDocument> documents,
                                    const ChartLimits& requested) -> ChartV5AnimationImportResult {
    const ChartLimits limits = limits_detail::effectiveLimits(requested);
    auto diagnostics = detail::makeDiagnostics(limits);
    const auto reject = [&] {
        return ChartV5AnimationImportResult{std::nullopt, std::move(diagnostics)};
    };
    if (detail::rejectInvalidDiagnosticLimit(diagnostics, limits)) {
        return reject();
    }
    const auto importLimit = std::min(limits.maxAnimationImports, limits.maxCxtV2Modules);
    if (source.animationTemplateImports.size() > importLimit) {
        detail::addV4Error(diagnostics, "cxt.budget.exceeded", "Too many animation imports",
                           "$/animationTemplateImports");
        return reject();
    }
    detail::AnimationSourceBudget budget;
    if (!budget.consumeClips(source.animationClips.size(), limits) ||
        !std::ranges::all_of(source.animationClips, [&](const auto& clip) {
            return budget.consumeTypedClip(clip, limits);
        })) {
        detail::addV4Error(diagnostics, "chart.animation.generated_limit",
                           "Local clip counts exceed the configured limit", "$/animationClips");
        return reject();
    }
    std::map<std::string_view, const ProjectDocument*, std::less<>> byPath;
    std::set<std::string, std::less<>> documentPaths;
    for (const auto& document : documents) {
        if (!detail::isPortableProjectPath(document.path)) {
            detail::addV4Error(diagnostics, "cxt.template.invalid", "Project path is not portable",
                               "$/projectDocuments");
            continue;
        }
        if (!documentPaths.emplace(detail::portableProjectPathCaseKey(document.path)).second) {
            detail::addV4Error(diagnostics, "cxt.import.duplicate", "Project path is duplicated",
                               "$/projectDocuments");
            continue;
        }
        byPath.emplace(document.path, &document);
    }
    ChartV5AnimationImports output;
    for (const auto& import : source.animationTemplateImports) {
        if (diagnostics.limitReached()) {
            break;
        }
        const auto match = byPath.find(import.source);
        if (match == byPath.end()) {
            importError(diagnostics, import, "cxt.import.missing",
                        "Animation import is unavailable", import.fieldPath + "/source");
            continue;
        }
        readModule(*match->second, import, limits, budget, diagnostics, output);
    }
    diagnostics.sortDeterministically();
    if (diagnostics.hasErrors()) {
        return reject();
    }
    return ChartV5AnimationImportResult{std::move(output), std::move(diagnostics)};
}

} // namespace cuexis::chart
