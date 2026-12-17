[[nodiscard]] auto relationError(std::string reason, std::string path, std::string message)
    -> core::Error {
    return core::Error{"judgement.execution.relation_invalid", std::move(message)}
        .withContext("category", "invalid_relation")
        .withContext("severity", "error")
        .withContext("faulted", "false")
        .withContext("reason", std::move(reason))
        .withContext("fieldPath", std::move(path));
}

[[nodiscard]] auto requirementPath(std::size_t index) -> std::string {
    return "/gameplay/requirements/" + std::to_string(index);
}

[[nodiscard]] auto convertLatePolicy(const LatePolicyParameters& source)
    -> runtime::LatePolicyParameters {
    const auto convertTick =
        [](const MeasuredParameter<TickSpan>& parameter) -> runtime::MeasuredParameter<TickSpan> {
        if (const auto* value = parameter.measuredValue(); value != nullptr) {
            return runtime::MeasuredParameter<TickSpan>::measured(*value);
        }
        return runtime::MeasuredParameter<TickSpan>::pendingMeasurement();
    };
    runtime::LatePolicyParameters converted;
    converted.finalizationWatermark = convertTick(source.finalizationWatermark);
    converted.maxQueueHop = convertTick(source.maxQueueHop);
    converted.windowCloseThreshold = convertTick(source.windowCloseThreshold);
    converted.windowOpenThreshold = convertTick(source.windowOpenThreshold);
    if (source.policy) {
        converted.policy = *source.policy == LateEventPolicy::queueNextTick
                               ? runtime::LateEventPolicy::queueNextTick
                               : runtime::LateEventPolicy::rejectLate;
    }
    return converted;
}

[[nodiscard]] auto convertInputAction(InputAction action) -> runtime::InputAction {
    switch (action) {
    case InputAction::press:
        return runtime::InputAction::press;
    case InputAction::release:
        return runtime::InputAction::release;
    case InputAction::update:
        return runtime::InputAction::update;
    }
    return runtime::InputAction::press;
}

[[nodiscard]] auto convertResourceIntent(ResourceClaimIntent intent)
    -> core::Result<runtime::ResourceClaimIntent> {
    switch (intent) {
    case ResourceClaimIntent::observe:
        return runtime::ResourceClaimIntent::observe;
    case ResourceClaimIntent::claim:
        return runtime::ResourceClaimIntent::claim;
    case ResourceClaimIntent::consume:
        //  The running record mirror carries the observe/claim split only. A consuming claim
        //  cannot be represented without inventing a semantics, so it is rejected instead of being
        //  silently folded into one of the two carried intents.
        return core::unexpected(relationError(
            "unsupported_resource_intent", "/gameplay/requirements/resourceClaims",
            "a consuming resource claim is not representable in the running records"));
    }
    return core::unexpected(relationError("unsupported_resource_intent",
                                          "/gameplay/requirements/resourceClaims",
                                          "the resource intent is outside the accepted set"));
}

[[nodiscard]] auto convertGraceMode(GraceOverrideMode mode) -> runtime::GraceOverrideMode {
    switch (mode) {
    case GraceOverrideMode::none:
        return runtime::GraceOverrideMode::none;
    case GraceOverrideMode::sticky:
        return runtime::GraceOverrideMode::sticky;
    case GraceOverrideMode::observe:
        return runtime::GraceOverrideMode::observe;
    }
    return runtime::GraceOverrideMode::none;
}

[[nodiscard]] auto convertAtomBinding(const AtomBinding& source) -> runtime::AtomBinding {
    runtime::AtomBinding binding;
    binding.atomRef = source.atomRef;
    binding.domainToken = source.domainToken;
    binding.sourceClass = source.sourceClass;
    binding.channelToken = source.channelToken;
    binding.action = convertInputAction(source.action);
    if (source.amountRange) {
        binding.amountRange =
            runtime::AmountMatchRange{source.amountRange->minimum, source.amountRange->maximum};
    }
    binding.tailOnly = source.tailOnly;
    return binding;
}

