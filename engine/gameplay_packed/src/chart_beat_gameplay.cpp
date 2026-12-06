#include <cuexis/gameplay_packed/chart_beat_gameplay.hpp>

#include <cuexis/chart/chart_v5_timing.hpp>
#include <cuexis/chart/timing_source_adapter.hpp>

#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace cuexis::gameplay_packed {
namespace {

namespace j = cuexis::judgement;

[[nodiscard]] auto phaseKind(chart::BeatPhaseKind source) -> j::PhaseKind {
    switch (source) {
    case chart::BeatPhaseKind::tap:
        return j::PhaseKind::tap;
    case chart::BeatPhaseKind::head:
        return j::PhaseKind::head;
    case chart::BeatPhaseKind::body:
        return j::PhaseKind::body;
    case chart::BeatPhaseKind::tail:
        return j::PhaseKind::tail;
    }
    // The validated Chart DTO has exactly the four phase kinds. Preserve an invalid enum value
    // for the compiler's relation checks if a typed caller constructs one outside the loader.
    return static_cast<j::PhaseKind>(source);
}

[[nodiscard]] auto phase(const chart::BeatPhaseSource& source) -> j::PhaseDeclaration {
    return {phaseKind(source.kind), source.declarationOrdinal};
}

[[nodiscard]] auto comboAction(chart::ScoreComboAction source) -> j::ComboAction {
    switch (source) {
    case chart::ScoreComboAction::keep:
        return j::ComboAction::keep;
    case chart::ScoreComboAction::increment:
        return j::ComboAction::increment;
    case chart::ScoreComboAction::reset:
        return j::ComboAction::reset;
    }
    return static_cast<j::ComboAction>(source);
}

[[nodiscard]] auto invalidRelation(std::string reason, std::string path, const char* message) {
    return core::unexpected(core::Error{"judgement.execution.relation_invalid", message}
                                .withContext("category", "invalid_relation")
                                .withContext("reason", std::move(reason))
                                .withContext("fieldPath", std::move(path)));
}

[[nodiscard]] auto addAnchor(const chart::BeatSource& source,
                             std::vector<timing::RationalBeat>& anchors)
    -> core::Result<timing::RationalBeat> {
    auto beat = timing::RationalBeat::create(source.numerator, source.denominator);
    if (beat) {
        anchors.push_back(*beat);
    }
    return beat;
}

[[nodiscard]] auto gradeSelections(std::span<const chart::GradeSelectionSource> source)
    -> std::vector<j::BeatGradeSelection> {
    std::vector<j::BeatGradeSelection> result;
    result.reserve(source.size());
    for (const auto& selection : source) {
        result.push_back({phaseKind(selection.phase), selection.gradeTable});
    }
    return result;
}

[[nodiscard]] auto projectRequirement(const chart::BeatRequirementSource& source,
                                      const j::RequirementIdentity& identity,
                                      std::uint32_t entityOrdinal,
                                      std::vector<timing::RationalBeat>& anchors)
    -> core::Result<j::BeatRequirementSource> {
    j::BeatRequirementSource result{};
    result.identity = identity;
    result.entityOrdinal = entityOrdinal;
    auto end = addAnchor(source.timing.endBeat, anchors);
    if (!end) {
        return core::unexpected(std::move(end.error()));
    }
    result.beats.end = *end;
    if (source.timing.body) {
        auto start = addAnchor(source.timing.body->startBeat, anchors);
        if (!start) {
            return core::unexpected(std::move(start.error()));
        }
        auto bodyEnd = addAnchor(source.timing.body->endBeat, anchors);
        if (!bodyEnd) {
            return core::unexpected(std::move(bodyEnd.error()));
        }
        result.beats.body = std::pair{*start, *bodyEnd};
    }
    result.beats.phaseTargets.reserve(source.timing.phaseTargets.size());
    for (const auto& target : source.timing.phaseTargets) {
        auto targetBeat = addAnchor(target.beat, anchors);
        if (!targetBeat) {
            return core::unexpected(std::move(targetBeat.error()));
        }
        result.beats.phaseTargets.emplace_back(phaseKind(target.phase), *targetBeat);
    }
    result.successWindows.reserve(source.timing.successWindows.size());
    for (const auto& window : source.timing.successWindows) {
        result.successWindows.push_back({phase(window.phase), window.startMs, window.endMs});
    }
    result.noteType = source.noteType;
    result.gradeTables = gradeSelections(source.gradeTables);
    result.scoring.reserve(source.scoring.size());
    for (const auto& selection : source.scoring) {
        result.scoring.push_back({phaseKind(selection.phase), selection.unit});
    }
    return result;
}

[[nodiscard]] auto matchesIdentity(const chart::RequirementIdentitySource& source,
                                   const j::RequirementRecord& resolved) -> bool {
    const auto& id = resolved.identity;
    return std::tie(source.chartEntryId, source.invocationId, source.moduleId, source.exportId,
                    source.requirementLocalId, source.stableIdSourceDocumentId,
                    source.stableIdDeclarationOrdinal) ==
           std::tie(id.chartEntryId, id.invocationId, id.moduleId, id.exportId,
                    id.requirementLocalId, resolved.stableId.sourceDocumentId,
                    resolved.stableId.declarationOrdinal);
}

[[nodiscard]] auto projectMode(const chart::ScoreModeSource& source) -> j::ScoreMode {
    j::ScoreMode mode{source.id,
                      source.total,
                      source.mj,
                      source.mc,
                      source.resetOnExhausted ? j::ComboAction::reset : j::ComboAction::keep,
                      {},
                      {}};
    mode.comboRewards.reserve(source.comboRewards.size());
    for (const auto& segment : source.comboRewards) {
        mode.comboRewards.push_back({segment.from, segment.rewardAtFrom, segment.slope});
    }
    mode.rules.reserve(source.rules.size());
    for (const auto& rule : source.rules) {
        mode.rules.push_back({phaseKind(rule.phase), rule.hit ? j::Outcome::hit : j::Outcome::miss,
                              rule.grade, rule.qualifies, rule.judgePoints,
                              comboAction(rule.combo)});
    }
    return mode;
}

} // namespace

