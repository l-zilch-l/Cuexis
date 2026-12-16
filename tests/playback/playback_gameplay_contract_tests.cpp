#include "playback_gameplay_fixture.hpp"
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>

using namespace playback_gameplay_fixture;

// Candidate admission, fold, snapshot, binding and codec cases.

TEST_CASE("Candidate Gameplay zero-input Miss and pure playback compatibility",
          "[candidate][gameplay][golden]") {
    TestContent f;
    playback::PlaybackSession live, pure;
    f.load(live);
    REQUIRE(pure.load(presentation(), playback::PlaybackMode::ChartClock));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(live, {20}, {20}, {20.0, 0.0, 0}));
    REQUIRE(pure.update({20.0, 0.0, 0}));
    auto q = cuexis::playback::experimental::queryGameplay(live);
    REQUIRE(q);
    auto score = q->score();
    REQUIRE(score);
    CHECK(score->score == -1);
    CHECK(score->hits == 0);
    CHECK(score->misses == 1);
    CHECK(*q->factCount() == 1);
    CHECK(*q->publishableFactCount() == 1);
    CHECK_FALSE(cuexis::playback::experimental::queryGameplay(pure));
    CHECK(*cuexis::playback::experimental::gameplayState(pure) ==
          playback::GameplayState::Inactive);
    auto l = live.extractFrame({640, 480}), p = pure.extractFrame({640, 480});
    REQUIRE(l);
    REQUIRE(p);
    REQUIRE(l->objects.size() == 1);
    CHECK(playback::computeFrameDigest({20, 0, 0}, *l)->value ==
          playback::computeFrameDigest({20, 0, 0}, *p)->value);
    auto a = cuexis::playback::experimental::archiveGameplay(live);
    REQUIRE(a);
    auto e = cuexis::playback::experimental::evaluateGameplayReplay(live, *a);
    REQUIRE(e);
    CHECK(e->evidenceValid);
    CHECK(*q->sameResult(e->result));
    REQUIRE(live.unload());
    CHECK(*q->factCount() == 1);
}
TEST_CASE("Candidate Gameplay admission stales Prepared and frame rejection is atomic",
          "[candidate][gameplay][transaction]") {
    TestContent f;
    playback::PlaybackSession s;
    f.load(s);
    auto pending = cuexis::playback::experimental::prepareGameplayReload(
        s, presentation(), f.content(), playback::ReloadPolicy::KeepChartTime);
    REQUIRE(pending);
    const auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    CHECK_FALSE(s.commit(std::move(*pending)));
    auto old = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(old);
    CHECK_FALSE(cuexis::playback::experimental::advanceGameplay(
        s, {20}, {20}, {std::numeric_limits<double>::quiet_NaN(), 0, 0}));
    auto now = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(now);
    CHECK(*old->sameResult(*now));
    CHECK_FALSE(cuexis::playback::experimental::gameplayAdvanceReceipt(s));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20.0, 0, 0}));
    auto q = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(q);
    auto score = q->score();
    REQUIRE(score);
    CHECK(score->score == 2);
    CHECK(score->combo == 1);
    CHECK(score->misses == 0);
    CHECK_FALSE(cuexis::playback::experimental::advanceGameplay(s, {21}, {21}, {19.0, 0, 0}));
    CHECK(*q->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
    CHECK(cuexis::playback::experimental::gameplayAdvanceReceipt(s)->requestedHorizon.value == 20);
}
TEST_CASE("Candidate Gameplay Fold failure keeps sealed Fact and full ReplayEvaluation",
          "[candidate][gameplay][fault]") {
    TestContent f;
    f.config.maximumScore = 1;
    playback::PlaybackSession s;
    f.load(s);
    const auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    CHECK_FALSE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 0, 0}));
    auto q = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(q);
    CHECK(*q->state() == playback::GameplayState::Faulted);
    CHECK(*q->factCount() == 1);
    CHECK(*q->publishableFactCount() == 0);
    CHECK(q->score()->score == 0);
    auto r = cuexis::playback::experimental::gameplayAdvanceReceipt(s);
    REQUIRE(r);
    CHECK(r->faultStage == playback::GameplayFaultStage::Fold);
    CHECK_FALSE(r->publicationFailureStage);
    CHECK_FALSE(r->runtimeUpdated);
    CHECK_FALSE(s.update({20, 0, 0}));
    CHECK_FALSE(cuexis::playback::experimental::snapshotGameplay(s));
    auto a = cuexis::playback::experimental::archiveGameplay(s);
    REQUIRE(a);
    auto e = cuexis::playback::experimental::evaluateGameplayReplay(s, *a);
    REQUIRE(e);
    CHECK(e->evidenceValid);
    CHECK(*q->sameResult(e->result));
    REQUIRE(cuexis::playback::experimental::controlGameplay(s, playback::GameplayControl::Reset));
    CHECK(*cuexis::playback::experimental::queryGameplay(s)->factCount() == 0);
}
TEST_CASE("Candidate Gameplay Snapshot exact Seek and pause share actual kernel",
          "[candidate][gameplay][recovery]") {
    TestContent f;
    playback::PlaybackSession s;
    f.load(s);
    const auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    auto snap = cuexis::playback::experimental::snapshotGameplay(s);
    REQUIRE(snap);
    REQUIRE(cuexis::playback::experimental::controlGameplay(s, playback::GameplayControl::Pause));
    CHECK_FALSE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    CHECK_FALSE(s.update({1, 1, 0}));
    REQUIRE(cuexis::playback::experimental::controlGameplay(s, playback::GameplayControl::Resume));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 0, 0}));
    auto result = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(result);
    auto archive = cuexis::playback::experimental::archiveGameplay(s);
    REQUIRE(archive);
    REQUIRE(cuexis::playback::experimental::restoreGameplay(s, *snap, {20}, {20, 0, 0}));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 0, 0}));
    CHECK(*result->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
    REQUIRE(cuexis::playback::experimental::seekGameplay(s, *archive, {5}, {5}, {5, 0, 1}));
    CHECK(*cuexis::playback::experimental::queryGameplay(s)->factCount() == 0);
    REQUIRE(cuexis::playback::experimental::seekGameplay(s, *archive, {20}, {20}, {20, 0, 1}));
    CHECK(*result->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
}

TEST_CASE("Candidate FactBinding intervals rebuild actual resolver state",
          "[candidate][gameplay][presentation]") {
    TestContent f;
    const auto& e = f.request.assembly.sources[0].document.requirements[0].identity;
    playback::GameplayRequirementRef ref{e.chartEntryId, e.invocationId,       e.moduleId,
                                         e.exportId,     e.requirementLocalId, {}};
    for (const auto& step : e.emissionPath)
        ref.emissionPath.push_back({step.nodeId, step.repeatIndex});
    f.config.bindings = {{"binding.one",
                          ref,
                          playback::GameplayPhase::Tap,
                          playback::GameplayOutcome::Hit,
                          playback::GameplayTimingClass::Any,
                          "019b0000-0000-7abc-8def-000000000002",
                          false,
                          {0},
                          playback::GameplayPresentationTick{10}},
                         {"binding.one",
                          ref,
                          playback::GameplayPhase::Tap,
                          playback::GameplayOutcome::Hit,
                          playback::GameplayTimingClass::Any,
                          "019b0000-0000-7abc-8def-000000000002",
                          false,
                          {20},
                          playback::GameplayPresentationTick{30}}};
    playback::PlaybackSession s;
    f.load(s);
    auto pending = cuexis::playback::experimental::snapshotGameplay(s);
    REQUIRE(pending);
    const auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    const auto visible = [&] {
        auto frame = s.extractFrame({640, 480});
        REQUIRE(frame);
        REQUIRE(frame->objects.size() == 1);
        return frame->objects[0].visible;
    };
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {8}, {8}, {8, 0, 0}));
    CHECK_FALSE(visible());
    auto replay = cuexis::playback::experimental::archiveGameplay(s);
    REQUIRE(replay);
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {10}, {10, 2, 0}));
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {21}, {20}, {20, 10, 0}));
    CHECK_FALSE(visible());
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {32}, {30}, {30, 10, 0}));
    CHECK(visible());
    auto before = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(before);
    CHECK_FALSE(cuexis::playback::experimental::advanceGameplay(s, {33}, {5}, {31, 1, 0}));
    CHECK(*before->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
    REQUIRE(cuexis::playback::experimental::seekGameplay(s, *replay, {8}, {8}, {8, 0, 1}));
    CHECK_FALSE(visible());
    REQUIRE(cuexis::playback::experimental::controlGameplay(s, playback::GameplayControl::Reset));
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::restoreGameplay(s, *pending, {8}, {8, 0, 1}));
    CHECK(visible());
}

