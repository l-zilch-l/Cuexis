#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/chart/chart_v5_document.hpp>

#include "canonical_chart_event_reader_internal.hpp"
#include "chart_limits_internal.hpp"
#include "chart_parameter_resolver_internal.hpp"
#include "chart_v4_resolver_units_internal.hpp"
#include "chart_v5_core_reader_internal.hpp"

namespace cuexis::chart {

auto compileChartV5Source(std::string_view text, std::span<const ProjectDocument> documents,
                          const ChartLimits& requested) -> ChartV5CompileResult {
    const ChartLimits limits = limits_detail::effectiveLimits(requested);
    auto loaded = ChartV5Loader::load(text, limits);
    auto& diagnostics = loaded.diagnostics;
    const auto reject = [&] {
        diagnostics.sortDeterministically();
        return ChartV5CompileResult{std::nullopt, std::move(diagnostics)};
    };
    if (!loaded.hasValue()) {
        return reject();
    }
    auto& source = *loaded.document;
    validateEventBehaviorSources(source.behaviors, limits, diagnostics);
    if (diagnostics.hasErrors()) {
        return reject();
    }
    auto imported = resolveChartV5AnimationImports(source, documents, limits);
    diagnostics.append(std::move(imported.diagnostics));
    if (!imported.imports || diagnostics.hasErrors()) {
        return reject();
    }
    auto parameters =
        detail::resolveChartParameters(source.parameters, {}, {}, limits, diagnostics);
    if (!parameters) {
        return reject();
    }
    ProgramImports imports;
    for (std::size_t i = 0; i < imported.imports->templates.size(); ++i) {
        const auto& item = imported.imports->templates[i];
        imports.emplace(
            item.importId,
            ProgramTemplate{item.animation, source.animationTemplateImports.at(i).fieldPath});
    }
    std::map<std::string, AnimatorComponent, std::less<>> animators;
    for (auto& item : source.effectiveAnimators) {
        animators.emplace(item.ownerId, std::move(item.component));
    }
    source.effectiveAnimators.clear();
    auto program = buildProgram(source.animationClips, animators, imports, parameters->byId, limits,
                                diagnostics);
    validateProgram(program.program, source.objects, program.paths, imports, limits, diagnostics);
    if (diagnostics.hasErrors()) {
        return reject();
    }
    auto generated = resolveCoreScene(source, documents, limits, diagnostics);
    if (diagnostics.hasErrors()) {
        return reject();
    }
    return {ChartV5CompiledSource{std::move(source), std::move(generated),
                                  std::move(program.program),
                                  std::move(imported.imports->materials)},
            std::move(diagnostics)};
}

} // namespace cuexis::chart