auto compileChartBeatGameplay(const chart::ChartTimingSource& timing,
                              const chart::GameplayAuthorSource& author,
                              ResolvedChartBeatGameplay graph,
                              const j::GameplayCompileContext& context)
    -> core::Result<ChartBeatGameplayProduct> {
    if (author.requirements.size() != graph.placements.size()) {
        return invalidRelation("invalid_relation", "/gameplay/requirements",
                               "every typed requirement needs one resolved placement");
    }
    if (!author.common.scoreMode) {
        return invalidRelation("invalid_score_mode", "/gameplay/common/scoreMode",
                               "typed beat-us gameplay needs a score mode");
    }
    std::vector<timing::RationalBeat> anchors(graph.additionalAnchors.begin(),
                                              graph.additionalAnchors.end());
    std::vector<j::BeatRequirementSource> requirements;
    requirements.reserve(author.requirements.size());
    std::set<std::pair<std::size_t, std::size_t>> placements;
    for (std::size_t index = 0; index < author.requirements.size(); ++index) {
        const auto& row = author.requirements[index];
        const auto& slot = graph.placements[index];
        const auto path = "/gameplay/requirements/" + std::to_string(index);
        if (row.identity.chartEntryId != author.common.chartEntryId) {
            return invalidRelation("dangling_reference", path + "/identity/chartEntryId",
                                   "the requirement must name the authored chart entry");
        }
        if (slot.sourceIndex >= graph.sources.size() ||
            slot.requirementIndex >= graph.sources[slot.sourceIndex].document.requirements.size()) {
            return invalidRelation("dangling_reference", path + "/identity",
                                   "the resolved requirement placement does not exist");
        }
        auto& resolved =
            graph.sources[slot.sourceIndex].document.requirements[slot.requirementIndex];
        if (!matchesIdentity(row.identity, resolved) ||
            !placements.emplace(slot.sourceIndex, slot.requirementIndex).second) {
            return invalidRelation("binding_conflict", path + "/identity",
                                   "the resolved requirement identity does not match uniquely");
        }
        resolved.phases.clear();
        resolved.phases.reserve(row.phases.size());
        for (const auto& declaration : row.phases) {
            resolved.phases.push_back(phase(declaration));
        }
        auto requirement = projectRequirement(row, resolved.identity, slot.entityOrdinal, anchors);
        if (!requirement) {
            return core::unexpected(std::move(requirement.error()));
        }
        requirements.push_back(std::move(*requirement));
    }

    std::vector<j::BeatGradeTable> gradeTables;
    gradeTables.reserve(author.common.gradeTables.size());
    for (const auto& table : author.common.gradeTables) {
        j::BeatGradeTable projected{table.id, table.exactStartMs, table.exactEndMs, {}};
        projected.intervals.reserve(table.intervals.size());
        for (const auto& interval : table.intervals) {
            projected.intervals.push_back({interval.grade, interval.startMs, interval.endMs});
        }
        gradeTables.push_back(std::move(projected));
    }
    std::vector<j::BeatNoteType> noteTypes;
    noteTypes.reserve(author.common.noteTypes.size());
    for (const auto& noteType : author.common.noteTypes) {
        noteTypes.push_back({noteType.id, gradeSelections(noteType.gradeTables)});
    }
    const auto mode = projectMode(*author.common.scoreMode);
    const auto chartTiming = chart::makeChartTiming(timing);
    if (!chartTiming) {
        return core::unexpected(chartTiming.error());
    }
    auto timingSource = chart::makeTimingSource(*chartTiming);
    if (!timingSource) {
        return core::unexpected(std::move(timingSource.error()));
    }
    auto compiledTiming = chart::compileChartTiming(*chartTiming, anchors);
    if (!compiledTiming) {
        return core::unexpected(std::move(compiledTiming.error()));
    }
    const j::BeatGameplaySourceView view{timingSource->view(),
                                         graph.sources,
                                         graph.patternDefinitions,
                                         graph.measureDefinitions,
                                         requirements,
                                         graph.entityCount,
                                         gradeTables,
                                         noteTypes,
                                         mode,
                                         graph.latePolicy,
                                         graph.declaredCapabilities,
                                         graph.declaredFeatures,
                                         graph.closureContributions,
                                         "gameplay.execution.beat-us.v1",
                                         "gameplay.normalization.beat-us.v1",
                                         "coordinator.policy.greedy_v1"};
    auto gameplay = j::compileBeatGameplay(view, compiledTiming->map, context);
    if (!gameplay) {
        return core::unexpected(std::move(gameplay.error()));
    }
    return ChartBeatGameplayProduct{std::move(*compiledTiming), std::move(*gameplay)};
}