TEST_CASE("Candidate facade matches independent source scan and finite Fold golden",
          "[candidate][gameplay][oracle]") {
    TestContent f;
    const auto c = f.content();
    const auto* immutable = playback::detail::GameplayAccess::content(c);
    for (bool hit : {false, true}) {
        playback::PlaybackSession s;
        auto p = cuexis::playback::experimental::prepareGameplayLoad(
            s, presentation(), playback::PlaybackMode::ChartClock, c);
        REQUIRE(p);
        REQUIRE(s.commit(std::move(*p)));
        std::vector<AdmittedObservation> observations;
        if (hit) {
            auto event = input();
            REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
            observations.push_back({{ObservationTick{Tick{5}},
                                     "domain.binding.one",
                                     "keyboard",
                                     "lane.one",
                                     InputAction::press,
                                     {}},
                                    Tick{5},
                                    false,
                                    {},
                                    {}});
        }
        // Source scan does not call production advance, timers, Fold, replay or recovery.
        auto oracle = scanReference(immutable->capsule.gameplay, immutable->configuration,
                                    observations, Tick{20});
        REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {8}, {8}, {8, 0, 0}));
        REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 12, 0}));
        auto result = cuexis::playback::experimental::queryGameplay(s);
        REQUIRE(result);
        const auto& actual = playback::detail::GameplayAccess::result(*result)->kernel;
        CHECK(actual.facts == oracle.facts);
        CHECK(actual.phases == oracle.phases);
        CHECK(actual.resources == oracle.resources);
        CHECK(actual.contacts == oracle.contacts);
        CHECK(actual.ownership == oracle.ownership);
        CHECK(actual.observers == oracle.observers);
        CHECK(actual.receipts == oracle.receipts);
        CHECK(actual.processedFrontier == oracle.processedFrontier);
        REQUIRE(actual.fold);
        const auto& fold = *actual.fold;
        CHECK(fold.score == (hit ? 2 : -1));
        CHECK(fold.combo == (hit ? 1 : 0));
        CHECK(fold.maxCombo == (hit ? 1 : 0));
        CHECK(fold.hits == (hit ? 1 : 0));
        CHECK(fold.misses == (hit ? 0 : 1));
        CHECK(fold.factCursor == 1);
        CHECK(fold.produced.empty());
        CHECK(fold.hookConsumerCursor == 0);
        CHECK(fold.bonus == 0);
        CHECK(fold.monoidValue == 0);
        CHECK(fold.ledgerDerivedCount == 1);
        CHECK(fold.strayCount == 0);
        CHECK(fold.consumeEmptyCount == 0);
        const std::vector<StatisticsCount> expected{
            {PhaseKind::tap, Outcome::hit, {}, hit ? 1U : 0U},
            {PhaseKind::tap, Outcome::miss, {}, hit ? 0U : 1U}};
        CHECK(fold.counts == expected);
        auto archive = cuexis::playback::experimental::archiveGameplay(s);
        REQUIRE(archive);
        auto replay = cuexis::playback::experimental::evaluateGameplayReplay(s, *archive);
        REQUIRE(replay);
        CHECK(replay->evidenceValid);
        CHECK(*result->sameResult(replay->result));
    }
}

