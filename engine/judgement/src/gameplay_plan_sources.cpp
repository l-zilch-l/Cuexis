#include "gameplay_plan_internal.hpp"

#include <string>
#include <string_view>
#include <unordered_map>

namespace cuexis::judgement::ge_a1::detail {

namespace {

auto stateLabel(GeA1MatchLabel label) noexcept -> bool {
    return label == GeA1MatchLabel::stateOff || label == GeA1MatchLabel::stateOn ||
           label == GeA1MatchLabel::stateGap;
}

auto booleanLabel(GeA1MatchLabel label) noexcept -> bool {
    return label == GeA1MatchLabel::booleanTrue || label == GeA1MatchLabel::booleanFalse ||
           label == GeA1MatchLabel::booleanGap;
}

auto labelFitsType(GeA1MatchLabel label, GeA1ValueType type, bool statePayload) noexcept -> bool {
    if (!known(label) || !known(type))
        return false;
    if (statePayload)
        return type == GeA1ValueType::stateValue && stateLabel(label);
    if (type == GeA1ValueType::factToken)
        return true;
    if (type == GeA1ValueType::stateValue)
        return stateLabel(label);
    if (type == GeA1ValueType::boolean)
        return booleanLabel(label);
    return false;
}

auto numericConstantType(GeA1ValueType type) noexcept -> bool {
    return type == GeA1ValueType::timeMilliseconds || type == GeA1ValueType::durationMilliseconds;
}

auto sourceError(const GeA1Operation& operation, std::string_view path, std::string_view code,
                 std::string_view summary, std::string_view expected = {},
                 std::string_view actual = {}) -> core::Error {
    return operationError(code, kInvalidRelation, path, summary, operation, expected, actual);
}

} // namespace

auto validateValueSourceShape(const GeA1Operation& operation, std::string_view path,
                              const GeA1ValueSource& source, GeA1ValueType expectedType,
                              bool statePayload) -> core::Result<void> {
    if (!known(source.kind)) {
        return core::unexpected(sourceError(operation, path, "gea1.plan.type.unknown",
                                            "the payload source kind is not known"));
    }
    if (!known(source.type) || source.type != expectedType) {
        return core::unexpected(sourceError(
            operation, path, "gea1.plan.value.type_mismatch",
            "a state write or committed fact payload source type differs from its declaration",
            std::to_string(static_cast<unsigned>(expectedType)),
            std::to_string(static_cast<unsigned>(source.type))));
    }
    if (source.kind == GeA1ValueSourceKind::result) {
        if (source.resultId.empty() || source.constantValue || source.label) {
            return core::unexpected(
                sourceError(operation, path,
                            source.resultId.empty() ? "gea1.plan.value.reference_missing"
                                                    : "gea1.plan.value.source",
                            "a result payload source needs exactly one nonempty result reference",
                            "result reference", source.resultId));
        }
        return {};
    }
    if (source.kind == GeA1ValueSourceKind::constant) {
        if (!source.constantValue || !source.resultId.empty() || source.label) {
            return core::unexpected(
                sourceError(operation, path, "gea1.plan.value.source",
                            "a constant payload source needs exactly one finite numeric constant",
                            "numeric constant", "missing or mixed"));
        }
        if (!numericConstantType(source.type)) {
            return core::unexpected(
                sourceError(operation, path, "gea1.plan.value.type_mismatch",
                            "a constant payload source requires a Time or Duration type",
                            std::to_string(static_cast<unsigned>(GeA1ValueType::timeMilliseconds)),
                            std::to_string(static_cast<unsigned>(source.type))));
        }
        return {};
    }
    if (!source.label || !source.resultId.empty() || source.constantValue) {
        return core::unexpected(sourceError(
            operation, path,
            source.label ? "gea1.plan.value.source" : "gea1.plan.value.reference_missing",
            "a label payload source needs exactly one explicit finite label", "finite label",
            "missing or mixed"));
    }
    if (!labelFitsType(*source.label, source.type, statePayload)) {
        return core::unexpected(
            sourceError(operation, path, "gea1.plan.value.type_mismatch",
                        "a payload label is outside the finite domain of its declared value type",
                        std::to_string(static_cast<unsigned>(source.type)),
                        std::to_string(static_cast<unsigned>(*source.label))));
    }
    return {};
}

auto validateTimeSourceShape(const GeA1Operation& operation, std::string_view path,
                             const GeA1TimeSource& source) -> core::Result<void> {
    if (!known(source.kind)) {
        return core::unexpected(sourceError(operation, path, "gea1.plan.type.unknown",
                                            "the logical-time source kind is not known"));
    }
    switch (source.kind) {
    case GeA1TimeSourceKind::ruleTime:
        if (!source.reference.empty() || source.explicitMs) {
            return core::unexpected(
                sourceError(operation, path, "gea1.plan.time.source",
                            "a rule-time source cannot also name a result or explicit quantity"));
        }
        return {};
    case GeA1TimeSourceKind::explicitTime:
        if (!source.explicitMs || !source.reference.empty()) {
            return core::unexpected(
                sourceError(operation, path, "gea1.plan.time.source_missing",
                            "an explicit logical-time source needs exactly one millisecond value"));
        }
        return {};
    case GeA1TimeSourceKind::inputTime:
    case GeA1TimeSourceKind::resultTime:
        if (source.reference.empty() || source.explicitMs) {
            return core::unexpected(sourceError(
                operation, path,
                source.reference.empty() ? "gea1.plan.time.reference_missing"
                                         : "gea1.plan.time.source",
                "an input or result logical-time source needs exactly one value reference"));
        }
        return {};
    }
    return core::unexpected(sourceError(operation, path, "gea1.plan.type.unknown",
                                        "the logical-time source kind is not known"));
}

auto collectPredicates(const GeA1Plan& plan,
                       const std::unordered_map<std::string, const GeA1Entity*>& entities)
    -> core::Result<std::unordered_map<std::string, const GeA1Predicate*>> {
    std::unordered_map<std::string, const GeA1Predicate*> predicates;
    for (const auto& predicate : plan.body.predicates) {
        if (predicate.id.empty() || !predicates.emplace(predicate.id, &predicate).second) {
            return core::unexpected(planError("gea1.plan.duplicate_id", kInvalidRelation,
                                              "/body/predicates/" + predicate.id,
                                              "a Match predicate needs a unique nonempty id"));
        }
        if (predicate.entityId.empty() || !entities.contains(predicate.entityId)) {
            return core::unexpected(planError("gea1.plan.value.scope", kInvalidRelation,
                                              "/body/predicates/" + predicate.id,
                                              "a Match predicate needs a declared owning entity",
                                              "declared entity", predicate.entityId));
        }
        if (predicate.valueId.empty()) {
            return core::unexpected(
                planError("gea1.plan.value.reference_missing", kInvalidRelation,
                          "/body/predicates/" + predicate.id,
                          "a Match predicate needs an explicit matched value reference"));
        }
        if (!known(predicate.label)) {
            return core::unexpected(planError("gea1.plan.match.label", kInvalidRelation,
                                              "/body/predicates/" + predicate.id,
                                              "a Match predicate names an unknown label"));
        }
    }
    return predicates;
}

auto validateStateWriteSources(const GeA1Operation& operation, std::string_view path,
                               const GeA1WriteState& write, const GeA1State& state)
    -> core::Result<void> {
    if (auto valid = validateValueSourceShape(operation, path, write.value, write.type, true);
        !valid)
        return valid;
    if (auto valid = validateTimeSourceShape(operation, path, write.logicalTime); !valid)
        return valid;
    if (write.logicalTime.kind == GeA1TimeSourceKind::explicitTime &&
        *write.logicalTime.explicitMs != state.availableAtMs) {
        return core::unexpected(sourceError(
            operation, path, "gea1.plan.state.write_time",
            "an explicit state write time differs from its declared decision time",
            std::to_string(state.availableAtMs), std::to_string(*write.logicalTime.explicitMs)));
    }
    return {};
}

auto validateCommitFactSources(const GeA1Operation& operation, std::string_view path,
                               const GeA1CommitFact& commit) -> core::Result<void> {
    if (auto valid =
            validateValueSourceShape(operation, path, commit.payload, commit.payloadType, false);
        !valid)
        return valid;
    return validateTimeSourceShape(operation, path, commit.logicalTime);
}

auto validateStateReadTiming(const GeA1Operation& operation, std::string_view path,
                             const GeA1ReadState& read, const GeA1State& state)
    -> core::Result<void> {
    if (state.availableAtMs >= operation.logicalTimeMs) {
        return core::unexpected(sourceError(
            operation, path, "gea1.plan.state.not_earlier",
            "a rule must read state that was already decided strictly earlier",
            "< " + std::to_string(operation.logicalTimeMs), std::to_string(state.availableAtMs)));
    }
    if (read.startMs < state.availableAtMs) {
        return core::unexpected(
            sourceError(operation, path, "gea1.plan.state.before_write",
                        "a state read window cannot begin before the state is available",
                        ">= " + std::to_string(state.availableAtMs), std::to_string(read.startMs)));
    }
    return {};
}

} // namespace cuexis::judgement::ge_a1::detail
