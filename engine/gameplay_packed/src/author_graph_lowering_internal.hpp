#pragma once
#include <algorithm>
#include <cuexis/chart/cxt_v2_loader.hpp>
#include <cuexis/json/gameplay_author.hpp>
#include <cuexis/judgement/gameplay_assembler.hpp>
#include <map>
#include <set>
namespace cuexis::gameplay_graph_detail {
namespace dto = json::gameplay;
using namespace judgement;
struct Reject {
    core::Error error;
};
inline auto invalid(std::string_view field, std::string_view message) -> core::Error {
    return core::Error{"judgement.execution.relation_invalid", std::string{message}}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("field.path", std::string{field});
}
inline void require(bool condition, std::string_view field, std::string_view message) {
    if (!condition) {
        throw Reject{invalid(field, message)};
    }
}
template <class T> auto checked(core::Result<T> value) -> T {
    if (!value) {
        throw Reject{value.error()};
    }
    return std::move(*value);
}
inline auto stable(const dto::StableId& d) -> StableDeclarationId {
    return {d.sourceDocumentId, d.declarationOrdinal};
}
inline auto identity(const dto::Identity& d) -> RequirementIdentity {
    RequirementIdentity result{d.chartEntryId,      d.invocationId, d.moduleId, d.exportId, {},
                               d.requirementLocalId};
    for (const auto& step : d.emissionPath) {
        result.emissionPath.push_back({step.nodeId, step.repeatIndex});
    }
    return result;
}
inline auto refs(const dto::Refs& d) -> RequiredRefs {
    RequiredRefs result;
    for (const auto& f : d.features) {
        result.features.push_back({f});
    }
    for (const auto& c : d.capabilities) {
        result.capabilities.push_back({c.capabilityId, c.revision.value_or("")});
    }
    return result;
}
inline auto phase(std::string_view value) -> PhaseKind {
    if (value == "tap") {
        return PhaseKind::tap;
    }
    if (value == "head") {
        return PhaseKind::head;
    }
    if (value == "body") {
        return PhaseKind::body;
    }
    require(value == "tail", "phase", "unknown phase");
    return PhaseKind::tail;
}
inline auto duration(dto::Q value) -> RationalDuration {
    return checked(RationalDuration::create(value.numerator, value.denominator));
}
inline auto beat(dto::Q value) -> RationalBeat {
    return checked(RationalBeat::create(value.numerator, value.denominator));
}
inline auto optionalDuration(std::optional<dto::Q> value) -> std::optional<RationalDuration> {
    return value ? std::optional{duration(*value)} : std::nullopt;
}
inline auto node(const dto::PatternNode& d) -> PatternNodeDeclaration {
    const std::map<std::string, PatternPrimitive> primitives{
        {"atom", PatternPrimitive::atom},
        {"sequence", PatternPrimitive::sequence},
        {"choice", PatternPrimitive::choice},
        {"boundedRepeat", PatternPrimitive::boundedRepeat},
        {"skip", PatternPrimitive::skip},
        {"instant", PatternPrimitive::instant},
        {"complement", PatternPrimitive::complement}};
    const auto found = primitives.find(d.primitive);
    require(found != primitives.end(), "pattern.primitive", "unknown Pattern opcode");
    PatternNodeDeclaration result{found->second, {}, d.atomRef.value_or(""), {}, {}};
    if (d.repeatBounds) {
        result.repeatBounds =
            RepeatBoundsDeclaration{d.repeatBounds->first, d.repeatBounds->second};
    }
    for (const auto& child : d.operands) {
        result.operands.push_back(node(child));
    }
    return result;
}
inline auto pattern(const dto::Pattern& d) -> PatternDeclaration {
    require(d.matchPolicy == "leftmost-first", "pattern.matchPolicy",
            "unsupported matching policy");
    return {d.patternId.value_or(""), MatchPolicy::leftmostFirst, node(d.root),
            refs(d.requiredRefs)};
}
inline auto measure(const dto::Measure& d) -> MeasureSpecDeclaration {
    MeasureSpecDeclaration result{{}, refs(d.requiredRefs)};
    for (const auto& c : d.components) {
        result.components.push_back({phase(c.phase), c.categoryToken, c.gradeTokens, {}});
    }
    return result;
}
inline auto grace(const dto::Grace& d) -> GraceDeclaration {
    const auto policy = d.policy == "explicit"    ? GraceResolutionPolicy::explicitDeclaration
                        : d.policy == "inherited" ? GraceResolutionPolicy::inheritedDeclaration
                                                  : GraceResolutionPolicy::defaultDeclaration;
    return {policy, d.inheritedFromDeclarationId.value_or(""), d.allowChartGrace};
}
inline auto graceInputs(const dto::GraceInputs& d) -> GraceResolutionInputs {
    return {duration(d.unitInTicks),
            d.minimumCanonical,
            d.maximumCanonical,
            optionalDuration(d.chartDuration),
            optionalDuration(d.inheritedDuration),
            optionalDuration(d.defaultDuration),
            {}};
}
inline auto requirement(const dto::Requirement& d, PreparedGrace resolvedGrace,
                        bool legacyTiming = true) -> RequirementRecord {
    RequirementRecord result;
    result.stableId = stable(d.stableId);
    result.identity = identity(d.identity);
    for (const auto& action : d.requiredActions) {
        result.requiredActions.push_back(checked(RequiredActionRef::fromToken(action)));
    }
    result.domainBinding = checked(DomainBindingRef::fromToken(d.domainBinding));
    result.judgementDomainId = d.judgementDomainId;
    for (const auto& p : d.phases) {
        result.phases.push_back({phase(p.kind), p.declarationOrdinal});
    }
    result.requiresReleaseTailSemantics = d.requiresReleaseTailSemantics;
    result.pattern = pattern(d.pattern);
    result.patternArmRefs = d.patternArmRefs;
    result.maxArmElements = MeasuredParameter<std::uint64_t>::measured(d.maxArmElements);
    result.maxDeadlineElements = MeasuredParameter<std::uint64_t>::measured(d.maxDeadlineElements);
    result.measure = measure(d.measure);
    for (const auto& c : d.resourceClaims) {
        require(c.policyToken == "coordinator.policy.greedy_v1", "resourceClaims.policyToken",
                "claim must declare selected greedy policy");
        auto intent = c.intent == "observe"   ? ResourceClaimIntent::observe
                      : c.intent == "consume" ? ResourceClaimIntent::consume
                                              : ResourceClaimIntent::claim;
        result.resourceClaims.push_back({{c.resourceId},
                                         {c.policyToken, "", {}},
                                         intent,
                                         {GraceOverrideMode::none, c.overrideToken}});
    }
    result.grace = grace(d.grace);
    result.preparedGrace = resolvedGrace;
    if (legacyTiming) {
        result.timing = RequirementRecord::Timing{Tick{d.timing.end}, {}, {}, {}};
        for (const auto& w : d.timing.successWindows) {
            result.timing->successWindows.push_back(
                {Tick{w.start}, Tick{w.end}, {phase(w.phase.kind), w.phase.declarationOrdinal}});
        }
        if (d.timing.body) {
            result.timing->body =
                TimeInterval{Tick{d.timing.body->start}, Tick{d.timing.body->end}};
        }
        for (const auto& t : d.timing.phaseTargets) {
            result.timing->phaseTargets.push_back({phase(t.phase), Tick{t.chartTick}});
        }
    }
    for (const auto& b : d.atomBindings) {
        AtomBinding binding{b.atomRef,
                            b.domainToken,
                            b.sourceClass,
                            b.channelToken,
                            b.action == "press"     ? InputAction::press
                            : b.action == "release" ? InputAction::release
                                                    : InputAction::update,
                            {},
                            b.tailOnly};
        if (b.amountRange) {
            binding.amountRange = AmountMatchRange{b.amountRange->first, b.amountRange->second};
        }
        result.atomBindings.push_back(std::move(binding));
    }
    result.solverProfileRef = d.solverProfileRef;
    result.localClosePolicyToken = d.localClosePolicyToken;
    result.factBindingRefs = d.factBindingRefs;
    result.required = refs(d.requiredRefs);
    return result;
}
inline auto lowerCommon(const dto::AuthorSource& source) -> GameplaySourceDocument {
    const auto& c = source.common;
    GameplaySourceDocument result{source.sourceDocumentId, 5, 2, {}, {}, {}, {}, {}, {}, {}};
    const std::map<std::string, DeclarationKind> kinds{
        {"requirement", DeclarationKind::requirement},
        {"patternDefinition", DeclarationKind::patternDefinition},
        {"measureDefinition", DeclarationKind::measureDefinition},
        {"resourceRecord", DeclarationKind::resourceRecord},
        {"judgementDomain", DeclarationKind::judgementDomain},
        {"solverProfile", DeclarationKind::solverProfile}};
    for (const auto& d : c.declarations) {
        require(d.stableId.sourceDocumentId == source.sourceDocumentId, "declarations.stableId",
                "declaration belongs to another source document");
        LocalDeclaration row{
            stable(d.stableId), kinds.at(d.kind), d.localName, {}, refs(d.requiredRefs)};
        for (const auto& r : d.references) {
            row.references.push_back({r.scope == "sameDocument"
                                          ? ReferenceScope::sameDocument
                                          : ReferenceScope::explicitCrossDocument,
                                      r.sourceDocumentId.value_or(""), r.declarationOrdinal});
        }
        result.declarations.push_back(std::move(row));
    }
    for (const auto& r : c.resources) {
        result.resources.push_back({{r.resourceId},
                                    r.declaredCapacity,
                                    r.slotToken,
                                    r.decisionPolicyRef,
                                    r.terminalAfterTermination,
                                    TickSpan{r.declaredGapGrace},
                                    {},
                                    refs(r.requiredRefs)});
    }
    for (const auto& r : c.relations) {
        require(r.policyToken == "coordinator.policy.greedy_v1", "relations.policyToken",
                "relation must declare selected policy");
        RelationDeclaration row{RelationKind::exclusive, {r.resourceId},     {},
                                {r.policyToken, "", {}}, r.declaredCapacity, refs(r.requiredRefs)};
        for (const auto& member : r.members) {
            row.members.push_back(stable(member));
        }
        result.relations.push_back(std::move(row));
    }
    for (const auto& s : c.solverProfiles) {
        result.solverProfiles.push_back({s.solverId, s.revision, s.algorithmToken, s.objective,
                                         s.tieBreak, s.rejectIfNonUnique, refs(s.requiredRefs)});
    }
    for (const auto& f : c.factBindings) {
        result.factBindings.push_back({f});
    }
    for (const auto& d : c.judgementDomains) {
        JudgementDomainRecord row{d.domainId, d.coordinateSystemToken,
                                  {},         FrameResolution::staticDeclaration,
                                  "",         refs(d.requiredRefs)};
        for (const auto& axis : d.axes) {
            row.axes.push_back({axis.axisToken, axis.minimum, axis.maximum});
        }
        result.judgementDomains.push_back(std::move(row));
    }
    return result;
}

inline auto frozenCount(const dto::RepeatCount& count, const dto::AuthorSource& source,
                        const chart::CxtV2Invocation* invocation) -> std::uint64_t {
    if (count.literal) {
        return *count.literal;
    }
    require(count.parameter.has_value() && invocation != nullptr, "rankAssignment.radices",
            "repeat parameter is not frozen");
    const auto& parameters = invocation->parameters;
    auto binding = std::find_if(parameters.begin(), parameters.end(),
                                [&](const auto& p) { return p.id == *count.parameter; });
    std::int64_t value = 0;
    if (binding != parameters.end()) {
        require(std::holds_alternative<std::int64_t>(binding->value), "rankAssignment.radices",
                "repeat requires integer Binding");
        value = std::get<std::int64_t>(binding->value);
    } else {
        auto declared = std::find_if(source.integerDefaults.begin(), source.integerDefaults.end(),
                                     [&](const auto& d) { return d.id == *count.parameter; });
        require(declared != source.integerDefaults.end(), "rankAssignment.radices",
                "repeat parameter default is missing");
        value = declared->value;
    }
    require(value >= 0, "rankAssignment.radices", "negative repeat cardinality");
    return static_cast<std::uint64_t>(value);
}
inline auto affineRank(const dto::RankBlock& block, const RequirementIdentity& e,
                       const dto::AuthorSource& source, const chart::CxtV2Invocation* invocation)
    -> std::uint64_t {
    require(block.stride > 0 && block.nodeOrder.size() == block.radices.size(), "rankAssignment",
            "invalid affine stride or radix count");
    const dto::EmissionFamily* family = nullptr;
    for (const auto& f : source.emissionFamilies) {
        if (f.exportId != e.exportId || f.repeats.size() + 1 != e.emissionPath.size() ||
            e.emissionPath.back().nodeId != f.emitNodeId ||
            e.emissionPath.back().repeatIndex != 0) {
            continue;
        }
        bool match = true;
        for (std::size_t i = 0; i < f.repeats.size(); ++i) {
            match = match && f.repeats[i].nodeId == e.emissionPath[i].nodeId;
        }
        if (match) {
            require(family == nullptr, "rankAssignment.nodeOrder", "ambiguous emission family");
            family = &f;
        }
    }
    require(family != nullptr && family->repeats.size() == block.nodeOrder.size(),
            "rankAssignment.nodeOrder", "affine block does not cover complete Repeat ancestry");
    std::set<std::string> nodes;
    std::uint64_t index = 0;
    for (std::size_t i = 0; i < block.nodeOrder.size(); ++i) {
        const auto count = frozenCount(family->repeats[i], source, invocation);
        const auto marker = e.emissionPath[i].repeatIndex;
        require(nodes.insert(block.nodeOrder[i]).second &&
                    block.nodeOrder[i] == family->repeats[i].nodeId && block.radices[i] == count &&
                    marker > 0 && marker <= count,
                "rankAssignment.nodeOrder", "node order, marker or frozen radix mismatch");
        require(count != 0 && index <= UINT64_MAX / count, "rankAssignment",
                "mixed radix product overflow");
        index *= count;
        require(marker - 1 <= UINT64_MAX - index, "rankAssignment", "mixed radix sum overflow");
        index += marker - 1;
    }
    require(index <= (UINT64_MAX - block.base) / block.stride, "rankAssignment",
            "affine rank overflow");
    return block.base + block.stride * index;
}
inline void ranks(GameplaySourceDocument& document, const dto::AuthorSource& source,
                  const auto& findInvocation) {
    const auto& assignment = source.rankAssignment;
    std::vector<bool> usedRows(assignment.rows.size(), false),
        usedBlocks(assignment.blocks.size(), false);
    for (auto& r : document.requirements) {
        if (!r.resourceClaims.empty() &&
            r.resourceClaims[0].intent == ResourceClaimIntent::observe) {
            continue;
        }
        std::optional<ClaimPolicyDeclaration::CompetitionKey> pair;
        std::string nameSpace;
        if (assignment.mode == "explicit") {
            for (std::size_t i = 0; i < assignment.rows.size(); ++i) {
                const auto& row = assignment.rows[i];
                if (identity(row.identity) != r.identity) {
                    continue;
                }
                require(!pair && !usedRows[i], "rankAssignment.rows", "duplicate rank row");
                pair = {row.priority, row.tieRank};
                nameSpace = row.nameSpace;
                usedRows[i] = true;
            }
        } else {
            for (std::size_t i = 0; i < assignment.blocks.size(); ++i) {
                const auto& b = assignment.blocks[i];
                if (std::tie(b.invocationId, b.moduleId, b.exportId, b.requirementLocalId) !=
                    std::tie(r.identity.invocationId, r.identity.moduleId, r.identity.exportId,
                             r.identity.requirementLocalId)) {
                    continue;
                }
                require(!pair, "rankAssignment.blocks", "overlapping affine blocks");
                pair = {b.priority,
                        affineRank(b, r.identity, source, findInvocation(r.identity.invocationId))};
                nameSpace = b.nameSpace;
                usedBlocks[i] = true;
            }
        }
        require(pair.has_value(), "rankAssignment", "occupying Requirement has no rank");
        if (r.resourceClaims.empty()) {
            require(nameSpace == "@independent", "rankAssignment.namespace",
                    "independent namespace must be explicit");
            r.independentCompetition = pair;
        } else {
            require(!nameSpace.empty() && nameSpace != "@independent", "rankAssignment.namespace",
                    "real claim needs a real namespace");
            r.resourceClaims[0].claimPolicy.claimKeyToken = nameSpace;
            r.resourceClaims[0].claimPolicy.competition = pair;
        }
    }
    require(std::all_of(usedRows.begin(), usedRows.end(), [](bool used) { return used; }),
            "rankAssignment.rows", "unknown or observe rank row");
    require(std::all_of(usedBlocks.begin(), usedBlocks.end(), [](bool used) { return used; }),
            "rankAssignment.blocks", "unused affine block");
}
} // namespace cuexis::gameplay_graph_detail
