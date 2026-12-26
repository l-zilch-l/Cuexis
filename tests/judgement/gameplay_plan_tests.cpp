#include <cuexis/judgement/gameplay_plan.hpp>

#include "../../engine/judgement/src/gameplay_plan_internal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace gea1_tests {
using namespace cuexis::judgement;
using namespace cuexis::judgement::ge_a1;

auto errorContext(const cuexis::core::Error& error, std::string_view key) -> std::string {
    for (const auto& entry : error.context()) {
        if (entry.key == key)
            return entry.value;
    }
    return {};
}

auto labelSource(GeA1ValueType type, GeA1MatchLabel label) -> GeA1ValueSource {
    return GeA1ValueSource{GeA1ValueSourceKind::label, {}, type, std::nullopt, label};
}

auto resultSource(GeA1ValueType type, std::string resultId) -> GeA1ValueSource {
    return GeA1ValueSource{GeA1ValueSourceKind::result, std::move(resultId), type, std::nullopt,
                           std::nullopt};
}

auto constantSource(GeA1ValueType type, std::int64_t value) -> GeA1ValueSource {
    return GeA1ValueSource{GeA1ValueSourceKind::constant, {}, type, value, std::nullopt};
}

auto ruleTimeSource() -> GeA1TimeSource {
    return GeA1TimeSource{GeA1TimeSourceKind::ruleTime, {}, std::nullopt};
}

auto explicitTimeSource(std::int64_t timeMs) -> GeA1TimeSource {
    return GeA1TimeSource{GeA1TimeSourceKind::explicitTime, {}, timeMs};
}

auto inputTimeSource(std::string queryId) -> GeA1TimeSource {
    return GeA1TimeSource{GeA1TimeSourceKind::inputTime, std::move(queryId), std::nullopt};
}

auto resultTimeSource(std::string resultId) -> GeA1TimeSource {
    return GeA1TimeSource{GeA1TimeSourceKind::resultTime, std::move(resultId), std::nullopt};
}

auto predicateBinding(std::string id, std::string valueId, GeA1MatchLabel label,
                      std::string entityId = "A") -> GeA1Predicate {
    return GeA1Predicate{std::move(id), std::move(entityId), std::move(valueId), label};
}

template <class Instruction>
auto operation(std::string id, std::string ruleId, std::string entityId, std::int64_t timeMs,
               std::string resourceId, GeA1ResourceAccess access, Instruction instruction,
               std::uint64_t workUnits = 1) -> GeA1Operation {
    return GeA1Operation{std::move(id),
                         std::move(ruleId),
                         std::move(entityId),
                         timeMs,
                         workUnits,
                         std::move(resourceId),
                         access,
                         GeA1Instruction{std::move(instruction)}};
}

auto openRule(const std::string& suffix, const std::string& ruleId, const std::string& entityId,
              const std::string& regionStateId, const std::string& factId,
              const std::string& feedbackId) -> std::vector<GeA1Operation> {
    const auto resource = std::string{"feedback"};
    return {
        operation("open." + suffix + ".read", ruleId, entityId, 8020, resource,
                  GeA1ResourceAccess::observe,
                  GeA1ReadInput{"p2", GeA1ValueType::inputSample, GeA1WindowShape::halfOpen, 7980,
                                8020, 4, 1, 20}),
        operation("open." + suffix + ".write", ruleId, entityId, 8020, resource,
                  GeA1ResourceAccess::observe,
                  GeA1WriteState{regionStateId, GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()}),
        operation("open." + suffix + ".fact", ruleId, entityId, 8020, resource,
                  GeA1ResourceAccess::occupy,
                  GeA1CommitFact{factId, "region.opened", GeA1FactKind::regionState,
                                 GeA1ValueType::factToken, 1,
                                 labelSource(GeA1ValueType::factToken, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()}),
        operation("open." + suffix + ".feedback", ruleId, entityId, 8020, resource,
                  GeA1ResourceAccess::occupy,
                  GeA1EmitFeedback{feedbackId, factId, "region.feedback", 2}),
    };
}

auto targetRule(const std::string& suffix, const std::string& ruleId, const std::string& entityId,
                const std::string& regionStateId, const std::string& targetStateId,
                const std::string& factId, const std::string& feedbackId)
    -> std::vector<GeA1Operation> {
    const auto resource = std::string{"feedback"};
    auto result = std::vector<GeA1Operation>{};
    for (const auto* port : {"p1", "p2", "p3"}) {
        const auto portName = std::string{port};
        result.push_back(operation("target." + suffix + "." + portName, ruleId, entityId, 9020,
                                   resource, GeA1ResourceAccess::observe,
                                   GeA1ReadInput{portName, GeA1ValueType::inputSample,
                                                 GeA1WindowShape::halfOpen, 8980, 9020, 4, 1, 20}));
    }
    result.push_back(operation("target." + suffix + ".state", ruleId, entityId, 9020, resource,
                               GeA1ResourceAccess::observe,
                               GeA1ReadState{regionStateId, GeA1ValueType::stateValue,
                                             GeA1WindowShape::singlePoint, 8020, 8020}));
    result.push_back(
        operation("target." + suffix + ".write", ruleId, entityId, 9020, resource,
                  GeA1ResourceAccess::observe,
                  GeA1WriteState{targetStateId, GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()}));
    result.push_back(operation(
        "target." + suffix + ".fact", ruleId, entityId, 9020, resource, GeA1ResourceAccess::occupy,
        GeA1CommitFact{factId, "target.hit", GeA1FactKind::targetOutcome, GeA1ValueType::factToken,
                       3, labelSource(GeA1ValueType::factToken, GeA1MatchLabel::timeFound),
                       ruleTimeSource()}));
    result.push_back(operation("target." + suffix + ".feedback", ruleId, entityId, 9020, resource,
                               GeA1ResourceAccess::occupy,
                               GeA1EmitFeedback{feedbackId, factId, "target.feedback", 4}));
    return result;
}

auto coverageRule() -> GeA1Operation {
    return operation("coverage.read", "coverage.rule", {}, 8020, "feedback",
                     GeA1ResourceAccess::observe,
                     GeA1ReadInput{"p4", GeA1ValueType::inputSample, GeA1WindowShape::halfOpen,
                                   7980, 8020, 4, 1, 20});
}

auto appendOperations(std::vector<GeA1Operation>& target, std::vector<GeA1Operation> source)
    -> void {
    for (auto& operationValue : source)
        target.push_back(std::move(operationValue));
}

auto callOperation(std::string id, std::string callerRule, std::int64_t timeMs,
                   std::string calleeRule) -> GeA1Operation {
    return operation(std::move(id), std::move(callerRule), {}, timeMs, {},
                     GeA1ResourceAccess::observe, GeA1CallRule{std::move(calleeRule)}, 0);
}

auto expectedRequirements(bool named) -> std::vector<GeA1Requirement> {
    std::vector<GeA1Requirement> result;
    const auto add = [&](std::string_view kind, std::initializer_list<std::string_view> ids) {
        for (const auto id : ids)
            result.push_back(GeA1Requirement{std::string{kind}, std::string{id}});
    };
    add("entity", {"direct:A", "cxt:first-chart/S/target"});
    add("port", {"p1", "p2", "p3", "p4"});
    add("state",
        {"state.direct.region", "state.direct.target", "state.cxt.region", "state.cxt.target"});
    add("resource", {"feedback"});
    add("block", {"open", "target", "no_open"});
    add("branch", {"open.next", "target.next"});
    add("fact", {"fact.open.direct", "fact.open.cxt", "fact.hit.direct", "fact.hit.cxt"});
    add("premise", {"input.confirmation_ms", "resource.feedback.slots"});
    if (named)
        add("rule", {"open.direct", "open.cxt", "target.direct", "target.cxt"});
    add("operation", {"open.direct.read",     "open.direct.write",  "open.direct.fact",
                      "open.direct.feedback", "open.cxt.read",      "open.cxt.write",
                      "open.cxt.fact",        "open.cxt.feedback",  "target.direct.p1",
                      "target.direct.p2",     "target.direct.p3",   "target.direct.state",
                      "target.direct.write",  "target.direct.fact", "target.direct.feedback",
                      "target.cxt.p1",        "target.cxt.p2",      "target.cxt.p3",
                      "target.cxt.state",     "target.cxt.write",   "target.cxt.fact",
                      "target.cxt.feedback",  "coverage.read"});
    if (named)
        add("operation",
            {"call.open.direct", "call.open.cxt", "call.target.direct", "call.target.cxt"});
    std::sort(result.begin(), result.end());
    return result;
}

auto expectedBounds(bool named) -> GeA1DerivedBounds {
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 23;
    bounds.values[budgetIndex(GeA1BudgetDimension::stateHistory)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 36;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDisorder)] = 9;
    bounds.values[budgetIndex(GeA1BudgetDimension::confirmationLag)] = 180;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingEvents)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 36;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 44;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = named ? 3312 : 2928;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = named ? 2768 : 2384;
    bounds.values[budgetIndex(GeA1BudgetDimension::snapshotMemory)] = 128;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 23;
    return bounds;
}

auto firstChartPlan(bool named, bool withDebug = false) -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = named ? "plan.gea1.first-chart.named" : "plan.gea1.first-chart.inline";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {
        GeA1Entity{"A", GeA1EntityKind::direct, {}, {}},
        GeA1Entity{"S/target", GeA1EntityKind::cxt, "first-chart", "S/target"},
    };
    plan.body.ports = {
        GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p2", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p3", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p4", GeA1ValueType::inputSample, "input.confirmation_ms"},
    };
    plan.body.states = {
        GeA1State{"state.direct.region", "A", "region", GeA1ValueType::stateValue, "open.direct",
                  8020},
        GeA1State{"state.direct.target", "A", "target", GeA1ValueType::stateValue, "target.direct",
                  9020},
        GeA1State{"state.cxt.region", "S/target", "region", GeA1ValueType::stateValue, "open.cxt",
                  8020},
        GeA1State{"state.cxt.target", "S/target", "target", GeA1ValueType::stateValue, "target.cxt",
                  9020},
    };
    plan.body.resources = {
        GeA1Resource{"feedback", 4, "resource.feedback.slots"},
    };

    const auto makeOpenDirect = [&]() {
        return openRule("direct", "open.direct", "A", "state.direct.region", "fact.open.direct",
                        "feedback.open.direct");
    };
    const auto makeOpenCxt = [&]() {
        return openRule("cxt", "open.cxt", "S/target", "state.cxt.region", "fact.open.cxt",
                        "feedback.open.cxt");
    };
    const auto makeTargetDirect = [&]() {
        return targetRule("direct", "target.direct", "A", "state.direct.region",
                          "state.direct.target", "fact.hit.direct", "feedback.hit.direct");
    };
    const auto makeTargetCxt = [&]() {
        return targetRule("cxt", "target.cxt", "S/target", "state.cxt.region", "state.cxt.target",
                          "fact.hit.cxt", "feedback.hit.cxt");
    };

    if (named) {
        plan.body.namedRules = {
            GeA1NamedRule{"open.direct", makeOpenDirect()},
            GeA1NamedRule{"open.cxt", makeOpenCxt()},
            GeA1NamedRule{"target.direct", makeTargetDirect()},
            GeA1NamedRule{"target.cxt", makeTargetCxt()},
        };
        GeA1ExecutionBlock openBlock;
        openBlock.id = "open";
        openBlock.operations = {
            callOperation("call.open.direct", "caller.open", 8020, "open.direct"),
            callOperation("call.open.cxt", "caller.open", 8020, "open.cxt"),
        };
        openBlock.branches = {GeA1BranchEdge{"open.next", "target"}};
        GeA1ExecutionBlock targetBlock;
        targetBlock.id = "target";
        targetBlock.operations = {
            callOperation("call.target.direct", "caller.target", 9020, "target.direct"),
            callOperation("call.target.cxt", "caller.target", 9020, "target.cxt"),
        };
        targetBlock.branches = {GeA1BranchEdge{"target.next", "no_open"}};
        GeA1ExecutionBlock noOpenBlock;
        noOpenBlock.id = "no_open";
        noOpenBlock.operations = {coverageRule()};
        plan.body.blocks = {std::move(openBlock), std::move(targetBlock), std::move(noOpenBlock)};
    } else {
        GeA1ExecutionBlock openBlock;
        openBlock.id = "open";
        appendOperations(openBlock.operations, makeOpenDirect());
        appendOperations(openBlock.operations, makeOpenCxt());
        openBlock.branches = {GeA1BranchEdge{"open.next", "target"}};
        GeA1ExecutionBlock targetBlock;
        targetBlock.id = "target";
        appendOperations(targetBlock.operations, makeTargetDirect());
        appendOperations(targetBlock.operations, makeTargetCxt());
        targetBlock.branches = {GeA1BranchEdge{"target.next", "no_open"}};
        GeA1ExecutionBlock noOpenBlock;
        noOpenBlock.id = "no_open";
        noOpenBlock.operations = {coverageRule()};
        plan.body.blocks = {std::move(openBlock), std::move(targetBlock), std::move(noOpenBlock)};
    }
    plan.body.entryBlockId = "open";
    plan.evidence.requirements = expectedRequirements(named);
    plan.evidence.declaredUpperBounds = expectedBounds(named);
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.confirmation_ms", 20, "milliseconds", "product.first-chart"},
        GeA1ExternalPremise{"resource.feedback.slots", 4, "slots", "product.first-chart"},
    };
    if (withDebug) {
        plan.debugMapping = GeA1DebugMapping{"gea1.candidate.debug.v1",
                                             {{"open.direct.read", "first_chart.gea1.cpp", 16},
                                              {"target.direct.p3", "first_chart.gea1.cpp", 42}}};
    }
    return plan;
}

auto targetFor(const GeA1DerivedBounds& bounds) -> GeA1TargetConfiguration {
    GeA1TargetConfiguration target;
    target.name = "headless-t02-candidate-fixture";
    target.facts = {GeA1TargetFact{"input.confirmation_ms", 20},
                    GeA1TargetFact{"resource.feedback.slots", 4}};
    target.memoryModel = GeA1MemoryModel{64, 32, 64, 32, 96, 24, 32, 16};
    target.maxExpansionOperations = 4096;
    target.limits.reserve(kGeA1BudgetDimensionCount);
    for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
        const auto dimension = static_cast<GeA1BudgetDimension>(index);
        target.limits.push_back(GeA1BudgetLimit{dimension, bounds.values[index]});
    }
    return target;
}

auto findNamedOperation(GeA1Plan& plan, std::string_view ruleId, std::string_view operationId)
    -> GeA1Operation* {
    for (auto& rule : plan.body.namedRules) {
        if (rule.id != ruleId)
            continue;
        for (auto& operationValue : rule.operations) {
            if (operationValue.id == operationId)
                return &operationValue;
        }
    }
    return nullptr;
}

auto findBlockOperation(GeA1Plan& plan, std::string_view blockId, std::string_view operationId)
    -> GeA1Operation* {
    for (auto& block : plan.body.blocks) {
        if (block.id != blockId)
            continue;
        for (auto& operationValue : block.operations) {
            if (operationValue.id == operationId)
                return &operationValue;
        }
    }
    return nullptr;
}

auto containsRequirement(const std::vector<GeA1Requirement>& requirements, std::string_view kind,
                         std::string_view id) -> bool {
    return std::any_of(requirements.begin(), requirements.end(), [&](const auto& requirement) {
        return requirement.kind == kind && requirement.id == id;
    });
}

auto typedFirstChartPlan(bool named, bool withDebug) -> GeA1Plan;
auto typedBounds(bool named) -> GeA1DerivedBounds;
auto typedTargetFor(const GeA1DerivedBounds& bounds) -> GeA1TargetConfiguration;

} // namespace gea1_tests

TEST_CASE("GE-A1 candidate plan preflights every branch and keeps direct/CXT and named/inline "
          "equivalence separate from debug mapping",
          "[judgement][ge-a1][t-02][positive][differential]") {
    using namespace gea1_tests;
    auto plan = firstChartPlan(true, false);
    auto target = targetFor(expectedBounds(true));
    auto prepared = preparePlan(plan, target);
    REQUIRE(prepared);
    const auto& summary = prepared->summary();
    CHECK_FALSE(summary.scoreProduced);
    CHECK(summary.scoringMode == GeA1ScoringMode::unscored);
    CHECK_FALSE(summary.debugMappingPresent);
    CHECK(summary.requirements == expectedRequirements(true));
    CHECK(summary.upperBounds == expectedBounds(true));
    REQUIRE(summary.premises.size() == 2);
    CHECK(summary.premises[0].key == "input.confirmation_ms");
    CHECK(summary.premises[0].requiredValue == 20);
    CHECK(summary.premises[0].targetValue == 20);
    CHECK(summary.premises[1].key == "resource.feedback.slots");
    CHECK(summary.premises[1].requiredValue == 4);
    CHECK(summary.budgets.size() == kGeA1BudgetDimensionCount);
    const auto advance =
        std::find_if(summary.budgets.begin(), summary.budgets.end(), [](const auto& value) {
            return value.dimension == GeA1BudgetDimension::advanceWork;
        });
    REQUIRE(advance != summary.budgets.end());
    CHECK(advance->computedUpperBound == 23);
    CHECK(advance->limit == 23);
    CHECK(advance->verdict == GeA1BudgetVerdict::atLimit);

    auto debugPlan = firstChartPlan(true, true);
    auto debugPrepared = preparePlan(debugPlan, target);
    REQUIRE(debugPrepared);
    CHECK(debugPrepared->summary().debugMappingPresent);
    CHECK(debugPrepared->candidateFingerprint() == prepared->candidateFingerprint());
    CHECK(debugPrepared->summary().requirements == summary.requirements);
    CHECK(debugPrepared->summary().upperBounds == summary.upperBounds);

    auto directCxt = diffDirectAndCxt(*prepared);
    REQUIRE(directCxt);
    CHECK(directCxt->equivalent);
    CHECK(directCxt->identityDistinctionVerified);
    CHECK(directCxt->stateIsolationVerified);
    CHECK(directCxt->mismatches.empty());

    auto inlinePlan = firstChartPlan(false, false);
    auto inlineTarget = targetFor(expectedBounds(false));
    auto inlinePrepared = preparePlan(inlinePlan, inlineTarget);
    REQUIRE(inlinePrepared);
    auto namedInline = diffNamedAndInline(*prepared, *inlinePrepared);
    REQUIRE(namedInline);
    CHECK(namedInline->equivalent);
    CHECK(namedInline->stateIsolationVerified);
    CHECK(namedInline->mismatches.empty());

    auto narrowed = firstChartPlan(true, false);
    auto* cxtP1 = findNamedOperation(narrowed, "target.cxt", "target.cxt.p1");
    REQUIRE(cxtP1 != nullptr);
    auto& cxtRead = std::get<GeA1ReadInput>(cxtP1->instruction);
    cxtRead.startMs = 8990;
    cxtRead.endMs = 9010;
    auto narrowedPrepared = preparePlan(narrowed, target);
    REQUIRE(narrowedPrepared);
    auto narrowedDiff = diffDirectAndCxt(*narrowedPrepared);
    REQUIRE(narrowedDiff);
    CHECK_FALSE(narrowedDiff->equivalent);
    REQUIRE_FALSE(narrowedDiff->mismatches.empty());
    CHECK(narrowedDiff->mismatches.front().aspect == "query_range");

    auto narrowedInline = firstChartPlan(false, false);
    auto* inlineCxtP1 = findBlockOperation(narrowedInline, "target", "target.cxt.p1");
    REQUIRE(inlineCxtP1 != nullptr);
    auto& inlineRead = std::get<GeA1ReadInput>(inlineCxtP1->instruction);
    inlineRead.startMs = 8990;
    inlineRead.endMs = 9010;
    auto narrowedInlinePrepared = preparePlan(narrowedInline, inlineTarget);
    REQUIRE(narrowedInlinePrepared);
    auto narrowedInlineDiff = diffNamedAndInline(*prepared, *narrowedInlinePrepared);
    REQUIRE(narrowedInlineDiff);
    CHECK_FALSE(narrowedInlineDiff->equivalent);
    REQUIRE_FALSE(narrowedInlineDiff->mismatches.empty());
    CHECK(narrowedInlineDiff->mismatches.front().aspect == "query_range");

    auto stateResultPlan = firstChartPlan(true, false);
    auto* stateRead = findNamedOperation(stateResultPlan, "target.direct", "target.direct.state");
    REQUIRE(stateRead != nullptr);
    std::get<GeA1ReadState>(stateRead->instruction).resultId = "region.direct.result";
    auto stateResultPrepared = preparePlan(stateResultPlan, target);
    REQUIRE(stateResultPrepared);
    const auto& stateTrace = stateResultPrepared->summary().semanticTrace;
    const auto stateAction =
        std::find_if(stateTrace.begin(), stateTrace.end(), [](const auto& action) {
            return action.kind == "state.read" && action.resultId == "region.direct.result";
        });
    REQUIRE(stateAction != stateTrace.end());
    CHECK(stateAction->definitionSource == "operation:target.direct.state@rule:target.direct");
}

