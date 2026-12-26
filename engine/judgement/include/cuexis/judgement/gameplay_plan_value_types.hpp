#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cuexis::judgement::ge_a1 {

enum class GeA1ValueType : std::uint8_t {
    boolean,
    timeMilliseconds,
    inputSample,
    stateValue,
    factToken,
    durationMilliseconds,
    observationDependency
};

enum class GeA1WindowShape : std::uint8_t { halfOpen, singlePoint };
enum class GeA1ReadMode : std::uint8_t { staticQuery, incrementalObserve };
enum class GeA1MatchLabel : std::uint8_t {
    booleanTrue,
    booleanFalse,
    booleanGap,
    timeFound,
    timeEmpty,
    timeGap,
    stateOff,
    stateOn,
    stateGap,
    unlabeled
};

// Observe(P, R) binds a finite logical port set and one window to an explicit query result.
// Incremental observations describe dependencies that may extend ahead of the current rule time;
// static queries remain bounded by the operation's logical time.
struct GeA1Observe final {
    std::string queryId;
    std::vector<std::string> portIds;
    GeA1ValueType eventType{GeA1ValueType::inputSample};
    GeA1WindowShape shape{GeA1WindowShape::halfOpen};
    std::int64_t startMs{0};
    std::int64_t endMs{0};
    std::uint64_t maxObservations{1};
    std::uint64_t maxOutOfOrder{0};
    std::uint64_t confirmationLagMs{0};
    GeA1ReadMode readMode{GeA1ReadMode::incrementalObserve};
};

struct GeA1AtLeast final {
    std::string resultId;
    std::string queryId;
    std::optional<std::int64_t> threshold;
};

struct GeA1Exactly final {
    std::string resultId;
    std::string queryId;
    std::optional<std::int64_t> threshold;
};

struct GeA1EarliestPortCoverage final {
    std::string portId;
    std::int64_t prefixStartMs{0};
    std::int64_t prefixEndMs{0};
    std::int64_t confirmationBoundaryMs{0};
    std::string premiseKey;
    friend auto operator==(const GeA1EarliestPortCoverage&, const GeA1EarliestPortCoverage&)
        -> bool = default;
};

struct GeA1EarliestTime final {
    std::string resultId;
    std::string queryId;
    std::optional<std::int64_t> candidateTimeMs;
    std::vector<GeA1EarliestPortCoverage> coverage;
};

struct GeA1TimeOperand final {
    std::string valueId;
    std::optional<std::int64_t> constantMs;
    GeA1ValueType type{GeA1ValueType::timeMilliseconds};
};

struct GeA1Subtract final {
    std::string resultId;
    GeA1TimeOperand minuend;
    GeA1TimeOperand target;
};

struct GeA1Match final {
    std::string valueId;
    GeA1ValueType type{GeA1ValueType::boolean};
};

// Finite payload source for a state write or committed fact. A result reference must resolve in
// the operation's instance, a constant is limited to finite numeric payload types, and a label is
// a known GeA1MatchLabel compatible with the declared payload type.
enum class GeA1ValueSourceKind : std::uint8_t { result, constant, label };

struct GeA1ValueSource final {
    GeA1ValueSourceKind kind{GeA1ValueSourceKind::result};
    std::string resultId;
    GeA1ValueType type{GeA1ValueType::factToken};
    std::optional<std::int64_t> constantValue;
    std::optional<GeA1MatchLabel> label;
    friend auto operator==(const GeA1ValueSource&, const GeA1ValueSource&) -> bool = default;
};

// Logical-time provenance for a state write or fact commit. inputTime names the minimum qualified
// input occurrence bound to an Observe query; resultTime names a time-valued result definition.
enum class GeA1TimeSourceKind : std::uint8_t { ruleTime, explicitTime, inputTime, resultTime };

struct GeA1TimeSource final {
    GeA1TimeSourceKind kind{GeA1TimeSourceKind::ruleTime};
    std::string reference;
    std::optional<std::int64_t> explicitMs;
    friend auto operator==(const GeA1TimeSource&, const GeA1TimeSource&) -> bool = default;
};

// Explicit Match predicate binding. Each branch names a declaration that binds one matched value in
// one instance to one finite label.
struct GeA1Predicate final {
    std::string id;
    std::string entityId;
    std::string valueId;
    GeA1MatchLabel label{GeA1MatchLabel::booleanTrue};
    friend auto operator==(const GeA1Predicate&, const GeA1Predicate&) -> bool = default;
};

struct GeA1NormalizedOperand final {
    std::string role;
    std::string reference;
    GeA1ValueType type{GeA1ValueType::boolean};
    std::optional<std::int64_t> constantMs;
    friend auto operator==(const GeA1NormalizedOperand&, const GeA1NormalizedOperand&)
        -> bool = default;
};

struct GeA1NormalizedMatchBranch final {
    std::string predicateId;
    std::string predicateEntityIdentity;
    std::string predicateValueId;
    GeA1MatchLabel predicateLabel{GeA1MatchLabel::booleanTrue};
    GeA1MatchLabel label{GeA1MatchLabel::booleanTrue};
    std::string targetBlockId;
    bool terminal{false};
    friend auto operator==(const GeA1NormalizedMatchBranch&, const GeA1NormalizedMatchBranch&)
        -> bool = default;
};

} // namespace cuexis::judgement::ge_a1
