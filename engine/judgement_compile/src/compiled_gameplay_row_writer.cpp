#include "compiled_gameplay_row_writer.hpp"

//  The structural-key encoder is the only byte-exact projection implementation. It stays a private
//  include of the compile side until T-10 moves it to a shared internal root; copying it would let
//  the Reader and the Writer disagree on a key the Reader compares byte for byte.
#include "claim_key_internal.hpp"
#include "structural_key_codec_internal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace cuexis::judgement::compile_detail {
namespace {

//  The frozen registries of `gameplay_capsule_visit_internal.hpp::registry`. The ordinal is the
//  wire tag, so the table is data, not an implementation detail of the writer.
constexpr std::array kPhaseKinds{PhaseKind::tap, PhaseKind::head, PhaseKind::body, PhaseKind::tail};
constexpr std::array kDeclarationKinds{
    DeclarationKind::requirement,       DeclarationKind::patternDefinition,
    DeclarationKind::measureDefinition, DeclarationKind::resourceRecord,
    DeclarationKind::judgementDomain,   DeclarationKind::solverProfile};
constexpr std::array kClaimIntents{ResourceClaimIntent::observe, ResourceClaimIntent::consume,
                                   ResourceClaimIntent::claim};
constexpr std::array kLatePolicies{LateEventPolicy::rejectLate, LateEventPolicy::queueNextTick};
constexpr std::array kInputActions{InputAction::press, InputAction::release, InputAction::update};
constexpr std::array kPatternPrimitives{
    PatternPrimitive::atom,          PatternPrimitive::sequence, PatternPrimitive::choice,
    PatternPrimitive::boundedRepeat, PatternPrimitive::skip,     PatternPrimitive::instant,
    PatternPrimitive::complement};
constexpr std::array kGracePolicies{GraceResolutionPolicy::explicitDeclaration,
                                    GraceResolutionPolicy::inheritedDeclaration,
                                    GraceResolutionPolicy::defaultDeclaration};

template <typename E, std::size_t N>
auto registryTag(const std::array<E, N>& table, E value) -> std::optional<std::uint8_t> {
    for (std::size_t index = 0; index < N; ++index) {
        if (table[index] == value) {
            return static_cast<std::uint8_t>(index + 1);
        }
    }
    return std::nullopt;
}

struct StructuralKeyBuffer final {
    std::string bytes;
    bool overflow{};
    void write(std::span<const std::byte> data) {
        if (!data.empty()) {
            bytes.append(reinterpret_cast<const char*>(data.data()), data.size());
        }
    }
    auto checkedCount(std::size_t value) -> std::uint32_t {
        if (value > std::numeric_limits<std::uint32_t>::max()) {
            overflow = true;
            return 0;
        }
        return static_cast<std::uint32_t>(value);
    }
    void validateText(std::string_view) const noexcept {}
};

[[nodiscard]] auto finishKey(StructuralKeyBuffer& buffer) -> core::Result<std::string> {
    if (buffer.overflow) {
        return core::unexpected(rowError("row_projection_overflow", "/GPH0",
                                         "a structural projection key exceeds the u32 frame"));
    }
    const auto limit = std::string{}.max_size();
    if (detail::structuralProjectionKeySize(buffer.bytes.size(), limit) > limit) {
        return core::unexpected(rowError("row_projection_overflow", "/GPH0",
                                         "a structural projection key exceeds the owning string"));
    }
    return detail::formatStructuralProjectionKey(std::as_bytes(std::span{buffer.bytes}), [] {});
}

[[nodiscard]] auto projectionKey(std::uint8_t subdomain,
                                 std::initializer_list<std::string_view> tokens,
                                 const RequirementIdentity* identity) -> core::Result<std::string> {
    StructuralKeyBuffer buffer;
    detail::StructuralKeyEncoder encoder{buffer};
    detail::structuralProjectionFields(encoder, subdomain, tokens, identity);
    return finishKey(buffer);
}

[[nodiscard]] auto claimKey(std::string_view explicitNamespace, const RequirementIdentity& identity)
    -> core::Result<std::string> {
    StructuralKeyBuffer buffer;
    detail::StructuralKeyEncoder encoder{buffer};
    detail::claimKeyFields(encoder, explicitNamespace, identity);
    return finishKey(buffer);
}

[[nodiscard]] auto rowResult(RowWriter&& writer, std::string_view path) -> core::Result<GraphRow> {
    if (!writer.ok()) {
        return core::unexpected(rowError("invalid_relation", std::string{path}, writer.error()));
    }
    return std::move(writer).take();
}

template <typename E, std::size_t N>
void enumAtom(RowWriter& writer, const std::array<E, N>& table, E value) {
    const auto tag = registryTag(table, value);
    if (!tag.has_value()) {
        writer.fail("an enum value is outside the frozen wire registry");
        return;
    }
    writer.unsignedValue(*tag);
}

} // namespace