TEST_CASE("GE-A1 candidate budgets accept L-1 and L, reject L+1, and detect uint64 overflow",
          "[judgement][ge-a1][t-02][budget][boundary]") {
    using namespace gea1_tests;
    const auto baseline = firstChartPlan(true, false);
    const auto target = targetFor(expectedBounds(true));
    const auto atLimit = preparePlan(baseline, target);
    REQUIRE(atLimit);
    const auto atLimitBudget = std::find_if(
        atLimit->summary().budgets.begin(), atLimit->summary().budgets.end(),
        [](const auto& value) { return value.dimension == GeA1BudgetDimension::advanceWork; });
    REQUIRE(atLimitBudget != atLimit->summary().budgets.end());
    CHECK(atLimitBudget->computedUpperBound == 23);
    CHECK(atLimitBudget->limit == 23);
    CHECK(atLimitBudget->verdict == GeA1BudgetVerdict::atLimit);

    auto below = baseline;
    auto* belowOp = findNamedOperation(below, "open.direct", "open.direct.read");
    REQUIRE(belowOp != nullptr);
    belowOp->workUnits = 0;
    below.evidence.declaredUpperBounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 22;
    auto belowResult = preparePlan(below, target);
    REQUIRE(belowResult);
    const auto belowBudget = std::find_if(
        belowResult->summary().budgets.begin(), belowResult->summary().budgets.end(),
        [](const auto& value) { return value.dimension == GeA1BudgetDimension::advanceWork; });
    REQUIRE(belowBudget != belowResult->summary().budgets.end());
    CHECK(belowBudget->computedUpperBound == 22);
    CHECK(belowBudget->verdict == GeA1BudgetVerdict::withinLimit);

    auto above = baseline;
    auto* aboveOp = findNamedOperation(above, "open.direct", "open.direct.read");
    REQUIRE(aboveOp != nullptr);
    aboveOp->workUnits = 2;
    above.evidence.declaredUpperBounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 24;
    auto aboveResult = preparePlan(above, target);
    REQUIRE_FALSE(aboveResult);
    CHECK(aboveResult.error().code() == "gea1.plan.budget.exceeded");
    CHECK(errorContext(aboveResult.error(), "category") == "budget_exceeded");
    CHECK(errorContext(aboveResult.error(), "budget.dimension") == "advanceWork");
    CHECK(errorContext(aboveResult.error(), "budget.limit") == "23");
    CHECK(errorContext(aboveResult.error(), "budget.computed") == "24");

    auto overflow = baseline;
    auto* overflowOp = findNamedOperation(overflow, "open.direct", "open.direct.read");
    REQUIRE(overflowOp != nullptr);
    overflowOp->workUnits = std::numeric_limits<std::uint64_t>::max();
    auto overflowResult = preparePlan(overflow, target);
    REQUIRE_FALSE(overflowResult);
    CHECK(overflowResult.error().code() == "gea1.plan.budget.overflow");
    CHECK(errorContext(overflowResult.error(), "category") == "budget_exceeded");
    CHECK(errorContext(overflowResult.error(), "budget.dimension") == "advanceWork");
}

TEST_CASE("GE-A1 candidate publication keeps A intact when a real prepare of invalid B fails",
          "[judgement][ge-a1][t-02][atomic][candidate-publication]") {
    using namespace gea1_tests;
    const auto target = targetFor(expectedBounds(true));
    GeA1PlanPublication publication;
    auto planA = firstChartPlan(true, false);
    planA.identity = "plan.gea1.candidate.A";
    REQUIRE(prepareInto(publication, planA, target));
    const auto* activeAfterA = publication.active();
    REQUIRE(activeAfterA != nullptr);
    const auto identityAfterA = std::string{activeAfterA->identity()};
    const auto fingerprintAfterA = std::string{activeAfterA->candidateFingerprint()};
    const auto requirementsAfterA = activeAfterA->summary().requirements;
    const auto boundsAfterA = activeAfterA->summary().upperBounds;
    const auto traceSizeAfterA = activeAfterA->summary().semanticTrace.size();

    auto planB = firstChartPlan(true, false);
    planB.identity = "plan.gea1.candidate.B";
    planB.body.blocks.front().branches.front().id = "candidate.b.branch";
    planB.body.blocks.front().branches.front().targetBlockId = "candidate.b.missing";
    auto rejected = prepareInto(publication, planB, target);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "gea1.plan.target.missing");
    CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
    CHECK(publication.active() == activeAfterA);
    REQUIRE(publication.active() != nullptr);
    CHECK(publication.active()->identity() == identityAfterA);
    CHECK(publication.active()->candidateFingerprint() == fingerprintAfterA);
    CHECK(publication.active()->summary().requirements == requirementsAfterA);
    CHECK(publication.active()->summary().upperBounds == boundsAfterA);
    CHECK(publication.active()->summary().semanticTrace.size() == traceSizeAfterA);
    CHECK_FALSE(containsRequirement(publication.active()->summary().requirements, "branch",
                                    "candidate.b.branch"));
}

TEST_CASE("GE-A1 candidate preflight rejects invalid types, causality, resources, evidence and "
          "unsupported operations with stable diagnostic categories",
          "[judgement][ge-a1][t-02][negative]") {
    using namespace gea1_tests;
    const auto baseline = firstChartPlan(true, false);
    const auto baselineTarget = targetFor(expectedBounds(true));
    const auto expectRejection = [&](const GeA1Plan& plan, const GeA1TargetConfiguration& target,
                                     std::string_view code, std::string_view category) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == category);
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
        return rejected.error();
    };

    SECTION("unknown execution layer version") {
        auto plan = baseline;
        plan.versions.replaySpec = "replay.unknown.v9";
        auto error = expectRejection(plan, baselineTarget, "gea1.plan.version.unsupported",
                                     "ambiguous_migration");
        CHECK(errorContext(error, "field.path") == "/versions.replaySpec");
    }
    SECTION("unknown operation token") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        value->instruction = GeA1UnsupportedOperation{"v9.rotate"};
        auto error = expectRejection(plan, baselineTarget, "gea1.plan.operation.unknown",
                                     "unknown_capability");
        CHECK(errorContext(error, "capabilityId") == "v9.rotate");
        auto repeated = preparePlan(plan, baselineTarget);
        REQUIRE_FALSE(repeated);
        CHECK(repeated.error().code() == error.code());
        CHECK(repeated.error().message() == error.message());
    }
    SECTION("known operation outside the GE-A1 entry") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        value->instruction = GeA1UnsupportedOperation{"v1.host.callback"};
        auto error = expectRejection(plan, baselineTarget, "gea1.plan.operation.unsupported",
                                     "capability_disabled");
        CHECK(errorContext(error, "capabilityId") == "v1.host.callback");
        CHECK(errorContext(error, "remediation") == "GE-B");
    }
    SECTION("missing logical port") {
        auto plan = baseline;
        plan.body.ports.erase(std::remove_if(plan.body.ports.begin(), plan.body.ports.end(),
                                             [](const auto& port) { return port.id == "p1"; }),
                              plan.body.ports.end());
        expectRejection(plan, baselineTarget, "gea1.plan.type.port_missing", "invalid_relation");
    }
    SECTION("port value type mismatch") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.p1");
        REQUIRE(value != nullptr);
        std::get<GeA1ReadInput>(value->instruction).type = GeA1ValueType::boolean;
        expectRejection(plan, baselineTarget, "gea1.plan.type.port", "invalid_relation");
    }
    SECTION("static query reaches into the future") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.p3");
        REQUIRE(value != nullptr);
        value->logicalTimeMs = 9000;
        expectRejection(plan, baselineTarget, "gea1.plan.query.future", "invalid_relation");
    }
    SECTION("single-point window must be exact") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        std::get<GeA1ReadInput>(value->instruction).shape = GeA1WindowShape::singlePoint;
        expectRejection(plan, baselineTarget, "gea1.plan.query.window", "invalid_relation");
    }
    SECTION("state read is not strictly earlier than its rule time") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.state");
        REQUIRE(value != nullptr);
        value->logicalTimeMs = 8020;
        auto& read = std::get<GeA1ReadState>(value->instruction);
        read.startMs = 8010;
        read.endMs = 8010;
        expectRejection(plan, baselineTarget, "gea1.plan.state.not_earlier", "invalid_relation");
    }
    SECTION("second writer conflicts with the declared owner") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.write");
        REQUIRE(value != nullptr);
        value->ruleId = "intruder.rule";
        expectRejection(plan, baselineTarget, "gea1.plan.state.multiple_writers",
                        "invalid_relation");
    }
    SECTION("missing resource") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.fact");
        REQUIRE(value != nullptr);
        value->resourceId = "missing.resource";
        expectRejection(plan, baselineTarget, "gea1.plan.resource.missing", "invalid_relation");
    }
    SECTION("exclusive resource capacity is too small") {
        auto plan = baseline;
        plan.body.resources.front().capacity = 3;
        expectRejection(plan, baselineTarget, "gea1.plan.resource.capacity", "invalid_relation");
    }
    SECTION("feedback precedes or coincides with its fact") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.feedback");
        REQUIRE(value != nullptr);
        std::get<GeA1EmitFeedback>(value->instruction).publicationOrdinal = 1;
        expectRejection(plan, baselineTarget, "gea1.plan.feedback.order", "invalid_relation");
    }
    SECTION("scoring operation in an unscored plan") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        value->instruction = GeA1ScoreUpdate{1};
        expectRejection(plan, baselineTarget, "gea1.plan.score.forbidden", "capability_disabled");
    }
    SECTION("missing external premise in the product evidence") {
        auto plan = baseline;
        plan.evidence.externalPremises.erase(
            std::remove_if(
                plan.evidence.externalPremises.begin(), plan.evidence.externalPremises.end(),
                [](const auto& premise) { return premise.key == "resource.feedback.slots"; }),
            plan.evidence.externalPremises.end());
        auto error = expectRejection(plan, baselineTarget, "gea1.plan.external_premise.missing",
                                     "invalid_relation");
        CHECK(errorContext(error, "field.path") ==
              "/evidence/externalPremises/resource.feedback.slots");
    }
    SECTION("target configuration fails a declared external premise") {
        auto target = baselineTarget;
        for (auto& fact : target.facts) {
            if (fact.key == "input.confirmation_ms")
                fact.value = 19;
        }
        expectRejection(baseline, target, "gea1.plan.external_premise.target_insufficient",
                        "invalid_relation");
    }
    SECTION("unrun branch operation is omitted from verification evidence") {
        auto plan = baseline;
        plan.evidence.requirements.erase(
            std::remove_if(plan.evidence.requirements.begin(), plan.evidence.requirements.end(),
                           [](const auto& requirement) {
                               return requirement.kind == "operation" &&
                                      requirement.id == "coverage.read";
                           }),
            plan.evidence.requirements.end());
        auto error =
            expectRejection(plan, baselineTarget, "gea1.plan.evidence.requirement.mismatch",
                            "identity_closure_incomplete");
        CHECK(errorContext(error, "expected") == "operation:coverage.read");
    }
    SECTION("verification evidence underclaims a worst-case bound") {
        auto plan = baseline;
        plan.evidence.declaredUpperBounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 21;
        auto error = expectRejection(plan, baselineTarget, "gea1.plan.evidence.bound_mismatch",
                                     "invalid_relation");
        CHECK(errorContext(error, "expected") == "23");
        CHECK(errorContext(error, "actual") == "21");
    }
    SECTION("cross-entity state write is rejected before it can leak direct/CXT facts") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.cxt", "open.cxt.write");
        REQUIRE(value != nullptr);
        value->entityId = "A";
        expectRejection(plan, baselineTarget, "gea1.plan.state.scope", "invalid_relation");
    }
    SECTION("declared external premise is weaker than the body requirement") {
        auto plan = baseline;
        plan.evidence.externalPremises[0].requiredValue = 19;
        auto error =
            expectRejection(plan, baselineTarget, "gea1.plan.external_premise.claim_insufficient",
                            "invalid_relation");
        CHECK(errorContext(error, "expected") == "20");
        CHECK(errorContext(error, "actual") == "19");
    }
    SECTION("target configuration omits a required finite budget limit") {
        auto target = baselineTarget;
        target.limits.erase(std::remove_if(target.limits.begin(), target.limits.end(),
                                           [](const auto& limit) {
                                               return limit.dimension ==
                                                      GeA1BudgetDimension::advanceWork;
                                           }),
                            target.limits.end());
        expectRejection(baseline, target, "gea1.plan.budget.limit_missing", "invalid_relation");
    }
    SECTION("uncalled named rule remains in the delivered body") {
        auto plan = baseline;
        plan.body.namedRules.push_back(GeA1NamedRule{
            "unused.rule",
            {operation("unused.op", "unused.rule", {}, 8020, "", GeA1ResourceAccess::observe,
                       GeA1ReadInput{"p4", GeA1ValueType::inputSample, GeA1WindowShape::halfOpen,
                                     7980, 8020, 4, 1, 20})}});
        expectRejection(plan, baselineTarget, "gea1.plan.control.unreachable", "invalid_relation");
    }
    SECTION("transparent named call cannot hide unaccounted work") {
        auto plan = baseline;
        auto* value = findBlockOperation(plan, "open", "call.open.direct");
        REQUIRE(value != nullptr);
        value->workUnits = 1;
        expectRejection(plan, baselineTarget, "gea1.plan.operation.unsupported",
                        "capability_disabled");
    }
    SECTION("empty state operation entity cannot bypass scope isolation") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.state");
        REQUIRE(value != nullptr);
        value->entityId.clear();
        expectRejection(plan, baselineTarget, "gea1.plan.state.scope", "invalid_relation");
    }
    SECTION("empty fact commit entity cannot bypass fact isolation") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.fact");
        REQUIRE(value != nullptr);
        value->entityId.clear();
        expectRejection(plan, baselineTarget, "gea1.plan.state.scope", "invalid_relation");
    }
    SECTION("empty feedback entity cannot bypass fact isolation") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.feedback");
        REQUIRE(value != nullptr);
        value->entityId.clear();
        expectRejection(plan, baselineTarget, "gea1.plan.state.scope", "invalid_relation");
    }
    SECTION("empty occupied resource cannot bypass capacity accounting") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "target.direct", "target.direct.fact");
        REQUIRE(value != nullptr);
        value->resourceId.clear();
        value->resourceAccess = GeA1ResourceAccess::occupy;
        expectRejection(plan, baselineTarget, "gea1.plan.resource.missing", "invalid_relation");
    }
    SECTION("input density participates in the target external premise check") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        std::get<GeA1ReadInput>(value->instruction).maxObservations = 21;
        plan.evidence.declaredUpperBounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] =
            49;
        auto target = baselineTarget;
        for (auto& limit : target.limits) {
            if (limit.dimension == GeA1BudgetDimension::inputDensity)
                limit.limit = 49;
        }
        auto error = expectRejection(plan, target, "gea1.plan.external_premise.claim_insufficient",
                                     "invalid_relation");
        CHECK(errorContext(error, "expected") == "21");
        CHECK(errorContext(error, "actual") == "20");
    }
    SECTION("input disorder participates in the target external premise check") {
        auto plan = baseline;
        auto* value = findNamedOperation(plan, "open.direct", "open.direct.read");
        REQUIRE(value != nullptr);
        std::get<GeA1ReadInput>(value->instruction).maxOutOfOrder = 21;
        plan.evidence.declaredUpperBounds.values[budgetIndex(GeA1BudgetDimension::inputDisorder)] =
            28;
        auto target = baselineTarget;
        for (auto& limit : target.limits) {
            if (limit.dimension == GeA1BudgetDimension::inputDisorder)
                limit.limit = 28;
        }
        auto error = expectRejection(plan, target, "gea1.plan.external_premise.claim_insufficient",
                                     "invalid_relation");
        CHECK(errorContext(error, "expected") == "21");
        CHECK(errorContext(error, "actual") == "20");
    }
}

TEST_CASE("GE-A1 candidate accepts empty half-open windows and state reads ending at caller time",
          "[judgement][ge-a1][t-02][window][positive]") {
    using namespace gea1_tests;
    const auto target = targetFor(expectedBounds(true));

    auto emptyWindow = firstChartPlan(true, false);
    auto* inputRead = findNamedOperation(emptyWindow, "open.direct", "open.direct.read");
    REQUIRE(inputRead != nullptr);
    auto& emptyRead = std::get<GeA1ReadInput>(inputRead->instruction);
    emptyRead.startMs = 8020;
    emptyRead.endMs = 8020;
    REQUIRE(preparePlan(emptyWindow, target));

    auto boundary = firstChartPlan(true, false);
    auto* stateRead = findNamedOperation(boundary, "target.direct", "target.direct.state");
    REQUIRE(stateRead != nullptr);
    auto& read = std::get<GeA1ReadState>(stateRead->instruction);
    read.shape = GeA1WindowShape::halfOpen;
    read.startMs = 8020;
    read.endMs = 9020;
    REQUIRE(preparePlan(boundary, target));

    auto backwards = firstChartPlan(true, false);
    auto* invalidRead = findNamedOperation(backwards, "open.direct", "open.direct.read");
    REQUIRE(invalidRead != nullptr);
    auto& invalidWindow = std::get<GeA1ReadInput>(invalidRead->instruction);
    invalidWindow.startMs = 8021;
    invalidWindow.endMs = 8020;
    auto rejected = preparePlan(backwards, target);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "gea1.plan.query.window");
}

TEST_CASE("GE-A1 named/inline differential closes fact IDs, branch reconnection and path "
          "publication order",
          "[judgement][ge-a1][t-02][differential][closure]") {
    using namespace gea1_tests;
    const auto namedTarget = targetFor(expectedBounds(true));
    const auto inlineTarget = targetFor(expectedBounds(false));
    auto namedPrepared = preparePlan(firstChartPlan(true, false), namedTarget);
    REQUIRE(namedPrepared);
    auto inlinePrepared = preparePlan(firstChartPlan(false, false), inlineTarget);
    REQUIRE(inlinePrepared);
    const auto hasMismatch = [](const GeA1DiffResult& result, std::string_view aspect) {
        return std::any_of(result.mismatches.begin(), result.mismatches.end(),
                           [&](const auto& mismatch) { return mismatch.aspect == aspect; });
    };

    auto renamedPlan = firstChartPlan(true, false);
    auto* factOperation = findNamedOperation(renamedPlan, "open.direct", "open.direct.fact");
    REQUIRE(factOperation != nullptr);
    std::get<GeA1CommitFact>(factOperation->instruction).factId = "fact.open.direct.renamed";
    auto* feedbackOperation =
        findNamedOperation(renamedPlan, "open.direct", "open.direct.feedback");
    REQUIRE(feedbackOperation != nullptr);
    std::get<GeA1EmitFeedback>(feedbackOperation->instruction).factId = "fact.open.direct.renamed";
    for (auto& requirement : renamedPlan.evidence.requirements) {
        if (requirement.kind == "fact" && requirement.id == "fact.open.direct")
            requirement.id = "fact.open.direct.renamed";
    }
    std::sort(renamedPlan.evidence.requirements.begin(), renamedPlan.evidence.requirements.end());
    auto renamedPrepared = preparePlan(renamedPlan, namedTarget);
    REQUIRE(renamedPrepared);
    auto identityDiff = diffNamedAndInline(*renamedPrepared, *inlinePrepared);
    REQUIRE(identityDiff);
    CHECK_FALSE(identityDiff->equivalent);
    CHECK(hasMismatch(*identityDiff, "fact_identity"));

    auto rewiredNamed =
        preparePlan(typedFirstChartPlan(true, false), typedTargetFor(typedBounds(true)));
    REQUIRE(rewiredNamed);
    auto rewiredPlan = typedFirstChartPlan(false, false);
    auto& branches = rewiredPlan.body.blocks.front().branches;
    REQUIRE(branches.size() == 3);
    branches[1].targetBlockId = "idle";
    GeA1ExecutionBlock idle;
    idle.id = "idle";
    idle.branches = {GeA1BranchEdge{"idle.coverage", "coverage"}};
    rewiredPlan.body.blocks.insert(rewiredPlan.body.blocks.begin() + 3, std::move(idle));
    rewiredPlan.evidence.requirements.push_back(GeA1Requirement{"block", "idle"});
    rewiredPlan.evidence.requirements.push_back(GeA1Requirement{"branch", "idle.coverage"});
    std::sort(rewiredPlan.evidence.requirements.begin(), rewiredPlan.evidence.requirements.end());
    auto rewiredBounds = typedBounds(false);
    ++rewiredBounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)];
    ++rewiredBounds.values[budgetIndex(GeA1BudgetDimension::productMemory)];
    rewiredPlan.evidence.declaredUpperBounds = rewiredBounds;
    auto rewiredPrepared = preparePlan(rewiredPlan, typedTargetFor(rewiredBounds));
    REQUIRE(rewiredPrepared);
    auto branchDiff = diffNamedAndInline(*rewiredNamed, *rewiredPrepared);
    REQUIRE(branchDiff);
    CHECK_FALSE(branchDiff->equivalent);
    CHECK(hasMismatch(*branchDiff, "branch_reconnection"));

    auto reorderedPublicationPlan = firstChartPlan(false, false);
    auto* commitOperation =
        findBlockOperation(reorderedPublicationPlan, "target", "target.direct.fact");
    REQUIRE(commitOperation != nullptr);
    std::get<GeA1CommitFact>(commitOperation->instruction).publicationOrdinal = 4;
    auto* orderFeedback =
        findBlockOperation(reorderedPublicationPlan, "target", "target.direct.feedback");
    REQUIRE(orderFeedback != nullptr);
    std::get<GeA1EmitFeedback>(orderFeedback->instruction).publicationOrdinal = 5;
    auto reorderedPrepared = preparePlan(reorderedPublicationPlan, inlineTarget);
    REQUIRE(reorderedPrepared);
    auto orderDiff = diffNamedAndInline(*namedPrepared, *reorderedPrepared);
    REQUIRE(orderDiff);
    CHECK_FALSE(orderDiff->equivalent);
    CHECK(hasMismatch(*orderDiff, "publication_order"));
}

