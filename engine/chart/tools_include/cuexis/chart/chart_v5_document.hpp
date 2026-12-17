#pragma once

//  Chart v5 candidate source document.
//
//  Build-only typed view of the explicit v5 author path. The v4 loader, the canonical
//  Chart reader and every existing Playback/Player entry keep their current acceptance
//  sets; nothing selects this header or `ChartV5Loader` implicitly.
//
//  Local Clip v2, Behavior Event v2 and Animator values are typed here. CXT documents
//  are resolved separately against the caller's project snapshot.

#include <cuexis/chart/animation_program_input.hpp>
#include <cuexis/chart/animation_template_document.hpp>
#include <cuexis/chart/cxt_v2_loader.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/chart/rational_beat.hpp>
#include <cuexis/core/diagnostic.hpp>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace cuexis::json::gameplay {
struct AuthorSource;
}
namespace cuexis::chart {

struct ProjectDocument;

//  The four Author phase kinds, in the order the contract lists them.
enum class BeatPhaseKind : std::uint8_t { tap, head, body, tail };

//  A declared phase instance: the kind plus the author declaration ordinal. The pair is
//  kept together so a success window never loses the ordinal it was declared with.
struct BeatPhaseSource final {
    BeatPhaseKind kind{BeatPhaseKind::tap};
    std::uint32_t declarationOrdinal{};
    [[nodiscard]] auto operator==(const BeatPhaseSource&) const -> bool = default;
};

//  A source Beat. The author may leave it unreduced; reduction belongs to the compiler.
struct BeatSource final {
    std::int64_t numerator{};
    std::int64_t denominator{1};
};

//  `successWindows[]`: endpoints are relative milliseconds around the phase target.
struct BeatWindowSource final {
    BeatPhaseSource phase;
    double startMs{};
    double endMs{};
    std::string fieldPath;
};

//  `phaseTargets[]`: the phase kind only, as the contract keeps this array kind-keyed.
struct BeatPhaseTargetSource final {
    BeatPhaseKind phase{BeatPhaseKind::tap};
    BeatSource beat;
    std::string fieldPath;
};

struct BeatIntervalSource final {
    BeatSource startBeat;
    BeatSource endBeat;
};

//  The v3 Timing delta. Stop declarations stay in the Chart-level `timing.stops`, the
//  only timing authority on both old and v3 paths.
struct BeatTimingSource final {
    BeatSource endBeat;
    std::vector<BeatPhaseTargetSource> phaseTargets;
    std::vector<BeatWindowSource> successWindows;
    std::optional<BeatIntervalSource> body;
    std::string fieldPath;
};

struct GradeIntervalSource final {
    std::string grade;
    double startMs{};
    double endMs{};
};

//  One grade band table. Intervals are stored in contract order (ascending start), and
//  the exact band keeps its author endpoints independently of the interval geometry.
struct GradeTableSource final {
    std::string id;
    double exactStartMs{};
    double exactEndMs{};
    std::vector<GradeIntervalSource> intervals;
    std::string fieldPath;
};

//  `{phase, gradeTable}`; one selection per phase inside one owner.
struct GradeSelectionSource final {
    BeatPhaseKind phase{BeatPhaseKind::tap};
    std::string gradeTable;
    std::string fieldPath;
};

//  `{phase, unit}` or `{phase, disabled:true}`. A missing unit means disabled.
struct ScoreSelectionSource final {
    BeatPhaseKind phase{BeatPhaseKind::tap};
    std::optional<std::string> unit;
    std::string fieldPath;
};

struct NoteTypeSource final {
    std::string id;
    std::vector<GradeSelectionSource> gradeTables;
    std::string fieldPath;
};

struct ComboRewardSegmentSource final {
    std::uint32_t from{};
    std::uint64_t rewardAtFrom{};
    std::uint32_t slope{};
};

enum class ScoreComboAction : std::uint8_t { keep, increment, reset };

struct ScoreRuleRowSource final {
    BeatPhaseKind phase{BeatPhaseKind::tap};
    bool hit{};
    std::optional<std::string> grade;
    bool qualifies{};
    std::uint64_t judgePoints{};
    ScoreComboAction combo{ScoreComboAction::keep};
    std::string fieldPath;
};

//  A cross-chart scoring mode. The reward table and every rule key are kept in contract
//  order; validation rejects duplicate keys before any sorting can hide them.
struct ScoreModeSource final {
    std::string id;
    std::uint32_t total{};
    std::uint32_t mj{};
    std::uint32_t mc{};
    bool resetOnExhausted{};
    std::vector<ComboRewardSegmentSource> comboRewards;
    std::vector<ScoreRuleRowSource> rules;
    std::string fieldPath;
};

//  One step of a binding's source identity (canonical u64 decimal string at the source edge).
struct BindingEmissionStepSource final {
    std::string nodeId;
    std::uint64_t repeatIndex{};
    std::string fieldPath;
};

struct RequirementIdentitySource final {
    std::string chartEntryId, invocationId, moduleId, exportId, requirementLocalId;
    std::vector<BindingEmissionStepSource> emissionPath;
    std::string stableIdSourceDocumentId;
    std::uint32_t stableIdDeclarationOrdinal{};
};

struct BeatMeasureComponentSource final {
    BeatPhaseKind phase{BeatPhaseKind::tap};
    std::string categoryToken;
};

//  One v3 Requirement source row. The retained v4-shaped fields are validated by the
//  candidate schema; the typed value carries the fields the timing/gameplay compiler
//  consumes plus every selection declaration.
struct BeatRequirementSource final {
    RequirementIdentitySource identity;
    std::vector<BeatPhaseSource> phases;
    std::vector<BeatMeasureComponentSource> measureComponents;
    BeatTimingSource timing;
    std::optional<std::string> noteType;
    std::vector<GradeSelectionSource> gradeTables;
    std::vector<ScoreSelectionSource> scoring;
    std::vector<std::string> factBindingRefs;
    std::string fieldPath;
};

//  The Chart-level `timing` block. The v4 shape is unchanged; the v3 path still reads
//  the one timing authority here. `stops[]` accepts only `beat` and a finite positive
//  `durationMs`; an `endBeat` member is not part of the shape.
struct ChartTempoEventSource final {
    RationalBeat startBeat{RationalBeat::zero()};
    RationalBeat durationBeats{RationalBeat::zero()};
    double startBpm{}, endBpm{}, startSlope{}, endSlope{};
};

struct ChartStopSource final {
    RationalBeat beat{RationalBeat::zero()};
    double durationMs{};
};

struct ChartTimingSource final {
    double offsetMs{};
    double defaultBpm{};
    std::vector<ChartTempoEventSource> tempoEvents;
    std::vector<ChartStopSource> stops;
};

struct BindingSourceIdentitySource final {
    std::string chartEntryId, invocationId, moduleId, exportId, requirementLocalId;
    std::vector<BindingEmissionStepSource> emissionPath;
    std::string fieldPath;
};

enum class BindingOutcomeKind : std::uint8_t { hit, miss };
enum class BindingTimingClass : std::uint8_t { any, early, exact, late };
enum class BindingAggregationKind : std::uint8_t { any, all, groupCommit };

//  One `gameplay.common.presentationBindings[]` row. This is a Chart build-only DTO: Playback's
//  GameplayFactBinding type stays out of the Chart headers. The values are the exact JSON shape
//  of the source contract, including canonical u64 decimal strings for repeatIndex.
struct PresentationBindingSource final {
    std::string bindingId;
    BindingSourceIdentitySource source;
    BeatPhaseKind phase{BeatPhaseKind::tap};
    BindingOutcomeKind outcome{BindingOutcomeKind::hit};
    BindingTimingClass timing{BindingTimingClass::any};
    std::string target;
    bool visible{};
    std::int64_t start{};
    std::optional<std::int64_t> end;
    BindingAggregationKind aggregation{BindingAggregationKind::any};
    std::vector<std::string> groupMembers;
    std::string fieldPath;
};

struct GameplayCommonSource final {
    std::string chartEntryId;
    std::vector<GradeTableSource> gradeTables;
    std::vector<NoteTypeSource> noteTypes;
    std::optional<ScoreModeSource> scoreMode;
    std::vector<PresentationBindingSource> presentationBindings;
    std::vector<std::string> factBindings;
};

struct GameplayAuthorSource final {
    std::string sourceDocumentId;
    GameplayCommonSource common;
    std::vector<BeatRequirementSource> requirements;
    std::shared_ptr<const json::gameplay::AuthorSource> graphFields;
};

//  Author framing: the exact author pair and whether `verticalScale` was written.
struct ChartFramingSource final {
    std::uint32_t width{};
    std::uint32_t height{};
    std::optional<double> verticalScale;
};

//  Prepared framing: the GCD-reduced pair and the default-filled scale. The source keeps
//  the author pair; this projection is what the later prepared/commit step consumes.
struct NormalizedFramingSource final {
    std::uint32_t width{};
    std::uint32_t height{};
    double verticalScale{1.0};
};

// Effective object component. Its byte remains exact for CanonicalRenderable::alpha.
struct ChartV5StaticRenderable final {
    std::string ownerId;
    std::uint8_t alpha{255};
    std::string fieldPath;
};

struct ChartCoreInstance final {
    CxtV2Invocation invocation;
    std::string exportKind;
};
struct ChartCoreGameplay final {
    std::string moduleId;
    GameplayAuthorSource gameplay;
};
struct ChartV5SourceDocument final {
    std::vector<AnimationTemplateImport> coreImports;
    std::vector<ChartCoreInstance> coreInstances;
    std::vector<ChartCoreGameplay> coreGameplay;
    std::string chartId;
    ChartTimingSource timing;
    GameplayAuthorSource gameplay;
    std::vector<ChartFramingSource> framings;
    std::vector<NormalizedFramingSource> normalizedFramings;
    std::vector<ChartV5StaticRenderable> staticRenderables;
    CameraData camera;
    std::optional<ChartAudioData> audio;
    std::vector<ChartObject> objects;
    std::vector<AnimatorSource> effectiveAnimators;
    std::vector<std::string> capabilityRequirements;
    std::vector<AnimationTemplateImport> animationTemplateImports;
    std::vector<AnimationClip> animationClips;
    std::vector<ChartBehavior> behaviors;
    std::vector<ChartParameterDeclaration> parameters;
    std::vector<AnimatorSource> animators;
    OpaqueJson canonicalSource;
};

struct ChartV5SourceResult final {
    std::optional<ChartV5SourceDocument> document;
    core::Diagnostics diagnostics;