auto rowError(std::string reason, std::string path, std::string message) -> core::Error {
    return core::Error{"judgement.execution.relation_invalid", std::move(message)}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", std::move(path));
}

void RowWriter::boolean(bool value) {
    row_.emplace_back(value);
}

void RowWriter::integer(std::int64_t value) {
    if (value < 0) {
        row_.emplace_back(value);
    } else {
        row_.emplace_back(static_cast<std::uint64_t>(value));
    }
}

void RowWriter::unsignedValue(std::uint64_t value) {
    row_.emplace_back(value);
}

void RowWriter::text(std::string_view value) {
    row_.emplace_back(std::string{value});
}

void RowWriter::reference(std::uint8_t kind, std::string_view token) {
    row_.emplace_back(GraphReference{kind, std::string{token}});
}

void RowWriter::count(std::size_t value) {
    if (value > std::numeric_limits<std::uint32_t>::max()) {
        fail("a row count exceeds the u32 frame");
        return;
    }
    unsignedValue(value);
}

void RowWriter::projected(std::uint8_t kind, std::uint8_t subdomain,
                          std::initializer_list<std::string_view> tokens,
                          const RequirementIdentity* identity) {
    auto key = projectionKey(subdomain, tokens, identity);
    if (!key) {
        fail(std::string{key.error().message()});
        return;
    }
    reference(kind, *key);
}

void RowWriter::claimProjection(std::string_view explicitNamespace,
                                const RequirementIdentity& identity) {
    auto key = claimKey(explicitNamespace, identity);
    if (!key) {
        fail(std::string{key.error().message()});
        return;
    }
    reference(11, *key);
}

void RowWriter::write(const PhaseDeclaration& value) {
    enumeration(value.kind);
    unsignedValue(value.declarationOrdinal);
}

void RowWriter::write(const PhaseTarget& value) {
    enumeration(value.phase);
    write(value.chartTick);
}

void RowWriter::write(const Tick& value) {
    integer(value.value());
}

void RowWriter::write(const TickSpan& value) {
    integer(value.value());
}

void RowWriter::write(const RationalBeat& value) {
    integer(value.numerator());
    unsignedValue(static_cast<std::uint64_t>(value.denominator()));
}

void RowWriter::write(const RationalDuration& value) {
    integer(value.numerator());
    unsignedValue(static_cast<std::uint64_t>(value.denominator()));
}

void RowWriter::write(const StableDeclarationId& value) {
    text(value.sourceDocumentId);
    unsignedValue(value.declarationOrdinal);
}

void RowWriter::write(const RequirementIdentity& value) {
    text(value.chartEntryId);
    text(value.invocationId);
    text(value.moduleId);
    text(value.exportId);
    count(value.emissionPath.size());
    for (const auto& step : value.emissionPath) {
        text(step.nodeId);
        unsignedValue(step.repeatIndex);
    }
    text(value.requirementLocalId);
}

void RowWriter::write(const RequiredRefs& value) {
    write(value.features);
    write(value.capabilities);
}

void RowWriter::write(const FeatureRef& value) {
    reference(7, value.featureId);
}

void RowWriter::write(const CapabilityRef& value) {
    projected(13, 0, {value.capabilityId});
    const bool present = !value.revision.empty();
    boolean(present);
    if (present) {
        text(value.revision);
    }
}