auto compileChartBeatGameplay(const chart::ChartV5SourceDocument& document,
                              ResolvedChartBeatGameplay graph,
                              const j::GameplayCompileContext& context)
    -> core::Result<ChartBeatGameplayProduct> {
    std::vector<timing::RationalBeat> anchors(graph.additionalAnchors.begin(),
                                              graph.additionalAnchors.end());
    for (const auto& behavior : document.behaviors) {
        for (const auto& step : behavior.stepEvents) {
            auto beat =
                timing::RationalBeat::create(step.beat.numerator(), step.beat.denominator());
            if (!beat)
                return core::unexpected(std::move(beat.error()));
            anchors.push_back(*beat);
        }
    }
    graph.additionalAnchors = anchors;
    auto result =
        compileChartBeatGameplay(document.timing, document.gameplay, std::move(graph), context);
    if (!result)
        return core::unexpected(std::move(result.error()));
    for (const auto& behavior : document.behaviors) {
        auto tracks = chart::compileChartStepTracks(behavior.stepEvents, result->timing);
        if (!tracks)
            return core::unexpected(std::move(tracks.error()));
        result->stepBehaviors.push_back(chart::RuntimeBehavior{chart::BehaviorId{behavior.id},
                                                               "behavior.event",
                                                               behavior.version,
                                                               {},
                                                               {},
                                                               std::move(*tracks)});
    }
    return result;
}

} // namespace cuexis::gameplay_packed
