// T-14 R14/R15: D-12 safe-resume negatives and D-14 Resume failure classification. The same real
// compiled carrier, production ExecutionHost and session worker are driven as the application; the
// fake audio device and an injected clock source provide the device-side facts. No window, GL
// context or real audio device is created.
//
// The conflicted settled-input-boundary vector exercises the compiled configuration used by Resume
// settlement. The accepted negatives here are the frozen-position hold during the
// device-confirmation wait, the bounded-wait fault classification, and the source-class conflict;
// the positive path resumes with a non-empty, canonicalizable trace.

#include "../rpa/compiled_realtime_fixture.hpp"
#include "../rpa/rpa_b5_host_fixture.hpp"
#include "rr_host_settlement_test_access.hpp"
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace {
using namespace cuexis;
using namespace cuexis::playback;

class ResumeRenderer final : public presentation_renderer::IPresentationRenderer {
  public:
    ResumeRenderer() {
        capabilities_ = inner_.capabilities();
        capabilities_.hostExtensionIds = {"cuexis.chart.v5",
                                          "cuexis.animation.clip.v2",
                                          "cuexis.animation.layers.v1",
                                          "cuexis.behavior.event.v2",
                                          "cuexis.material.snapshot.v1",
                                          "cuexis.render.visibility.v1",
                                          "cuexis.source.cxt.v2",
                                          "cuexis.presentation.frame-layout.v1",
                                          "cuexis.gameplay.rpa.v1"};
    }
    auto capabilities() const noexcept -> const PresentationCapabilities& override {
        return capabilities_;
    }
    auto identity() const noexcept -> presentation_renderer::RendererIdentity override {
        return inner_.identity();
    }
    auto prepare(PreparedPlayback& prepared, const PresentationRequest& request)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        return inner_.prepare(prepared, request);
    }
    auto prepareOwned(const PresentationCandidateInput& candidate)
        -> core::Result<presentation_renderer::PreparedPresentation> override {
        auto compatible = candidate;
        compatible.capabilities = inner_.capabilities();
        return inner_.prepareOwned(compatible);
    }
    auto accepts(const presentation_renderer::PreparedPresentation& candidate) const
        -> core::Result<void> override {
        return inner_.accepts(candidate);
    }
    void activate(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.activate(std::move(candidate));
    }
    void discard(presentation_renderer::PreparedPresentation&& candidate) noexcept override {
        inner_.discard(std::move(candidate));
    }
    bool hasActivePresentation() const noexcept override {
        return inner_.hasActivePresentation();
    }
    auto submit(const FrameSnapshot& snapshot, const render::RenderScene* debugScene = nullptr)
        -> core::Result<presentation_renderer::DrawSummary> override {
        return inner_.submit(snapshot, debugScene);
    }
    auto present() -> core::Result<void> override {
        return inner_.present();
    }
    auto resize(std::uint32_t width, std::uint32_t height) -> core::Result<void> override {
        return inner_.resize(width, height);
    }
    auto rebuild() -> core::Result<void> override {
        return inner_.rebuild();
    }
    auto close() -> core::Result<void> override {
        return inner_.close();
    }

  private:
    void detachCandidate(std::uint64_t, std::uint64_t,
                         const PresentationCandidateToken&) noexcept override {}
    presentation_renderer::TestPresentationRenderer inner_;
    PresentationCapabilities capabilities_;
};