void RowWriter::write(const ResourceRef& value) {
    reference(10, value.resourceId);
}

void RowWriter::write(const AtomBinding& value) {
    text(value.atomRef);
    text(value.domainToken);
    text(value.sourceClass);
    text(value.channelToken);
    enumeration(value.action);
    write(value.amountRange);
    boolean(value.tailOnly);
}

void RowWriter::write(const AmountMatchRange& value) {
    integer(value.minimum);
    integer(value.maximum);
}

void RowWriter::write(const TimeInterval& value) {
    write(value.start);
    write(value.end);
}

void RowWriter::enumeration(PhaseKind value) {
    enumAtom(*this, kPhaseKinds, value);
}

void RowWriter::enumeration(DeclarationKind value) {
    enumAtom(*this, kDeclarationKinds, value);
}

void RowWriter::enumeration(ResourceClaimIntent value) {
    enumAtom(*this, kClaimIntents, value);
}

void RowWriter::enumeration(LateEventPolicy value) {
    enumAtom(*this, kLatePolicies, value);
}

void RowWriter::enumeration(InputAction value) {
    enumAtom(*this, kInputActions, value);
}

void RowWriter::enumeration(PatternPrimitive value) {
    enumAtom(*this, kPatternPrimitives, value);
}

void RowWriter::enumeration(GraceResolutionPolicy value) {
    enumAtom(*this, kGracePolicies, value);
}

void RowWriter::measured(const MeasuredParameter<TickSpan>& value) {
    if (const auto* measured = value.measuredValue(); measured != nullptr) {
        unsignedValue(2);
        integer(measured->value());
    } else {
        unsignedValue(1);
    }
}

void RowWriter::measured(const MeasuredParameter<std::uint64_t>& value) {
    if (const auto* measured = value.measuredValue(); measured != nullptr) {
        unsignedValue(2);
        unsignedValue(*measured);
    } else {
        unsignedValue(1);
    }
}

void RowWriter::fail(std::string reason) {
    if (error_.empty()) {
        error_ = std::move(reason);
    }
}

auto RowWriter::take() && -> GraphRow {
    return std::move(row_);
}

auto writeGlobalRow(const GlobalRowValues& values) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.unsignedValue(3); // gameplayVersion
    writer.unsignedValue(3); // graphRevision
    writer.text(values.rulesetRef);
    writer.projected(13, 8, {values.rulesetRef});
    writer.text(values.normalizationProfileToken);
    writer.projected(13, 4, {values.normalizationProfileToken});
    writer.text(values.coordinatorPolicyToken);
    writer.projected(13, 6, {values.coordinatorPolicyToken});
    writer.text("grace.resolver.s2.v1");
    writer.text("local.close.t4.v1");
    constexpr std::string_view kTimebaseProfile = "engine.tick.us.v1";
    writer.projected(13, 2, {kTimebaseProfile});
    writer.text(kTimebaseProfile);
    writer.text("us");
    writer.integer(1); // tickScale 1/1
    writer.unsignedValue(1);
    writer.integer(0); // originBeat 0/1
    writer.unsignedValue(1);
    writer.boolean(false); // initialTempo absent
    writer.count(0);       // tempoSections
    writer.count(0);       // stopSections
    writer.projected(13, 3, {kTimebaseProfile});
    if (values.latePolicy == nullptr) {
        return core::unexpected(
            rowError("row_emission", "/GPH0", "the GPH0 row needs the prepared late policy"));
    }
    const bool hasPolicy = values.latePolicy->policy.has_value();
    writer.boolean(hasPolicy);
    if (hasPolicy) {
        writer.enumeration(*values.latePolicy->policy);
    }
    writer.measured(values.latePolicy->finalizationWatermark);
    writer.measured(values.latePolicy->maxQueueHop);
    writer.measured(values.latePolicy->windowCloseThreshold);
    writer.measured(values.latePolicy->windowOpenThreshold);
    writer.write(values.declaredFeatures.features);
    writer.write(values.declaredCapabilities.capabilities);
    writer.write(values.closureContributions.features);
    writer.write(values.closureContributions.capabilities);
    writer.write(values.derivedFeatures.features);
    writer.write(values.derivedCapabilities.capabilities);
    writer.write(values.resourceClosure.resources);
    writer.write(values.sourceDocumentIds);
    writer.text(values.compilerProfileToken);
    for (const auto count : values.counts) {
        writer.count(count);
    }
    writer.text(values.executionProfile);
    return rowResult(std::move(writer), "/GPH0");
}

