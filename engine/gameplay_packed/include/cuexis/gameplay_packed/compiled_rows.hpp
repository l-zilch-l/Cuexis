#pragma once

// Owning scene, behavior, animation, timing, preparation and resource rows.

#include <cuexis/chart/animation_program_input.hpp>
#include <cuexis/chart/canonical_semantic_chart.hpp>
#include <cuexis/chart/chart_document.hpp>
#include <cuexis/core/math.hpp>
#include <cuexis/gameplay_packed/compiled_graph_limits.hpp>
#include <cuexis/gameplay_packed/prepared_binding_rows.hpp>
#include <cuexis/judgement/phase_types.hpp>
#include <cuexis/timing/rational_beat.hpp>

#include <array>
#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace cuexis::gameplay_packed {

using Digest = std::array<std::uint8_t, 32>;

// ---------------------------------------------------------------------------
// SCN1
// ---------------------------------------------------------------------------

struct SceneDefaultTransform final {
    core::Quat rotation{};
    core::Vec3 scale{1.0F, 1.0F, 1.0F};
};

struct SceneFramingRow final {
    std::uint32_t width{};
    std::uint32_t height{};
    double verticalScale{1.0};
};

struct SceneEntityFlags final {
    bool element{};
    std::optional<timing::RationalBeat> noteBeat;
};

struct SceneRows final {
    std::optional<SceneDefaultTransform> defaultTransform;
    std::vector<SceneFramingRow> framings;
    std::vector<SceneEntityFlags> entities;
};

// ---------------------------------------------------------------------------
// BHV1
// ---------------------------------------------------------------------------

// Wire ordinal domain for BHV1 and ANI1; per-track property subsets are checked separately.
enum class PresentationProperty : std::uint8_t {
    transformPositionX = 0,
    transformPositionY = 1,
    transformPositionZ = 2,
    transformRotation = 3,
    transformScale = 4,
    cameraFovY = 5,
    materialOpacity = 6,
    materialTint = 7,
    renderVisible = 8,
    renderMaterial = 9,
};

struct BehaviorValue final {
    std::variant<double, core::Vec3, core::Quat> value{};
};

struct BehaviorStepValue final {
    std::variant<bool, chart::AssetId> value{};
};

struct BehaviorKeyRow final {
    timing::RationalBeat beat;
    BehaviorValue value;
    std::uint8_t easing{};
};

struct BehaviorKeyTrackRow final {
    PresentationProperty property{PresentationProperty::transformPositionX};
    std::vector<BehaviorKeyRow> keys;
};

struct BehaviorEventRow final {
    timing::RationalBeat start;
    timing::RationalBeat end;
    BehaviorValue startValue;
    BehaviorValue endValue;
    double startSlope{};
    double endSlope{};
};

struct BehaviorEventTrackRow final {
    PresentationProperty property{PresentationProperty::transformPositionX};
    std::vector<BehaviorEventRow> events;
};

struct BehaviorStepRow final {
    timing::RationalBeat beat;
    BehaviorStepValue value;
};

struct BehaviorStepTrackRow final {
    PresentationProperty property{PresentationProperty::renderVisible};
    std::vector<BehaviorStepRow> steps;
};

struct BehaviorDefinitionRow final {
    std::string id;
    std::uint8_t kind{}; // v5/v3 profile accepts only 2 (behavior.event v2)
    std::vector<BehaviorKeyTrackRow> keyTracks;
    std::vector<BehaviorEventTrackRow> eventTracks;
    std::vector<BehaviorStepTrackRow> stepTracks;
};

struct BehaviorBindingRow final {
    std::uint32_t owner{};
    std::uint32_t definition{};
};

struct BehaviorRows final {
    std::vector<BehaviorDefinitionRow> definitions;
    std::vector<BehaviorBindingRow> bindings;
};

// ---------------------------------------------------------------------------
// ANI1
// ---------------------------------------------------------------------------

struct GeneratedAnimationRowIdentity final {
    std::uint32_t owner{};
    std::string bindingId;
    std::string templateId;
    chart::GeneratedRecordKind recordKind{chart::GeneratedRecordKind::Clip};
};

using AnimationRowIdentity = std::variant<std::string, GeneratedAnimationRowIdentity>;

struct AnimationCurveSegmentRow final {
    timing::RationalBeat start;
    timing::RationalBeat end;
    BehaviorValue startValue;
    BehaviorValue endValue;
    double startSlope{};
    double endSlope{};
};

struct AnimationCurveTrackRow final {
    PresentationProperty property{PresentationProperty::transformPositionX};
    std::vector<AnimationCurveSegmentRow> segments;
};

struct AnimationStepRow final {
    timing::RationalBeat beat;
    BehaviorStepValue value;
};

struct AnimationStepTrackRow final {
    PresentationProperty property{PresentationProperty::renderVisible};
    std::vector<AnimationStepRow> steps;
};

struct AnimationClipRow final {
    AnimationRowIdentity identity;
    timing::RationalBeat duration;
    std::vector<AnimationCurveTrackRow> tracks;
    std::vector<AnimationStepTrackRow> stepTracks;
};

struct AnimationInstanceRow final {
    AnimationRowIdentity identity;
    std::uint32_t clip{};
    timing::RationalBeat start;
    timing::RationalBeat scale{timing::RationalBeat::one()};
    std::uint16_t iterations{};
    std::uint8_t fill{};
    double weight{1.0};
    std::uint16_t mask{};
};

struct AnimationBlendGroupRow final {
    AnimationRowIdentity identity;
    std::uint8_t mode{};
    double weight{1.0};
    std::vector<AnimationInstanceRow> instances;
};

struct AnimationLayerRow final {
    AnimationRowIdentity identity;
    std::int64_t priority{};
    double weight{1.0};
    std::uint16_t mask{};
    std::vector<AnimationBlendGroupRow> groups;
};

struct AnimationObjectProgramRow final {
    std::uint32_t owner{};
    std::vector<AnimationLayerRow> layers;
};

struct AnimationRows final {
    std::vector<AnimationClipRow> clips;
    std::vector<AnimationObjectProgramRow> objects;
};

struct PresentationRows final {
    SceneRows scene;
    BehaviorRows behavior;
    AnimationRows animation;
};

// ---------------------------------------------------------------------------
// RES1
// ---------------------------------------------------------------------------

enum class ResourceUse : std::uint8_t {
    mainMusic = 0,
    mesh = 1,
    materialStatic = 2,
    behaviorMaterial = 3,
    animationMaterial = 4,
};

enum class ResourceAssetType : std::uint8_t {
    mesh = 0,
    material = 1,
    texture = 2,
    audio = 3,
    shader = 4,
};

struct ResourceUseRow final {
    std::string assetId;
    ResourceUse use{ResourceUse::mainMusic};
};

struct ResourceAssetRow final {
    std::string id;
    ResourceAssetType type{ResourceAssetType::mesh};
    std::string rootId;
    std::string logicalSource;
    std::vector<std::string> dependencies;
    std::uint64_t byteCount{};
    Digest sha256{};
};

using CompiledAssetInput = ResourceAssetRow;

struct ResourceRows final {
    std::vector<ResourceUseRow> uses;
    std::vector<ResourceAssetRow> assets;
    std::vector<PreparedBindingRow> bindings;
};

} // namespace cuexis::gameplay_packed