TEST_CASE("GE-A1 candidate handles deep acyclic named and block graphs without host recursion",
          "[judgement][ge-a1][t-02][graph][iterative]") {
    using namespace gea1_tests;
    constexpr std::size_t depth = 8192;
    constexpr auto maximum = std::numeric_limits<std::uint64_t>::max();

    auto target = []() {
        GeA1TargetConfiguration value;
        value.name = "deep-acyclic-candidate";
        value.memoryModel = GeA1MemoryModel{1, 1, 1, 1, 1, 1, 1, 1};
        value.maxExpansionOperations = depth + 1U;
        for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index)
            value.limits.push_back(
                GeA1BudgetLimit{static_cast<GeA1BudgetDimension>(index), maximum});
        return value;
    }();

    GeA1Plan named;
    named.identity = "plan.gea1.deep.named";
    named.body.ports = {GeA1InputPort{"p", GeA1ValueType::inputSample, "input.deep"}};
    named.body.namedRules.reserve(depth);
    for (std::size_t index = 0; index < depth; ++index) {
        GeA1NamedRule rule;
        rule.id = "rule." + std::to_string(index);
        if (index + 1U < depth) {
            rule.operations.push_back(callOperation("call." + std::to_string(index), rule.id, 0,
                                                    "rule." + std::to_string(index + 1U)));
        } else {
            rule.operations.push_back(
                operation("leaf.operation", rule.id, {}, 0, "", GeA1ResourceAccess::observe,
                          GeA1ReadInput{"p", GeA1ValueType::inputSample, GeA1WindowShape::halfOpen,
                                        0, 0, 1, 0, 0}));
        }
        named.body.namedRules.push_back(std::move(rule));
    }
    GeA1ExecutionBlock entryBlock;
    entryBlock.id = "entry";
    entryBlock.operations = {callOperation("call.entry", "caller", 0, "rule.0")};
    named.body.blocks = {std::move(entryBlock)};
    named.body.entryBlockId = "entry";
    named.evidence.requirements = {GeA1Requirement{"port", "p"}, GeA1Requirement{"block", "entry"},
                                   GeA1Requirement{"premise", "input.deep"},
                                   GeA1Requirement{"operation", "call.entry"}};
    for (const auto& rule : named.body.namedRules) {
        named.evidence.requirements.push_back(GeA1Requirement{"rule", rule.id});
        for (const auto& value : rule.operations)
            named.evidence.requirements.push_back(GeA1Requirement{"operation", value.id});
    }
    std::sort(named.evidence.requirements.begin(), named.evidence.requirements.end());
    named.evidence.externalPremises = {
        GeA1ExternalPremise{"input.deep", 1, "observations", "deep-test"}};
    target.facts = {GeA1TargetFact{"input.deep", 1}};
    auto namedRejected = preparePlan(named, target);
    REQUIRE_FALSE(namedRejected);
    CHECK(namedRejected.error().code() == "gea1.plan.evidence.bound_mismatch");

    GeA1Plan blocks;
    blocks.identity = "plan.gea1.deep.blocks";
    blocks.body.blocks.reserve(depth);
    for (std::size_t index = 0; index < depth; ++index) {
        GeA1ExecutionBlock block;
        block.id = "block." + std::to_string(index);
        if (index + 1U < depth) {
            block.branches.push_back(GeA1BranchEdge{"edge." + std::to_string(index),
                                                    "block." + std::to_string(index + 1U)});
        }
        blocks.evidence.requirements.push_back(GeA1Requirement{"block", block.id});
        for (const auto& branch : block.branches)
            blocks.evidence.requirements.push_back(GeA1Requirement{"branch", branch.id});
        blocks.body.blocks.push_back(std::move(block));
    }
    blocks.body.entryBlockId = "block.0";
    std::sort(blocks.evidence.requirements.begin(), blocks.evidence.requirements.end());
    target.facts.clear();
    auto blocksRejected = preparePlan(blocks, target);
    REQUIRE_FALSE(blocksRejected);
    CHECK(blocksRejected.error().code() == "gea1.plan.evidence.bound_mismatch");
}

namespace gea1_tests {

auto typedDispatchOperations() -> std::vector<GeA1Operation> {
    return {
        operation("typed.observe", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1Observe{"q.target",
                              {"p1", "p2", "p3"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              8980,
                              9020,
                              4,
                              1,
                              20,
                              GeA1ReadMode::incrementalObserve}),
        operation("typed.atleast", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"at.least.one", "q.target", std::int64_t{1}}),
        operation("typed.exactly", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1Exactly{"exact.one", "q.target", std::int64_t{1}}),
        operation("typed.observe.open", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1Observe{"q.open",
                              {"p2"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              7980,
                              8020,
                              4,
                              1,
                              20,
                              GeA1ReadMode::incrementalObserve}),
        operation("typed.atleast.open", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"open.one", "q.open", std::int64_t{1}}),
        operation("typed.match.bool", "rule.dispatch", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1Match{"open.one", GeA1ValueType::boolean}),
    };
}

auto typedEarliestOperations() -> std::vector<GeA1Operation> {
    return {
        operation("typed.write.region", "rule.earliest", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1WriteState{"state.A.region", GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()}),
        operation("typed.commit.opened", "rule.earliest", "A", 9020, "",
                  GeA1ResourceAccess::observe,
                  GeA1CommitFact{"fact.opened", "region.opened", GeA1FactKind::regionState,
                                 GeA1ValueType::factToken, 1,
                                 labelSource(GeA1ValueType::factToken, GeA1MatchLabel::stateOn),
                                 inputTimeSource("q.open")}),
        operation("typed.feedback.opened", "rule.earliest", "A", 9020, "",
                  GeA1ResourceAccess::observe,
                  GeA1EmitFeedback{"feedback.opened", "fact.opened", "region.feedback", 2}),
        operation("typed.earliest", "rule.earliest", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1EarliestTime{"earliest.target",
                                   "q.target",
                                   std::int64_t{9001},
                                   {{"p1", 8980, 9001, 9001, "input.confirmation_ms"},
                                    {"p2", 8980, 9001, 9001, "input.confirmation_ms"},
                                    {"p3", 8980, 9001, 9001, "input.confirmation_ms"}}}),
        operation("typed.match.time", "rule.earliest", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1Match{"earliest.target", GeA1ValueType::timeMilliseconds}),
    };
}

auto typedCalcOperations() -> std::vector<GeA1Operation> {
    return {
        operation(
            "typed.subtract", "rule.calc", "A", 9020, "", GeA1ResourceAccess::observe,
            GeA1Subtract{
                "delta",
                GeA1TimeOperand{"earliest.target", std::nullopt, GeA1ValueType::timeMilliseconds},
                GeA1TimeOperand{{}, std::int64_t{9000}, GeA1ValueType::timeMilliseconds}}),
        operation("typed.write.target", "rule.calc", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1WriteState{"state.A.target", GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()}),
        operation("typed.commit.hit", "rule.calc", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1CommitFact{"fact.hit", "target.hit", GeA1FactKind::targetOutcome,
                                 GeA1ValueType::durationMilliseconds, 3,
                                 resultSource(GeA1ValueType::durationMilliseconds, "delta"),
                                 resultTimeSource("earliest.target")}),
        operation("typed.feedback.hit", "rule.calc", "A", 9020, "", GeA1ResourceAccess::observe,
                  GeA1EmitFeedback{"feedback.hit", "fact.hit", "target.feedback", 4}),
    };
}

auto typedCoverageOperations() -> std::vector<GeA1Operation> {
    return {
        operation("typed.coverage.observe", "rule.coverage", "A", 8020, "",
                  GeA1ResourceAccess::observe,
                  GeA1Observe{"q.coverage",
                              {"p4"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              7980,
                              8020,
                              4,
                              1,
                              20,
                              GeA1ReadMode::incrementalObserve}),
        operation("typed.coverage.atleast", "rule.coverage", "A", 8020, "",
                  GeA1ResourceAccess::observe,
                  GeA1AtLeast{"coverage.any", "q.coverage", std::int64_t{0}}),
    };
}

auto typedRequirements(bool named) -> std::vector<GeA1Requirement> {
    std::vector<GeA1Requirement> result;
    const auto add = [&](std::string_view kind, std::initializer_list<std::string_view> ids) {
        for (const auto id : ids)
            result.push_back(GeA1Requirement{std::string{kind}, std::string{id}});
    };
    add("entity", {"direct:A"});
    add("port", {"p1", "p2", "p3", "p4"});
    add("state", {"state.A.region", "state.A.target"});
    add("block", {"dispatch", "earliest", "calc", "coverage"});
    add("branch", {"dispatch.true", "dispatch.false", "dispatch.gap", "earliest.found",
                   "earliest.empty", "earliest.gap"});
    add("predicate",
        {"predicate.dispatch.true", "predicate.dispatch.false", "predicate.dispatch.gap",
         "predicate.earliest.found", "predicate.earliest.empty", "predicate.earliest.gap"});
    add("fact", {"fact.opened", "fact.hit"});
    add("operation",
        {"typed.observe", "typed.atleast", "typed.exactly", "typed.observe.open",
         "typed.atleast.open", "typed.match.bool", "typed.write.region", "typed.commit.opened",
         "typed.feedback.opened", "typed.earliest", "typed.match.time", "typed.subtract",
         "typed.write.target", "typed.commit.hit", "typed.feedback.hit", "typed.coverage.observe",
         "typed.coverage.atleast"});
    add("premise", {"input.confirmation_ms"});
    if (named) {
        add("rule", {"rule.dispatch", "rule.earliest", "rule.calc", "rule.coverage"});
        add("operation", {"call.dispatch", "call.earliest", "call.calc", "call.coverage"});
    }
    std::sort(result.begin(), result.end());
    return result;
}

auto typedBounds(bool named) -> GeA1DerivedBounds {
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 15;
    bounds.values[budgetIndex(GeA1BudgetDimension::stateHistory)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 12;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDisorder)] = 3;
    bounds.values[budgetIndex(GeA1BudgetDimension::confirmationLag)] = 60;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingEvents)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 12;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 14;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = named ? 36 : 32;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = named ? 29 : 25;
    bounds.values[budgetIndex(GeA1BudgetDimension::snapshotMemory)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 15;
    return bounds;
}

auto typedTargetFor(const GeA1DerivedBounds& bounds) -> GeA1TargetConfiguration {
    GeA1TargetConfiguration target;
    target.name = "headless-typed-t02-fixture";
    target.facts = {GeA1TargetFact{"input.confirmation_ms", 20}};
    target.memoryModel = GeA1MemoryModel{1, 1, 1, 1, 1, 1, 1, 1};
    target.maxExpansionOperations = 64;
    target.limits.reserve(kGeA1BudgetDimensionCount);
    for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
        const auto dimension = static_cast<GeA1BudgetDimension>(index);
        target.limits.push_back(GeA1BudgetLimit{dimension, bounds.values[index]});
    }
    return target;
}

auto typedFirstChartPlan(bool named = false, bool withDebug = false) -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = named ? "plan.gea1.typed.named" : "plan.gea1.typed.inline";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.ports = {
        GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p2", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p3", GeA1ValueType::inputSample, "input.confirmation_ms"},
        GeA1InputPort{"p4", GeA1ValueType::inputSample, "input.confirmation_ms"},
    };
    plan.body.states = {
        GeA1State{
            "state.A.region", "A", "region", GeA1ValueType::stateValue, "rule.earliest", 9020, {}},
        GeA1State{
            "state.A.target", "A", "target", GeA1ValueType::stateValue, "rule.calc", 9020, {}},
    };
    plan.body.predicates = {
        predicateBinding("predicate.dispatch.true", "open.one", GeA1MatchLabel::booleanTrue),
        predicateBinding("predicate.dispatch.false", "open.one", GeA1MatchLabel::booleanFalse),
        predicateBinding("predicate.dispatch.gap", "open.one", GeA1MatchLabel::booleanGap),
        predicateBinding("predicate.earliest.found", "earliest.target", GeA1MatchLabel::timeFound),
        predicateBinding("predicate.earliest.empty", "earliest.target", GeA1MatchLabel::timeEmpty),
        predicateBinding("predicate.earliest.gap", "earliest.target", GeA1MatchLabel::timeGap),
    };

    GeA1ExecutionBlock dispatch;
    dispatch.id = "dispatch";
    dispatch.branches = {
        GeA1BranchEdge{"dispatch.true", "earliest", "predicate.dispatch.true",
                       GeA1MatchLabel::booleanTrue, false},
        GeA1BranchEdge{"dispatch.false", "coverage", "predicate.dispatch.false",
                       GeA1MatchLabel::booleanFalse, false},
        GeA1BranchEdge{"dispatch.gap", "coverage", "predicate.dispatch.gap",
                       GeA1MatchLabel::booleanGap, false},
    };
    GeA1ExecutionBlock earliest;
    earliest.id = "earliest";
    earliest.branches = {
        GeA1BranchEdge{"earliest.found", "calc", "predicate.earliest.found",
                       GeA1MatchLabel::timeFound, false},
        GeA1BranchEdge{"earliest.empty", "coverage", "predicate.earliest.empty",
                       GeA1MatchLabel::timeEmpty, false},
        GeA1BranchEdge{"earliest.gap", "coverage", "predicate.earliest.gap",
                       GeA1MatchLabel::timeGap, false},
    };
    GeA1ExecutionBlock calc;
    calc.id = "calc";
    GeA1ExecutionBlock coverage;
    coverage.id = "coverage";

    if (named) {
        plan.body.namedRules = {
            GeA1NamedRule{"rule.dispatch", typedDispatchOperations()},
            GeA1NamedRule{"rule.earliest", typedEarliestOperations()},
            GeA1NamedRule{"rule.calc", typedCalcOperations()},
            GeA1NamedRule{"rule.coverage", typedCoverageOperations()},
        };
        dispatch.operations = {
            callOperation("call.dispatch", "caller.dispatch", 9020, "rule.dispatch")};
        earliest.operations = {
            callOperation("call.earliest", "caller.earliest", 9020, "rule.earliest")};
        calc.operations = {callOperation("call.calc", "caller.calc", 9020, "rule.calc")};
        coverage.operations = {
            callOperation("call.coverage", "caller.coverage", 8020, "rule.coverage")};
    } else {
        dispatch.operations = typedDispatchOperations();
        earliest.operations = typedEarliestOperations();
        calc.operations = typedCalcOperations();
        coverage.operations = typedCoverageOperations();
    }
    plan.body.blocks = {std::move(dispatch), std::move(earliest), std::move(calc),
                        std::move(coverage)};
    plan.body.entryBlockId = "dispatch";
    plan.evidence.requirements = typedRequirements(named);
    plan.evidence.declaredUpperBounds = typedBounds(named);
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.confirmation_ms", 20, "milliseconds",
                            "product.typed-first-chart"},
    };
    if (withDebug) {
        plan.debugMapping =
            GeA1DebugMapping{"gea1.candidate.debug.v1",
                             {{"typed.observe", "typed_first_chart.gea1.cpp", 17},
                              {"typed.subtract", "typed_first_chart.gea1.cpp", 44}}};
    }
    return plan;
}

auto findTypedAction(const GeA1PreflightSummary& summary, std::string_view kind,
                     std::string_view resultOrValue) -> const GeA1NormalizedAction* {
    const auto action = std::find_if(
        summary.semanticTrace.begin(), summary.semanticTrace.end(), [&](const auto& value) {
            return value.kind == kind &&
                   (value.resultId == resultOrValue || value.matchedValueId == resultOrValue);
        });
    return action == summary.semanticTrace.end() ? nullptr : &*action;
}

auto findTypedActionByInstruction(const GeA1PreflightSummary& summary, std::string_view kind,
                                  std::string_view instructionId) -> const GeA1NormalizedAction* {
    const auto action = std::find_if(
        summary.semanticTrace.begin(), summary.semanticTrace.end(), [&](const auto& value) {
            return value.kind == kind && value.instructionId == instructionId;
        });
    return action == summary.semanticTrace.end() ? nullptr : &*action;
}

auto hasTypedMismatch(const GeA1DiffResult& result, std::string_view aspect) -> bool {
    return std::any_of(result.mismatches.begin(), result.mismatches.end(),
                       [&](const auto& mismatch) { return mismatch.aspect == aspect; });
}

auto stateMatchRequirements() -> std::vector<GeA1Requirement> {
    std::vector<GeA1Requirement> result;
    result.push_back(GeA1Requirement{"block", "dispatch"});
    result.push_back(GeA1Requirement{"branch", "state.gap"});
    result.push_back(GeA1Requirement{"branch", "state.off"});
    result.push_back(GeA1Requirement{"branch", "state.on"});
    result.push_back(GeA1Requirement{"entity", "direct:A"});
    result.push_back(GeA1Requirement{"operation", "state.phase.match"});
    result.push_back(GeA1Requirement{"operation", "state.phase.read"});
    result.push_back(GeA1Requirement{"operation", "state.phase.write"});
    result.push_back(GeA1Requirement{"predicate", "predicate.state.off"});
    result.push_back(GeA1Requirement{"predicate", "predicate.state.on"});
    result.push_back(GeA1Requirement{"predicate", "predicate.state.gap"});
    result.push_back(GeA1Requirement{"state", "state.A.phase"});
    std::sort(result.begin(), result.end());
    return result;
}

auto stateMatchBounds() -> GeA1DerivedBounds {
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 3;
    bounds.values[budgetIndex(GeA1BudgetDimension::stateHistory)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 6;
    bounds.values[budgetIndex(GeA1BudgetDimension::snapshotMemory)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 3;
    return bounds;
}

auto stateMatchPlan() -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = "plan.gea1.typed.state-match";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.states = {
        GeA1State{"state.A.phase",
                  "A",
                  "phase",
                  GeA1ValueType::stateValue,
                  "rule.state.write",
                  8020,
                  {GeA1MatchLabel::stateOff, GeA1MatchLabel::stateOn, GeA1MatchLabel::stateGap}}};
    plan.body.predicates = {
        predicateBinding("predicate.state.off", "state.phase.value", GeA1MatchLabel::stateOff),
        predicateBinding("predicate.state.on", "state.phase.value", GeA1MatchLabel::stateOn),
        predicateBinding("predicate.state.gap", "state.phase.value", GeA1MatchLabel::stateGap),
    };

    GeA1ExecutionBlock dispatch;
    dispatch.id = "dispatch";
    dispatch.operations = {
        operation("state.phase.write", "rule.state.write", "A", 8020, "",
                  GeA1ResourceAccess::observe,
                  GeA1WriteState{"state.A.phase", GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOff),
                                 ruleTimeSource()}),
        operation("state.phase.read", "rule.state.dispatch", "A", 9020, "",
                  GeA1ResourceAccess::observe,
                  GeA1ReadState{"state.A.phase", GeA1ValueType::stateValue,
                                GeA1WindowShape::singlePoint, 8020, 8020, "state.phase.value"}),
        operation("state.phase.match", "rule.state.dispatch", "A", 9020, "",
                  GeA1ResourceAccess::observe,
                  GeA1Match{"state.phase.value", GeA1ValueType::stateValue})};
    dispatch.branches = {
        GeA1BranchEdge{"state.off", {}, "predicate.state.off", GeA1MatchLabel::stateOff, true},
        GeA1BranchEdge{"state.on", {}, "predicate.state.on", GeA1MatchLabel::stateOn, true},
        GeA1BranchEdge{"state.gap", {}, "predicate.state.gap", GeA1MatchLabel::stateGap, true}};
    plan.body.blocks = {std::move(dispatch)};
    plan.body.entryBlockId = "dispatch";
    plan.evidence.requirements = stateMatchRequirements();
    plan.evidence.declaredUpperBounds = stateMatchBounds();
    return plan;
}

auto identityDiffRequirements() -> std::vector<GeA1Requirement> {
    std::vector<GeA1Requirement> result;
    const auto add = [&](std::string_view kind, std::initializer_list<std::string_view> ids) {
        for (const auto id : ids)
            result.push_back(GeA1Requirement{std::string{kind}, std::string{id}});
    };
    add("entity", {"direct:A", "cxt:test/S/target"});
    add("port", {"p1"});
    add("block", {"main"});
    add("fact", {"fact.a", "fact.b", "fact.cxt.a", "fact.cxt.b"});
    add("operation", {"a.observe", "a.atleast", "a.commit.one", "a.commit.two", "a.feedback.one",
                      "a.feedback.two", "c.observe", "c.atleast", "c.commit.one", "c.commit.two",
                      "c.feedback.one", "c.feedback.two"});
    add("premise", {"input.test"});
    std::sort(result.begin(), result.end());
    return result;
}

auto identityDiffBounds() -> GeA1DerivedBounds {
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 12;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingEvents)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 16;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 19;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 16;
    bounds.values[budgetIndex(GeA1BudgetDimension::snapshotMemory)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 12;
    return bounds;
}

auto targetForBounds(const GeA1DerivedBounds& bounds,
                     std::initializer_list<GeA1TargetFact> facts = {}) -> GeA1TargetConfiguration {
    GeA1TargetConfiguration target;
    target.name = "headless-identity-t02-fixture";
    target.facts = facts;
    target.memoryModel = GeA1MemoryModel{1, 1, 1, 1, 1, 1, 1, 1};
    target.maxExpansionOperations = 64;
    for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
        const auto dimension = static_cast<GeA1BudgetDimension>(index);
        target.limits.push_back(GeA1BudgetLimit{dimension, bounds.values[index]});
    }
    return target;
}