[[nodiscard]] auto convertClaim(const ResourceClaimDeclaration& source)
    -> core::Result<runtime::ResourceClaimDeclaration> {
    runtime::ResourceClaimDeclaration claim;
    claim.resourceId = source.resourceRef.resourceId;
    claim.claimPolicy.policyToken = source.claimPolicy.policyToken;
    claim.claimPolicy.claimKeyToken = source.claimPolicy.claimKeyToken;
    if (source.claimPolicy.competition) {
        claim.claimPolicy.competition = runtime::ClaimPolicyDeclaration::CompetitionKey{
            source.claimPolicy.competition->priority, source.claimPolicy.competition->tieRank};
    }
    auto intent = convertResourceIntent(source.intent);
    if (!intent) {
        return core::unexpected(std::move(intent.error()));
    }
    claim.intent = *intent;
    claim.graceOverride.mode = convertGraceMode(source.graceOverride.mode);
    claim.graceOverride.overrideToken = source.graceOverride.overrideToken;
    return claim;
}

[[nodiscard]] auto declaredPhase(const std::vector<PhaseDeclaration>& phases, PhaseKind kind)
    -> bool {
    return std::any_of(phases.begin(), phases.end(),
                       [kind](const PhaseDeclaration& phase) { return phase.kind == kind; });
}
[[nodiscard]] auto buildTimers(const std::vector<runtime::PreparedRequirement>& requirements,
                               std::span<const std::size_t> authoredIndices)
    -> core::Result<std::vector<runtime::PreparedTimerKey>> {
    std::vector<runtime::PreparedTimerKey> timers;
    for (std::size_t index = 0; index < requirements.size(); ++index) {
        const auto& requirement = requirements[index];
        const bool hasTap = declaredPhase(requirement.phases, PhaseKind::tap);
        const bool hasHead = declaredPhase(requirement.phases, PhaseKind::head);
        if (!hasTap && !hasHead) {
            return core::unexpected(relationError(
                "phase_target", requirementPath(authoredIndices[index]),
                "a requirement must declare a tap or head phase for timer preparation"));
        }
        const PhaseKind root = hasTap ? PhaseKind::tap : PhaseKind::head;
        const auto& timing = requirement.timing;
        std::optional<Tick> activation;
        const auto add = [&](PhaseKind phase, runtime::PreparedTimerKind kind, Tick tick,
                             std::optional<Tick> start = {}, std::optional<Tick> end = {}) {
            timers.push_back(
                runtime::PreparedTimerKey{requirement.identity, phase, kind, tick, start, end});
        };
        for (const auto& window : timing.successWindows) {
            if (window.phase.kind == root && (!activation || window.start < *activation)) {
                activation = window.start;
            }
            add(window.phase.kind, runtime::PreparedTimerKind::windowOpen, window.start,
                window.start, window.end);
            if (window.phase.kind == PhaseKind::body) {
                continue;
            }
            auto close = window.end;
            if (window.phase.kind == PhaseKind::head && timing.body) {
                auto upper = offsetTicks(timing.body->start, TickSpan{1});
                if (!upper) {
                    return core::unexpected(std::move(upper.error()));
                }
                close = std::min(close, *upper);
            }
            if (close > window.start) {
                add(window.phase.kind, runtime::PreparedTimerKind::phaseClose, close, window.start,
                    window.end);
            }
        }
        if (!activation) {
            return core::unexpected(relationError(
                "activation", requirementPath(authoredIndices[index]) + "/timing/successWindows",
                "a requirement has no window that opens the root phase"));
        }
        add(root, runtime::PreparedTimerKind::activation, *activation);
        if (timing.body) {
            add(PhaseKind::body, runtime::PreparedTimerKind::bodyEnd, timing.body->end);
            add(PhaseKind::body, runtime::PreparedTimerKind::phaseClose, timing.body->end,
                timing.body->start, timing.body->end);
        }
        add(root, runtime::PreparedTimerKind::hardDeadline, requirement.deadline);
    }
    std::sort(timers.begin(), timers.end(),
              [](const runtime::PreparedTimerKey& left, const runtime::PreparedTimerKey& right) {
                  return std::tie(left.tick, left.kind, left.requirement, left.phase,
                                  left.windowStart, left.windowEnd) <
                         std::tie(right.tick, right.kind, right.requirement, right.phase,
                                  right.windowStart, right.windowEnd);
              });
    timers.erase(std::unique(timers.begin(), timers.end()), timers.end());
    return timers;
}
