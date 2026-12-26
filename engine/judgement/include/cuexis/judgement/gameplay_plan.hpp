#pragma once

// Stage 7.5 GE-A1 candidate preflight surface.
//
// These types are a T-02 candidate test model, not a production API, artifact wire, ABI or
// capacity profile. The execution body contains only typed operations and control flow. The
// verification evidence carries product-supplied requirements, worst-case claims and external
// premises; it is checked independently against the body and the target configuration. An optional
// debug mapping is deliberately excluded from admission, bounds and candidate fingerprinting.

#include <cuexis/core/result.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "gameplay_plan_value_types.hpp"

namespace cuexis::judgement::ge_a1 {

inline constexpr std::string_view kExecutionSpec{"gea1.candidate.execution.v1"};
inline constexpr std::string_view kVerificationSpec{"gea1.candidate.verification.v1"};
inline constexpr std::string_view kArtifactBindingSpec{"gea1.candidate.binding.v1"};
inline constexpr std::string_view kQuantizationSpec{"gea1.candidate.quantization.ms.v1"};
inline constexpr std::string_view kInputConfigurationSpec{"gea1.candidate.input.v1"};
inline constexpr std::string_view kReplaySpec{"gea1.candidate.replay.v1"};

enum class GeA1EntityKind : std::uint8_t { direct, cxt };
enum class GeA1ScoringMode : std::uint8_t { unscored };
enum class GeA1ResourceAccess : std::uint8_t { observe, occupy };
enum class GeA1FactKind : std::uint8_t {
    regionState,
    targetOutcome,
    coverageOutcome,
    presentationFeedback
};

enum class GeA1BudgetDimension : std::uint8_t {
    entities,
    operations,
    stateHistory,
    inputDensity,
    inputDisorder,
    confirmationLag,
    pendingEvents,
    pendingReceipts,
    backlog,
    prepareMemory,
    productMemory,
    snapshotMemory,
    advanceWork
};

inline constexpr std::size_t kGeA1BudgetDimensionCount{
    static_cast<std::size_t>(GeA1BudgetDimension::advanceWork) + 1U};

[[nodiscard]] constexpr auto budgetIndex(GeA1BudgetDimension dimension) noexcept -> std::size_t {
    return static_cast<std::size_t>(dimension);
}

[[nodiscard]] constexpr auto budgetDimensionName(GeA1BudgetDimension dimension) noexcept
    -> std::string_view {
    switch (dimension) {
    case GeA1BudgetDimension::entities:
        return "entities";
    case GeA1BudgetDimension::operations:
        return "operations";
    case GeA1BudgetDimension::stateHistory:
        return "stateHistory";
    case GeA1BudgetDimension::inputDensity:
        return "inputDensity";
    case GeA1BudgetDimension::inputDisorder:
        return "inputDisorder";
    case GeA1BudgetDimension::confirmationLag:
        return "confirmationLag";
    case GeA1BudgetDimension::pendingEvents:
        return "pendingEvents";
    case GeA1BudgetDimension::pendingReceipts:
        return "pendingReceipts";
    case GeA1BudgetDimension::backlog:
        return "backlog";
    case GeA1BudgetDimension::prepareMemory:
        return "prepareMemory";
    case GeA1BudgetDimension::productMemory:
        return "productMemory";
    case GeA1BudgetDimension::snapshotMemory:
        return "snapshotMemory";
    case GeA1BudgetDimension::advanceWork:
        return "advanceWork";
    }
    return {};
}

struct GeA1PlanVersions final {
    std::string executionSpec{std::string{kExecutionSpec}};
    std::string verificationSpec{std::string{kVerificationSpec}};
    std::string artifactBindingSpec{std::string{kArtifactBindingSpec}};
    std::string quantizationSpec{std::string{kQuantizationSpec}};
    std::string inputConfigurationSpec{std::string{kInputConfigurationSpec}};
    std::string replaySpec{std::string{kReplaySpec}};
    friend auto operator==(const GeA1PlanVersions&, const GeA1PlanVersions&) -> bool = default;
};

struct GeA1Entity final {
    std::string id;
    GeA1EntityKind kind{GeA1EntityKind::direct};
    std::string cxtSchema;
    std::string cxtInstance;
};

struct GeA1InputPort final {
    std::string id;
    GeA1ValueType type{GeA1ValueType::inputSample};
    std::string externalPremiseKey;
};

struct GeA1State final {
    std::string id;
    std::string entityId;
    std::string slot;
    GeA1ValueType type{GeA1ValueType::stateValue};
    std::string writerRuleId;
    std::int64_t availableAtMs{0};
    std::vector<GeA1MatchLabel> matchLabels;
};

struct GeA1Resource final {
    std::string id;
    std::uint64_t capacity{1};
    std::string externalPremiseKey;
};

struct GeA1ReadInput final {
    std::string portId;
    GeA1ValueType type{GeA1ValueType::inputSample};
    GeA1WindowShape shape{GeA1WindowShape::halfOpen};
    std::int64_t startMs{0};
    std::int64_t endMs{0};
    std::uint64_t maxObservations{1};
    std::uint64_t maxOutOfOrder{0};
    std::uint64_t confirmationLagMs{0};
};

struct GeA1ReadState final {
    std::string stateId;
    GeA1ValueType type{GeA1ValueType::stateValue};
    GeA1WindowShape shape{GeA1WindowShape::halfOpen};
    std::int64_t startMs{0};
    std::int64_t endMs{0};
    std::string resultId;
};

struct GeA1WriteState final {
    std::string stateId;
    GeA1ValueType type{GeA1ValueType::stateValue};
    GeA1ValueSource value;
    GeA1TimeSource logicalTime;
};

struct GeA1CommitFact final {
    std::string factId;
    std::string semanticRole;
    GeA1FactKind kind{GeA1FactKind::regionState};
    GeA1ValueType payloadType{GeA1ValueType::factToken};
    std::uint64_t publicationOrdinal{0};
    GeA1ValueSource payload;
    GeA1TimeSource logicalTime;
};

struct GeA1EmitFeedback final {
    std::string feedbackId;
    std::string factId;
    std::string semanticRole;
    std::uint64_t publicationOrdinal{0};
};

struct GeA1ScoreUpdate final {
    std::int64_t delta{0};
};

struct GeA1CallRule final {
    std::string ruleId;
};

// Any operation not in the finite supported set travels as a token. A token registered as known
// but excluded from GE-A is distinct from an unknown operation.
struct GeA1UnsupportedOperation final {
    std::string token;
};

using GeA1Instruction =
    std::variant<GeA1ReadInput, GeA1ReadState, GeA1WriteState, GeA1CommitFact, GeA1EmitFeedback,
                 GeA1ScoreUpdate, GeA1CallRule, GeA1UnsupportedOperation, GeA1Observe, GeA1AtLeast,
                 GeA1Exactly, GeA1EarliestTime, GeA1Subtract, GeA1Match>;

struct GeA1Operation final {
    std::string id;
    std::string ruleId;
    std::string entityId;
    std::int64_t logicalTimeMs{0};
    std::uint64_t workUnits{1};
    std::string resourceId;
    GeA1ResourceAccess resourceAccess{GeA1ResourceAccess::observe};
    GeA1Instruction instruction;
};

struct GeA1BranchEdge final {
    std::string id;
    std::string targetBlockId;
    std::string predicateId;
    GeA1MatchLabel label{GeA1MatchLabel::unlabeled};
    bool terminal{false};
};

struct GeA1ExecutionBlock final {
    std::string id;
    std::vector<GeA1Operation> operations;
    std::vector<GeA1BranchEdge> branches;
};

struct GeA1NamedRule final {
    std::string id;
    std::vector<GeA1Operation> operations;
};

struct GeA1ExecutionBody final {
    std::vector<GeA1Entity> entities;
    std::vector<GeA1InputPort> ports;
    std::vector<GeA1State> states;
    std::vector<GeA1Predicate> predicates;
    std::vector<GeA1Resource> resources;
    std::vector<GeA1NamedRule> namedRules;
    std::vector<GeA1ExecutionBlock> blocks;
    std::string entryBlockId;
};

struct GeA1ExternalPremise final {
    std::string key;
    std::uint64_t requiredValue{0};
    std::string unit;
    std::string source;
};

struct GeA1DerivedBounds final {
    std::array<std::uint64_t, kGeA1BudgetDimensionCount> values{};
    friend auto operator==(const GeA1DerivedBounds&, const GeA1DerivedBounds&) -> bool = default;
};

struct GeA1Requirement final {
    std::string kind;
    std::string id;
    friend auto operator==(const GeA1Requirement&, const GeA1Requirement&) -> bool = default;
    friend auto operator<(const GeA1Requirement& left, const GeA1Requirement& right) -> bool {
        return left.kind < right.kind || (left.kind == right.kind && left.id < right.id);
    }
};

struct GeA1VerificationEvidence final {
    std::vector<GeA1Requirement> requirements;
    GeA1DerivedBounds declaredUpperBounds;
    std::vector<GeA1ExternalPremise> externalPremises;
};

struct GeA1DebugEntry final {
    std::string operationId;
    std::string sourceFile;
    std::uint32_t sourceLine{0};
};

struct GeA1DebugMapping final {
    std::string format;
    std::vector<GeA1DebugEntry> entries;
};

struct GeA1Plan final {
    std::string identity;
    GeA1PlanVersions versions;
    GeA1ScoringMode scoringMode{GeA1ScoringMode::unscored};
    GeA1ExecutionBody body;
    GeA1VerificationEvidence evidence;
    std::optional<GeA1DebugMapping> debugMapping;
};

struct GeA1MemoryModel final {
    std::uint64_t entityBytes{0};
    std::uint64_t portBytes{0};
    std::uint64_t stateBytes{0};
    std::uint64_t resourceBytes{0};
    std::uint64_t operationBytes{0};
    std::uint64_t branchBytes{0};
    std::uint64_t factBytes{0};
    std::uint64_t snapshotSlotBytes{0};
};

struct GeA1BudgetLimit final {
    GeA1BudgetDimension dimension{GeA1BudgetDimension::advanceWork};
    std::uint64_t limit{0};
};

struct GeA1TargetFact final {
    std::string key;
    std::uint64_t value{0};
};

struct GeA1TargetConfiguration final {
    std::string name;
    GeA1PlanVersions versions;
    std::vector<GeA1TargetFact> facts;
    GeA1MemoryModel memoryModel;
    std::uint64_t maxExpansionOperations{4096};
    std::vector<GeA1BudgetLimit> limits;
};

enum class GeA1BudgetVerdict : std::uint8_t { withinLimit, atLimit };

struct GeA1BudgetAssessment final {
    GeA1BudgetDimension dimension{GeA1BudgetDimension::advanceWork};
    std::uint64_t computedUpperBound{0};
    std::uint64_t limit{0};
    GeA1BudgetVerdict verdict{GeA1BudgetVerdict::withinLimit};
};

struct GeA1PremiseAssessment final {
    std::string key;
    std::uint64_t requiredValue{0};
    std::uint64_t targetValue{0};
    std::string source;
};

struct GeA1StateScope final {
    std::string entityIdentity;
    GeA1EntityKind entityKind{GeA1EntityKind::direct};
    std::string entityId;
    std::string stateId;
    std::string slot;
};

struct GeA1NormalizedAction final {
    std::string blockId;
    std::string entityIdentity;
    std::string kind;
    std::string semanticId;
    std::string instructionId;
    std::string operationId;
    std::string ruleId;
    std::string sourcePath;
    std::string expansionPath;
    std::uint64_t expansionOrdinal{0};
    std::string factId;
    std::int64_t logicalTimeMs{0};
    GeA1ValueType type{GeA1ValueType::boolean};
    GeA1WindowShape shape{GeA1WindowShape::halfOpen};
    std::int64_t startMs{0};
    std::int64_t endMs{0};
    std::uint64_t publicationOrdinal{0};
    std::string resultId;
    std::string definitionSource;
    std::string comparison;
    std::optional<std::int64_t> threshold;
    std::optional<std::int64_t> targetTimeMs;
    std::string matchedValueId;
    std::optional<GeA1ReadMode> readMode;
    std::optional<GeA1ValueType> eventType;
    std::uint64_t maxObservations{0};
    std::uint64_t maxOutOfOrder{0};
    std::uint64_t confirmationLagMs{0};
    std::vector<std::string> coveragePremises;
    std::optional<GeA1ValueSource> valueSource;
    std::optional<GeA1TimeSource> logicalTimeSource;
    std::optional<std::int64_t> resultMinimumTimeMs;
    std::optional<std::int64_t> resultMaximumTimeMs;
    std::optional<std::int64_t> resultMinimumDurationMs;
    std::optional<std::int64_t> resultMaximumDurationMs;
    std::optional<std::int64_t> earliestCandidateTimeMs;
    std::vector<GeA1EarliestPortCoverage> earliestCoverage;
    std::optional<bool> resultCanBeFound;
    std::vector<GeA1NormalizedOperand> operands;
    std::vector<GeA1NormalizedMatchBranch> matchBranches;
};

struct GeA1NormalizedBlock final {
    std::string id;
    std::vector<GeA1BranchEdge> branches;
};

struct GeA1PreflightSummary final {
    std::string planIdentity;
    std::string candidateFingerprint;
    GeA1PlanVersions versions;
    GeA1ScoringMode scoringMode{GeA1ScoringMode::unscored};
    bool scoreProduced{false};
    bool debugMappingPresent{false};
    std::vector<GeA1Requirement> requirements;
    GeA1DerivedBounds upperBounds;
    std::vector<GeA1PremiseAssessment> premises;
    std::vector<GeA1BudgetAssessment> budgets;
    std::vector<GeA1StateScope> stateScopes;
    std::vector<GeA1Predicate> predicates;
    std::string entryBlockId;
    std::vector<GeA1NormalizedBlock> controlFlow;
    std::vector<GeA1NormalizedAction> semanticTrace;
};

class PreparedGeA1Plan final {
  public:
    [[nodiscard]] auto identity() const noexcept -> std::string_view {
        return summary_ ? std::string_view{summary_->planIdentity} : std::string_view{};
    }
    [[nodiscard]] auto candidateFingerprint() const noexcept -> std::string_view {
        return summary_ ? std::string_view{summary_->candidateFingerprint} : std::string_view{};
    }
    [[nodiscard]] auto summary() const noexcept -> const GeA1PreflightSummary& {
        static const GeA1PreflightSummary empty{};
        return summary_ ? *summary_ : empty;
    }