auto identityDiffPlan() -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = "plan.gea1.identity.differential";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}},
                          GeA1Entity{"S/target", GeA1EntityKind::cxt, "test", "S/target"}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.test"}};

    const auto observe = [](std::string id, std::string queryId, std::string entityId) {
        return operation(std::move(id), "rule.identity", std::move(entityId), 1000, "",
                         GeA1ResourceAccess::observe,
                         GeA1Observe{std::move(queryId),
                                     {"p1"},
                                     GeA1ValueType::inputSample,
                                     GeA1WindowShape::halfOpen,
                                     0,
                                     1000,
                                     4,
                                     0,
                                     0,
                                     GeA1ReadMode::incrementalObserve});
    };
    const auto commit = [](std::string id, std::string factId, std::string entityId,
                           std::uint64_t ordinal, GeA1MatchLabel label) {
        return operation(std::move(id), "rule.identity", std::move(entityId), 1000, "",
                         GeA1ResourceAccess::observe,
                         GeA1CommitFact{std::move(factId), "identity.fact",
                                        GeA1FactKind::regionState, GeA1ValueType::factToken,
                                        ordinal, labelSource(GeA1ValueType::factToken, label),
                                        ruleTimeSource()});
    };
    const auto feedback = [](std::string id, std::string factId, std::string entityId,
                             std::uint64_t ordinal) {
        auto eventId = id + ".event";
        return operation(
            std::move(id), "rule.identity", std::move(entityId), 1000, "",
            GeA1ResourceAccess::observe,
            GeA1EmitFeedback{std::move(eventId), std::move(factId), "identity.feedback", ordinal});
    };

    GeA1ExecutionBlock main;
    main.id = "main";
    main.operations = {
        observe("a.observe", "q.a", "A"),
        operation("a.atleast", "rule.identity", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"a.ready", "q.a", std::int64_t{1}}),
        commit("a.commit.one", "fact.a", "A", 1, GeA1MatchLabel::stateOn),
        commit("a.commit.two", "fact.b", "A", 2, GeA1MatchLabel::stateOff),
        feedback("a.feedback.one", "fact.a", "A", 3),
        feedback("a.feedback.two", "fact.b", "A", 4),
        observe("c.observe", "q.c", "S/target"),
        operation("c.atleast", "rule.identity", "S/target", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"c.ready", "q.c", std::int64_t{1}}),
        commit("c.commit.one", "fact.cxt.a", "S/target", 1, GeA1MatchLabel::stateOn),
        commit("c.commit.two", "fact.cxt.b", "S/target", 2, GeA1MatchLabel::stateOff),
        feedback("c.feedback.one", "fact.cxt.a", "S/target", 3),
        feedback("c.feedback.two", "fact.cxt.b", "S/target", 4),
    };
    plan.body.blocks = {std::move(main)};
    plan.body.entryBlockId = "main";
    plan.evidence.requirements = identityDiffRequirements();
    plan.evidence.declaredUpperBounds = identityDiffBounds();
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.test", 4, "observations", "identity-test"}};
    return plan;
}

auto exclusiveStateReadPlan() -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = "plan.gea1.state.exclusive-read";
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.test"}};
    plan.body.states = {
        GeA1State{"state.A.s", "A", "s", GeA1ValueType::stateValue, "rule.write", 1000, {}}};
    plan.body.predicates = {
        predicateBinding("predicate.exclusive.true", "ready", GeA1MatchLabel::booleanTrue),
        predicateBinding("predicate.exclusive.false", "ready", GeA1MatchLabel::booleanFalse),
        predicateBinding("predicate.exclusive.gap", "ready", GeA1MatchLabel::booleanGap),
    };

    GeA1ExecutionBlock entry;
    entry.id = "entry";
    entry.operations = {
        operation("entry.observe", "rule.entry", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Observe{"q",
                              {"p1"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              0,
                              1000,
                              1,
                              0,
                              0,
                              GeA1ReadMode::incrementalObserve}),
        operation("entry.atleast", "rule.entry", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"ready", "q", std::int64_t{1}}),
        operation("entry.match", "rule.entry", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Match{"ready", GeA1ValueType::boolean}),
    };
    entry.branches = {
        GeA1BranchEdge{"entry.true", "write", "predicate.exclusive.true",
                       GeA1MatchLabel::booleanTrue, false},
        GeA1BranchEdge{"entry.false", "idle", "predicate.exclusive.false",
                       GeA1MatchLabel::booleanFalse, false},
        GeA1BranchEdge{"entry.gap", "idle", "predicate.exclusive.gap", GeA1MatchLabel::booleanGap,
                       false},
    };

    GeA1ExecutionBlock write;
    write.id = "write";
    write.operations = {
        operation("write.state", "rule.write", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1WriteState{"state.A.s", GeA1ValueType::stateValue,
                                 labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOn),
                                 ruleTimeSource()})};
    write.branches = {GeA1BranchEdge{"write.join", "join"}};

    GeA1ExecutionBlock idle;
    idle.id = "idle";
    idle.branches = {GeA1BranchEdge{"idle.join", "join"}};

    GeA1ExecutionBlock join;
    join.id = "join";
    join.operations = {
        operation("join.read", "rule.read", "A", 2000, "", GeA1ResourceAccess::observe,
                  GeA1ReadState{"state.A.s", GeA1ValueType::stateValue,
                                GeA1WindowShape::singlePoint, 1000, 1000, "read.result"})};

    plan.body.blocks = {std::move(entry), std::move(write), std::move(idle), std::move(join)};
    plan.body.entryBlockId = "entry";
    return plan;
}