TEST_CASE("Candidate typed Packed entry enters actual combined prepare without fallback JSON",
          "[candidate][gameplay][entry]") {
    TestContent f;
    auto provider = content::MemoryContentProvider::create({});
    REQUIRE(provider);
    auto source = cuexis::playback::experimental::fromGameplayPacked(
        "typed-gameplay", "compiled/main.packed", f.packed(), f.config, {}, *provider);
    INFO((source ? "" : std::string{source.error().code()}));
    REQUIRE(source);
    playback::PlaybackSession s;
    auto p = s.prepareLoad(std::move(*source), playback::PlaybackMode::ChartClock);
    REQUIRE(p);
    CHECK_FALSE(cuexis::playback::experimental::queryGameplay(s));
    REQUIRE(s.commit(std::move(*p)));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 0, 0}));
    CHECK(cuexis::playback::experimental::queryGameplay(s)->score()->misses == 1);
    CHECK(s.contentInfo()->chartFormatVersion == 5);
    auto broken = f.packed();
    broken.pop_back();
    CHECK_FALSE(cuexis::playback::experimental::fromGameplayPacked(
        "typed-gameplay", "compiled/main.packed", std::move(broken), f.config, {}, *provider));
    CHECK(cuexis::playback::experimental::queryGameplay(s)->score()->misses == 1);
    CHECK_FALSE(cuexis::playback::experimental::fromGameplayPacked(
        "typed-gameplay", "../escape.packed", f.packed(), f.config, {}, *provider));
}