auto nowUs() -> std::int64_t {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

auto compiledOptions(const CompiledRealtimeFixture& fixture) -> player::ExecutionHostOptions {
    auto settings = options();
    settings.session.monotonicNow = nowUs;
    settings.session.capabilities = fixture.caps();
    settings.resumePolicy = detail::ResumeEpochPolicy::keepRun;
    settings.realtime = detail::SessionRealtimeStart{{100000000, 100, 64, "", true},
                                                     fixture.mapping(),
                                                     GameplayExecutionContext{1, 1, 1},
                                                     "test.clock"};
    return settings;
}

auto compiledSource(const CompiledRealtimeFixture& fixture, const char* id)
    -> core::Result<PlaybackSource> {
    return cuexis::playback::experimental::fromGameplayPacked(
        id, "gameplay/realtime", fixture.realtimeBytes, fixture.configuration, fixture.descriptors,
        fixture.provider, GameplayPrepareIntent::Presentation);
}

struct PausedRun final {
    std::optional<std::int64_t> cut;
    HostContext context;
    ClockObservation pauseClock;
};

// Loads the compiled run, drives one Waiting advance and pauses it. The returned pause clock is the
// exact observation that froze the host, so a Resume that replays it maps to the frozen tick.
auto pauseCompiledRun(player::ExecutionHost& host, const CompiledRealtimeFixture& fixture)
    -> PausedRun {
    auto clock = fixture.clock();
    clock.segment = host.context().clockSegment;
    clock.sampleMonotonicUs = nowUs();
    clock.validUntilMonotonicUs = clock.sampleMonotonicUs + 1000000;
    auto waiting = host.advance(clock);
    REQUIRE(waiting);
    CHECK(waiting->disposition == GameplayAdvanceDisposition::Waiting);
    auto event = input();
    event.observationTick = {4000000};
    event.sequence = 1;
    REQUIRE(host.capture(event));

    auto pauseClock = clock;
    pauseClock.publicationSequence = clock.publicationSequence + 1;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = host.pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    REQUIRE(host.state() == detail::HostState::paused);
    PausedRun frozen;
    frozen.cut = host.pausedCut();
    REQUIRE(frozen.cut.has_value());
    frozen.context = host.context();
    frozen.pauseClock = pauseClock;
    return frozen;
}

auto resumeClockAfter(const PausedRun& frozen) -> ClockObservation {
    auto resumeClock = frozen.pauseClock;
    resumeClock.segment = frozen.pauseClock.segment + 1;
    resumeClock.publicationSequence = frozen.pauseClock.publicationSequence + 1;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    return resumeClock;
}

auto frozenWaitClock(const PausedRun& frozen) -> ClockObservation {
    // Replaying a source position below the frozen tick maps to an observation tick that stays
    // under the cut: the Resume device wait must not treat it as a device confirmation.
    auto wait = frozen.pauseClock;
    wait.segment = frozen.pauseClock.segment + 1;
    wait.publicationSequence = frozen.pauseClock.publicationSequence + 1;
    wait.sampleMonotonicUs = nowUs();
    wait.validUntilMonotonicUs = wait.sampleMonotonicUs + 1000000;
    wait.source = ClockFramePosition{4000000, 1000000};
    wait.presented = wait.source;
    return wait;
}

void installZeroRequirementCompiledFixture(CompiledRealtimeFixture& fixture) {
    const auto tests = Path{CUEXIS_SOURCE_DIR} / "tests";
    const auto assetsRoot = tests / "fixtures/chart_format_update/cfu_f_reference_project/assets";
    const auto twins = tests / "gameplay_packed/fixtures";
    auto indexed = readAssets(assetsRoot, "main");

    auto chart = ok(json::parse(readFixture(twins / "presentation_source_twin.chart.json"),
                                json::ParseLimits{1U << 22, 128, 1U << 20}));
    auto* imports = chart.find("cxtImports");
    auto* instances = chart.find("cxtInstances");
    REQUIRE(imports != nullptr);
    REQUIRE(instances != nullptr);
    imports->array()->clear();
    instances->array()->clear();
    auto* gameplay = chart.find("gameplay");
    REQUIRE(gameplay != nullptr);
    auto* common = gameplay->find("common");
    REQUIRE(common != nullptr);
    auto* executionProfile = common->find("executionProfile");
    REQUIRE(executionProfile != nullptr);
    *executionProfile = json::Value{"gameplay.execution.t4-k4.rpa.v1"};

    auto module = ok(json::parse(readFixture(twins / "core_twin_module.cxt.json"),
                                 json::ParseLimits{1U << 22, 128, 1U << 20}));
    auto* extensions = module.find("extensions");
    REQUIRE(extensions != nullptr);
    auto* gameplayExtension = extensions->find("cuexis.gameplay.v3");
    REQUIRE(gameplayExtension != nullptr);
    auto* moduleCommon = gameplayExtension->find("common");
    REQUIRE(moduleCommon != nullptr);
    auto* moduleExecutionProfile = moduleCommon->find("executionProfile");
    REQUIRE(moduleExecutionProfile != nullptr);
    *moduleExecutionProfile = json::Value{"gameplay.execution.t4-k4.rpa.v1"};

    const std::vector<chart::ProjectDocument> docs{
        {"templates/core.cxt", ok(json::serialize(module))},
        {"templates/move-y.cxt", readFixture(twins / "presentation_twin.cxt.json")}};

    gp::CompiledDecodeContext decoded{};
    decoded.identities.session.normalizationProfileToken = "normalization.one";
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    auto admission = decoded;
    admission.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
    admission.identities.engine.lateAlgorithmToken = "late.window.batch.v1";
    admission.identities.engine.factSemanticRevision = "fact.semantic.rpa.v1";
    admission.expectedCompiledDigest.reset();
    auto artifact = ok(gp::compilePreparedArtifact(ok(json::serialize(chart)),
                                                   {admission, docs, indexed, {}}, limits));
    REQUIRE(artifact.gameplay.requirements().empty());
    REQUIRE(artifact.gameplay.records().executionProfile == "gameplay.execution.t4-k4.rpa.v1");
    fixture.realtimeBytes = ok(gp::encodeCompiledCapsule(artifact, limits));
    fixture.configuration = CompiledRealtimeFixture::makeConfiguration(admission.identities);
    fixture.configuration.calibration =
        ok(pb::RealtimeClock::calibrationIdentity(CompiledRealtimeFixture::mapping()));
}

} // namespace