    [[nodiscard]] auto hasValue() const noexcept -> bool {
        return document.has_value() && !diagnostics.hasErrors();
    }
};

// All material references, including those in definitions that are never exported or bound.
// The Source compiler checks these against its owning asset snapshot before publication.
struct ChartV5ImportedMaterial final {
    AssetId id;
    std::string source;
    std::string fieldPath;
};

struct ChartV5AnimationImportDocument final {
    std::string importId;
    std::string source;
    AnimationTemplateDocument animation;
};

struct ChartV5AnimationImports final {
    std::vector<ChartV5AnimationImportDocument> templates;
    std::vector<ChartV5ImportedMaterial> materials;
};

struct ChartV5AnimationImportResult final {
    std::optional<ChartV5AnimationImports> imports;
    core::Diagnostics diagnostics;

    [[nodiscard]] auto hasValue() const noexcept -> bool {
        return imports.has_value() && !diagnostics.hasErrors();
    }
};

// Resolve explicit animation imports from the same validated Chart source and a project
// snapshot. Each CXT is validated in full even if no Animator uses its export.
[[nodiscard]] auto resolveChartV5AnimationImports(const ChartV5SourceDocument& source,
                                                  std::span<const ProjectDocument> documents,
                                                  const ChartLimits& limits)
    -> ChartV5AnimationImportResult;

// Single source read plus project-bound animation resolution for the candidate Source compiler.
struct ChartV5CompiledSource final {
    ChartV5SourceDocument source;
    std::vector<CanonicalEntity> generatedEntities;
    AnimationProgramInput animation;
    std::vector<ChartV5ImportedMaterial> importedMaterials;
};
struct ChartV5CompileResult final {
    std::optional<ChartV5CompiledSource> value;
    core::Diagnostics diagnostics;
};
[[nodiscard]] auto compileChartV5Source(std::string_view text,
                                        std::span<const ProjectDocument> documents,
                                        const ChartLimits& limits) -> ChartV5CompileResult;

//  Explicit v5 candidate entry. The version alone decides whether this loader is
//  interested; callers are expected to hold the text for the real parse.
class ChartV5Loader final {
  public:
    [[nodiscard]] static auto isV5(std::string_view jsonText, const ChartLimits& limits) -> bool;
    [[nodiscard]] static auto load(std::string_view jsonText, const ChartLimits& limits)
        -> ChartV5SourceResult;
};

} // namespace cuexis::chart
