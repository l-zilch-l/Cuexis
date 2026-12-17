#include "playback_candidate_access.hpp"
// PlaybackSession gameplay commands: the gameplay session, its projection and the publication.

#include "playback_session_gameplay_hooks.hpp"
#include "playback_session_internal.hpp"

#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include <cmath>
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE) && defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/judgement/judgement_session_runtime.hpp>
#endif

namespace cuexis::playback {

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
auto detail::CandidateAccess::gameplayWriteGuard(const PlaybackSession& self)
    -> core::Result<void> {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay"));
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    if (self.state_->hostFence && !self.state_->hostCommitAuthorized)
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "Commit fence blocks gameplay mutation"});
#endif
    if (self.state_->gameplayState == GameplayState::Faulted)
        return core::unexpected(
            gameplayError("Faulted Gameplay is read-only until reset or replacement"));
    return {};
}
auto detail::CandidateAccess::attachGameplay(PlaybackSession& self, PreparedPlayback& p,
                                             const GameplayContent& c) -> core::Result<void> try {
    SessionOperation operation{self.state_->operationActive};
#if defined(CUEXIS_ENABLE_CHART_V5_CANDIDATE)
    if (p.valid() && p.state_->gameplay && !p.state_->gameplayContent.valid()) {
        const auto* expected = detail::GameplayAccess::compiledIdentity(c);
        auto actual = judgement::detail::SessionAccess::preparedIdentity(*p.state_->gameplay);
        if (!actual)
            return core::unexpected(std::move(actual.error()));
        if (!expected || *expected != *actual)
            return core::unexpected(gameplayError("Compiled Gameplay identities differ"));
        return {};
    }
#endif
    const auto* content = detail::GameplayAccess::content(c);
    if (!content || !p.valid())
        return core::unexpected(gameplayError("Empty Gameplay content or PreparedPlayback"));
    if (p.state_->contentInfo.chartId != content->capsule.chart.chartId.value)
        return core::unexpected(gameplayError("Presentation and Gameplay Chart identities differ"));
    auto session = makeGameplaySession(c);
    if (!session)
        return core::unexpected(detail::projectGameplayError(std::move(session.error())));
    auto index = prepareProjection(*content, p.state_->snapshotLayout);
    if (!index)
        return core::unexpected(std::move(index.error()));
    p.state_->gameplay = std::make_unique<judgement::JudgementSession>(std::move(*session));
    p.state_->gameplayContent = c;
    p.state_->gameplayProjectionIndex = std::move(*index);
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay prepare allocation failed"));
}
auto detail::CandidateAccess::prepareGameplayLoad(PlaybackSession& self, PlaybackSource&& source,
                                                  PlaybackMode mode, const GameplayContent& c)
    -> core::Result<PreparedPlayback> {
    auto p = self.prepareLoad(std::move(source), mode);
    if (!p)
        return core::unexpected(detail::projectGameplayError(std::move(p.error())));
    if (auto r = attachGameplay(self, *p, c); !r)
        return core::unexpected(detail::projectGameplayError(std::move(r.error())));
    return std::move(*p);
}
auto detail::CandidateAccess::prepareGameplayReload(PlaybackSession& self, PlaybackSource&& source,
                                                    const GameplayContent& c, ReloadPolicy policy)
    -> core::Result<PreparedPlayback> {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("prepare_gameplay_reload"));
    const auto target = self.state_->lastFrame.value_or(RuntimeFrame{});
    auto p = self.prepareReload(std::move(source), target, policy);
    if (!p)
        return core::unexpected(detail::projectGameplayError(std::move(p.error())));
    if (auto r = attachGameplay(self, *p, c); !r)
        return core::unexpected(detail::projectGameplayError(std::move(r.error())));
    return std::move(*p);
}
auto detail::CandidateAccess::submitGameplay(PlaybackSession& self,
                                             std::span<const GameplayInput> inputs)
    -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->gameplay || self.state_->gameplayState == GameplayState::Paused)
        return core::unexpected(gameplayError("Gameplay must be active and unpaused"));
    const auto* current = detail::GameplayAccess::content(self.state_->gameplayContent);
    if (!current)
        return core::unexpected(gameplayError("Legacy input requires a legacy Gameplay run"));
    std::vector<judgement::ClockedIngress> batch;
    batch.reserve(inputs.size());
    for (const auto& input : inputs) {
        auto channel = judgement::ChannelRef::fromToken(input.channel);
        auto source = judgement::SourceClass::fromToken(input.sourceClass);
        if (!channel)
            return core::unexpected(detail::projectGameplayError(std::move(channel.error())));
        if (!source)
            return core::unexpected(detail::projectGameplayError(std::move(source.error())));
        if (source->token() != current->configuration.inputMapping.view().sourceClass.token())
            return core::unexpected(
                gameplayError("Input source class does not match frozen mapping"));
        judgement::InputAction action;
        switch (input.action) {
        case GameplayInputAction::Press:
            action = judgement::InputAction::press;
            break;
        case GameplayInputAction::Release:
            action = judgement::InputAction::release;
            break;
        case GameplayInputAction::Update:
            action = judgement::InputAction::update;
            break;
        default:
            return core::unexpected(gameplayError("Unknown input action"));
        }
        std::optional<judgement::RationalBeat> amount;
        if (input.amount) {
            auto r =
                judgement::RationalBeat::create(input.amount->numerator, input.amount->denominator);
            if (!r)
                return core::unexpected(detail::projectGameplayError(std::move(r.error())));
            amount = *r;
        }
        batch.push_back({judgement::ObservationTick{judgement::Tick{input.observationTick.value}},
                         {judgement::IngressSequence{input.sequence},
                          action,
                          *channel,
                          input.domain,
                          {input.rawTimestamps.device, input.rawTimestamps.hostArrival,
                           input.rawTimestamps.audioFrame, input.rawTimestamps.renderFrame},
                          {input.crossedSamplingGap, input.reconnected, input.droppedSamples},
                          judgement::ContinuityKind::discrete,
                          amount}});
    }
    auto admitted = self.state_->gameplay->submit(std::move(batch));
    if (!admitted)
        return core::unexpected(detail::projectGameplayError(std::move(admitted.error())));
    if (!inputs.empty())
        self.state_->bumpGeneration();
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay input allocation failed"));
}
auto detail::CandidateAccess::advanceGameplay(PlaybackSession& self, GameplayTick h,
                                              GameplayPresentationTick t, const RuntimeFrame& frame)
    -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    SessionOperation operation{self.state_->operationActive};
    if (!self.state_->gameplay || self.state_->gameplayState == GameplayState::Paused)
        return core::unexpected(gameplayError("Gameplay must be active and unpaused"));
    if (auto valid = validateGameplayFrame(frame, self.state_->lastFrame); !valid)
        return valid;
    if (self.state_->gameplayProjection.lastTick &&
        t.value < self.state_->gameplayProjection.lastTick->value)
        return core::unexpected(
            gameplayError("Presentation Tick rewind requires explicit recovery"));
    auto selected = self.state_->gameplay->query();
    if (selected && selected->kernelView().rpa)
        return core::unexpected(
            gameplayError("Realtime profile requires the coordinated advance entry"));
    auto previousReceipt = std::move(self.state_->gameplayReceipt);
    self.state_->gameplayReceipt =
        GameplayAdvanceReceipt{h, {}, {}, {}, 0, 0, false, {}, {}, false, {}, {}};
    auto advanced = self.state_->gameplay->advance(judgement::Tick{h.value});
    // A successful kernel advance is already a mutation, even if the owning query allocates.
    if (advanced) {
        self.state_->bumpGeneration();
        self.state_->gameplayState = GameplayState::Running;
        self.state_->gameplayReceipt->admitted = true;
    }
    auto query = self.state_->gameplay->query();
    if (!query)
        return core::unexpected(detail::projectGameplayError(std::move(query.error())));
    const auto& k = query->kernelView();
    if (!advanced && k.state != judgement::KernelSessionState::Faulted) {
        self.state_->gameplayReceipt = std::move(previousReceipt);
        return core::unexpected(detail::projectGameplayError(std::move(advanced.error())));
    }
    if (!advanced)
        self.state_->bumpGeneration();
    self.state_->gameplayReceipt =
        GameplayAdvanceReceipt{h,
                               publicTick(k.processedFrontier),
                               publicTick(k.lastAdvanceHorizon),
                               publicTick(k.failedTick),
                               k.sealedFactCursor,
                               k.fold ? k.fold->factCursor : k.sealedFactCursor,
                               false,
                               publicFault(k.faultStage),
                               {},
                               true,
                               k.fold ? publicTick(k.fold->workTick) : std::nullopt,
                               {}};
    if (!advanced) {
        self.state_->gameplayState = GameplayState::Faulted;
        self.state_->gameplayReceipt->error = detail::projectGameplayError(advanced.error());
        return core::unexpected(detail::projectGameplayError(std::move(advanced.error())));
    }
    self.state_->gameplayState = GameplayState::Running;
    auto failureStage = GameplayPublicationFailureStage::Projection;
    auto published = detail::GameplayPublicationAccess::publish(self, *self.state_->gameplay, t,
                                                                frame, true, false, &failureStage);
    if (!published) {
        self.state_->gameplayReceipt->publicationFailureStage = failureStage;
        self.state_->gameplayReceipt->error = published.error();
        return published;
    }
    self.state_->gameplayReceipt->runtimeUpdated = static_cast<bool>(self.state_->runtimeSession);
    return {};
} catch (...) {
    auto error = gameplayError("Gameplay advance allocation failed");
    if (self.state_->gameplayReceipt) {
        self.state_->gameplayReceipt->publicationFailureStage =
            GameplayPublicationFailureStage::Result;
        self.state_->gameplayReceipt->error = error;
    }
    return core::unexpected(std::move(error));
}
void detail::GameplayPublicationAccess::finalize(PlaybackSession& session,
                                                 ProjectionCandidate&& candidate,
                                                 const RuntimeFrame& frame,
                                                 internal::presentation::Mutation& mutation,
                                                 CommittedPresentationState descriptor) noexcept {
    static_assert(std::is_nothrow_move_assignable_v<ProjectionState>);
    static_assert(std::is_nothrow_move_assignable_v<core::Diagnostics>);
    auto& state = *session.state_;
    state.gameplayProjection = std::move(candidate.state);
    state.lastFrame = frame;
    state.sessionState = SessionState::Running;
    state.lastOperationDiagnostics = std::move(candidate.diagnostics);
    state.publishPresentation(mutation, descriptor);
}