TEST_CASE("t14_d12_frozen_position_holds_while_the_device_confirmation_is_missing",
          "[player][realtime][safe-resume][d12][r14]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    auto settings = compiledOptions(fixture);
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(ok(compiledSource(fixture, "host.d12.wait"))));
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

    const auto frozen = pauseCompiledRun(*host, fixture);
    const auto eventsAfterPause = events.load();
    const auto waitClock = frozenWaitClock(frozen);
    const auto resumeClock = resumeClockAfter(frozen);

    // The device clock stays at the frozen tick for the first three confirmations, then crosses the
    // cut once. While the confirmation is missing, the frozen position, clock segment and result
    // rail must not move.
    unsigned waits = 0;
    bool waitFactsHeld = true;
    auto source = player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            if (waits < 3) {
                ++waits;
                // The resume starts its device confirmation phase; it must not be an ordinary
                // running advance while the frozen tick is not crossed.
                // The resume starts its device confirmation phase; it must stay in the
                // resumeStarting stage while the frozen tick is not crossed.
                waitFactsHeld = waitFactsHeld && host->pausedCut() == frozen.cut &&
                                host->context().clockSegment == frozen.context.clockSegment &&
                                !host->completedRun().has_value() &&
                                events.load() == eventsAfterPause &&
                                host->state() == detail::HostState::resumeStarting;
                return waitClock;
            }
            return resumeClock;
        }};
    auto resumed = host->resume(source);
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(resumed);
    CHECK(waits == 3);
    CHECK(waitFactsHeld);
    CHECK_FALSE(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::running);
    CHECK(host->context().runEpoch == frozen.context.runEpoch);
    CHECK(host->context().clockSegment == frozen.context.clockSegment + 1);
    // A plain Resume without newly settled facts publishes no settlement event and no score.
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    REQUIRE(host->close());
}

TEST_CASE("t14_d14_resume_wait_deadline_is_a_fault_not_a_silent_pause",
          "[player][realtime][d14][resume][r15]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    auto settings = compiledOptions(fixture);
    settings.replyDeadline = std::chrono::milliseconds{150};
    auto wired = ports(pumps);
#if !defined(NDEBUG)
    wired.testAudioTrack.resize(1);
#endif
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    auto loaded = host->load(ok(compiledSource(fixture, "host.d14.deadline")));
    if (!loaded)
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
    REQUIRE(loaded);
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

#if !defined(NDEBUG)
    REQUIRE(host->hasAudio());
#endif
    const auto frozen = pauseCompiledRun(*host, fixture);
    if (host->hasAudio())
        REQUIRE(ok(host->audioPublication()).clock.source.state == audio::PlaybackState::Paused);
    const auto eventsAfterPause = events.load();
    const auto waitClock = frozenWaitClock(frozen);
    // The Player's bounded device-wait: the clock never passes the cut, so the confirmation never
    // arrives. This is the "proof insufficient" class and must end in the existing failure/fault
    // path, not in a silently Paused run.
    bool sawPlaying = false;
    auto resumed = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            if (host->hasAudio() && !sawPlaying) {
                auto publication = host->audioPublication();
                sawPlaying =
                    publication && publication->clock.source.state == audio::PlaybackState::Playing;
            }
            return waitClock;
        }});
    if (host->hasAudio())
        CHECK(sawPlaying);
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE_FALSE(resumed);
    // Check the actual device publication before either a second command or Close.
    if (host->hasAudio())
        CHECK(ok(host->audioPublication()).clock.source.state == audio::PlaybackState::Stopped);
    CHECK(resumed.error().code() == "host.rpa.clock_invalid");
    CHECK(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(host->pausedCut() == frozen.cut);
    CHECK(host->context().clockSegment == frozen.context.clockSegment);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));

    // The unrecoverable wait failure refuses a later explicit Resume: the host does not fabricate a
    // second attempt or a completion on the held slot.
    auto repeated = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            return resumeClockAfter(frozen);
        }});
    REQUIRE_FALSE(repeated);
    CHECK(repeated.error().code() == "host.rpa.control_pending");
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    // The host is already in its failed/unrecovered state, so the cleanup outcome is not the
    // subject of this classification vector.
    static_cast<void>(host->close());
}

