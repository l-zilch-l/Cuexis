#pragma once

#include <cuexis/core/error.hpp>
#include <cuexis/judgement/gameplay_plan.hpp>

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

inline constexpr std::string_view kInvalidRelation{"invalid_relation"};
inline constexpr std::string_view kBudgetExceeded{"budget_exceeded"};
inline constexpr std::string_view kUnknownCapability{"unknown_capability"};
inline constexpr std::string_view kCapabilityDisabled{"capability_disabled"};
inline constexpr std::string_view kAmbiguousMigration{"ambiguous_migration"};
inline constexpr std::string_view kIdentityClosureIncomplete{"identity_closure_incomplete"};
inline constexpr std::string_view kNonTerminatingSource{"non_terminating_source"};

template <class... Ts> struct Overloaded : Ts... {
    using Ts::operator()...;
};

auto addContext(core::Error& error, std::string_view key, std::string_view value) -> void;

auto planError(std::string_view code, std::string_view category, std::string_view path,
               std::string_view summary, std::string_view expected = {},
               std::string_view actual = {}, std::string_view capabilityId = {},
               std::string_view remediation = {}, std::string_view requirementKind = {},
               std::string_view requirementIdentity = {}) -> core::Error;

auto operationError(std::string_view code, std::string_view category, std::string_view path,
                    std::string_view summary, const GeA1Operation& operation,
                    std::string_view expected = {}, std::string_view actual = {},
                    std::string_view capabilityId = {}, std::string_view remediation = {})
    -> core::Error;

auto known(GeA1ValueType value) noexcept -> bool;
auto known(GeA1EntityKind value) noexcept -> bool;
auto known(GeA1ScoringMode value) noexcept -> bool;
auto known(GeA1WindowShape value) noexcept -> bool;
auto known(GeA1ResourceAccess value) noexcept -> bool;
auto known(GeA1ReadMode value) noexcept -> bool;
auto known(GeA1MatchLabel value) noexcept -> bool;
auto known(GeA1ValueSourceKind value) noexcept -> bool;
auto known(GeA1TimeSourceKind value) noexcept -> bool;
auto known(GeA1FactKind value) noexcept -> bool;
auto knownUnsupportedOperation(std::string_view token) noexcept -> bool;
auto entityIdentity(const GeA1Entity& entity) -> std::string;

auto validateWindow(const GeA1Operation& operation, GeA1WindowShape shape, std::int64_t start,
                    std::int64_t end, std::int64_t logicalTime, bool strictEarlier,
                    std::string_view path) -> core::Result<void>;
auto validateVersions(const GeA1PlanVersions& versions, bool target, std::string_view prefix)
    -> core::Result<void>;
auto validateTargetShape(const GeA1TargetConfiguration& target) -> core::Result<void>;

auto checkedAdd(std::uint64_t& target, std::uint64_t amount, std::string_view path,
                std::string_view dimension) -> core::Result<void>;
auto checkedMultiply(std::uint64_t left, std::uint64_t right, std::string_view path,
                     std::string_view dimension) -> core::Result<std::uint64_t>;
auto addBudgetProduct(std::uint64_t& total, std::size_t count, std::uint64_t weight,
                      std::string_view path, GeA1BudgetDimension dimension) -> core::Result<void>;

auto diffFailure(std::string_view path, std::string_view summary) -> core::Error;
auto publicationOrderSignature(const GeA1PreflightSummary& summary,
                               std::unordered_map<std::string, std::size_t>& interner,
                               std::size_t& nextSignature) -> core::Result<std::size_t>;
auto directCxtPublicationOrderAligned(const GeA1PreflightSummary& summary) -> bool;

auto collectPredicates(const GeA1Plan& plan,
                       const std::unordered_map<std::string, const GeA1Entity*>& entities)
    -> core::Result<std::unordered_map<std::string, const GeA1Predicate*>>;

auto validateStateWriteSources(const GeA1Operation& operation, std::string_view path,
                               const GeA1WriteState& write, const GeA1State& state)
    -> core::Result<void>;
auto validateCommitFactSources(const GeA1Operation& operation, std::string_view path,
                               const GeA1CommitFact& commit) -> core::Result<void>;
auto validateStateReadTiming(const GeA1Operation& operation, std::string_view path,
                             const GeA1ReadState& read, const GeA1State& state)
    -> core::Result<void>;

auto makeFingerprint(const GeA1Plan& plan, const GeA1DerivedBounds& bounds,
                     const std::vector<GeA1Requirement>& requirements,
                     const std::vector<GeA1PremiseAssessment>& premises,
                     const std::vector<GeA1NormalizedAction>& trace) -> std::string;