TEST_CASE("Candidate public W2 codecs and certified checkpoint retain owning full results",
          "[candidate][gameplay][codec]") {
    TestContent f;
    const auto content = f.content();
    playback::PlaybackSession s;
    f.load(s);
    auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {20}, {20}, {20, 0, 0}));
    auto q = cuexis::playback::experimental::queryGameplay(s);
    REQUIRE(q);
    auto snapshot = cuexis::playback::experimental::snapshotGameplay(s);
    REQUIRE(snapshot);
    auto replay = cuexis::playback::experimental::archiveGameplay(s);
    REQUIRE(replay);
    auto snapshotBytes = snapshot->toBytes();
    REQUIRE(snapshotBytes);
    auto replayBytes = replay->toBytes();
    REQUIRE(replayBytes);
    const playback::GameplayCodecBudget budget{1024 * 1024, 100, 100000, true};
    auto decoded = playback::GameplaySnapshot::fromBytes(*snapshotBytes, content, budget);
    REQUIRE(decoded);
    auto archive = playback::GameplayReplay::fromBytes(*replayBytes, content, budget);
    REQUIRE(archive);
    CHECK(*q->sameResult(
        cuexis::playback::experimental::evaluateGameplayReplay(s, *archive)->result));
    auto checkpoint = cuexis::playback::experimental::checkpointGameplay(s, *archive, {20});
    REQUIRE(checkpoint);
    REQUIRE(checkpoint->valid());
    const auto* internal = playback::detail::GameplayAccess::replay(*archive);
    const auto cut = judgement::replayCutAt(internal->archive, Tick{20});
    REQUIRE(
        cuexis::playback::experimental::seekGameplay(s, *archive, {20}, {cut.completeRecords, {}},
                                                     std::span{&*checkpoint, 1}, {20}, {20, 0, 1}));
    CHECK(*q->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
    REQUIRE(cuexis::playback::experimental::restoreGameplay(s, *decoded, {20}, {20, 0, 1}));
    CHECK(*q->sameResult(*cuexis::playback::experimental::queryGameplay(s)));
    auto altered = *snapshotBytes;
    altered[0] ^= std::byte{1};
    CHECK_FALSE(playback::GameplaySnapshot::fromBytes(altered, content, budget));
    CHECK_FALSE(playback::GameplayReplay::fromBytes(*replayBytes, content, {1, 1, 1, true}));
    CHECK_FALSE(playback::GameplayReplay::fromBytes(*replayBytes, content,
                                                    {1024 * 1024, 100, 100000, false}));
    REQUIRE(s.unload());
    auto moved = std::move(*archive);
    CHECK_FALSE(archive->valid());
    CHECK(moved.valid());
    CHECK(moved.toBytes());
    CHECK_FALSE(playback::GameplaySnapshot{}.toBytes());
    CHECK_FALSE(playback::GameplayResult{}.score());
    CHECK(*q->factCount() == 1);
}