TEST_CASE("t14_r14_compiled_frozen_source_class_conflict_aborts_resume",
          "[player][realtime][safe-resume][d12][r14][compiled][conflict]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    std::atomic<std::size_t> resumeTraceSize{};
    auto settings = compiledOptions(fixture);
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (const auto* resume = std::get_if<detail::SessionResumeSettlement>(&command))
            resumeTraceSize = resume->reconciliation.trace.size();
    };
    auto wired = ports(pumps);
#if !defined(NDEBUG)
    wired.testAudioTrack.resize(1);
#endif
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    auto loaded = host->load(ok(compiledSource(fixture, "host.r14.conflict")));
    if (!loaded)
        UNSCOPED_INFO(loaded.error().code() << ": " << loaded.error().message());
    REQUIRE(loaded);
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

#if !defined(NDEBUG)
    REQUIRE(host->hasAudio());
#endif
    const auto frozen = pauseCompiledRun(*host, fixture);
    if (host->hasAudio())
        REQUIRE(ok(host->audioPublication()).clock.source.state == audio::PlaybackState::Paused);
    const auto eventsAfterPause = events.load();
    auto conflict = input();
    conflict.action = GameplayInputAction::Release;
    conflict.sourceClass = "gamepad";
    conflict.observationTick = {*frozen.cut};
    conflict.sequence = 2;
    // Capture records the raw paused transition. Resume settlement must normalize it against the
    // compiled configuration and reject this mismatch; it must not fall back to legacy content or
    // discard the non-empty trace.
    REQUIRE(host->capture(conflict));
    auto resumed = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            return resumeClockAfter(frozen);
        }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE_FALSE(resumed);
    // Check the actual device publication before either a second command or Close.
    if (host->hasAudio())
        CHECK(ok(host->audioPublication()).clock.source.state == audio::PlaybackState::Stopped);
    CHECK(resumeTraceSize.load() == 1);
    CHECK(resumed.error().code() == "host.rpa.resume_aborted");
    CHECK(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(host->pausedCut() == frozen.cut);
    CHECK(host->context().clockSegment == frozen.context.clockSegment);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));

    auto repeated = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            return resumeClockAfter(frozen);
        }});
    REQUIRE_FALSE(repeated);
    CHECK(repeated.error().code() == "host.rpa.control_pending");
    CHECK(host->state() == detail::HostState::suspended);
    CHECK(events.load() == eventsAfterPause);
    CHECK_FALSE(host->completedRun().has_value());
    static_cast<void>(host->close());
}

TEST_CASE("t14_r14_compiled_frozen_trace_normalizes_and_resumes",
          "[player][realtime][safe-resume][d12][r14][compiled][positive]") {
    CompiledRealtimeFixture fixture;
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::mutex resumeTraceMutex;
    std::optional<GameplayReconciliation> resumeTrace;
    auto settings = compiledOptions(fixture);
    settings.session.beforeDispatch = [&](std::uint64_t, const detail::SessionCommand& command) {
        if (const auto* resume = std::get_if<detail::SessionResumeSettlement>(&command)) {
            std::scoped_lock lock{resumeTraceMutex};
            resumeTrace = resume->reconciliation;
        }
    };
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(ok(compiledSource(fixture, "host.r14.positive"))));
    REQUIRE(player::HostSettlementTestAccess::owns(*host));

    const auto frozen = pauseCompiledRun(*host, fixture);
    auto release = input();
    release.action = GameplayInputAction::Release;
    release.observationTick = {*frozen.cut};
    release.sequence = 2;
    REQUIRE(host->capture(release));
    auto resumed = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> {
            return resumeClockAfter(frozen);
        }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(resumed);
    {
        std::scoped_lock lock{resumeTraceMutex};
        REQUIRE(resumeTrace.has_value());
        REQUIRE(resumeTrace->trace.size() == 1);
        const auto& normalizedPress = resumeTrace->trace[0];
        CHECK(normalizedPress.sequence == 0);
        CHECK(normalizedPress.occurrence.input.action == GameplayInputAction::Release);
        CHECK(normalizedPress.occurrence.input.sequence == 2);
        CHECK(normalizedPress.occurrence.input.observationTick.value == *frozen.cut);
        CHECK(normalizedPress.occurrence.input.domain == "domain.binding.one");
        CHECK(normalizedPress.occurrence.input.channel == "lane.one");
        CHECK(normalizedPress.occurrence.input.sourceClass == "keyboard");
        CHECK_FALSE(normalizedPress.occurrence.input.amount.has_value());
        CHECK(normalizedPress.occurrence.sourceLocalPosition == 0);
        CHECK(resumeTrace->cutTick.value == *frozen.cut);
        CHECK(resumeTrace->pauseEpoch != 0);
        CHECK(resumeTrace->finalTraceCut == 1);
    }
    CHECK_FALSE(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::running);
    CHECK(host->context().sessionScope == frozen.context.sessionScope);
    CHECK(host->context().runEpoch == frozen.context.runEpoch);
    CHECK(host->context().clockSegment == frozen.context.clockSegment + 1);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    REQUIRE(host->close());
}