auto inputTimeProofPlan() -> GeA1Plan {
    GeA1Plan plan;
    plan.identity = "plan.gea1.input-time.proof";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.proof"}};
    plan.body.predicates = {
        predicateBinding("predicate.proof.true", "ready", GeA1MatchLabel::booleanTrue),
        predicateBinding("predicate.proof.false", "ready", GeA1MatchLabel::booleanFalse),
        predicateBinding("predicate.proof.gap", "ready", GeA1MatchLabel::booleanGap),
    };

    GeA1ExecutionBlock choose;
    choose.id = "choose";
    choose.operations = {
        operation("choose.observe", "rule.proof", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Observe{"q.open",
                              {"p1"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              0,
                              1000,
                              1,
                              0,
                              0,
                              GeA1ReadMode::incrementalObserve}),
        operation("choose.atleast", "rule.proof", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"ready", "q.open", std::int64_t{1}}),
        operation("choose.match", "rule.proof", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Match{"ready", GeA1ValueType::boolean}),
    };
    choose.branches = {
        GeA1BranchEdge{"choose.true", "proof", "predicate.proof.true", GeA1MatchLabel::booleanTrue,
                       false},
        GeA1BranchEdge{
            "choose.false", {}, "predicate.proof.false", GeA1MatchLabel::booleanFalse, true},
        GeA1BranchEdge{"choose.gap", {}, "predicate.proof.gap", GeA1MatchLabel::booleanGap, true},
    };
    GeA1ExecutionBlock proof;
    proof.id = "proof";
    proof.branches = {GeA1BranchEdge{"proof.join", "join"}};
    GeA1ExecutionBlock join;
    join.id = "join";
    join.operations = {
        operation("join.commit", "rule.proof", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1CommitFact{"fact.proof", "proof.fact", GeA1FactKind::regionState,
                                 GeA1ValueType::factToken, 1,
                                 labelSource(GeA1ValueType::factToken, GeA1MatchLabel::stateOn),
                                 inputTimeSource("q.open")})};
    plan.body.blocks = {std::move(choose), std::move(proof), std::move(join)};
    plan.body.entryBlockId = "choose";
    plan.evidence.requirements = {
        GeA1Requirement{"block", "choose"},
        GeA1Requirement{"block", "proof"},
        GeA1Requirement{"block", "join"},
        GeA1Requirement{"branch", "choose.true"},
        GeA1Requirement{"branch", "choose.false"},
        GeA1Requirement{"branch", "choose.gap"},
        GeA1Requirement{"branch", "proof.join"},
        GeA1Requirement{"entity", "direct:A"},
        GeA1Requirement{"fact", "fact.proof"},
        GeA1Requirement{"operation", "choose.observe"},
        GeA1Requirement{"operation", "choose.atleast"},
        GeA1Requirement{"operation", "choose.match"},
        GeA1Requirement{"operation", "join.commit"},
        GeA1Requirement{"port", "p1"},
        GeA1Requirement{"predicate", "predicate.proof.true"},
        GeA1Requirement{"predicate", "predicate.proof.false"},
        GeA1Requirement{"predicate", "predicate.proof.gap"},
        GeA1Requirement{"premise", "input.proof"},
    };
    std::sort(plan.evidence.requirements.begin(), plan.evidence.requirements.end());
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingEvents)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 11;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 9;
    bounds.values[budgetIndex(GeA1BudgetDimension::snapshotMemory)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 4;
    plan.evidence.declaredUpperBounds = bounds;
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.proof", 1, "observations", "input-time-proof-test"}};
    return plan;
}

} // namespace gea1_tests
TEST_CASE("GE-A1 finite typed first-chart plan records queries, results, thresholds, targets and "
          "match labels across named and inline forms",
          "[judgement][ge-a1][t-02][finite-values][positive][differential]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    auto inlinePrepared = preparePlan(typedFirstChartPlan(false, false), target);
    REQUIRE(inlinePrepared);
    const auto& summary = inlinePrepared->summary();
    REQUIRE(summary.requirements == typedRequirements(false));
    CHECK(summary.upperBounds == typedBounds(false));
    CHECK_FALSE(inlinePrepared->candidateFingerprint().empty());

    const auto* observe = findTypedAction(summary, "query.observe", "q.target");
    REQUIRE(observe != nullptr);
    CHECK(observe->type == GeA1ValueType::observationDependency);
    CHECK(observe->eventType == GeA1ValueType::inputSample);
    CHECK(observe->shape == GeA1WindowShape::halfOpen);
    CHECK(observe->startMs == 8980);
    CHECK(observe->endMs == 9020);
    CHECK(observe->readMode == GeA1ReadMode::incrementalObserve);
    CHECK(observe->maxObservations == 4);
    CHECK(observe->maxOutOfOrder == 1);
    CHECK(observe->confirmationLagMs == 20);
    CHECK(observe->coveragePremises == std::vector<std::string>{"input.confirmation_ms"});
    CHECK(observe->definitionSource == "operation:typed.observe@rule:rule.dispatch");
    REQUIRE(observe->operands.size() == 3);
    CHECK(observe->operands[0].reference == "p1");
    CHECK(observe->operands[1].reference == "p2");
    CHECK(observe->operands[2].reference == "p3");

    const auto* atLeast = findTypedAction(summary, "bool.at_least", "at.least.one");
    REQUIRE(atLeast != nullptr);
    CHECK(atLeast->type == GeA1ValueType::boolean);
    CHECK(atLeast->comparison == "at_least");
    CHECK(atLeast->threshold == 1);
    REQUIRE(atLeast->operands.size() == 1);
    CHECK(atLeast->operands[0].role == "query");
    CHECK(atLeast->operands[0].reference == "q.target");
    CHECK(atLeast->definitionSource == "operation:typed.atleast@rule:rule.dispatch");

    const auto* exactly = findTypedAction(summary, "bool.exactly", "exact.one");
    REQUIRE(exactly != nullptr);
    CHECK(exactly->comparison == "exactly");
    CHECK(exactly->threshold == 1);
    REQUIRE(exactly->operands.size() == 1);
    CHECK(exactly->operands[0].reference == "q.target");

    const auto* earliest = findTypedAction(summary, "time.earliest", "earliest.target");
    REQUIRE(earliest != nullptr);
    CHECK(earliest->type == GeA1ValueType::timeMilliseconds);
    CHECK(earliest->definitionSource == "operation:typed.earliest@rule:rule.earliest");
    CHECK(earliest->resultMinimumTimeMs == 8980);
    CHECK(earliest->resultMaximumTimeMs == 9019);
    CHECK(earliest->resultCanBeFound == std::optional<bool>{true});
    REQUIRE(earliest->operands.size() == 1);
    CHECK(earliest->operands[0].reference == "q.target");
    CHECK(earliest->earliestCandidateTimeMs == 9001);
    REQUIRE(earliest->earliestCoverage.size() == 3);
    CHECK(earliest->earliestCoverage[0].portId == "p1");
    CHECK(earliest->earliestCoverage[0].prefixStartMs == 8980);
    CHECK(earliest->earliestCoverage[0].prefixEndMs == 9001);
    CHECK(earliest->earliestCoverage[0].confirmationBoundaryMs == 9001);
    CHECK(earliest->earliestCoverage[0].premiseKey == "input.confirmation_ms");
    CHECK(earliest->coveragePremises == std::vector<std::string>{"input.confirmation_ms"});

    const auto* subtract = findTypedAction(summary, "duration.subtract", "delta");
    REQUIRE(subtract != nullptr);
    CHECK(subtract->type == GeA1ValueType::durationMilliseconds);
    CHECK(subtract->targetTimeMs == 9000);
    CHECK(subtract->definitionSource == "operation:typed.subtract@rule:rule.calc");
    REQUIRE(subtract->operands.size() == 2);
    CHECK(subtract->operands[0].role == "minuend");
    CHECK(subtract->operands[0].reference == "earliest.target");
    CHECK_FALSE(subtract->operands[0].constantMs.has_value());
    CHECK(subtract->operands[1].role == "target");
    CHECK(subtract->operands[1].reference.empty());
    CHECK(subtract->operands[1].constantMs == 9000);
    CHECK(subtract->resultMinimumDurationMs == -20);
    CHECK(subtract->resultMaximumDurationMs == 19);

    const auto* booleanMatch = findTypedAction(summary, "control.match", "open.one");
    REQUIRE(booleanMatch != nullptr);
    CHECK(booleanMatch->type == GeA1ValueType::boolean);
    REQUIRE(booleanMatch->matchBranches.size() == 3);
    CHECK(booleanMatch->matchBranches[0].predicateId == "predicate.dispatch.true");
    CHECK(booleanMatch->matchBranches[0].label == GeA1MatchLabel::booleanTrue);
    CHECK(booleanMatch->matchBranches[0].targetBlockId == "earliest");
    CHECK(booleanMatch->matchBranches[1].label == GeA1MatchLabel::booleanFalse);
    CHECK(booleanMatch->matchBranches[1].targetBlockId == "coverage");
    CHECK(booleanMatch->matchBranches[2].label == GeA1MatchLabel::booleanGap);

    const auto* timeMatch = findTypedAction(summary, "control.match", "earliest.target");
    REQUIRE(timeMatch != nullptr);
    CHECK(timeMatch->type == GeA1ValueType::timeMilliseconds);
    REQUIRE(timeMatch->matchBranches.size() == 3);
    CHECK(timeMatch->matchBranches[0].predicateId == "predicate.earliest.found");
    CHECK(timeMatch->matchBranches[0].label == GeA1MatchLabel::timeFound);
    CHECK(timeMatch->matchBranches[0].targetBlockId == "calc");
    CHECK(timeMatch->matchBranches[1].label == GeA1MatchLabel::timeEmpty);
    CHECK(timeMatch->matchBranches[2].label == GeA1MatchLabel::timeGap);

    const auto* regionWrite =
        findTypedActionByInstruction(summary, "state.write", "state.A.region");
    REQUIRE(regionWrite != nullptr);
    CHECK(regionWrite->valueSource == std::optional<GeA1ValueSource>{labelSource(
                                          GeA1ValueType::stateValue, GeA1MatchLabel::stateOn)});
    CHECK(regionWrite->logicalTimeSource == std::optional<GeA1TimeSource>{ruleTimeSource()});

    const auto* openedFact = findTypedActionByInstruction(summary, "fact.commit", "fact.opened");
    REQUIRE(openedFact != nullptr);
    CHECK(openedFact->type == GeA1ValueType::factToken);
    CHECK(openedFact->valueSource == std::optional<GeA1ValueSource>{labelSource(
                                         GeA1ValueType::factToken, GeA1MatchLabel::stateOn)});
    CHECK(openedFact->logicalTimeSource ==
          std::optional<GeA1TimeSource>{inputTimeSource("q.open")});

    const auto* hitFact = findTypedActionByInstruction(summary, "fact.commit", "fact.hit");
    REQUIRE(hitFact != nullptr);
    CHECK(hitFact->type == GeA1ValueType::durationMilliseconds);
    CHECK(hitFact->valueSource == std::optional<GeA1ValueSource>{
                                      resultSource(GeA1ValueType::durationMilliseconds, "delta")});
    CHECK(hitFact->logicalTimeSource ==
          std::optional<GeA1TimeSource>{resultTimeSource("earliest.target")});

    auto namedPrepared =
        preparePlan(typedFirstChartPlan(true, false), typedTargetFor(typedBounds(true)));
    REQUIRE(namedPrepared);
    auto namedInline = diffNamedAndInline(*namedPrepared, *inlinePrepared);
    REQUIRE(namedInline);
    CHECK(namedInline->equivalent);
    CHECK(namedInline->mismatches.empty());

    auto emptyObservePlan = typedFirstChartPlan(false, false);
    auto* coverageObserve =
        findBlockOperation(emptyObservePlan, "coverage", "typed.coverage.observe");
    REQUIRE(coverageObserve != nullptr);
    auto& emptyObserve = std::get<GeA1Observe>(coverageObserve->instruction);
    emptyObserve.shape = GeA1WindowShape::halfOpen;
    emptyObserve.startMs = 8020;
    emptyObserve.endMs = 8020;
    emptyObserve.readMode = GeA1ReadMode::staticQuery;
    auto emptyObservePrepared = preparePlan(emptyObservePlan, target);
    REQUIRE(emptyObservePrepared);
    const auto* observedEmpty =
        findTypedAction(emptyObservePrepared->summary(), "query.observe", "q.coverage");
    REQUIRE(observedEmpty != nullptr);
    CHECK(observedEmpty->startMs == 8020);
    CHECK(observedEmpty->endMs == 8020);
    CHECK(observedEmpty->readMode == GeA1ReadMode::staticQuery);

    auto debugPrepared = preparePlan(typedFirstChartPlan(false, true), target);
    REQUIRE(debugPrepared);
    CHECK(debugPrepared->summary().debugMappingPresent);
    CHECK(debugPrepared->candidateFingerprint() == inlinePrepared->candidateFingerprint());

    auto reorderedPorts = typedFirstChartPlan(false, false);
    auto* observeOperation = findBlockOperation(reorderedPorts, "dispatch", "typed.observe");
    REQUIRE(observeOperation != nullptr);
    auto& observeValue = std::get<GeA1Observe>(observeOperation->instruction);
    std::reverse(observeValue.portIds.begin(), observeValue.portIds.end());
    auto reorderedPrepared = preparePlan(reorderedPorts, target);
    REQUIRE(reorderedPrepared);
    CHECK(reorderedPrepared->candidateFingerprint() == inlinePrepared->candidateFingerprint());

    auto reorderedBranches = typedFirstChartPlan(false, false);
    auto& dispatchBranches = reorderedBranches.body.blocks.front().branches;
    REQUIRE(dispatchBranches.size() == 3);
    std::swap(dispatchBranches[0], dispatchBranches[1]);
    auto branchPrepared = preparePlan(reorderedBranches, target);
    REQUIRE(branchPrepared);
    CHECK(branchPrepared->candidateFingerprint() == inlinePrepared->candidateFingerprint());

    auto renamedResultPlan = typedFirstChartPlan(false, false);
    auto* matchedOperation =
        findBlockOperation(renamedResultPlan, "dispatch", "typed.atleast.open");
    auto* matchOperation = findBlockOperation(renamedResultPlan, "dispatch", "typed.match.bool");
    REQUIRE(matchedOperation != nullptr);
    REQUIRE(matchOperation != nullptr);
    std::get<GeA1AtLeast>(matchedOperation->instruction).resultId = "open.renamed";
    std::get<GeA1Match>(matchOperation->instruction).valueId = "open.renamed";
    for (auto& predicate : renamedResultPlan.body.predicates) {
        if (predicate.valueId == "open.one")
            predicate.valueId = "open.renamed";
    }
    auto renamedPrepared = preparePlan(renamedResultPlan, target);
    REQUIRE(renamedPrepared);
    auto renamedDiff = diffNamedAndInline(*namedPrepared, *renamedPrepared);
    REQUIRE(renamedDiff);
    CHECK(renamedDiff->equivalent);

    auto thresholdPlan = typedFirstChartPlan(false, false);
    auto* thresholdOperation = findBlockOperation(thresholdPlan, "dispatch", "typed.exactly");
    REQUIRE(thresholdOperation != nullptr);
    std::get<GeA1Exactly>(thresholdOperation->instruction).threshold = 2;
    auto thresholdPrepared = preparePlan(thresholdPlan, target);
    REQUIRE(thresholdPrepared);
    CHECK(thresholdPrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto thresholdDiff = diffNamedAndInline(*namedPrepared, *thresholdPrepared);
    REQUIRE(thresholdDiff);
    CHECK_FALSE(thresholdDiff->equivalent);
    CHECK(hasTypedMismatch(*thresholdDiff, "threshold"));

    auto targetPlan = typedFirstChartPlan(false, false);
    auto* subtractOperation = findBlockOperation(targetPlan, "calc", "typed.subtract");
    REQUIRE(subtractOperation != nullptr);
    std::get<GeA1Subtract>(subtractOperation->instruction).target.constantMs = 9002;
    auto targetPrepared = preparePlan(targetPlan, target);
    REQUIRE(targetPrepared);
    CHECK(targetPrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto targetDiff = diffNamedAndInline(*namedPrepared, *targetPrepared);
    REQUIRE(targetDiff);
    CHECK_FALSE(targetDiff->equivalent);
    CHECK(hasTypedMismatch(*targetDiff, "target"));

    auto referencePlan = typedFirstChartPlan(false, false);
    auto* referenceMatch = findBlockOperation(referencePlan, "dispatch", "typed.match.bool");
    REQUIRE(referenceMatch != nullptr);
    std::get<GeA1Match>(referenceMatch->instruction).valueId = "at.least.one";
    for (auto& predicate : referencePlan.body.predicates) {
        if (predicate.valueId == "open.one")
            predicate.valueId = "at.least.one";
    }
    auto* referenceCommit = findBlockOperation(referencePlan, "earliest", "typed.commit.opened");
    REQUIRE(referenceCommit != nullptr);
    std::get<GeA1CommitFact>(referenceCommit->instruction).logicalTime =
        inputTimeSource("q.target");
    auto referencePrepared = preparePlan(referencePlan, target);
    REQUIRE(referencePrepared);
    CHECK(referencePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto referenceDiff = diffNamedAndInline(*namedPrepared, *referencePrepared);
    REQUIRE(referenceDiff);
    CHECK_FALSE(referenceDiff->equivalent);
    CHECK(hasTypedMismatch(*referenceDiff, "value_reference"));

    auto predicatePlan = typedFirstChartPlan(false, false);
    auto& changedPredicate = predicatePlan.body.blocks.front().branches.front();
    changedPredicate.predicateId = "predicate.dispatch.true.changed";
    for (auto& predicate : predicatePlan.body.predicates) {
        if (predicate.id == "predicate.dispatch.true")
            predicate.id = "predicate.dispatch.true.changed";
    }
    for (auto& requirement : predicatePlan.evidence.requirements) {
        if (requirement.kind == "predicate" && requirement.id == "predicate.dispatch.true")
            requirement.id = "predicate.dispatch.true.changed";
    }
    std::sort(predicatePlan.evidence.requirements.begin(),
              predicatePlan.evidence.requirements.end());
    auto predicatePrepared = preparePlan(predicatePlan, target);
    REQUIRE(predicatePrepared);
    CHECK(predicatePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto predicateDiff = diffNamedAndInline(*namedPrepared, *predicatePrepared);
    REQUIRE(predicateDiff);
    CHECK_FALSE(predicateDiff->equivalent);
    CHECK(hasTypedMismatch(*predicateDiff, "match_branch"));

    auto payloadPlan = typedFirstChartPlan(false, false);
    auto* payloadWrite = findBlockOperation(payloadPlan, "earliest", "typed.write.region");
    REQUIRE(payloadWrite != nullptr);
    std::get<GeA1WriteState>(payloadWrite->instruction).value =
        labelSource(GeA1ValueType::stateValue, GeA1MatchLabel::stateOff);
    auto payloadPrepared = preparePlan(payloadPlan, target);
    REQUIRE(payloadPrepared);
    CHECK(payloadPrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto payloadDiff = diffNamedAndInline(*namedPrepared, *payloadPrepared);
    REQUIRE(payloadDiff);
    CHECK_FALSE(payloadDiff->equivalent);
    CHECK(hasTypedMismatch(*payloadDiff, "payload_source"));

    auto timeSourcePlan = typedFirstChartPlan(false, false);
    auto* openedCommit = findBlockOperation(timeSourcePlan, "earliest", "typed.commit.opened");
    REQUIRE(openedCommit != nullptr);
    std::get<GeA1CommitFact>(openedCommit->instruction).logicalTime = ruleTimeSource();
    auto timeSourcePrepared = preparePlan(timeSourcePlan, target);
    REQUIRE(timeSourcePrepared);
    CHECK(timeSourcePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto timeSourceDiff = diffNamedAndInline(*namedPrepared, *timeSourcePrepared);
    REQUIRE(timeSourceDiff);
    CHECK_FALSE(timeSourceDiff->equivalent);
    CHECK(hasTypedMismatch(*timeSourceDiff, "time_source"));

    auto coveragePlan = typedFirstChartPlan(false, false);
    auto* coverageQueryOperation = findBlockOperation(coveragePlan, "dispatch", "typed.observe");
    REQUIRE(coverageQueryOperation != nullptr);
    std::get<GeA1Observe>(coverageQueryOperation->instruction).maxObservations = 3;
    auto coverageBounds = typedBounds(false);
    coverageBounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 11;
    coverageBounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 11;
    coverageBounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 13;
    coveragePlan.evidence.declaredUpperBounds = coverageBounds;
    auto coveragePrepared = preparePlan(coveragePlan, typedTargetFor(coverageBounds));
    REQUIRE(coveragePrepared);
    const auto* coverageAction =
        findTypedAction(coveragePrepared->summary(), "query.observe", "q.target");
    REQUIRE(coverageAction != nullptr);
    CHECK(coverageAction->maxObservations == 3);
    CHECK(coveragePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto coverageDiff = diffNamedAndInline(*namedPrepared, *coveragePrepared);
    REQUIRE(coverageDiff);
    CHECK_FALSE(coverageDiff->equivalent);
    CHECK(hasTypedMismatch(*coverageDiff, "query_coverage"));

    auto readModePlan = typedFirstChartPlan(false, false);
    auto* readModeObserve = findBlockOperation(readModePlan, "dispatch", "typed.observe");
    REQUIRE(readModeObserve != nullptr);
    std::get<GeA1Observe>(readModeObserve->instruction).readMode = GeA1ReadMode::staticQuery;
    auto readModePrepared = preparePlan(readModePlan, target);
    REQUIRE(readModePrepared);
    CHECK(readModePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto readModeDiff = diffNamedAndInline(*namedPrepared, *readModePrepared);
    REQUIRE(readModeDiff);
    CHECK_FALSE(readModeDiff->equivalent);
    CHECK(hasTypedMismatch(*readModeDiff, "read_mode"));

    auto rangePlan = typedFirstChartPlan(false, false);
    auto* rangeObserve = findBlockOperation(rangePlan, "dispatch", "typed.observe");
    REQUIRE(rangeObserve != nullptr);
    std::get<GeA1Observe>(rangeObserve->instruction).startMs = 8981;
    auto* rangeEarliest = findBlockOperation(rangePlan, "earliest", "typed.earliest");
    REQUIRE(rangeEarliest != nullptr);
    for (auto& coverage : std::get<GeA1EarliestTime>(rangeEarliest->instruction).coverage) {
        coverage.prefixStartMs = 8981;
    }
    auto rangePrepared = preparePlan(rangePlan, target);
    REQUIRE(rangePrepared);
    CHECK(rangePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto rangeDiff = diffNamedAndInline(*namedPrepared, *rangePrepared);
    REQUIRE(rangeDiff);
    CHECK_FALSE(rangeDiff->equivalent);
    CHECK(hasTypedMismatch(*rangeDiff, "query_range"));

    auto reorderedMatchPlan = typedFirstChartPlan(false, false);
    auto& reorderedDispatch = reorderedMatchPlan.body.blocks.front().branches;
    REQUIRE(reorderedDispatch.size() == 3);
    std::swap(reorderedDispatch[0], reorderedDispatch[1]);
    auto reorderedMatchPrepared = preparePlan(reorderedMatchPlan, target);
    REQUIRE(reorderedMatchPrepared);
    auto reorderedMatchDiff = diffNamedAndInline(*namedPrepared, *reorderedMatchPrepared);
    REQUIRE(reorderedMatchDiff);
    CHECK(reorderedMatchDiff->equivalent);

    auto eventTypePlan = typedFirstChartPlan(false, false);
    for (auto& port : eventTypePlan.body.ports)
        port.type = GeA1ValueType::stateValue;
    for (auto& block : eventTypePlan.body.blocks) {
        for (auto& operationValue : block.operations) {
            if (auto* typedObserveValue = std::get_if<GeA1Observe>(&operationValue.instruction))
                typedObserveValue->eventType = GeA1ValueType::stateValue;
        }
    }
    auto eventTypePrepared = preparePlan(eventTypePlan, target);
    REQUIRE(eventTypePrepared);
    const auto* typedObserve =
        findTypedAction(eventTypePrepared->summary(), "query.observe", "q.target");
    REQUIRE(typedObserve != nullptr);
    CHECK(typedObserve->eventType == GeA1ValueType::stateValue);
    CHECK(eventTypePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto eventTypeDiff = diffNamedAndInline(*namedPrepared, *eventTypePrepared);
    REQUIRE(eventTypeDiff);
    CHECK_FALSE(eventTypeDiff->equivalent);
    CHECK(hasTypedMismatch(*eventTypeDiff, "event_type"));
}
TEST_CASE("GE-A1 finite typed plan rejects missing or duplicate definitions, bad operands, "
          "unbound queries, incomplete Match dispatch and unsafe Found paths",
          "[judgement][ge-a1][t-02][finite-values][negative]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
        return rejected.error();
    };

    SECTION("missing threshold") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.exactly");
        REQUIRE(value != nullptr);
        std::get<GeA1Exactly>(value->instruction).threshold.reset();
        expectInvalid(plan, "gea1.plan.condition.threshold_missing");
    }
    SECTION("negative threshold") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.atleast");
        REQUIRE(value != nullptr);
        std::get<GeA1AtLeast>(value->instruction).threshold = -1;
        expectInvalid(plan, "gea1.plan.condition.threshold_invalid");
    }
    SECTION("missing result reference") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        std::get<GeA1Subtract>(value->instruction).resultId.clear();
        expectInvalid(plan, "gea1.plan.value.reference_missing");
    }
    SECTION("duplicate result definition in one instance") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.atleast");
        REQUIRE(value != nullptr);
        std::get<GeA1AtLeast>(value->instruction).resultId = "exact.one";
        expectInvalid(plan, "gea1.plan.value.duplicate_definition");
    }
    SECTION("unbound observation query") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.atleast");
        REQUIRE(value != nullptr);
        std::get<GeA1AtLeast>(value->instruction).queryId = "q.missing";
        expectInvalid(plan, "gea1.plan.query.unbound");
    }
    SECTION("query reference has the wrong value type") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.exactly");
        REQUIRE(value != nullptr);
        std::get<GeA1Exactly>(value->instruction).queryId = "at.least.one";
        expectInvalid(plan, "gea1.plan.value.type_mismatch");
    }
    SECTION("Subtract target is missing") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        std::get<GeA1Subtract>(value->instruction).target = GeA1TimeOperand{};
        expectInvalid(plan, "gea1.plan.value.target_missing");
    }
    SECTION("Subtract target supplies both a reference and a constant") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        auto& subtract = std::get<GeA1Subtract>(value->instruction);
        subtract.target.valueId = "earliest.target";
        subtract.target.constantMs = 9000;
        expectInvalid(plan, "gea1.plan.value.operand");
    }
    SECTION("Subtract operand has a non-Time type") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        auto& subtract = std::get<GeA1Subtract>(value->instruction);
        subtract.minuend.type = GeA1ValueType::durationMilliseconds;
        expectInvalid(plan, "gea1.plan.value.type_mismatch");
    }
    SECTION("Subtract minuend references a boolean result") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        std::get<GeA1Subtract>(value->instruction).minuend.valueId = "exact.one";
        expectInvalid(plan, "gea1.plan.value.type_mismatch");
    }
    SECTION("Subtract worst-case range overflows int64") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        std::get<GeA1Subtract>(value->instruction).target.constantMs =
            std::numeric_limits<std::int64_t>::min();
        expectInvalid(plan, "gea1.plan.value.range_overflow");
    }
    SECTION("Match references an undefined value") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.match.bool");
        REQUIRE(value != nullptr);
        std::get<GeA1Match>(value->instruction).valueId = "missing.value";
        expectInvalid(plan, "gea1.plan.value.reference_missing");
    }
    SECTION("Match value type disagrees with its definition") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.match.bool");
        REQUIRE(value != nullptr);
        std::get<GeA1Match>(value->instruction).type = GeA1ValueType::timeMilliseconds;
        expectInvalid(plan, "gea1.plan.value.type_mismatch");
    }
    SECTION("Match branch predicate is missing") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branch = plan.body.blocks.front().branches.front();
        branch.predicateId.clear();
        expectInvalid(plan, "gea1.plan.match.predicate_missing");
    }
    SECTION("Match branch predicates repeat") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branches = plan.body.blocks.front().branches;
        REQUIRE(branches.size() == 3);
        branches[1].predicateId = branches[0].predicateId;
        expectInvalid(plan, "gea1.plan.match.duplicate_predicate");
    }
    SECTION("Match branch labels repeat") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branches = plan.body.blocks.front().branches;
        REQUIRE(branches.size() == 3);
        branches[1].label = branches[0].label;
        expectInvalid(plan, "gea1.plan.match.duplicate_label");
    }
    SECTION("Match branch domain is incomplete") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branches = plan.body.blocks.front().branches;
        REQUIRE(branches.size() == 3);
        branches.erase(branches.begin() + 2);
        expectInvalid(plan, "gea1.plan.match.incomplete");
    }
    SECTION("terminal Match branch also names a successor") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branch = plan.body.blocks.front().branches.front();
        branch.terminal = true;
        expectInvalid(plan, "gea1.plan.match.termination");
    }
    SECTION("Subtract reads a time result on an Empty path") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branches = plan.body.blocks[1].branches;
        REQUIRE(branches.size() == 3);
        auto foundTarget = branches[0].targetBlockId;
        auto emptyTarget = branches[1].targetBlockId;
        branches[0].targetBlockId = emptyTarget;
        branches[1].targetBlockId = foundTarget;
        expectInvalid(plan, "gea1.plan.value.found_required");
    }
    SECTION("query is used before its Observe definition") {
        auto plan = typedFirstChartPlan(false, false);
        auto& operations = plan.body.blocks.front().operations;
        REQUIRE(operations.size() == 6);
        std::swap(operations[0], operations[1]);
        expectInvalid(plan, "gea1.plan.value.before_definition");
    }
    SECTION("a value reference crosses instance scopes") {
        auto plan = typedFirstChartPlan(false, false);
        plan.body.entities.push_back(GeA1Entity{"B", GeA1EntityKind::direct, {}, {}});
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        value->entityId = "B";
        expectInvalid(plan, "gea1.plan.value.scope");
    }
    SECTION("Observe result reference is missing") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(value != nullptr);
        std::get<GeA1Observe>(value->instruction).queryId.clear();
        expectInvalid(plan, "gea1.plan.value.reference_missing");
    }
    SECTION("Observe lists an undeclared port") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(value != nullptr);
        std::get<GeA1Observe>(value->instruction).portIds = {"p1", "p.missing"};
        expectInvalid(plan, "gea1.plan.type.port_missing");
    }
    SECTION("Observe repeats a logical port") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(value != nullptr);
        std::get<GeA1Observe>(value->instruction).portIds = {"p1", "p1"};
        expectInvalid(plan, "gea1.plan.duplicate_id");
    }
    SECTION("Observe event type differs from its ports") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(value != nullptr);
        std::get<GeA1Observe>(value->instruction).eventType = GeA1ValueType::boolean;
        expectInvalid(plan, "gea1.plan.type.port");
    }
    SECTION("incremental observation window cannot run backwards") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(value != nullptr);
        auto& observe = std::get<GeA1Observe>(value->instruction);
        observe.startMs = 9021;
        observe.endMs = 9020;
        expectInvalid(plan, "gea1.plan.query.window");
    }
    SECTION("EarliestTime names an unbound query") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "earliest", "typed.earliest");
        REQUIRE(value != nullptr);
        std::get<GeA1EarliestTime>(value->instruction).queryId = "q.missing";
        expectInvalid(plan, "gea1.plan.query.unbound");
    }
    SECTION("Subtract target reference is undefined") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(value != nullptr);
        auto& subtract = std::get<GeA1Subtract>(value->instruction);
        subtract.target =
            GeA1TimeOperand{"missing.target", std::nullopt, GeA1ValueType::timeMilliseconds};
        expectInvalid(plan, "gea1.plan.value.reference_missing");
    }
    SECTION("Match branch label is outside the matched value domain") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branch = plan.body.blocks.front().branches.front();
        branch.label = GeA1MatchLabel::timeFound;
        expectInvalid(plan, "gea1.plan.match.label");
    }
    SECTION("EarliestTime over an empty half-open Observe cannot supply Found to Subtract") {
        auto plan = typedFirstChartPlan(false, false);
        auto* observe = findBlockOperation(plan, "dispatch", "typed.observe");
        REQUIRE(observe != nullptr);
        auto& value = std::get<GeA1Observe>(observe->instruction);
        value.startMs = 9020;
        value.endMs = 9020;
        expectInvalid(plan, "gea1.plan.earliest.coverage_candidate");
    }
    SECTION("incremental observation may name a future window while static query may not") {
        auto incremental = typedFirstChartPlan(false, false);
        auto* observe = findBlockOperation(incremental, "dispatch", "typed.observe");
        REQUIRE(observe != nullptr);
        observe->logicalTimeMs = 8000;
        REQUIRE(preparePlan(incremental, target));

        auto staticPlan = incremental;
        auto* staticObserve = findBlockOperation(staticPlan, "dispatch", "typed.observe");
        REQUIRE(staticObserve != nullptr);
        auto& value = std::get<GeA1Observe>(staticObserve->instruction);
        value.readMode = GeA1ReadMode::staticQuery;
        expectInvalid(staticPlan, "gea1.plan.query.future");
    }
    SECTION("threshold exceeds the finite observation upper bound") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.exactly");
        REQUIRE(value != nullptr);
        std::get<GeA1Exactly>(value->instruction).threshold = 5;
        expectInvalid(plan, "gea1.plan.condition.threshold_exceeds_observations");
    }
    SECTION("threshold may equal the finite observation upper bound") {
        auto plan = typedFirstChartPlan(false, false);
        auto* value = findBlockOperation(plan, "dispatch", "typed.exactly");
        REQUIRE(value != nullptr);
        std::get<GeA1Exactly>(value->instruction).threshold = 4;
        auto prepared = preparePlan(plan, target);
        REQUIRE(prepared);
        const auto* exact = findTypedAction(prepared->summary(), "bool.exactly", "exact.one");
        REQUIRE(exact != nullptr);
        CHECK(exact->threshold == 4);
    }
    SECTION("Match branch predication must be declared in the body") {
        auto plan = typedFirstChartPlan(false, false);
        auto& branch = plan.body.blocks.front().branches.front();
        branch.predicateId = "predicate.undeclared";
        expectInvalid(plan, "gea1.plan.match.predicate_undeclared");
    }
    SECTION("Match predicate must bind the matched value") {
        auto plan = typedFirstChartPlan(false, false);
        const auto predicate =
            std::find_if(plan.body.predicates.begin(), plan.body.predicates.end(),
                         [](const auto& value) { return value.id == "predicate.dispatch.true"; });
        REQUIRE(predicate != plan.body.predicates.end());
        predicate->valueId = "at.least.one";
        expectInvalid(plan, "gea1.plan.match.predicate_value");
    }
    SECTION("Match predicate label must match its branch label") {
        auto plan = typedFirstChartPlan(false, false);
        const auto predicate =
            std::find_if(plan.body.predicates.begin(), plan.body.predicates.end(),
                         [](const auto& value) { return value.id == "predicate.dispatch.true"; });
        REQUIRE(predicate != plan.body.predicates.end());
        predicate->label = GeA1MatchLabel::booleanFalse;
        expectInvalid(plan, "gea1.plan.match.predicate_label");
    }
    SECTION("state write needs an explicit payload source") {
        auto plan = typedFirstChartPlan(false, false);
        auto* write = findBlockOperation(plan, "earliest", "typed.write.region");
        REQUIRE(write != nullptr);
        std::get<GeA1WriteState>(write->instruction).value = GeA1ValueSource{
            GeA1ValueSourceKind::result, {}, GeA1ValueType::stateValue, std::nullopt, std::nullopt};
        expectInvalid(plan, "gea1.plan.value.reference_missing");
    }
    SECTION("fact commit needs a recoverable logical time source") {
        auto plan = typedFirstChartPlan(false, false);
        auto* commit = findBlockOperation(plan, "calc", "typed.commit.hit");
        REQUIRE(commit != nullptr);
        std::get<GeA1CommitFact>(commit->instruction).logicalTime =
            GeA1TimeSource{GeA1TimeSourceKind::explicitTime, {}, std::nullopt};
        expectInvalid(plan, "gea1.plan.time.source_missing");
    }
    SECTION("fact result time must reference a time result") {
        auto plan = typedFirstChartPlan(false, false);
        auto* commit = findBlockOperation(plan, "calc", "typed.commit.hit");
        REQUIRE(commit != nullptr);
        std::get<GeA1CommitFact>(commit->instruction).logicalTime = resultTimeSource("exact.one");
        expectInvalid(plan, "gea1.plan.time.type_mismatch");
    }
}
TEST_CASE("GE-A1 finite Observe retains empty half-open windows, single points and zero thresholds",
          "[judgement][ge-a1][t-02][finite-values][window]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));

    auto baseline = preparePlan(typedFirstChartPlan(false, false), target);
    REQUIRE(baseline);
    const auto* coverageAtLeast =
        findTypedAction(baseline->summary(), "bool.at_least", "coverage.any");
    REQUIRE(coverageAtLeast != nullptr);
    CHECK(coverageAtLeast->type == GeA1ValueType::boolean);
    CHECK(coverageAtLeast->threshold == 0);
    REQUIRE(coverageAtLeast->operands.size() == 1);
    CHECK(coverageAtLeast->operands[0].reference == "q.coverage");

    auto emptyWindow = typedFirstChartPlan(false, false);
    auto* observeOperation = findBlockOperation(emptyWindow, "coverage", "typed.coverage.observe");
    auto* compareOperation = findBlockOperation(emptyWindow, "coverage", "typed.coverage.atleast");
    REQUIRE(observeOperation != nullptr);
    REQUIRE(compareOperation != nullptr);
    auto& observe = std::get<GeA1Observe>(observeOperation->instruction);
    observe.startMs = 8020;
    observe.endMs = 8020;
    const auto previous = std::get<GeA1AtLeast>(compareOperation->instruction);
    compareOperation->instruction =
        GeA1Exactly{previous.resultId, previous.queryId, previous.threshold};
    auto emptyPrepared = preparePlan(emptyWindow, target);
    REQUIRE(emptyPrepared);
    const auto* emptyObserve =
        findTypedAction(emptyPrepared->summary(), "query.observe", "q.coverage");
    REQUIRE(emptyObserve != nullptr);
    CHECK(emptyObserve->shape == GeA1WindowShape::halfOpen);
    CHECK(emptyObserve->startMs == 8020);
    CHECK(emptyObserve->endMs == 8020);
    CHECK(emptyObserve->readMode == GeA1ReadMode::incrementalObserve);
    CHECK(emptyObserve->eventType == GeA1ValueType::inputSample);
    const auto* exactZero =
        findTypedAction(emptyPrepared->summary(), "bool.exactly", "coverage.any");
    REQUIRE(exactZero != nullptr);
    CHECK(exactZero->comparison == "exactly");
    CHECK(exactZero->threshold == 0);
    CHECK(exactZero->type == GeA1ValueType::boolean);

    auto singlePoint = typedFirstChartPlan(false, false);
    auto* pointOperation = findBlockOperation(singlePoint, "coverage", "typed.coverage.observe");
    REQUIRE(pointOperation != nullptr);
    auto& point = std::get<GeA1Observe>(pointOperation->instruction);
    point.shape = GeA1WindowShape::singlePoint;
    point.startMs = 8030;
    point.endMs = 8030;
    auto pointPrepared = preparePlan(singlePoint, target);
    REQUIRE(pointPrepared);
    const auto* pointAction =
        findTypedAction(pointPrepared->summary(), "query.observe", "q.coverage");
    REQUIRE(pointAction != nullptr);
    CHECK(pointAction->shape == GeA1WindowShape::singlePoint);
    CHECK(pointAction->startMs == 8030);
    CHECK(pointAction->endMs == 8030);
    CHECK(pointAction->readMode == GeA1ReadMode::incrementalObserve);
}
TEST_CASE(
    "GE-A1 finite state Match retains the read definition, label domain and terminal branches",
    "[judgement][ge-a1][t-02][finite-values][state-match]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(stateMatchBounds());
    auto prepared = preparePlan(stateMatchPlan(), target);
    REQUIRE(prepared);
    const auto& summary = prepared->summary();

    const auto* stateRead = findTypedAction(summary, "state.read", "state.phase.value");
    REQUIRE(stateRead != nullptr);
    CHECK(stateRead->type == GeA1ValueType::stateValue);
    CHECK(stateRead->semanticId == "phase");
    CHECK(stateRead->instructionId == "state.A.phase");
    CHECK(stateRead->shape == GeA1WindowShape::singlePoint);
    CHECK(stateRead->startMs == 8020);
    CHECK(stateRead->endMs == 8020);
    CHECK(stateRead->definitionSource == "operation:state.phase.read@rule:rule.state.dispatch");

    const auto* match = findTypedAction(summary, "control.match", "state.phase.value");
    REQUIRE(match != nullptr);
    CHECK(match->type == GeA1ValueType::stateValue);
    CHECK(match->matchedValueId == "state.phase.value");
    REQUIRE(match->operands.size() == 1);
    CHECK(match->operands[0].role == "value");
    CHECK(match->operands[0].reference == "state.phase.value");
    CHECK(match->operands[0].type == GeA1ValueType::stateValue);
    REQUIRE(match->matchBranches.size() == 3);
    CHECK(match->matchBranches[0].label == GeA1MatchLabel::stateOff);
    CHECK(match->matchBranches[0].predicateId == "predicate.state.off");
    CHECK(match->matchBranches[0].terminal);
    CHECK(match->matchBranches[1].label == GeA1MatchLabel::stateOn);
    CHECK(match->matchBranches[1].predicateId == "predicate.state.on");
    CHECK(match->matchBranches[2].label == GeA1MatchLabel::stateGap);
    CHECK(match->matchBranches[2].predicateId == "predicate.state.gap");
    for (const auto& branch : match->matchBranches) {
        CHECK(branch.targetBlockId.empty());
        CHECK(branch.terminal);
    }

    auto reordered = stateMatchPlan();
    std::reverse(reordered.body.states.front().matchLabels.begin(),
                 reordered.body.states.front().matchLabels.end());
    std::reverse(reordered.body.blocks.front().branches.begin(),
                 reordered.body.blocks.front().branches.end());
    auto reorderedPrepared = preparePlan(reordered, target);
    REQUIRE(reorderedPrepared);
    CHECK(reorderedPrepared->candidateFingerprint() == prepared->candidateFingerprint());

    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
    };
    SECTION("state Match needs an explicit finite label domain") {
        auto plan = stateMatchPlan();
        plan.body.states.front().matchLabels.clear();
        expectInvalid(plan, "gea1.plan.match.domain");
    }
    SECTION("state Match rejects labels from another value domain") {
        auto plan = stateMatchPlan();
        plan.body.states.front().matchLabels.back() = GeA1MatchLabel::booleanTrue;
        expectInvalid(plan, "gea1.plan.match.domain");
    }
    SECTION("state Match rejects a branch label outside its declared domain") {
        auto plan = stateMatchPlan();
        plan.body.states.front().matchLabels.pop_back();
        expectInvalid(plan, "gea1.plan.match.label");
    }
    SECTION("state Match requires every declared label branch") {
        auto plan = stateMatchPlan();
        plan.body.blocks.front().branches.pop_back();
        expectInvalid(plan, "gea1.plan.match.incomplete");
    }
}