auto detail::GameplayPublicationAccess::publish(
    PlaybackSession& session, judgement::JudgementSession& source, GameplayPresentationTick t,
    const RuntimeFrame& frame, bool tickLifetimes, bool rebuildScope,
    GameplayPublicationFailureStage* failureStage) -> core::Result<void> try {
    auto* state_ = session.state_.get();
    internal::pd::Timer measurement{internal::pd::Stage::projection};
    using internal::pd::memory::structure;
    structure("index.snapshot-layout", state_->snapshotLayout.entities.size(),
              state_->snapshotLayout.entities.capacity());
    structure("index.projection-rows", state_->gameplayProjectionIndex.rows.size(),
              state_->gameplayProjectionIndex.rows.capacity());
    structure("index.projection-sources", state_->gameplayProjectionIndex.sources.size(),
              state_->gameplayProjectionIndex.sources.size());
    structure("index.projection-targets", state_->gameplayProjectionIndex.targets.size(),
              state_->gameplayProjectionIndex.targets.size());
    structure("current.projection-active", state_->gameplayProjection.active.size(),
              state_->gameplayProjection.active.capacity());
    structure("current.projection-future", state_->gameplayProjection.future.size(),
              state_->gameplayProjection.future.size());
    if (failureStage)
        *failureStage = GameplayPublicationFailureStage::Projection;
    if (auto valid = validateGameplayFrame(frame, state_->lastFrame); !valid)
        return valid;
    auto scope = judgement::detail::PublicationAccess::scope(source);
    if (!scope)
        return core::unexpected(projectGameplayError(std::move(scope.error())));
    const ProjectionState fresh;
    const auto& projection =
        rebuildScope || !state_->gameplayProjection.scope ? fresh : state_->gameplayProjection;
    // A first publication or an explicit recovery establishes a new consumption scope.
    // Ordinary sampling must never silently rewind a mismatching scope.
    const auto expectedScope = projection.scope ? projection.scope : *scope;
    auto read =
        judgement::detail::PublicationAccess::readSince(source, expectedScope, projection.cursor);
    if (!read)
        return core::unexpected(projectGameplayError(std::move(read.error())));
    auto metadata = read->metadata();
    if (!metadata)
        return core::unexpected(std::move(metadata.error()));
    const auto& publication = metadata->get();
    if (!publication.mayProject)
        return core::unexpected(
            publication.faultDiagnostic
                ? projectGameplayError(*publication.faultDiagnostic)
                : gameplayError("Faulted Gameplay cannot publish presentation"));
    if (publication.realtime && !publication.hasFold)
        return core::unexpected(
            core::Error{"host.rpa.control_pending", "No successful Fold prefix to sample"});
    if (!state_->runtimeSession) {
        auto next = projection;
        next.scope = publication.runScope;
        next.lastTick = t;
        state_->gameplayProjection = std::move(next);
        state_->lastFrame = frame;
        state_->sessionState = SessionState::Running;
        return {};
    }
    auto mutation =
        internal::presentation::Mutation::reserve(state_->presentationClock, false, !rebuildScope);
    if (!mutation)
        return core::unexpected(std::move(mutation.error()));
    auto candidate = PresentationProjectionAdapter::project(
        state_->gameplayProjectionIndex, projection, publication, t,
        [&](std::uint64_t ordinal) { return read->fact(ordinal); },
        [&](std::size_t index, std::string_view id) -> core::Result<bool> {
            return projectionTargetExists(state_->snapshotLayout, *state_->runtimeSession, index,
                                          id);
        });
    if (!candidate)
        return core::unexpected(std::move(candidate.error()));
    measurement.items(candidate->matchedRows);
    if (!candidate->state.sourceScope)
        candidate->state.sourceScope = allocatePlaybackSessionToken();
    std::vector<runtime::PropertyOverrideWrite> writes;
    writes.reserve(candidate->writes.size());
    for (const auto& [id, value] : candidate->writes)
        writes.push_back({chart::ChartObjectId{id}, world::PropertyId::RenderVisible, value});
    CommittedPresentationState descriptor;
    descriptor.source = rebuildScope ? internal::presentation::Source::Restore
                                     : internal::presentation::Source::RuntimeUpdate;
    descriptor.frame = frame;
    descriptor.presentationTick = t.value;
    descriptor.factCursor = publication.publishableCursor;
    descriptor.controlCursor = publication.controlCursor;
    descriptor.hasFold = publication.hasFold;
    const auto work = publication.hasFold ? publication.foldWorkTick : publication.kernelWorkTick;
    if (work)
        descriptor.workTick = work->value();
    descriptor.activationRevision = mutation->version();
    if (failureStage)
        *failureStage = GameplayPublicationFailureStage::Runtime;
    auto updated =
        state_->runtimeSession->updateGameplay(runtimeFrame(frame), writes, tickLifetimes);
    if (!updated) {
        return updated;
    }
    finalize(session, std::move(*candidate), frame, *mutation, descriptor);
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay projection allocation failed"));
}