TEST_CASE("Candidate reconstruction preserves Host frame lifetime and failed Runtime frame",
          "[candidate][gameplay][transaction][resolver]") {
    TestContent f;
    const auto& e = f.request.assembly.sources[0].document.requirements[0].identity;
    playback::GameplayRequirementRef ref{e.chartEntryId, e.invocationId,       e.moduleId,
                                         e.exportId,     e.requirementLocalId, {}};
    for (const auto& step : e.emissionPath)
        ref.emissionPath.push_back({step.nodeId, step.repeatIndex});
    f.config.bindings = {{"binding.one",
                          ref,
                          playback::GameplayPhase::Tap,
                          playback::GameplayOutcome::Hit,
                          playback::GameplayTimingClass::Any,
                          "019b0000-0000-7abc-8def-000000000002",
                          false,
                          {0},
                          {}}};
    playback::PlaybackSession s;
    f.load(s);
    REQUIRE(s.update({0, 0, 0}));
    const playback::HostOverrideWrite write{"019b0000-0000-7abc-8def-000000000002",
                                            playback::HostPropertyId::RenderVisible, true};
    auto token = s.acquireHostOverride(
        "host", INT64_MIN, playback::hostPropertyBit(playback::HostPropertyId::RenderVisible),
        {.kind = playback::HostOverrideLifetimeKind::RemainingFrames, .remainingFrames = 2},
        std::span{&write, 1});
    REQUIRE(token);
    auto event = input();
    REQUIRE(cuexis::playback::experimental::submitGameplay(s, std::span{&event, 1}));
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {8}, {8}, {8, 0, 0}));
    auto snap = cuexis::playback::experimental::snapshotGameplay(s);
    REQUIRE(snap);
    auto archive = cuexis::playback::experimental::archiveGameplay(s);
    REQUIRE(archive);
    const auto visible = [&] {
        auto frame = s.extractFrame({640, 480});
        REQUIRE(frame);
        return frame->objects[0].visible;
    };
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::restoreGameplay(s, *snap, {8}, {8, 0, 0}));
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::seekGameplay(s, *archive, {8}, {8}, {8, 0, 1}));
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {9}, {9}, {9, 1, 1}));
    CHECK(visible());
    REQUIRE(cuexis::playback::experimental::advanceGameplay(s, {10}, {10}, {10, 1, 1}));
    CHECK_FALSE(visible());
    auto before = s.extractFrame({640, 480});
    REQUIRE(before);
    CHECK_FALSE(cuexis::playback::experimental::advanceGameplay(
        s, {20}, {20}, {std::numeric_limits<double>::max(), 0, 1}));
    auto after = s.extractFrame({640, 480});
    REQUIRE(after);
    CHECK(playback::computeFrameDigest({10, 1, 1}, *before)->value ==
          playback::computeFrameDigest({10, 1, 1}, *after)->value);
    auto receipt = cuexis::playback::experimental::gameplayAdvanceReceipt(s);
    REQUIRE(receipt);
    CHECK(receipt->requestedHorizon.value == 20);
    CHECK(receipt->admitted);
    CHECK_FALSE(receipt->runtimeUpdated);
    REQUIRE(receipt->error);
    CHECK_FALSE(receipt->faultStage);
    CHECK(receipt->publicationFailureStage == playback::GameplayPublicationFailureStage::Runtime);
    CHECK(*cuexis::playback::experimental::queryGameplay(s)->state() ==
          playback::GameplayState::Running);
}