TEST_CASE("GE-A1 feedback cannot borrow a fact committed only on a mutually exclusive branch",
          "[judgement][ge-a1][t-02][finite-values][feedback-path][negative]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    GeA1Plan plan;
    plan.identity = "plan.gea1.feedback.exclusive";

    GeA1ExecutionBlock choose;
    choose.id = "choose";
    choose.operations = {
        operation("branch.observe", "rule.branch", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Observe{"q.branch",
                              {"p1"},
                              GeA1ValueType::inputSample,
                              GeA1WindowShape::halfOpen,
                              0,
                              1000,
                              1,
                              0,
                              0,
                              GeA1ReadMode::staticQuery}),
        operation("branch.atleast", "rule.branch", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"branch.open", "q.branch", std::int64_t{1}}),
        operation("branch.match", "rule.branch", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1Match{"branch.open", GeA1ValueType::boolean})};
    choose.branches = {GeA1BranchEdge{"choose.commit", "commit", "predicate.branch.true",
                                      GeA1MatchLabel::booleanTrue, false},
                       GeA1BranchEdge{"choose.feedback", "feedback", "predicate.branch.false",
                                      GeA1MatchLabel::booleanFalse, false},
                       GeA1BranchEdge{"choose.feedback.gap", "feedback", "predicate.branch.gap",
                                      GeA1MatchLabel::booleanGap, false}};
    GeA1ExecutionBlock commitBlock;
    commitBlock.id = "commit";
    commitBlock.operations = {operation(
        "branch.commit", "rule.branch", "A", 1000, "", GeA1ResourceAccess::observe,
        GeA1CommitFact{
            "fact.branch", "branch.fact", GeA1FactKind::regionState, GeA1ValueType::factToken, 1,
            labelSource(GeA1ValueType::factToken, GeA1MatchLabel::stateOn), ruleTimeSource()})};
    commitBlock.branches = {GeA1BranchEdge{"commit.join", "join"}};
    GeA1ExecutionBlock feedbackBlock;
    feedbackBlock.id = "feedback";
    feedbackBlock.operations = {
        operation("branch.feedback", "rule.branch", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1EmitFeedback{"feedback.branch", "fact.branch", "branch.feedback", 2})};
    feedbackBlock.branches = {GeA1BranchEdge{"feedback.join", "join"}};
    GeA1ExecutionBlock join;
    join.id = "join";

    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.branch"}};
    plan.body.predicates = {
        predicateBinding("predicate.branch.true", "branch.open", GeA1MatchLabel::booleanTrue),
        predicateBinding("predicate.branch.false", "branch.open", GeA1MatchLabel::booleanFalse),
        predicateBinding("predicate.branch.gap", "branch.open", GeA1MatchLabel::booleanGap),
    };
    plan.body.blocks = {std::move(choose), std::move(commitBlock), std::move(feedbackBlock),
                        std::move(join)};
    plan.body.entryBlockId = "choose";

    auto rejected = preparePlan(plan, target);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "gea1.plan.feedback.path");
    CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
}

TEST_CASE(
    "GE-A1 finite value paths reject multiple unconditional successors, joined state reads and "
    "reads before state availability",
    "[judgement][ge-a1][t-02][finite-values][paths][negative]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
    };

    SECTION("without Match a block has at most one unconditional successor") {
        auto plan = firstChartPlan(false, false);
        auto& branches = plan.body.blocks.front().branches;
        REQUIRE(branches.size() == 1);
        branches.push_back(GeA1BranchEdge{"open.extra", "no_open"});
        expectInvalid(plan, "gea1.plan.control.multiple_successors");
    }

    SECTION("a state read cannot consume a state written only on one incoming branch") {
        expectInvalid(exclusiveStateReadPlan(), "gea1.plan.state.path");
    }

    SECTION("a state read window cannot begin before its writer is available") {
        auto plan = stateMatchPlan();
        auto* read = findBlockOperation(plan, "dispatch", "state.phase.read");
        REQUIRE(read != nullptr);
        auto& instruction = std::get<GeA1ReadState>(read->instruction);
        instruction.startMs = 8019;
        instruction.endMs = 8019;
        auto matchTarget = typedTargetFor(stateMatchBounds());
        auto rejected = preparePlan(plan, matchTarget);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "gea1.plan.state.before_write");
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
    }
}

TEST_CASE("GE-A1 shared external premise keys use the maximum resource demand",
          "[judgement][ge-a1][t-02][finite-values][premise][boundary]") {
    using namespace gea1_tests;
    auto plan = firstChartPlan(false, false);
    plan.body.resources.push_back(GeA1Resource{"backup", 2, "resource.feedback.slots"});
    auto requirements = expectedRequirements(false);
    requirements.push_back(GeA1Requirement{"resource", "backup"});
    std::sort(requirements.begin(), requirements.end());
    plan.evidence.requirements = std::move(requirements);
    auto bounds = expectedBounds(false);
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] += 32;
    plan.evidence.declaredUpperBounds = bounds;
    for (auto& premise : plan.evidence.externalPremises) {
        if (premise.key == "resource.feedback.slots")
            premise.requiredValue = 3;
    }
    auto target = targetFor(bounds);
    for (auto& fact : target.facts) {
        if (fact.key == "resource.feedback.slots")
            fact.value = 3;
    }
    auto rejected = preparePlan(plan, target);
    REQUIRE_FALSE(rejected);
    CHECK(rejected.error().code() == "gea1.plan.external_premise.claim_insufficient");
    CHECK(errorContext(rejected.error(), "expected") == "4");
    CHECK(errorContext(rejected.error(), "actual") == "3");

    for (auto& premise : plan.evidence.externalPremises) {
        if (premise.key == "resource.feedback.slots")
            premise.requiredValue = 4;
    }
    for (auto& fact : target.facts) {
        if (fact.key == "resource.feedback.slots")
            fact.value = 4;
    }
    auto prepared = preparePlan(plan, target);
    REQUIRE(prepared);
    CHECK(prepared->summary().upperBounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] ==
          bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)]);
}

TEST_CASE(
    "GE-A1 direct/CXT differential derives fact and feedback identity from normalized closure",
    "[judgement][ge-a1][t-02][finite-values][identity][differential]") {
    using namespace gea1_tests;
    const auto target = targetForBounds(identityDiffBounds(), {GeA1TargetFact{"input.test", 4}});
    auto baselinePrepared = preparePlan(identityDiffPlan(), target);
    REQUIRE(baselinePrepared);
    auto baselineDiff = diffDirectAndCxt(*baselinePrepared);
    REQUIRE(baselineDiff);
    CHECK(baselineDiff->identityDistinctionVerified);
    CHECK_FALSE(baselineDiff->equivalent);

    auto commitSwap = identityDiffPlan();
    auto* firstCxtCommit = findBlockOperation(commitSwap, "main", "c.commit.one");
    auto* secondCxtCommit = findBlockOperation(commitSwap, "main", "c.commit.two");
    REQUIRE(firstCxtCommit != nullptr);
    REQUIRE(secondCxtCommit != nullptr);
    std::swap(std::get<GeA1CommitFact>(firstCxtCommit->instruction).factId,
              std::get<GeA1CommitFact>(secondCxtCommit->instruction).factId);
    auto commitSwapPrepared = preparePlan(commitSwap, target);
    REQUIRE(commitSwapPrepared);
    auto commitSwapDiff = diffDirectAndCxt(*commitSwapPrepared);
    REQUIRE(commitSwapDiff);
    CHECK_FALSE(commitSwapDiff->identityDistinctionVerified);
    CHECK_FALSE(commitSwapDiff->equivalent);
    CHECK(std::any_of(commitSwapDiff->mismatches.begin(), commitSwapDiff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "feedback_identity"; }));

    auto feedbackSwap = identityDiffPlan();
    auto* firstFeedback = findBlockOperation(feedbackSwap, "main", "c.feedback.one");
    auto* secondFeedback = findBlockOperation(feedbackSwap, "main", "c.feedback.two");
    REQUIRE(firstFeedback != nullptr);
    REQUIRE(secondFeedback != nullptr);
    std::swap(std::get<GeA1EmitFeedback>(firstFeedback->instruction).factId,
              std::get<GeA1EmitFeedback>(secondFeedback->instruction).factId);
    auto feedbackSwapPrepared = preparePlan(feedbackSwap, target);
    REQUIRE(feedbackSwapPrepared);
    auto feedbackSwapDiff = diffDirectAndCxt(*feedbackSwapPrepared);
    REQUIRE(feedbackSwapDiff);
    CHECK_FALSE(feedbackSwapDiff->identityDistinctionVerified);
    CHECK_FALSE(feedbackSwapDiff->equivalent);
    CHECK(std::any_of(feedbackSwapDiff->mismatches.begin(), feedbackSwapDiff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "feedback_identity"; }));
}

TEST_CASE("GE-A1 direct/CXT differential rejects cross-instance publication interleaving changes",
          "[judgement][ge-a1][t-02][finite-values][identity][differential][publication]") {
    using namespace gea1_tests;
    const auto target = targetFor(expectedBounds(false));
    auto baselinePrepared = preparePlan(firstChartPlan(false, false), target);
    REQUIRE(baselinePrepared);
    auto baselineDiff = diffDirectAndCxt(*baselinePrepared);
    REQUIRE(baselineDiff);
    CHECK(baselineDiff->equivalent);
    CHECK(baselineDiff->identityDistinctionVerified);

    auto interleavedPlan = firstChartPlan(false, false);
    auto& openOperations = interleavedPlan.body.blocks.front().operations;
    const auto directFeedback =
        std::find_if(openOperations.begin(), openOperations.end(),
                     [](const auto& value) { return value.id == "open.direct.feedback"; });
    REQUIRE(directFeedback != openOperations.end());
    auto movedFeedback = std::move(*directFeedback);
    openOperations.erase(directFeedback);
    const auto cxtFeedback =
        std::find_if(openOperations.begin(), openOperations.end(),
                     [](const auto& value) { return value.id == "open.cxt.feedback"; });
    REQUIRE(cxtFeedback != openOperations.end());
    openOperations.insert(cxtFeedback, std::move(movedFeedback));

    auto interleavedPrepared = preparePlan(interleavedPlan, target);
    REQUIRE(interleavedPrepared);
    CHECK(interleavedPrepared->candidateFingerprint() != baselinePrepared->candidateFingerprint());
    auto interleavedDiff = diffDirectAndCxt(*interleavedPrepared);
    REQUIRE(interleavedDiff);
    CHECK_FALSE(interleavedDiff->equivalent);
    CHECK_FALSE(interleavedDiff->identityDistinctionVerified);
    CHECK(hasTypedMismatch(*interleavedDiff, "publication_order"));

    auto alternatingPlan = firstChartPlan(false, false);
    auto& alternatingOperations = alternatingPlan.body.blocks.front().operations;
    const auto publicationRank = [](std::string_view id) -> std::size_t {
        constexpr std::string_view order[] = {
            "open.direct.read", "open.direct.write", "open.cxt.read",        "open.cxt.write",
            "open.direct.fact", "open.cxt.fact",     "open.direct.feedback", "open.cxt.feedback"};
        for (std::size_t index = 0; index < std::size(order); ++index) {
            if (order[index] == id)
                return index;
        }
        return std::size(order);
    };
    std::stable_sort(alternatingOperations.begin(), alternatingOperations.end(),
                     [&](const GeA1Operation& left, const GeA1Operation& right) {
                         return publicationRank(left.id) < publicationRank(right.id);
                     });
    auto alternatingPrepared = preparePlan(alternatingPlan, target);
    REQUIRE(alternatingPrepared);
    CHECK(alternatingPrepared->candidateFingerprint() != baselinePrepared->candidateFingerprint());
    auto alternatingDiff = diffDirectAndCxt(*alternatingPrepared);
    REQUIRE(alternatingDiff);
    CHECK_FALSE(alternatingDiff->equivalent);
    CHECK_FALSE(alternatingDiff->identityDistinctionVerified);
    CHECK(hasTypedMismatch(*alternatingDiff, "publication_order"));

    auto reversedPlan = firstChartPlan(false, false);
    auto& reversedOperations = reversedPlan.body.blocks.front().operations;
    const auto reversedRank = [](std::string_view id) -> std::size_t {
        constexpr std::string_view order[] = {
            "open.cxt.read", "open.cxt.write",    "open.direct.read", "open.direct.write",
            "open.cxt.fact", "open.cxt.feedback", "open.direct.fact", "open.direct.feedback"};
        for (std::size_t index = 0; index < std::size(order); ++index) {
            if (order[index] == id)
                return index;
        }
        return std::size(order);
    };
    std::stable_sort(reversedOperations.begin(), reversedOperations.end(),
                     [&](const GeA1Operation& left, const GeA1Operation& right) {
                         return reversedRank(left.id) < reversedRank(right.id);
                     });
    auto reversedPrepared = preparePlan(reversedPlan, target);
    REQUIRE(reversedPrepared);
    CHECK(reversedPrepared->candidateFingerprint() != baselinePrepared->candidateFingerprint());
    auto reversedDiff = diffDirectAndCxt(*reversedPrepared);
    REQUIRE(reversedDiff);
    CHECK_FALSE(reversedDiff->equivalent);
    CHECK_FALSE(reversedDiff->identityDistinctionVerified);
    CHECK(hasTypedMismatch(*reversedDiff, "publication_order"));
}

TEST_CASE("GE-A1 direct/CXT Match branch mapping pairs predicate declarations by semantics",
          "[judgement][ge-a1][t-02][finite-values][identity][differential][match]") {
    using namespace gea1_tests;
    namespace plan_detail = cuexis::judgement::ge_a1::detail;

    const std::string directEntity{"direct:A"};
    const std::string cxtEntity{"cxt:test/S/target"};
    const auto branch = [](std::string predicateId, std::string entityIdentity, std::string valueId,
                           GeA1MatchLabel label, std::string target, bool terminal = false) {
        return GeA1NormalizedMatchBranch{std::move(predicateId),
                                         std::move(entityIdentity),
                                         std::move(valueId),
                                         label,
                                         label,
                                         std::move(target),
                                         terminal};
    };

    const std::vector<GeA1NormalizedMatchBranch> directBranches = {
        branch("predicate.direct.true", directEntity, "ready.a", GeA1MatchLabel::booleanTrue,
               "hit"),
        branch("predicate.direct.false", directEntity, "ready.a", GeA1MatchLabel::booleanFalse,
               "miss"),
        branch("predicate.direct.gap", directEntity, "ready.a", GeA1MatchLabel::booleanGap, {},
               true),
    };
    std::vector<GeA1NormalizedMatchBranch> cxtBranches = {
        branch("predicate.cxt.gap", cxtEntity, "ready.cxt", GeA1MatchLabel::booleanGap, {}, true),
        branch("predicate.cxt.true", cxtEntity, "ready.cxt", GeA1MatchLabel::booleanTrue, "hit"),
        branch("predicate.cxt.false", cxtEntity, "ready.cxt", GeA1MatchLabel::booleanFalse, "miss"),
    };
    const std::unordered_map<std::string, std::size_t> directDefinitions = {
        {plan_detail::valueKey(directEntity, "ready.a"), 3}};
    const std::unordered_map<std::string, std::size_t> cxtDefinitions = {
        {plan_detail::valueKey(cxtEntity, "ready.cxt"), 3}};

    CHECK(plan_detail::sameDirectCxtMatchBranches(directBranches, cxtBranches, directEntity,
                                                  cxtEntity, directDefinitions, cxtDefinitions));

    auto duplicatedPredicate = cxtBranches;
    duplicatedPredicate[1].predicateId = duplicatedPredicate[0].predicateId;
    CHECK_FALSE(plan_detail::sameDirectCxtMatchBranches(directBranches, duplicatedPredicate,
                                                        directEntity, cxtEntity, directDefinitions,
                                                        cxtDefinitions));

    auto shiftedDefinition = cxtDefinitions;
    shiftedDefinition[plan_detail::valueKey(cxtEntity, "ready.cxt")] = 4;
    CHECK_FALSE(plan_detail::sameDirectCxtMatchBranches(directBranches, cxtBranches, directEntity,
                                                        cxtEntity, directDefinitions,
                                                        shiftedDefinition));

    auto wrongPredicateLabel = cxtBranches;
    wrongPredicateLabel[1].predicateLabel = GeA1MatchLabel::booleanFalse;
    CHECK_FALSE(plan_detail::sameDirectCxtMatchBranches(directBranches, wrongPredicateLabel,
                                                        directEntity, cxtEntity, directDefinitions,
                                                        cxtDefinitions));

    auto crossInstancePredicate = cxtBranches;
    crossInstancePredicate[1].predicateEntityIdentity = directEntity;
    CHECK_FALSE(plan_detail::sameDirectCxtMatchBranches(directBranches, crossInstancePredicate,
                                                        directEntity, cxtEntity, directDefinitions,
                                                        cxtDefinitions));

    auto wrongTarget = cxtBranches;
    wrongTarget[1].targetBlockId = "elsewhere";
    CHECK_FALSE(plan_detail::sameDirectCxtMatchBranches(
        directBranches, wrongTarget, directEntity, cxtEntity, directDefinitions, cxtDefinitions));
}

TEST_CASE("GE-A1 direct/CXT differential detects state identity swaps while retaining isolation",
          "[judgement][ge-a1][t-02][finite-values][identity][state][differential]") {
    using namespace gea1_tests;
    auto plan = firstChartPlan(false, false);
    auto& states = plan.body.states;
    REQUIRE(states.size() == 4);
    std::swap(states[0].slot, states[1].slot);
    auto target = targetFor(expectedBounds(false));
    auto prepared = preparePlan(plan, target);
    REQUIRE(prepared);
    auto diff = diffDirectAndCxt(*prepared);
    REQUIRE(diff);
    CHECK_FALSE(diff->equivalent);
    CHECK_FALSE(diff->identityDistinctionVerified);
    CHECK(diff->stateIsolationVerified);
    CHECK(std::any_of(diff->mismatches.begin(), diff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "state_identity"; }));
}