  private:
    explicit PreparedGeA1Plan(std::shared_ptr<const GeA1PreflightSummary> summary)
        : summary_(std::move(summary)) {}
    friend auto preparePlan(const GeA1Plan&, const GeA1TargetConfiguration&)
        -> core::Result<PreparedGeA1Plan>;
    std::shared_ptr<const GeA1PreflightSummary> summary_;
};

[[nodiscard]] auto preparePlan(const GeA1Plan& plan, const GeA1TargetConfiguration& target)
    -> core::Result<PreparedGeA1Plan>;

class GeA1PlanPublication final {
  public:
    [[nodiscard]] auto active() const noexcept -> const PreparedGeA1Plan* {
        return active_ ? &*active_ : nullptr;
    }

  private:
    friend auto prepareInto(GeA1PlanPublication&, const GeA1Plan&, const GeA1TargetConfiguration&)
        -> core::Result<void>;
    std::optional<PreparedGeA1Plan> active_;
};

[[nodiscard]] auto prepareInto(GeA1PlanPublication& publication, const GeA1Plan& plan,
                               const GeA1TargetConfiguration& target) -> core::Result<void>;

struct GeA1DiffMismatch final {
    std::string aspect;
    std::string left;
    std::string right;
};

struct GeA1DiffResult final {
    bool equivalent{false};
    bool identityDistinctionVerified{false};
    bool stateIsolationVerified{false};
    std::vector<GeA1DiffMismatch> mismatches;
};

[[nodiscard]] auto diffDirectAndCxt(const PreparedGeA1Plan& plan) -> core::Result<GeA1DiffResult>;
[[nodiscard]] auto diffNamedAndInline(const PreparedGeA1Plan& named,
                                      const PreparedGeA1Plan& inlinePlan)
    -> core::Result<GeA1DiffResult>;

} // namespace cuexis::judgement::ge_a1