auto writePatternRow(const PatternDeclaration& pattern) -> core::Result<GraphRow> {
    RowWriter writer;
    const bool named = !pattern.patternId.empty();
    writer.boolean(named);
    if (named) {
        writer.reference(8, pattern.patternId);
    }
    if (pattern.matchPolicy != MatchPolicy::leftmostFirst) {
        return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                         "the match policy is not leftmost-first"));
    }
    writer.unsignedValue(1); // matchPolicy leftmost-first
    writer.write(pattern.required);
    std::vector<const PatternNodeDeclaration*> nodes;
    std::vector<const PatternNodeDeclaration*> pending{&pattern.root};
    while (!pending.empty()) {
        const auto* node = pending.back();
        pending.pop_back();
        nodes.push_back(node);
        for (auto operand = node->operands.rbegin(); operand != node->operands.rend(); ++operand) {
            pending.push_back(&*operand);
        }
    }
    writer.count(nodes.size());
    for (const auto* node : nodes) {
        if (node->unsupportedForm.has_value()) {
            return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                             "a Pattern node carries a rejected content form"));
        }
        const auto children = static_cast<std::uint64_t>(node->operands.size());
        writer.enumeration(node->primitive);
        writer.unsignedValue(children);
        switch (node->primitive) {
        case PatternPrimitive::atom:
            if (children != 0 || node->repeatBounds.has_value() || node->atomRef.empty()) {
                return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                                 "an atom must be a leaf with a reference"));
            }
            writer.text(node->atomRef);
            break;
        case PatternPrimitive::sequence:
        case PatternPrimitive::choice:
            if (children == 0 || !node->atomRef.empty() || node->repeatBounds.has_value()) {
                return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                                 "a composed primitive needs operands only"));
            }
            break;
        case PatternPrimitive::boundedRepeat:
            if (children != 1 || !node->atomRef.empty() || !node->repeatBounds.has_value()) {
                return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                                 "a bounded repeat needs one bounded operand"));
            }
            writer.unsignedValue(node->repeatBounds->minimum);
            writer.unsignedValue(node->repeatBounds->maximum);
            break;
        case PatternPrimitive::complement:
            if (children != 1 || !node->atomRef.empty() || node->repeatBounds.has_value()) {
                return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                                 "a complement needs exactly one operand"));
            }
            break;
        case PatternPrimitive::skip:
        case PatternPrimitive::instant:
            if (children != 0 || !node->atomRef.empty() || node->repeatBounds.has_value()) {
                return core::unexpected(rowError("invalid_relation", "/GPD0/patterns",
                                                 "an empty-language primitive must be a leaf"));
            }
            break;
        }
    }
    return rowResult(std::move(writer), "/GPD0/patterns");
}

auto writeMeasureRow(const std::optional<std::string>& id,
                     const MeasureSpecDeclaration& declaration) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.boolean(id.has_value());
    if (id.has_value()) {
        if (id->empty()) {
            return core::unexpected(
                rowError("invalid_relation", "/GPD0/measures", "a present Measure id is empty"));
        }
        writer.reference(9, *id);
    }
    writer.count(declaration.components.size());
    for (const auto& component : declaration.components) {
        writer.enumeration(component.phase);
        writer.text(component.categoryToken);
        if (!component.declaredGradeTokens.empty() || component.gradeTable.has_value()) {
            return core::unexpected(rowError("invalid_relation", "/GPD0/measures",
                                             "a v3 Measure component must not declare grades"));
        }
        writer.count(component.declaredGradeTokens.size());
    }
    writer.write(declaration.required);
    return rowResult(std::move(writer), "/GPD0/measures");
}