struct GeA1ResultDefinition final {
    std::string resultId;
    std::string entityIdentity;
    std::string scopeId;
    std::string operationId;
    std::string ruleId;
    std::string kind;
    GeA1ValueType type{GeA1ValueType::boolean};
    std::string path;
    std::string expansionPath;
    std::string queryId;
    std::string queryKey;
    std::optional<std::int64_t> threshold;
    GeA1WindowShape queryShape{GeA1WindowShape::halfOpen};
    std::int64_t queryStartMs{0};
    std::int64_t queryEndMs{0};
    std::vector<std::string> queryPortIds;
    std::optional<std::int64_t> minimumTimeMs;
    std::optional<std::int64_t> maximumTimeMs;
    std::optional<std::int64_t> minimumDurationMs;
    std::optional<std::int64_t> maximumDurationMs;
    bool canBeFound{false};
    std::uint64_t maxObservations{0};
};

auto valueKey(std::string_view entityIdentity, std::string_view resultId) -> std::string;
auto scopedValueKey(std::string_view entityIdentity, std::string_view scopeId,
                    std::string_view resultId) -> std::string;

auto sameReferenceBinding(std::string_view role, const std::string& leftReference,
                          const std::string& rightReference, std::string_view leftEntity,
                          std::string_view rightEntity,
                          const std::unordered_map<std::string, std::size_t>& leftDefinitions,
                          const std::unordered_map<std::string, std::size_t>& rightDefinitions)
    -> bool;
auto sameNamedInlineMatchBranches(
    const std::vector<GeA1NormalizedMatchBranch>& left,
    const std::vector<GeA1NormalizedMatchBranch>& right, std::string_view leftEntity,
    std::string_view rightEntity,
    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool;
auto sameDirectCxtMatchBranches(
    const std::vector<GeA1NormalizedMatchBranch>& left,
    const std::vector<GeA1NormalizedMatchBranch>& right, std::string_view leftEntity,
    std::string_view rightEntity,
    const std::unordered_map<std::string, std::size_t>& leftDefinitions,
    const std::unordered_map<std::string, std::size_t>& rightDefinitions) -> bool;

struct GeA1ExpandedSite final {
    const GeA1Operation* operation{nullptr};
    std::string sourcePath;
    std::string expansionPath;
    std::string scopeId;
    std::uint64_t expansionOrdinal{0};
};

struct GeA1ValidationContext final {

    std::unordered_map<std::string, const GeA1Entity*> entities;
    std::unordered_map<std::string, std::string> entityIdentities;
    std::unordered_map<std::string, const GeA1InputPort*> ports;
    std::unordered_map<std::string, const GeA1State*> states;
    std::unordered_map<std::string, const GeA1Predicate*> predicates;
    std::unordered_map<std::string, const GeA1Resource*> resources;
    std::unordered_map<std::string, const GeA1NamedRule*> namedRules;
    std::unordered_map<std::string, std::size_t> blockIndex;
    std::vector<std::vector<GeA1ExpandedSite>> expanded;
    std::vector<GeA1Requirement> requirements;
    std::vector<GeA1PremiseAssessment> premises;
    std::unordered_map<std::string, GeA1ResultDefinition> valueDefinitions;
    std::size_t factCount{0};
};

auto expandFinitePlan(const GeA1Plan& plan, const GeA1ValidationContext& context,
                      std::uint64_t maxExpansionOperations)
    -> core::Result<std::vector<std::vector<GeA1ExpandedSite>>>;
auto validatePlan(const GeA1Plan& plan, const GeA1TargetConfiguration& target)
    -> core::Result<GeA1ValidationContext>;

auto validateFiniteInstruction(const GeA1Operation& operation,
                               const std::unordered_map<std::string, const GeA1InputPort*>& ports,
                               std::string_view path) -> core::Result<void>;

auto validateValueSourceShape(const GeA1Operation& operation, std::string_view path,
                              const GeA1ValueSource& source, GeA1ValueType expectedType,
                              bool statePayload) -> core::Result<void>;

auto validateTimeSourceShape(const GeA1Operation& operation, std::string_view path,
                             const GeA1TimeSource& source) -> core::Result<void>;

auto validateFiniteValues(const GeA1Plan& plan, GeA1ValidationContext& context,
                          std::uint64_t maxExpansionOperations,
                          std::map<std::string, std::uint64_t>& premiseNeed)
    -> core::Result<std::unordered_map<std::string, GeA1ResultDefinition>>;

auto validateFiniteDispatch(
    const GeA1Plan& plan, const GeA1ValidationContext& context,
    const std::unordered_map<std::string, const GeA1State*>& stateByResultKey,
    const std::unordered_map<std::string, GeA1ResultDefinition>& definitions) -> core::Result<void>;

auto validateFiniteValuePaths(
    const GeA1Plan& plan, const GeA1ValidationContext& context,
    const std::unordered_map<std::string, const GeA1State*>& stateByResultKey,
    std::unordered_map<std::string, GeA1ResultDefinition>& definitions) -> core::Result<void>;

auto buildSummary(const GeA1Plan& plan, const GeA1TargetConfiguration& target,
                  GeA1ValidationContext context) -> core::Result<GeA1PreflightSummary>;

} // namespace cuexis::judgement::ge_a1::detail