auto detail::CandidateAccess::gameplayState(const PlaybackSession& self)
    -> core::Result<GameplayState> {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay_state"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay_state"));
    return self.state_->gameplayState;
}

auto detail::CandidateAccess::queryGameplayPresentation(const PlaybackSession& self)
    -> core::Result<GameplayPresentationMap> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay_presentation_query"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay_presentation_query"));
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay must be explicitly active"));
    const auto& projection = self.state_->gameplayProjection;
    std::map<std::tuple<std::uint64_t, std::uint64_t, std::string>, GameplayPresentationSource>
        sources;
    for (const auto& scheduled : projection.active) {
        const auto& b = self.state_->gameplayProjectionIndex.rows[scheduled.row].binding;
        if (!scheduled.published || !projection.lastTick ||
            b.start.value > projection.lastTick->value ||
            (b.end && b.end->value <= projection.lastTick->value))
            continue;
        sources.try_emplace(
            {scheduled.factId.commitId, scheduled.factId.localOrdinal, b.target},
            GameplayPresentationSource{{scheduled.factId.commitId, scheduled.factId.localOrdinal},
                                       b.target,
                                       b.visible,
                                       b.start,
                                       b.end});
    }
    GameplayPresentationMap result{projection.sourceScope, {}};
    result.sources.reserve(sources.size());
    for (auto& [unused, source] : sources)
        result.sources.push_back(std::move(source));
    return result;
} catch (...) {
    return core::unexpected(gameplayError("Gameplay source map query allocation failed"));
}