auto writeDomainRow(const JudgementDomainRecord& domain) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.reference(4, domain.domainId);
    writer.text(domain.coordinateSystemToken);
    writer.count(domain.axes.size());
    for (const auto& axis : domain.axes) {
        writer.text(axis.axisToken);
        writer.integer(axis.minimum);
        writer.integer(axis.maximum);
    }
    if (domain.frameResolution != FrameResolution::staticDeclaration ||
        !domain.dynamicFrameProviderToken.empty()) {
        return core::unexpected(rowError("invalid_relation", "/GPD0/judgementDomains",
                                         "only the static frame declaration is representable"));
    }
    writer.unsignedValue(1); // frameResolution staticDeclaration
    writer.text(domain.dynamicFrameProviderToken);
    writer.write(domain.required);
    return rowResult(std::move(writer), "/GPD0/judgementDomains");
}

auto writeMergedRow(const MergedDeclaration& declaration) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.write(declaration.stableId);
    writer.enumeration(declaration.kind);
    writer.text(declaration.name);
    writer.write(declaration.references);
    writer.count(declaration.requiredFeatureIds.size());
    for (const auto& feature : declaration.requiredFeatureIds) {
        writer.reference(7, feature);
    }
    writer.count(declaration.requiredCapabilityIds.size());
    for (const auto& capability : declaration.requiredCapabilityIds) {
        writer.projected(13, 0, {capability});
        writer.boolean(false); // the merged namespace carries ids, not revisions
    }
    return rowResult(std::move(writer), "/GPD0/mergedDeclarations");
}

namespace {

void writeCompetition(RowWriter& writer,
                      const std::optional<ClaimPolicyDeclaration::CompetitionKey>& competition) {
    writer.boolean(competition.has_value());
    if (competition) {
        writer.fields(competition->priority, competition->tieRank);
    }
}

} // namespace

auto writeRequirementRow(const RequirementRecord& source,
                         const runtime::PreparedRequirement& prepared, std::uint32_t entity,
                         const RequirementRowIndices& indices) -> core::Result<GraphRow> {
    const bool inherited = !source.grace.inheritedFromDeclarationId.empty();
    if (!source.unsupportedForms.empty() || source.localClosePolicyToken != "local.close.t4.v1" ||
        inherited != (source.grace.policy == GraceResolutionPolicy::inheritedDeclaration)) {
        return core::unexpected(
            rowError("invalid_relation", "/GPR0",
                     "unsupported requirement form, close policy or grace provenance"));
    }
    RowWriter writer;
    // GraphOutput is wire mode: table links are ordinals. Hash traversal expands targets instead.
    writer.fields(entity, source.stableId, source.identity);
    writer.projected(12, 0, {}, &source.identity);
    writer.projected(13, 1, {}, &source.identity);
    writer.count(source.requiredActions.size());
    for (const auto& action : source.requiredActions) {
        writer.reference(5, action.token());
    }
    writer.fields(source.domainBinding.token(), indices.domain, prepared.phases,
                  source.requiresReleaseTailSemantics, indices.pattern);
    for (const auto* limit : {&source.maxArmElements, &source.maxDeadlineElements}) {
        if (*limit) {
            writer.measured(**limit);
        } else {
            writer.unsignedValue(0);
        }
    }
    writer.fields(source.patternArmRefs, indices.measure);
    writer.count(indices.claim.has_value() ? 1 : 0);
    if (indices.claim) {
        writer.write(*indices.claim);
    }
    writer.fields(source.preparedGrace.span(), source.localClosePolicyToken, indices.solver,
                  indices.bindings, source.required);
    const auto& timing = prepared.timing;
    writer.boolean(true); // v3 always carries quantized timing
    writer.write(timing.end);
    writer.count(timing.successWindows.size());
    for (const auto& window : timing.successWindows) {
        writer.fields(window.phase, window.start, window.end);
    }
    writer.write(timing.body);
    writer.enumeration(source.grace.policy);
    writer.boolean(inherited);
    if (inherited) {
        writer.text(source.grace.inheritedFromDeclarationId);
    }
    writer.boolean(source.grace.allowChartGrace);
    writer.count(timing.phaseTargets.size());
    for (const auto& target : timing.phaseTargets) {
        writer.enumeration(target.phase);
        writer.write(target.chartTick);
    }
    writer.write(source.atomBindings);
    writeCompetition(writer, source.independentCompetition);
    return rowResult(std::move(writer), "/GPR0");
}