TEST_CASE("t14_p0_compiled_pause_resume_keeps_run",
          "[player][realtime][safe-resume][r14][compiled][p0][positive]") {
    CompiledRealtimeFixture fixture;
    installZeroRequirementCompiledFixture(fixture);
    ResumeRenderer renderer;
    std::atomic<unsigned> pumps{};
    std::atomic<unsigned> events{};
    std::atomic<unsigned> finished{};
    auto settings = compiledOptions(fixture);
    auto wired = ports(pumps);
    wired.now = [] { return std::chrono::steady_clock::now(); };
    wired.onSettlement = [&](GameplayRunKey, GameplaySettlementEvent,
                             const GameplaySettlementDictionary&) { ++events; };
    wired.onRunFinished = [&](playback::detail::CompletedRun&&) { ++finished; };
    auto created = player::ExecutionHost::create(renderer, settings, std::move(wired));
    REQUIRE(created);
    auto host = std::move(*created);
    REQUIRE(host->load(ok(compiledSource(fixture, "host.r14.p0"))));
    REQUIRE(player::HostSettlementTestAccess::owns(*host));
    const auto initial = host->context();

    // No ordinary advance has run. A P=0 compiled v3 run still owns a valid zero-slot settlement
    // buffer, so Pause must reach advanceToFrontier instead of falling back to the legacy path.
    auto pauseClock = fixture.clock();
    pauseClock.segment = initial.clockSegment;
    pauseClock.sampleMonotonicUs = nowUs();
    pauseClock.validUntilMonotonicUs = pauseClock.sampleMonotonicUs + 1000000;
    pauseClock.source = ClockFramePosition{5000000, 1000000};
    pauseClock.presented = pauseClock.source;
    auto paused = host->pause(pauseClock);
    if (!paused) {
        UNSCOPED_INFO(paused.error().code() << ": " << paused.error().message());
        for (const auto& entry : paused.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(paused);
    CHECK(host->state() == detail::HostState::paused);
    CHECK(host->pausedCut().has_value());
    const auto pausedContext = host->context();
    CHECK(pausedContext.sessionScope == initial.sessionScope);
    CHECK(pausedContext.runEpoch == initial.runEpoch);
    CHECK(pausedContext.clockSegment == initial.clockSegment);
    CHECK(events.load() == 0);
    CHECK(finished.load() == 0);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));

    auto resumeClock = pauseClock;
    resumeClock.segment = pauseClock.segment + 1;
    resumeClock.publicationSequence = pauseClock.publicationSequence + 1;
    resumeClock.sampleMonotonicUs = nowUs();
    resumeClock.validUntilMonotonicUs = resumeClock.sampleMonotonicUs + 1000000;
    resumeClock.source = ClockFramePosition{6000000, 1000000};
    resumeClock.presented = resumeClock.source;
    auto resumed = host->resume(player::ExecutionHost::ClockSource{
        [&](const HostContext&) -> core::Result<ClockObservation> { return resumeClock; }});
    if (!resumed) {
        UNSCOPED_INFO(resumed.error().code() << ": " << resumed.error().message());
        for (const auto& entry : resumed.error().context())
            UNSCOPED_INFO(entry.key << "=" << entry.value);
    }
    REQUIRE(resumed);
    CHECK_FALSE(host->failedUnrecovered());
    CHECK(host->state() == detail::HostState::running);
    const auto resumedContext = host->context();
    CHECK(resumedContext.sessionScope == initial.sessionScope);
    CHECK(resumedContext.runEpoch == initial.runEpoch);
    CHECK(resumedContext.clockSegment == pausedContext.clockSegment + 1);
    CHECK(events.load() == 0);
    CHECK(finished.load() == 0);
    CHECK_FALSE(host->completedRun().has_value());
    CHECK(player::HostSettlementTestAccess::owns(*host));
    REQUIRE(host->close());
}