auto detail::CandidateAccess::queryGameplayCapability(const PlaybackSession& self,
                                                      std::string_view id,
                                                      std::string_view revision,
                                                      const GameplayConfiguration* pending)
    -> core::Result<GameplayCapabilityQuery> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay_capability"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay_capability"));
    const auto refused = [&](GameplayCapabilityState status, std::string_view code,
                             std::string_view category) {
        return GameplayCapabilityQuery{
            std::string{id}, std::string{revision}, status,
            core::Error{
                std::string{code},
                "Gameplay capability query did not find a matching validated active capability"}
                .withContext("category", std::string{category})
                .withContext("severity", "error")
                .withContext("faulted", "false")
                .withContext("capabilityId", std::string{id})
                .withContext("revision", std::string{revision})};
    };
    auto registry = gameplayCapabilities();
    if (!registry)
        return core::unexpected(std::move(registry.error()));
    const auto capability =
        std::ranges::find_if(*registry, [&](const auto& row) { return row.id == id; });
    if (capability == registry->end())
        return refused(GameplayCapabilityState::Unknown, "capability.unknown",
                       "unknown_capability");
    if (capability->revision != revision)
        return refused(GameplayCapabilityState::Unknown, "capability.revision_mismatch",
                       "unknown_capability");
    const auto* content = detail::GameplayAccess::content(self.state_->gameplayContent);
    const auto enabled = pending   ? std::span<const std::string>{pending->enabledCapabilities}
                         : content ? std::span<const std::string>{content->enabledCapabilities}
                                   : std::span<const std::string>{};
    if (std::ranges::find(enabled, id) == enabled.end())
        return refused(GameplayCapabilityState::Disabled, "capability.disabled",
                       "capability_disabled");
    bool matching = content && self.state_->gameplay;
    if (matching && pending) {
        auto config = encodeGameplayConfiguration(*pending);
        matching = config && *config == content->publicConfiguration;
    }
    if (!matching)
        return refused(GameplayCapabilityState::Insufficient, "capability.budget_insufficient",
                       "budget_exceeded");
    return GameplayCapabilityQuery{
        std::string{id}, std::string{revision}, GameplayCapabilityState::Available, {}};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay capability query allocation failed"));
}
auto detail::CandidateAccess::queryGameplay(const PlaybackSession& self)
    -> core::Result<GameplayResult> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("query_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("query_gameplay"));
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay inactive"));
    auto q = self.state_->gameplay->query();
    if (!q)
        return core::unexpected(detail::projectGameplayError(std::move(q.error())));
    return detail::GameplayAccess::result(q->kernelView(), self.state_->gameplayState);
} catch (...) {
    return core::unexpected(gameplayError("Gameplay query allocation failed"));
}
auto detail::CandidateAccess::gameplayAdvanceReceipt(const PlaybackSession& self)
    -> core::Result<GameplayAdvanceReceipt> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("gameplay_receipt"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("gameplay_receipt"));
    if (!self.state_->gameplayReceipt)
        return core::unexpected(gameplayError("No admitted advance receipt"));
    return *self.state_->gameplayReceipt;
} catch (...) {
    return core::unexpected(gameplayError("Gameplay receipt allocation failed"));
}
auto detail::CandidateAccess::archiveGameplay(const PlaybackSession& self)
    -> core::Result<GameplayReplay> try {
    const internal::pd::memory::ExecutionDomainScope memoryScope{
        internal::pd::memory::domainOwning};
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("archive_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("archive_gameplay"));
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay inactive"));
    auto a = self.state_->gameplay->archive();
    if (!a)
        return core::unexpected(detail::projectGameplayError(std::move(a.error())));
    return detail::GameplayAccess::replay(std::move(*a));
} catch (...) {
    return core::unexpected(gameplayError("Gameplay archive allocation failed"));
}
auto detail::CandidateAccess::snapshotGameplay(const PlaybackSession& self)
    -> core::Result<GameplaySnapshot> try {
    const internal::pd::memory::ExecutionDomainScope memoryScope{
        internal::pd::memory::domainOwning};
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("snapshot_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("snapshot_gameplay"));
    if (!self.state_->gameplay)
        return core::unexpected(gameplayError("Gameplay inactive"));
    auto s = self.state_->gameplay->snapshot();
    if (!s)
        return core::unexpected(detail::projectGameplayError(std::move(s.error())));
    return detail::GameplayAccess::snapshot(std::move(*s));
} catch (...) {
    return core::unexpected(gameplayError("Gameplay snapshot allocation failed"));
}
auto detail::CandidateAccess::evaluateGameplayReplay(const PlaybackSession& self,
                                                     const GameplayReplay& a)
    -> core::Result<GameplayReplayEvaluation> try {
    const internal::pd::memory::ExecutionDomainScope memoryScope{
        internal::pd::memory::domainOwning};
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("evaluate_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("evaluate_gameplay"));
    const auto* archive = detail::GameplayAccess::replay(a);
    if (!archive)
        return core::unexpected(gameplayError("Empty Replay"));
    auto e = judgement::JudgementSession::evaluateReplay(archive->archive);
    if (!e)
        return core::unexpected(detail::projectGameplayError(std::move(e.error())));
    const auto s = e->result->state == judgement::KernelSessionState::Faulted
                       ? GameplayState::Faulted
                       : GameplayState::Running;
    return GameplayReplayEvaluation{e->evidenceValid,
                                    detail::GameplayAccess::result(*e->result, s)};
} catch (...) {
    return core::unexpected(gameplayError("Replay evaluation allocation failed"));
}
auto detail::CandidateAccess::restoreGameplay(PlaybackSession& self, const GameplaySnapshot& s,
                                              GameplayPresentationTick t, const RuntimeFrame& frame)
    -> core::Result<void> try {
    if (auto guard = gameplayWriteGuard(self); !guard)
        return guard;
    SessionOperation operation{self.state_->operationActive};
    const auto* snapshot = detail::GameplayAccess::snapshot(s);
    const auto* content = detail::GameplayAccess::content(self.state_->gameplayContent);
    if (!snapshot || !content)
        return core::unexpected(gameplayError("Snapshot or current content absent"));
    auto restored = judgement::JudgementSession::recover(
        snapshot->snapshot, {content->configuration, content->capsule.gameplay});
    if (!restored)
        return core::unexpected(detail::projectGameplayError(std::move(restored.error())));
    auto candidate = std::make_unique<judgement::JudgementSession>(std::move(*restored));
    auto q = candidate->query();
    if (!q)
        return core::unexpected(detail::projectGameplayError(std::move(q.error())));
    if (auto published =
            detail::GameplayPublicationAccess::publish(self, *candidate, t, frame, false, true);
        !published)
        return published;
    self.state_->gameplayState =
        q->kernelView().state == judgement::KernelSessionState::Faulted
            ? GameplayState::Faulted
            : (q->kernelView().rpa && q->kernelView().rpa->paused ? GameplayState::Paused
                                                                  : GameplayState::Running);
    if (self.state_->executionScheduler)
        self.state_->pendingRetiredRequestFloor =
            self.state_->executionScheduler->retentionProgress().lastAcceptedId;
    self.state_->executionScheduler.reset();
    self.state_->realtimeClock.reset();
    self.state_->executionContext.reset();
    self.state_->realtimeWasStarted = false;
    self.state_->gameplay.swap(candidate);
    self.state_->gameplayReceipt.reset();
    self.state_->bumpGeneration();
    return {};
} catch (...) {
    return core::unexpected(gameplayError("Gameplay restore allocation failed"));
}
auto detail::CandidateAccess::checkpointGameplay(const PlaybackSession& self,
                                                 const GameplayReplay& a, GameplayTick h)
    -> core::Result<GameplayCheckpoint> try {
    if (!self.state_->ownerThread.isCurrent())
        return core::unexpected(ownerError("checkpoint_gameplay"));
    if (self.state_->operationActive)
        return core::unexpected(reentryError("checkpoint_gameplay"));
    const auto* archive = detail::GameplayAccess::replay(a);
    if (!archive)
        return core::unexpected(gameplayError("Empty Replay"));
    auto checkpoint =
        judgement::JudgementSession::checkpoint(archive->archive, judgement::Tick{h.value});
    if (!checkpoint)
        return core::unexpected(detail::projectGameplayError(std::move(checkpoint.error())));
    return detail::GameplayAccess::checkpoint(std::move(*checkpoint));
} catch (...) {
    return core::unexpected(gameplayError("Checkpoint allocation failed"));
}

// Experimental functions forward to the build-only candidate implementation.
namespace experimental {
auto prepareGameplayLoad(PlaybackSession& session, PlaybackSource&& source, PlaybackMode mode,
                         const GameplayContent& content) -> core::Result<PreparedPlayback> {
    return detail::CandidateAccess::prepareGameplayLoad(session, std::move(source), mode, content);
}
auto prepareGameplayReload(PlaybackSession& session, PlaybackSource&& source,
                           const GameplayContent& content, ReloadPolicy policy)
    -> core::Result<PreparedPlayback> {
    return detail::CandidateAccess::prepareGameplayReload(session, std::move(source), content,
                                                          policy);
}
auto submitGameplay(PlaybackSession& session, std::span<const GameplayInput> inputs)
    -> core::Result<void> {
    return detail::CandidateAccess::submitGameplay(session, inputs);
}
auto advanceGameplay(PlaybackSession& session, GameplayTick advancementTick,
                     GameplayPresentationTick presentationTick, const RuntimeFrame& frame)
    -> core::Result<void> {
    return detail::CandidateAccess::advanceGameplay(session, advancementTick, presentationTick,
                                                    frame);
}
auto gameplayState(const PlaybackSession& session) -> core::Result<GameplayState> {
    return detail::CandidateAccess::gameplayState(session);
}
auto queryGameplayCapability(const PlaybackSession& session, std::string_view id,
                             std::string_view revision, const GameplayConfiguration* pending)
    -> core::Result<GameplayCapabilityQuery> {
    return detail::CandidateAccess::queryGameplayCapability(session, id, revision, pending);
}
auto queryGameplay(const PlaybackSession& session) -> core::Result<GameplayResult> {
    return detail::CandidateAccess::queryGameplay(session);
}
auto queryGameplayPresentation(const PlaybackSession& session)
    -> core::Result<GameplayPresentationMap> {
    return detail::CandidateAccess::queryGameplayPresentation(session);
}
auto gameplayAdvanceReceipt(const PlaybackSession& session)
    -> core::Result<GameplayAdvanceReceipt> {
    return detail::CandidateAccess::gameplayAdvanceReceipt(session);
}
auto archiveGameplay(const PlaybackSession& session) -> core::Result<GameplayReplay> {
    return detail::CandidateAccess::archiveGameplay(session);
}
auto snapshotGameplay(const PlaybackSession& session) -> core::Result<GameplaySnapshot> {
    return detail::CandidateAccess::snapshotGameplay(session);
}
auto evaluateGameplayReplay(const PlaybackSession& session, const GameplayReplay& replay)
    -> core::Result<GameplayReplayEvaluation> {
    return detail::CandidateAccess::evaluateGameplayReplay(session, replay);
}
auto restoreGameplay(PlaybackSession& session, const GameplaySnapshot& snapshot,
                     GameplayPresentationTick presentationTick, const RuntimeFrame& frame)
    -> core::Result<void> {
    return detail::CandidateAccess::restoreGameplay(session, snapshot, presentationTick, frame);
}
auto checkpointGameplay(const PlaybackSession& session, const GameplayReplay& replay,
                        GameplayTick horizon) -> core::Result<GameplayCheckpoint> {
    return detail::CandidateAccess::checkpointGameplay(session, replay, horizon);
}
} // namespace experimental
#endif

} // namespace cuexis::playback