TEST_CASE("GE-A1 direct/CXT differential detects value reference exchanges by definition position",
          "[judgement][ge-a1][t-02][finite-values][identity][value][differential]") {
    using namespace gea1_tests;
    GeA1Plan plan;
    plan.identity = "plan.gea1.value-identity.differential";
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}},
                          GeA1Entity{"S/target", GeA1EntityKind::cxt, "test", "S/target"}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.test"}};
    const auto observe = [](std::string id, std::string queryId, std::string entityId) {
        return operation(std::move(id), "rule.value", std::move(entityId), 1000, "",
                         GeA1ResourceAccess::observe,
                         GeA1Observe{std::move(queryId),
                                     {"p1"},
                                     GeA1ValueType::inputSample,
                                     GeA1WindowShape::halfOpen,
                                     0,
                                     1000,
                                     4,
                                     0,
                                     0,
                                     GeA1ReadMode::incrementalObserve});
    };
    const auto compare = [](std::string id, std::string resultId, std::string queryId,
                            std::string entityId) {
        return operation(std::move(id), "rule.value", std::move(entityId), 1000, "",
                         GeA1ResourceAccess::observe,
                         GeA1AtLeast{std::move(resultId), std::move(queryId), std::int64_t{1}});
    };
    GeA1ExecutionBlock main;
    main.id = "main";
    main.operations = {
        observe("a.observe.one", "q.a.one", "A"),
        observe("a.observe.two", "q.a.two", "A"),
        compare("a.atleast.one", "r.a.one", "q.a.one", "A"),
        compare("a.atleast.two", "r.a.two", "q.a.two", "A"),
        observe("c.observe.one", "q.c.one", "S/target"),
        observe("c.observe.two", "q.c.two", "S/target"),
        compare("c.atleast.one", "r.c.one", "q.c.one", "S/target"),
        compare("c.atleast.two", "r.c.two", "q.c.two", "S/target"),
    };
    plan.body.blocks = {std::move(main)};
    plan.body.entryBlockId = "main";
    plan.evidence.requirements = {
        GeA1Requirement{"block", "main"},
        GeA1Requirement{"entity", "direct:A"},
        GeA1Requirement{"entity", "cxt:test/S/target"},
        GeA1Requirement{"operation", "a.observe.one"},
        GeA1Requirement{"operation", "a.observe.two"},
        GeA1Requirement{"operation", "a.atleast.one"},
        GeA1Requirement{"operation", "a.atleast.two"},
        GeA1Requirement{"operation", "c.observe.one"},
        GeA1Requirement{"operation", "c.observe.two"},
        GeA1Requirement{"operation", "c.atleast.one"},
        GeA1Requirement{"operation", "c.atleast.two"},
        GeA1Requirement{"port", "p1"},
        GeA1Requirement{"premise", "input.test"},
    };
    std::sort(plan.evidence.requirements.begin(), plan.evidence.requirements.end());
    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 16;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 16;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 16;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 11;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 8;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 8;
    plan.evidence.declaredUpperBounds = bounds;
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.test", 4, "observations", "value-identity-test"}};
    const auto target = targetForBounds(bounds, {GeA1TargetFact{"input.test", 4}});
    auto baseline = preparePlan(plan, target);
    REQUIRE(baseline);
    auto baselineDiff = diffDirectAndCxt(*baseline);
    REQUIRE(baselineDiff);
    CHECK(baselineDiff->identityDistinctionVerified);

    auto* firstDirectCompare = findBlockOperation(plan, "main", "a.atleast.one");
    auto* secondDirectCompare = findBlockOperation(plan, "main", "a.atleast.two");
    REQUIRE(firstDirectCompare != nullptr);
    REQUIRE(secondDirectCompare != nullptr);
    std::swap(std::get<GeA1AtLeast>(firstDirectCompare->instruction).queryId,
              std::get<GeA1AtLeast>(secondDirectCompare->instruction).queryId);
    auto changed = preparePlan(plan, target);
    REQUIRE(changed);
    auto changedDiff = diffDirectAndCxt(*changed);
    REQUIRE(changedDiff);
    CHECK_FALSE(changedDiff->identityDistinctionVerified);
    CHECK_FALSE(changedDiff->equivalent);
    CHECK(std::any_of(changedDiff->mismatches.begin(), changedDiff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "value_reference"; }));
}

TEST_CASE("GE-A1 input-time payloads require a Found proof on every reachable path",
          "[judgement][ge-a1][t-02][finite-values][time-proof][negative]") {
    using namespace gea1_tests;
    auto baselinePlan = inputTimeProofPlan();
    const auto bounds = baselinePlan.evidence.declaredUpperBounds;
    const auto target = targetForBounds(bounds, {GeA1TargetFact{"input.proof", 1}});
    auto prepared = preparePlan(baselinePlan, target);
    REQUIRE(prepared);
    const auto* commit =
        findTypedActionByInstruction(prepared->summary(), "fact.commit", "fact.proof");
    REQUIRE(commit != nullptr);
    CHECK(commit->logicalTimeSource == std::optional<GeA1TimeSource>{inputTimeSource("q.open")});

    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
    };

    auto noFound = baselinePlan;
    auto* atLeast = findBlockOperation(noFound, "choose", "choose.atleast");
    REQUIRE(atLeast != nullptr);
    std::get<GeA1AtLeast>(atLeast->instruction).threshold = 0;
    expectInvalid(noFound, "gea1.plan.value.found_required");

    auto exclusiveProof = baselinePlan;
    auto& falseBranch = exclusiveProof.body.blocks.front().branches[1];
    REQUIRE(falseBranch.label == GeA1MatchLabel::booleanFalse);
    falseBranch.terminal = false;
    falseBranch.targetBlockId = "join";
    expectInvalid(exclusiveProof, "gea1.plan.value.found_required");
}

TEST_CASE("GE-A1 EarliestTime records and validates explicit per-port earliest coverage",
          "[judgement][ge-a1][t-02][finite-values][earliest-coverage][negative]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    auto baseline = preparePlan(typedFirstChartPlan(false, false), target);
    REQUIRE(baseline);
    const auto* earliestAction =
        findTypedAction(baseline->summary(), "time.earliest", "earliest.target");
    REQUIRE(earliestAction != nullptr);
    CHECK(earliestAction->earliestCandidateTimeMs == 9001);
    REQUIRE(earliestAction->earliestCoverage.size() == 3);
    CHECK(earliestAction->earliestCoverage.front().prefixStartMs == 8980);
    CHECK(earliestAction->earliestCoverage.front().prefixEndMs == 9001);
    CHECK(earliestAction->earliestCoverage.front().confirmationBoundaryMs == 9001);

    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
        CHECK(errorContext(rejected.error(), "category") == "invalid_relation");
        CHECK(errorContext(rejected.error(), "stage") == "prepare");
        CHECK(errorContext(rejected.error(), "phase") == "preflight");
    };
    const auto earliestOf = [](GeA1Plan& plan) -> GeA1EarliestTime& {
        auto* operation = findBlockOperation(plan, "earliest", "typed.earliest");
        REQUIRE(operation != nullptr);
        return std::get<GeA1EarliestTime>(operation->instruction);
    };

    auto missingCandidate = typedFirstChartPlan(false, false);
    earliestOf(missingCandidate).candidateTimeMs.reset();
    expectInvalid(missingCandidate, "gea1.plan.earliest.coverage_missing");

    auto missingCoverage = typedFirstChartPlan(false, false);
    earliestOf(missingCoverage).coverage.clear();
    expectInvalid(missingCoverage, "gea1.plan.earliest.coverage_missing");

    auto candidateOutside = typedFirstChartPlan(false, false);
    auto& outside = earliestOf(candidateOutside);
    outside.candidateTimeMs = 9020;
    for (auto& coverage : outside.coverage) {
        coverage.prefixEndMs = 9020;
        coverage.confirmationBoundaryMs = 9020;
    }
    expectInvalid(candidateOutside, "gea1.plan.earliest.coverage_candidate");

    auto zeroObservationBound = typedFirstChartPlan(false, false);
    auto* zeroObserve = findBlockOperation(zeroObservationBound, "dispatch", "typed.observe");
    auto* zeroAtLeast = findBlockOperation(zeroObservationBound, "dispatch", "typed.atleast");
    auto* zeroExactly = findBlockOperation(zeroObservationBound, "dispatch", "typed.exactly");
    REQUIRE(zeroObserve != nullptr);
    REQUIRE(zeroAtLeast != nullptr);
    REQUIRE(zeroExactly != nullptr);
    std::get<GeA1Observe>(zeroObserve->instruction).maxObservations = 0;
    std::get<GeA1AtLeast>(zeroAtLeast->instruction).threshold = 0;
    std::get<GeA1Exactly>(zeroExactly->instruction).threshold = 0;
    expectInvalid(zeroObservationBound, "gea1.plan.earliest.coverage_candidate");

    auto extraPort = typedFirstChartPlan(false, false);
    earliestOf(extraPort).coverage.push_back(
        GeA1EarliestPortCoverage{"p4", 8980, 9001, 9001, "input.confirmation_ms"});
    expectInvalid(extraPort, "gea1.plan.earliest.coverage_port");

    auto duplicatePort = typedFirstChartPlan(false, false);
    earliestOf(duplicatePort)
        .coverage.push_back(
            GeA1EarliestPortCoverage{"p1", 8980, 9001, 9001, "input.confirmation_ms"});
    expectInvalid(duplicatePort, "gea1.plan.earliest.coverage_port");

    auto missingPort = typedFirstChartPlan(false, false);
    earliestOf(missingPort).coverage.pop_back();
    expectInvalid(missingPort, "gea1.plan.earliest.coverage_missing");

    auto wrongPrefix = typedFirstChartPlan(false, false);
    earliestOf(wrongPrefix).coverage.front().prefixStartMs = 8981;
    expectInvalid(wrongPrefix, "gea1.plan.earliest.coverage_prefix");

    auto wrongBoundary = typedFirstChartPlan(false, false);
    earliestOf(wrongBoundary).coverage.front().confirmationBoundaryMs = 9002;
    expectInvalid(wrongBoundary, "gea1.plan.earliest.coverage_boundary");

    auto wrongPremise = typedFirstChartPlan(false, false);
    earliestOf(wrongPremise).coverage.front().premiseKey = "input.other";
    expectInvalid(wrongPremise, "gea1.plan.earliest.coverage_premise");

    auto movedCandidate = typedFirstChartPlan(false, false);
    auto& moved = earliestOf(movedCandidate);
    moved.candidateTimeMs = 9002;
    for (auto& coverage : moved.coverage) {
        coverage.prefixEndMs = 9002;
        coverage.confirmationBoundaryMs = 9002;
    }
    auto movedPrepared = preparePlan(movedCandidate, target);
    REQUIRE(movedPrepared);
    CHECK(movedPrepared->candidateFingerprint() != baseline->candidateFingerprint());
    auto movedDiff = diffNamedAndInline(*baseline, *movedPrepared);
    REQUIRE(movedDiff);
    CHECK_FALSE(movedDiff->equivalent);
    CHECK(hasTypedMismatch(*movedDiff, "query_coverage"));

    auto leftBoundary = typedFirstChartPlan(false, false);
    auto& leftHit = earliestOf(leftBoundary);
    leftHit.candidateTimeMs = 8980;
    for (auto& coverage : leftHit.coverage) {
        coverage.prefixStartMs = 8980;
        coverage.prefixEndMs = 8980;
        coverage.confirmationBoundaryMs = 8980;
    }
    REQUIRE(preparePlan(leftBoundary, target));

    auto singlePoint = typedFirstChartPlan(false, false);
    auto* pointObserve = findBlockOperation(singlePoint, "dispatch", "typed.observe");
    REQUIRE(pointObserve != nullptr);
    auto& pointQuery = std::get<GeA1Observe>(pointObserve->instruction);
    pointQuery.shape = GeA1WindowShape::singlePoint;
    pointQuery.startMs = 9001;
    pointQuery.endMs = 9001;
    auto& pointEarliest = earliestOf(singlePoint);
    for (auto& coverage : pointEarliest.coverage) {
        coverage.prefixStartMs = 9001;
        coverage.prefixEndMs = 9001;
        coverage.confirmationBoundaryMs = 9001;
    }
    auto pointPrepared = preparePlan(singlePoint, target);
    REQUIRE(pointPrepared);
    const auto* pointAction =
        findTypedAction(pointPrepared->summary(), "time.earliest", "earliest.target");
    REQUIRE(pointAction != nullptr);
    CHECK(pointAction->resultMinimumTimeMs == 9001);
    CHECK(pointAction->resultMaximumTimeMs == 9001);
}

TEST_CASE("GE-A1 Subtract reports signed duration bounds at positive, zero, negative and boundary "
          "targets",
          "[judgement][ge-a1][t-02][finite-values][subtract][range]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    auto baselinePrepared = preparePlan(typedFirstChartPlan(false, false), target);
    REQUIRE(baselinePrepared);
    const auto* baselineAction =
        findTypedAction(baselinePrepared->summary(), "duration.subtract", "delta");
    REQUIRE(baselineAction != nullptr);
    CHECK(baselineAction->resultMinimumDurationMs == -20);
    CHECK(baselineAction->resultMaximumDurationMs == 19);

    struct RangeObservation final {
        std::int64_t minimum;
        std::int64_t maximum;
        std::string fingerprint;
    };
    const auto observeRange = [&](std::int64_t targetTimeMs) -> RangeObservation {
        auto plan = typedFirstChartPlan(false, false);
        auto* operation = findBlockOperation(plan, "calc", "typed.subtract");
        REQUIRE(operation != nullptr);
        std::get<GeA1Subtract>(operation->instruction).target.constantMs = targetTimeMs;
        auto prepared = preparePlan(plan, target);
        REQUIRE(prepared);
        const auto* action = findTypedAction(prepared->summary(), "duration.subtract", "delta");
        REQUIRE(action != nullptr);
        CHECK(action->targetTimeMs == std::optional<std::int64_t>{targetTimeMs});
        return RangeObservation{*action->resultMinimumDurationMs, *action->resultMaximumDurationMs,
                                std::string{prepared->candidateFingerprint()}};
    };

    const auto zeroBoundary = observeRange(8980);
    CHECK(zeroBoundary.minimum == 0);
    CHECK(zeroBoundary.maximum == 39);
    CHECK(zeroBoundary.fingerprint != baselinePrepared->candidateFingerprint());

    const auto positiveBoundary = observeRange(0);
    CHECK(positiveBoundary.minimum == 8980);
    CHECK(positiveBoundary.maximum == 9019);
    CHECK(positiveBoundary.fingerprint != baselinePrepared->candidateFingerprint());

    const auto shifted = observeRange(9001);
    CHECK(shifted.minimum == -21);
    CHECK(shifted.maximum == 18);
    CHECK(shifted.fingerprint != baselinePrepared->candidateFingerprint());

    const auto negative = observeRange(9020);
    CHECK(negative.minimum == -40);
    CHECK(negative.maximum == -1);
    CHECK(negative.fingerprint != baselinePrepared->candidateFingerprint());

    auto zeroTargetPlan = typedFirstChartPlan(false, false);
    auto* zeroTargetOperation = findBlockOperation(zeroTargetPlan, "calc", "typed.subtract");
    REQUIRE(zeroTargetOperation != nullptr);
    std::get<GeA1Subtract>(zeroTargetOperation->instruction).target.constantMs = 8980;
    auto zeroTargetPrepared = preparePlan(zeroTargetPlan, target);
    REQUIRE(zeroTargetPrepared);
    auto rangeDiff = diffNamedAndInline(*baselinePrepared, *zeroTargetPrepared);
    REQUIRE(rangeDiff);
    CHECK_FALSE(rangeDiff->equivalent);
    CHECK(hasTypedMismatch(*rangeDiff, "target"));

    auto extremeTarget = typedFirstChartPlan(false, false);
    auto* maxTarget = findBlockOperation(extremeTarget, "calc", "typed.subtract");
    REQUIRE(maxTarget != nullptr);
    std::get<GeA1Subtract>(maxTarget->instruction).target.constantMs =
        std::numeric_limits<std::int64_t>::max();
    auto extremePrepared = preparePlan(extremeTarget, target);
    REQUIRE(extremePrepared);
    const auto* extremeAction =
        findTypedAction(extremePrepared->summary(), "duration.subtract", "delta");
    REQUIRE(extremeAction != nullptr);
    CHECK(extremeAction->resultMinimumDurationMs ==
          std::numeric_limits<std::int64_t>::min() + 8981);
    CHECK(extremeAction->resultMaximumDurationMs ==
          std::numeric_limits<std::int64_t>::min() + 9020);
}