TEST_CASE("Compiled GameplayOnly binds the verified RES1 identity without a presentation manifest",
          "[candidate][gameplay][compiled-resource-identity]") {
    using namespace playback;
    const auto fixture =
        std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests/playback/fixtures/settlement_buffer";
    const auto read = [&](const std::string& name) {
        std::ifstream file{fixture / name, std::ios::binary};
        REQUIRE(file);
        const std::string bytes{std::istreambuf_iterator<char>{file}, {}};
        const auto view = std::as_bytes(std::span{bytes});
        return std::vector<std::byte>{view.begin(), view.end()};
    };
    const auto bytes = read("source.capsule");
    GameplayConfiguration configuration{};
    configuration.testOnly = true;
    configuration.engine[4] = "gameplay.execution.beat-us.v1";
    configuration.session[2] = "gameplay.normalization.beat-us.v1";
    std::vector<PlaybackAssetDescriptor> descriptors;
    std::vector<content::MemoryContentEntry> entries;
    for (const std::string id :
         {"material.note", "material.step", "material.unused", "mesh.note"}) {
        const auto type = id == "mesh.note" ? PlaybackAssetType::Mesh : PlaybackAssetType::Material;
        descriptors.push_back({id, type, "test.root", id, {}});
        entries.push_back({"test.root", id, read(id)});
    }
    const auto capabilities = PlaybackCapabilitySet{
        1,
        {"cuexis.chart.v5", "cuexis.behavior.event.v2", "cuexis.animation.clip.v2",
         "cuexis.animation.layers.v1", "cuexis.material.snapshot.v1"}};
    const auto source = [&] {
        // Keep the test's provider reusable: Catch re-enters the test case for every SECTION.
        auto localEntries = entries;
        auto localDescriptors = descriptors;
        auto provider = content::MemoryContentProvider::create(std::move(localEntries));
        REQUIRE(provider);
        return playback::experimental::fromGameplayPacked(
            "identity-test", "compiled/main.packed", bytes, configuration,
            std::move(localDescriptors), *provider, GameplayPrepareIntent::GameplayOnly);
    };
    const auto contextValue = [](const core::Error& error,
                                 std::string_view key) -> std::string_view {
        for (const auto& context : error.context()) {
            if (context.key == key) {
                return context.value;
            }
        }
        return {};
    };
    SECTION("same-size substitution of a non-rendered material is rejected") {
        entries[2].bytes.front() ^= std::byte{1};
        auto result = source();
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "playback.source.compiled_asset_bytes_mismatch");
    }
    SECTION("wrong descriptor type is rejected even for a non-rendered material") {
        descriptors[2].type = PlaybackAssetType::Mesh;
        auto result = source();
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "playback.source.compiled_asset_descriptor_mismatch");
    }
    SECTION("public prepare and commit publish the verified capsule digest") {
        auto input = source();
        REQUIRE(input);
        auto contentValue = GameplayContent::fromPacked(bytes, configuration);
        REQUIRE(contentValue);
        PlaybackSession session{capabilities};
        auto prepared = playback::experimental::prepareGameplayLoad(
            session, std::move(*input), PlaybackMode::ChartClock, *contentValue);
        REQUIRE(prepared);
        const auto identity = prepared->semanticIdentity();
        REQUIRE(identity);
        // The rev5 header stores the verified compiled digest at bytes [32, 64).
        REQUIRE(bytes.size() >= 64);
        CHECK(std::ranges::equal(std::as_bytes(std::span{identity->sha256}),
                                 std::span{bytes}.subspan(32, 32)));
        REQUIRE(session.commit(std::move(*prepared)));
        auto active = session.semanticIdentity();
        REQUIRE(active);
        CHECK(*active == *identity);
        const std::array legacyInput{playback_gameplay_fixture::input()};
        auto legacySubmit = playback::experimental::submitGameplay(session, legacyInput);
        REQUIRE_FALSE(legacySubmit);
        CHECK(legacySubmit.error().code() == "playback.gameplay.invalid");
        auto buffer = playback::experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE(buffer);
        CHECK_FALSE(buffer->dictionary().phases.empty());
    }
    SECTION("public settlement validator rejects a wrong run") {
        auto input = source();
        REQUIRE(input);
        auto contentValue = GameplayContent::fromPacked(bytes, configuration);
        REQUIRE(contentValue);
        PlaybackSession session{capabilities};
        auto prepared = playback::experimental::prepareGameplayLoad(
            session, std::move(*input), PlaybackMode::ChartClock, *contentValue);
        REQUIRE(prepared);
        REQUIRE(session.commit(std::move(*prepared)));
        auto buffer = playback::experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE(buffer);
        const auto rejected = playback::experimental::advanceGameplay(
            session, GameplayTick{10000000}, GameplayRunKey{2, 99}, *buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "session.mutation_rejected");
        CHECK(contextValue(rejected.error(), "reason") == "run_mismatch");
        CHECK(contextValue(rejected.error(), "fieldPath") == "/run");
        CHECK_FALSE(buffer->at(0));
    }
    SECTION("public settlement validator rejects an old buffer after unload") {
        auto input = source();
        REQUIRE(input);
        auto contentValue = GameplayContent::fromPacked(bytes, configuration);
        REQUIRE(contentValue);
        PlaybackSession session{capabilities};
        auto prepared = playback::experimental::prepareGameplayLoad(
            session, std::move(*input), PlaybackMode::ChartClock, *contentValue);
        REQUIRE(prepared);
        REQUIRE(session.commit(std::move(*prepared)));
        auto buffer = playback::experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE(buffer);
        CHECK_FALSE(buffer->dictionary().phases.empty());
        REQUIRE(session.unload());
        const auto rejected = playback::experimental::advanceGameplay(
            session, GameplayTick{10000000}, GameplayRunKey{2, 1}, *buffer);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "session.mutation_rejected");
        CHECK(contextValue(rejected.error(), "reason") == "not_prepared");
        CHECK(contextValue(rejected.error(), "fieldPath") == "/session/state");
        CHECK_FALSE(buffer->at(0));
        CHECK_FALSE(buffer->dictionary().phases.empty());
    }
    SECTION("public settlement validator rejects an unprepared session") {
        PlaybackSession session{capabilities};
        const auto buffer = playback::experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE_FALSE(buffer);
        CHECK(buffer.error().code() == "session.mutation_rejected");
        CHECK(contextValue(buffer.error(), "reason") == "not_prepared");
        CHECK(contextValue(buffer.error(), "fieldPath") == "/session/state");
    }
}