auto writeClaimRow(const ResourceClaimDeclaration& claim, const RequirementIdentity& identity,
                   std::uint32_t requirementIndex, std::uint32_t resourceIndex)
    -> core::Result<GraphRow> {
    const auto& policy = claim.claimPolicy;
    const bool occupying = claim.intent != ResourceClaimIntent::observe;
    if (occupying != !policy.claimKeyToken.empty() || occupying != policy.competition.has_value() ||
        claim.graceOverride.mode != GraceOverrideMode::none ||
        !claim.graceOverride.overrideToken.empty()) {
        return core::unexpected(rowError("invalid_relation", "/GRC0/claims",
                                         "invalid claim namespace, competition or grace override"));
    }
    RowWriter writer;
    writer.fields(requirementIndex, resourceIndex);
    writer.enumeration(claim.intent);
    writer.text(policy.policyToken);
    writer.boolean(occupying); // explicit namespace
    if (occupying) {
        writer.text(policy.claimKeyToken);
    }
    writer.boolean(occupying); // claim-key projection
    if (occupying) {
        writer.claimProjection(policy.claimKeyToken, identity);
    }
    writeCompetition(writer, policy.competition);
    writer.boolean(occupying); // capacity-one slot
    if (occupying) {
        writer.unsignedValue(0);
    }
    writer.unsignedValue(0); // graceOverride none
    return rowResult(std::move(writer), "/GRC0/claims");
}

auto writeResourceRow(const ResourceRecord& resource) -> core::Result<GraphRow> {
    if (!resource.unsupportedForms.empty()) {
        return core::unexpected(rowError("invalid_relation", "/GRC0/resources",
                                         "a resource carries a rejected representation form"));
    }
    RowWriter writer;
    writer.write(resource.ref);
    writer.unsignedValue(resource.declaredCapacity);
    writer.text(resource.slotToken);
    writer.text(resource.decisionPolicyRef);
    writer.boolean(resource.terminalAfterTermination);
    writer.write(resource.declaredGapGrace);
    writer.write(resource.required);
    return rowResult(std::move(writer), "/GRC0/resources");
}

auto writeRelationRow(const RelationDeclaration& relation, std::uint32_t resourceIndex)
    -> core::Result<GraphRow> {
    if (relation.kind != RelationKind::exclusive || !relation.policy.claimKeyToken.empty() ||
        relation.policy.competition.has_value()) {
        return core::unexpected(rowError("invalid_relation", "/GRC0/relations",
                                         "the relation is outside the accepted declaration set"));
    }
    RowWriter writer;
    writer.unsignedValue(1); // relation kind exclusive
    writer.unsignedValue(resourceIndex);
    writer.write(relation.members);
    writer.text(relation.policy.policyToken);
    writer.unsignedValue(relation.declaredCapacity);
    writer.write(relation.required);
    return rowResult(std::move(writer), "/GRC0/relations");
}

auto writeSolverRow(const SolverProfileDeclaration& profile) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.text(profile.solverId);
    writer.text(profile.revision);
    writer.text(profile.algorithmToken);
    writer.write(profile.objective);
    writer.write(profile.tieBreak);
    writer.boolean(profile.rejectIfNonUnique);
    writer.write(profile.required);
    writer.projected(13, 5, {profile.solverId, profile.revision});
    return rowResult(std::move(writer), "/GRC0/solverProfiles");
}

auto writeBindingRow(const FactBindingRef& binding) -> core::Result<GraphRow> {
    RowWriter writer;
    writer.text(binding.bindingId);
    writer.projected(13, 7, {binding.bindingId});
    return rowResult(std::move(writer), "/GRC0/factBindings");
}

} // namespace cuexis::judgement::compile_detail