TEST_CASE("GE-A1 side-effect summaries retain complete provenance and same-path publication order",
          "[judgement][ge-a1][t-02][finite-values][provenance][publication]") {
    using namespace gea1_tests;
    const auto target = typedTargetFor(typedBounds(false));
    auto inlinePrepared = preparePlan(typedFirstChartPlan(false, false), target);
    auto namedPrepared =
        preparePlan(typedFirstChartPlan(true, false), typedTargetFor(typedBounds(true)));
    REQUIRE(inlinePrepared);
    REQUIRE(namedPrepared);

    const auto* write =
        findTypedActionByInstruction(inlinePrepared->summary(), "state.write", "state.A.region");
    const auto* commit =
        findTypedActionByInstruction(inlinePrepared->summary(), "fact.commit", "fact.opened");
    const auto* feedback =
        findTypedActionByInstruction(inlinePrepared->summary(), "feedback.emit", "feedback.opened");
    REQUIRE(write != nullptr);
    REQUIRE(commit != nullptr);
    REQUIRE(feedback != nullptr);
    CHECK(write->blockId == "earliest");
    CHECK(write->operationId == "typed.write.region");
    CHECK(write->ruleId == "rule.earliest");
    CHECK(write->sourcePath == "/body/blocks/earliest/operations/0");
    CHECK(write->expansionPath == "block:earliest/op.0:typed.write.region");
    CHECK(write->expansionOrdinal == 0);
    CHECK(commit->operationId == "typed.commit.opened");
    CHECK(commit->sourcePath == "/body/blocks/earliest/operations/1");
    CHECK(commit->expansionOrdinal == 1);
    CHECK(feedback->operationId == "typed.feedback.opened");
    CHECK(feedback->sourcePath == "/body/blocks/earliest/operations/2");
    CHECK(feedback->expansionOrdinal == 2);

    const auto traceIndex = [&](std::string_view operationId) -> std::size_t {
        const auto found =
            std::find_if(inlinePrepared->summary().semanticTrace.begin(),
                         inlinePrepared->summary().semanticTrace.end(),
                         [&](const auto& action) { return action.operationId == operationId; });
        REQUIRE(found != inlinePrepared->summary().semanticTrace.end());
        return static_cast<std::size_t>(
            std::distance(inlinePrepared->summary().semanticTrace.begin(), found));
    };
    CHECK(traceIndex("typed.write.region") < traceIndex("typed.commit.opened"));
    CHECK(traceIndex("typed.commit.opened") < traceIndex("typed.feedback.opened"));

    const auto* namedWrite =
        findTypedActionByInstruction(namedPrepared->summary(), "state.write", "state.A.region");
    REQUIRE(namedWrite != nullptr);
    CHECK(namedWrite->sourcePath == "/body/namedRules/rule.earliest/operations/0");
    CHECK(namedWrite->expansionPath ==
          "block:earliest/call.1:rule.earliest/op.0:typed.write.region");

    auto reorderedPlan = typedFirstChartPlan(false, false);
    auto& earliestOperations = reorderedPlan.body.blocks[1].operations;
    REQUIRE(earliestOperations.size() >= 3);
    std::swap(earliestOperations[0], earliestOperations[1]);
    auto reorderedPrepared = preparePlan(reorderedPlan, target);
    REQUIRE(reorderedPrepared);
    CHECK(reorderedPrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto reorderedDiff = diffNamedAndInline(*inlinePrepared, *reorderedPrepared);
    REQUIRE(reorderedDiff);
    CHECK_FALSE(reorderedDiff->equivalent);
    CHECK(hasTypedMismatch(*reorderedDiff, "publication_order"));

    auto provenancePlan = typedFirstChartPlan(false, false);
    auto* changedFeedback = findBlockOperation(provenancePlan, "earliest", "typed.feedback.opened");
    REQUIRE(changedFeedback != nullptr);
    changedFeedback->ruleId = "rule.earliest.changed";
    auto provenancePrepared = preparePlan(provenancePlan, target);
    REQUIRE(provenancePrepared);
    CHECK(provenancePrepared->candidateFingerprint() != inlinePrepared->candidateFingerprint());
    auto provenanceDiff = diffNamedAndInline(*inlinePrepared, *provenancePrepared);
    REQUIRE(provenanceDiff);
    CHECK_FALSE(provenanceDiff->equivalent);
    CHECK(hasTypedMismatch(*provenanceDiff, "publication_order"));
}

TEST_CASE("GE-A1 unconditional branches reject labels and publication ordinals stay per entity and "
          "ordered",
          "[judgement][ge-a1][t-02][finite-values][publication][labels]") {
    using namespace gea1_tests;
    const auto typedTarget = typedTargetFor(typedBounds(false));
    const auto firstTarget = targetFor(expectedBounds(false));

    auto unconditional = firstChartPlan(false, false);
    REQUIRE(preparePlan(unconditional, firstTarget));

    auto labelled = firstChartPlan(false, false);
    labelled.body.blocks.front().branches.front().label = GeA1MatchLabel::booleanTrue;
    auto labelledRejected = preparePlan(labelled, firstTarget);
    REQUIRE_FALSE(labelledRejected);
    CHECK(labelledRejected.error().code() == "gea1.plan.match.unconditional_label");

    auto unknownLabel = firstChartPlan(false, false);
    unknownLabel.body.blocks.front().branches.front().label = static_cast<GeA1MatchLabel>(250);
    auto unknownRejected = preparePlan(unknownLabel, firstTarget);
    REQUIRE_FALSE(unknownRejected);
    CHECK(unknownRejected.error().code() == "gea1.plan.match.unconditional_label");

    const auto expectOrdinalInvalid = [&](auto mutate, std::string_view code) {
        auto plan = typedFirstChartPlan(false, false);
        mutate(plan);
        auto rejected = preparePlan(plan, typedTarget);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
    };
    expectOrdinalInvalid(
        [](GeA1Plan& plan) {
            auto* commit = findBlockOperation(plan, "calc", "typed.commit.hit");
            REQUIRE(commit != nullptr);
            std::get<GeA1CommitFact>(commit->instruction).publicationOrdinal = 2;
        },
        "gea1.plan.publication.order");
    expectOrdinalInvalid(
        [](GeA1Plan& plan) {
            auto* commit = findBlockOperation(plan, "calc", "typed.commit.hit");
            REQUIRE(commit != nullptr);
            std::get<GeA1CommitFact>(commit->instruction).publicationOrdinal = 1;
        },
        "gea1.plan.publication.order");
    expectOrdinalInvalid(
        [](GeA1Plan& plan) {
            auto* commit = findBlockOperation(plan, "earliest", "typed.commit.opened");
            REQUIRE(commit != nullptr);
            std::get<GeA1CommitFact>(commit->instruction).publicationOrdinal = 0;
        },
        "gea1.plan.publication.order");
    expectOrdinalInvalid(
        [](GeA1Plan& plan) {
            auto* feedback = findBlockOperation(plan, "calc", "typed.feedback.hit");
            REQUIRE(feedback != nullptr);
            std::get<GeA1EmitFeedback>(feedback->instruction).publicationOrdinal = 3;
        },
        "gea1.plan.feedback.order");
    expectOrdinalInvalid(
        [](GeA1Plan& plan) {
            auto* feedback = findBlockOperation(plan, "calc", "typed.feedback.hit");
            REQUIRE(feedback != nullptr);
            std::get<GeA1EmitFeedback>(feedback->instruction).publicationOrdinal = 0;
        },
        "gea1.plan.publication.order");

    auto crossEntity = identityDiffPlan();
    auto crossEntityPrepared = preparePlan(
        crossEntity, targetForBounds(identityDiffBounds(), {GeA1TargetFact{"input.test", 4}}));
    REQUIRE(crossEntityPrepared);
    CHECK(crossEntityPrepared->candidateFingerprint().size() > 0);
}
TEST_CASE(
    "GE-A1 without Match permits one explicit terminal branch and rejects labels or bad targets",
    "[judgement][ge-a1][t-02][finite-values][labels][publication]") {
    using namespace gea1_tests;
    auto terminalPlan = typedFirstChartPlan(false, false);
    const auto coverageBlock =
        std::find_if(terminalPlan.body.blocks.begin(), terminalPlan.body.blocks.end(),
                     [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(coverageBlock != terminalPlan.body.blocks.end());
    REQUIRE(coverageBlock->branches.empty());
    coverageBlock->branches = {
        GeA1BranchEdge{"coverage.terminal", {}, {}, GeA1MatchLabel::unlabeled, true}};

    auto bounds = typedBounds(false);
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] += 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] += 1;
    terminalPlan.evidence.declaredUpperBounds = bounds;
    auto requirements = typedRequirements(false);
    requirements.push_back(GeA1Requirement{"branch", "coverage.terminal"});
    std::sort(requirements.begin(), requirements.end());
    terminalPlan.evidence.requirements = std::move(requirements);
    const auto target = typedTargetFor(bounds);

    auto prepared = preparePlan(terminalPlan, target);
    REQUIRE(prepared);
    const auto coverageFlow =
        std::find_if(prepared->summary().controlFlow.begin(), prepared->summary().controlFlow.end(),
                     [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(coverageFlow != prepared->summary().controlFlow.end());
    REQUIRE(coverageFlow->branches.size() == 1);
    CHECK(coverageFlow->branches.front().terminal);
    CHECK(coverageFlow->branches.front().targetBlockId.empty());

    const auto expectInvalid = [&](const GeA1Plan& plan, std::string_view code) {
        auto rejected = preparePlan(plan, target);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == code);
    };

    auto labelled = terminalPlan;
    auto labelledBlock = std::find_if(labelled.body.blocks.begin(), labelled.body.blocks.end(),
                                      [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(labelledBlock != labelled.body.blocks.end());
    labelledBlock->branches.front().label = GeA1MatchLabel::booleanTrue;
    expectInvalid(labelled, "gea1.plan.match.unconditional_label");

    auto terminalWithTarget = terminalPlan;
    auto targetedBlock =
        std::find_if(terminalWithTarget.body.blocks.begin(), terminalWithTarget.body.blocks.end(),
                     [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(targetedBlock != terminalWithTarget.body.blocks.end());
    targetedBlock->branches.front().targetBlockId = "dispatch";
    expectInvalid(terminalWithTarget, "gea1.plan.match.termination");

    auto missingTarget = terminalPlan;
    auto missingBlock =
        std::find_if(missingTarget.body.blocks.begin(), missingTarget.body.blocks.end(),
                     [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(missingBlock != missingTarget.body.blocks.end());
    missingBlock->branches.front().terminal = false;
    expectInvalid(missingTarget, "gea1.plan.target.missing");

    auto predicated = terminalPlan;
    auto predicatedBlock =
        std::find_if(predicated.body.blocks.begin(), predicated.body.blocks.end(),
                     [](const auto& block) { return block.id == "coverage"; });
    REQUIRE(predicatedBlock != predicated.body.blocks.end());
    predicatedBlock->branches.front().predicateId = "predicate.dispatch.true";
    expectInvalid(predicated, "gea1.plan.match.unbound");
}
TEST_CASE(
    "GE-A1 repeated named-rule calls isolate local results and keep bounded expansion provenance",
    "[judgement][ge-a1][t-02][finite-values][scope][named]") {
    using namespace gea1_tests;
    GeA1Plan plan;
    plan.identity = "plan.gea1.local-scope.repeated";
    plan.scoringMode = GeA1ScoringMode::unscored;
    plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
    plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.scope"}};
    plan.body.namedRules = {GeA1NamedRule{
        "rule.local",
        {operation("local.observe", "rule.local", "A", 1000, "", GeA1ResourceAccess::observe,
                   GeA1Observe{"q.local",
                               {"p1"},
                               GeA1ValueType::inputSample,
                               GeA1WindowShape::halfOpen,
                               0,
                               1000,
                               1,
                               0,
                               0,
                               GeA1ReadMode::incrementalObserve}),
         operation("local.atleast", "rule.local", "A", 1000, "", GeA1ResourceAccess::observe,
                   GeA1AtLeast{"r.local", "q.local", std::int64_t{1}})}}};
    GeA1ExecutionBlock main;
    main.id = "main";
    main.operations = {callOperation("call.local.one", "caller", 1000, "rule.local"),
                       callOperation("call.local.two", "caller", 1000, "rule.local")};
    plan.body.blocks = {std::move(main)};
    plan.body.entryBlockId = "main";

    GeA1DerivedBounds bounds;
    bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 1;
    bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 2;
    bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = 6;
    bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = 4;
    bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = 4;
    plan.evidence.declaredUpperBounds = bounds;
    plan.evidence.requirements = {
        GeA1Requirement{"block", "main"},
        GeA1Requirement{"entity", "direct:A"},
        GeA1Requirement{"operation", "call.local.one"},
        GeA1Requirement{"operation", "call.local.two"},
        GeA1Requirement{"operation", "local.observe"},
        GeA1Requirement{"operation", "local.atleast"},
        GeA1Requirement{"port", "p1"},
        GeA1Requirement{"premise", "input.scope"},
        GeA1Requirement{"rule", "rule.local"},
    };
    std::sort(plan.evidence.requirements.begin(), plan.evidence.requirements.end());
    plan.evidence.externalPremises = {
        GeA1ExternalPremise{"input.scope", 1, "observations", "local-scope-test"}};

    GeA1TargetConfiguration target;
    target.name = "local-scope-target";
    target.facts = {GeA1TargetFact{"input.scope", 1}};
    target.memoryModel = GeA1MemoryModel{1, 1, 1, 1, 1, 1, 1, 1};
    target.maxExpansionOperations = 16;
    for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
        target.limits.push_back(
            GeA1BudgetLimit{static_cast<GeA1BudgetDimension>(index), bounds.values[index]});
    }

    auto prepared = preparePlan(plan, target);
    REQUIRE(prepared);
    std::vector<const GeA1NormalizedAction*> observes;
    for (const auto& action : prepared->summary().semanticTrace) {
        if (action.kind == "query.observe")
            observes.push_back(&action);
    }
    REQUIRE(observes.size() == 2);
    CHECK(observes[0]->resultId == "q.local");
    CHECK(observes[1]->resultId == "q.local");
    CHECK(observes[0]->sourcePath == "/body/namedRules/rule.local/operations/0");
    CHECK(observes[1]->sourcePath == "/body/namedRules/rule.local/operations/0");
    CHECK(observes[0]->expansionPath == "block:main/call.1:rule.local/op.0:local.observe");
    CHECK(observes[1]->expansionPath == "block:main/call.2:rule.local/op.2:local.observe");
    CHECK(observes[0]->expansionOrdinal == 0);
    CHECK(observes[1]->expansionOrdinal == 2);
    CHECK(observes[0]->expansionPath != observes[1]->expansionPath);

    auto consumedPlan = plan;
    consumedPlan.body.blocks.front().operations.push_back(
        operation("main.read.returned", "caller", "A", 1000, "", GeA1ResourceAccess::observe,
                  GeA1AtLeast{"returned", "r.local", std::int64_t{1}}));
    auto consumed = preparePlan(consumedPlan, target);
    REQUIRE_FALSE(consumed);
    CHECK(consumed.error().code() == "gea1.plan.value.ambiguous_binding");
}

TEST_CASE("GE-A1 branch-local named calls do not merge scoped results or falsely collide",
          "[judgement][ge-a1][t-02][finite-values][scope][path]") {
    using namespace gea1_tests;
    const auto makePlan = [](bool readMergedLocal) -> GeA1Plan {
        GeA1Plan plan;
        plan.identity = readMergedLocal ? "plan.gea1.local-scope.merge.invalid"
                                        : "plan.gea1.local-scope.merge.valid";
        plan.scoringMode = GeA1ScoringMode::unscored;
        plan.body.entities = {GeA1Entity{"A", GeA1EntityKind::direct, {}, {}}};
        plan.body.ports = {GeA1InputPort{"p1", GeA1ValueType::inputSample, "input.scope"}};
        plan.body.predicates = {
            predicateBinding("predicate.scope.true", "choose.ready", GeA1MatchLabel::booleanTrue),
            predicateBinding("predicate.scope.false", "choose.ready", GeA1MatchLabel::booleanFalse),
            predicateBinding("predicate.scope.gap", "choose.ready", GeA1MatchLabel::booleanGap),
        };
        plan.body.namedRules = {GeA1NamedRule{
            "rule.local",
            {operation("local.observe", "rule.local", "A", 1000, "", GeA1ResourceAccess::observe,
                       GeA1Observe{"q.local",
                                   {"p1"},
                                   GeA1ValueType::inputSample,
                                   GeA1WindowShape::halfOpen,
                                   0,
                                   1000,
                                   1,
                                   0,
                                   0,
                                   GeA1ReadMode::incrementalObserve}),
             operation("local.atleast", "rule.local", "A", 1000, "", GeA1ResourceAccess::observe,
                       GeA1AtLeast{"r.local", "q.local", std::int64_t{1}})}}};

        GeA1ExecutionBlock choose;
        choose.id = "choose";
        choose.operations = {
            operation("choose.observe", "rule.choose", "A", 1000, "", GeA1ResourceAccess::observe,
                      GeA1Observe{"q.choose",
                                  {"p1"},
                                  GeA1ValueType::inputSample,
                                  GeA1WindowShape::halfOpen,
                                  0,
                                  1000,
                                  1,
                                  0,
                                  0,
                                  GeA1ReadMode::incrementalObserve}),
            operation("choose.atleast", "rule.choose", "A", 1000, "", GeA1ResourceAccess::observe,
                      GeA1AtLeast{"choose.ready", "q.choose", std::int64_t{1}}),
            operation("choose.match", "rule.choose", "A", 1000, "", GeA1ResourceAccess::observe,
                      GeA1Match{"choose.ready", GeA1ValueType::boolean})};
        choose.branches = {GeA1BranchEdge{"choose.true", "left", "predicate.scope.true",
                                          GeA1MatchLabel::booleanTrue, false},
                           GeA1BranchEdge{"choose.false", "right", "predicate.scope.false",
                                          GeA1MatchLabel::booleanFalse, false},
                           GeA1BranchEdge{"choose.gap", "right", "predicate.scope.gap",
                                          GeA1MatchLabel::booleanGap, false}};
        GeA1ExecutionBlock left;
        left.id = "left";
        left.operations = {callOperation("call.left", "caller", 1000, "rule.local")};
        left.branches = {GeA1BranchEdge{"left.next", "join"}};
        GeA1ExecutionBlock right;
        right.id = "right";
        right.operations = {callOperation("call.right", "caller", 1000, "rule.local")};
        right.branches = {GeA1BranchEdge{"right.next", "join"}};
        GeA1ExecutionBlock join;
        join.id = "join";
        if (readMergedLocal) {
            join.operations = {operation("join.atleast", "rule.join", "A", 1000, "",
                                         GeA1ResourceAccess::observe,
                                         GeA1AtLeast{"joined.result", "q.local", std::int64_t{1}})};
        }
        plan.body.blocks = {std::move(choose), std::move(left), std::move(right), std::move(join)};
        plan.body.entryBlockId = "choose";

        GeA1DerivedBounds bounds;
        bounds.values[budgetIndex(GeA1BudgetDimension::entities)] = 1;
        bounds.values[budgetIndex(GeA1BudgetDimension::operations)] = readMergedLocal ? 6 : 5;
        bounds.values[budgetIndex(GeA1BudgetDimension::inputDensity)] = 2;
        bounds.values[budgetIndex(GeA1BudgetDimension::pendingReceipts)] = 2;
        bounds.values[budgetIndex(GeA1BudgetDimension::backlog)] = 2;
        bounds.values[budgetIndex(GeA1BudgetDimension::prepareMemory)] = readMergedLocal ? 15 : 14;
        bounds.values[budgetIndex(GeA1BudgetDimension::productMemory)] = readMergedLocal ? 13 : 12;
        bounds.values[budgetIndex(GeA1BudgetDimension::advanceWork)] = readMergedLocal ? 6 : 5;
        plan.evidence.declaredUpperBounds = bounds;
        plan.evidence.requirements = {
            GeA1Requirement{"block", "choose"},
            GeA1Requirement{"block", "left"},
            GeA1Requirement{"block", "right"},
            GeA1Requirement{"block", "join"},
            GeA1Requirement{"branch", "choose.true"},
            GeA1Requirement{"branch", "choose.false"},
            GeA1Requirement{"branch", "choose.gap"},
            GeA1Requirement{"branch", "left.next"},
            GeA1Requirement{"branch", "right.next"},
            GeA1Requirement{"entity", "direct:A"},
            GeA1Requirement{"operation", "call.left"},
            GeA1Requirement{"operation", "call.right"},
            GeA1Requirement{"operation", "choose.observe"},
            GeA1Requirement{"operation", "choose.atleast"},
            GeA1Requirement{"operation", "choose.match"},
            GeA1Requirement{"operation", "local.observe"},
            GeA1Requirement{"operation", "local.atleast"},
            GeA1Requirement{"predicate", "predicate.scope.true"},
            GeA1Requirement{"predicate", "predicate.scope.false"},
            GeA1Requirement{"predicate", "predicate.scope.gap"},
            GeA1Requirement{"port", "p1"},
            GeA1Requirement{"premise", "input.scope"},
            GeA1Requirement{"rule", "rule.local"},
        };
        if (readMergedLocal)
            plan.evidence.requirements.push_back(GeA1Requirement{"operation", "join.atleast"});
        std::sort(plan.evidence.requirements.begin(), plan.evidence.requirements.end());
        plan.evidence.externalPremises = {
            GeA1ExternalPremise{"input.scope", 1, "observations", "local-scope-test"}};
        return plan;
    };
    const auto makeTarget = [](const GeA1Plan& plan) {
        GeA1TargetConfiguration target;
        target.name = "local-scope-branch-target";
        target.facts = {GeA1TargetFact{"input.scope", 1}};
        target.memoryModel = GeA1MemoryModel{1, 1, 1, 1, 1, 1, 1, 1};
        target.maxExpansionOperations = 32;
        for (std::size_t index = 0; index < kGeA1BudgetDimensionCount; ++index) {
            target.limits.push_back(
                GeA1BudgetLimit{static_cast<GeA1BudgetDimension>(index),
                                plan.evidence.declaredUpperBounds.values[index]});
        }
        return target;
    };

    const auto validPlan = makePlan(false);
    auto validPrepared = preparePlan(validPlan, makeTarget(validPlan));
    REQUIRE(validPrepared);
    std::vector<const GeA1NormalizedAction*> localObserves;
    for (const auto& action : validPrepared->summary().semanticTrace) {
        if (action.kind == "query.observe" && action.resultId == "q.local")
            localObserves.push_back(&action);
    }
    REQUIRE(localObserves.size() == 2);
    CHECK(localObserves[0]->expansionPath != localObserves[1]->expansionPath);

    const auto invalidPlan = makePlan(true);
    auto invalidPrepared = preparePlan(invalidPlan, makeTarget(invalidPlan));
    REQUIRE_FALSE(invalidPrepared);
    CHECK(invalidPrepared.error().code() == "gea1.plan.value.before_definition");
}
TEST_CASE("GE-A1 Exactly false zero proves Found only for a query with a possible Found result",
          "[judgement][ge-a1][t-02][finite-values][time-proof][boundary]") {
    using namespace gea1_tests;
    const auto makePlan = [](bool emptyWindow, bool zeroObservationBound) {
        auto plan = inputTimeProofPlan();
        auto* compare = findBlockOperation(plan, "choose", "choose.atleast");
        REQUIRE(compare != nullptr);
        const auto previous = std::get<GeA1AtLeast>(compare->instruction);
        compare->instruction = GeA1Exactly{previous.resultId, previous.queryId, std::int64_t{0}};
        auto& branches = plan.body.blocks.front().branches;
        REQUIRE(branches.size() == 3);
        branches[0].terminal = true;
        branches[0].targetBlockId.clear();
        branches[1].terminal = false;
        branches[1].targetBlockId = "proof";
        if (emptyWindow || zeroObservationBound) {
            auto* observe = findBlockOperation(plan, "choose", "choose.observe");
            REQUIRE(observe != nullptr);
            auto& query = std::get<GeA1Observe>(observe->instruction);
            if (emptyWindow) {
                query.startMs = 1000;
                query.endMs = 1000;
            }
            if (zeroObservationBound)
                query.maxObservations = 0;
        }
        return plan;
    };
    const auto validPlan = makePlan(false, false);
    auto validPrepared =
        preparePlan(validPlan, targetForBounds(validPlan.evidence.declaredUpperBounds,
                                               {GeA1TargetFact{"input.proof", 1}}));
    REQUIRE(validPrepared);

    const auto emptyPlan = makePlan(true, false);
    auto emptyPrepared =
        preparePlan(emptyPlan, targetForBounds(emptyPlan.evidence.declaredUpperBounds,
                                               {GeA1TargetFact{"input.proof", 1}}));
    REQUIRE_FALSE(emptyPrepared);
    CHECK(emptyPrepared.error().code() == "gea1.plan.value.found_required");

    const auto zeroBoundPlan = makePlan(false, true);
    auto zeroBoundPrepared =
        preparePlan(zeroBoundPlan, targetForBounds(zeroBoundPlan.evidence.declaredUpperBounds,
                                                   {GeA1TargetFact{"input.proof", 1}}));
    REQUIRE_FALSE(zeroBoundPrepared);
    CHECK(zeroBoundPrepared.error().code() == "gea1.plan.value.found_required");
}
TEST_CASE("GE-A1 direct/CXT differential checks fact payload and logical-time sources",
          "[judgement][ge-a1][t-02][finite-values][identity][differential]") {
    using namespace gea1_tests;
    const auto target = targetForBounds(identityDiffBounds(), {GeA1TargetFact{"input.test", 4}});
    auto baselinePlan = identityDiffPlan();
    auto baseline = preparePlan(baselinePlan, target);
    REQUIRE(baseline);
    auto baselineDiff = diffDirectAndCxt(*baseline);
    REQUIRE(baselineDiff);
    CHECK(baselineDiff->identityDistinctionVerified);

    auto payloadPlan = identityDiffPlan();
    auto* first = findBlockOperation(payloadPlan, "main", "c.commit.one");
    auto* second = findBlockOperation(payloadPlan, "main", "c.commit.two");
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    auto& firstCommit = std::get<GeA1CommitFact>(first->instruction);
    auto& secondCommit = std::get<GeA1CommitFact>(second->instruction);
    std::swap(firstCommit.payload.label, secondCommit.payload.label);
    auto payloadPrepared = preparePlan(payloadPlan, target);
    REQUIRE(payloadPrepared);
    auto payloadDiff = diffDirectAndCxt(*payloadPrepared);
    REQUIRE(payloadDiff);
    CHECK_FALSE(payloadDiff->identityDistinctionVerified);
    CHECK_FALSE(payloadDiff->equivalent);
    CHECK(std::any_of(payloadDiff->mismatches.begin(), payloadDiff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "payload_source"; }));

    auto timePlan = identityDiffPlan();
    auto* changedTime = findBlockOperation(timePlan, "main", "c.commit.two");
    REQUIRE(changedTime != nullptr);
    std::get<GeA1CommitFact>(changedTime->instruction).logicalTime = explicitTimeSource(1000);
    auto timePrepared = preparePlan(timePlan, target);
    REQUIRE(timePrepared);
    auto timeDiff = diffDirectAndCxt(*timePrepared);
    REQUIRE(timeDiff);
    CHECK_FALSE(timeDiff->identityDistinctionVerified);
    CHECK_FALSE(timeDiff->equivalent);
    CHECK(std::any_of(timeDiff->mismatches.begin(), timeDiff->mismatches.end(),
                      [](const auto& mismatch) { return mismatch.aspect == "time_source"; }));
}
