#include "playback_session_prepare_internal.hpp"
#include "presentation_fixture.hpp"

#include <cuexis/core/diagnostic.hpp>
#include <cuexis/playback/author_source_access.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

using cuexis::playback::PlaybackMode;
using cuexis::playback::PlaybackSession;
using cuexis::playback::PlaybackSource;
using cuexis::playback::RuntimeFrame;
using cuexis::playback::detail::AuthorSourceAccess;
using cuexis::playback::experimental::FrameFraming;
using cuexis::playback::prepare_detail::PrepareArtifact;

static_assert(std::is_same_v<decltype(PrepareArtifact::framings), std::vector<FrameFraming>>);

[[nodiscard]] auto gameplayPayload() -> std::string {
    return R"JSON({
  "version": 3,
  "authorProfile": "gameplay.author.beat-us.v1",
  "sourceDocumentId": "doc.chart",
  "common": {
    "chartEntryId": "chart.entry.one",
    "graphRevision": "3",
    "normalizationProfileToken": "gameplay.normalization.v1",
    "coordinatorPolicy": "coordinator.policy.greedy_v1",
    "executionProfile": "gameplay.execution.t4-k4.v1",
    "latePolicy": {
      "mode": "queue_next_tick",
      "finalizationWatermark": {"state": "measured", "value": "8"},
      "maxQueueHop": {"state": "measured", "value": "4"},
      "windowCloseThreshold": {"state": "measured", "value": "3"},
      "windowOpenThreshold": {"state": "measured", "value": "2"}
    },
    "gradeTables": [
      {"id": "main", "exact": {"startMs": -10, "endMs": 15},
       "intervals": [
         {"grade": "Good", "startMs": 10, "endMs": 50},
         {"grade": "Great", "startMs": -10, "endMs": 10},
         {"grade": "Good", "startMs": -50, "endMs": -10}
       ]}
    ],
    "noteTypes": [
      {"id": "tap", "gradeTables": [{"phase": "tap", "gradeTable": "main"}]}
    ],
    "scoreMode": {
      "id": "standard", "total": 100, "mj": 90, "mc": 10, "onExhausted": "reset",
      "comboRewards": [{"from": 1, "rewardAtFrom": 1, "slope": 1}],
      "rules": [
        {"phase": "tap", "outcome": "hit", "grade": "Good", "qualifies": true,
         "judgePoints": 1, "combo": "increment"},
        {"phase": "tap", "outcome": "miss", "grade": null, "qualifies": false,
         "judgePoints": 0, "combo": "keep"},
        {"phase": "body", "outcome": "miss", "grade": "Great", "qualifies": true,
         "judgePoints": 1, "combo": "keep"},
        {"phase": "tail", "outcome": "miss", "grade": "Good", "qualifies": true,
         "judgePoints": 1, "combo": "keep"}
      ]
    },
    "graceInputs": [], "declarations": [], "resources": [], "relations": [],
    "solverProfiles": [], "factBindings": [], "judgementDomains": [], "declaredFeatures": [],
    "declaredCapabilities": [], "namedGraceDurations": [], "patternDefinitions": [],
    "measureDefinitions": []
  },
  "requirements": [
    {
      "stableId": {"sourceDocumentId": "doc.chart", "declarationOrdinal": 0},
      "identity": {
        "chartEntryId": "chart.entry.one", "invocationId": "invocation.one",
        "moduleId": "__chart__", "exportId": "__object__",
        "emissionPath": [{"nodeId": "__direct__", "repeatIndex": "0"}],
        "requirementLocalId": "req.one"
      },
      "requiredActions": [], "domainBinding": "domain.one",
      "judgementDomainId": "domain.one",
      "phases": [{"kind": "tap", "declarationOrdinal": 1}],
      "requiresReleaseTailSemantics": false,
      "pattern": {
        "patternId": "pattern.one", "matchPolicy": "leftmost-first",
        "root": {"primitive": "atom", "operands": [], "atomRef": "atom.one"},
        "requiredRefs": {"features": [], "capabilities": []}
      },
      "patternArmRefs": [],
      "maxArmElements": {"state": "measured", "value": "16"},
      "maxDeadlineElements": {"state": "measured", "value": "16"},
      "measure": {
        "components": [{"phase": "tap", "categoryToken": "tap", "gradeTokens": []}],
        "requiredRefs": {"features": [], "capabilities": []}
      },
      "resourceClaims": [],
      "grace": {"policy": "default", "allowChartGrace": false},
      "timing": {
        "endBeat": {"numerator": 21, "denominator": 10},
        "phaseTargets": [{"phase": "tap", "beat": {"numerator": 2, "denominator": 1}}],
        "successWindows": [
          {"phase": {"kind": "tap", "declarationOrdinal": 1},
           "startMs": -50, "endMs": 50}
        ]
      },
      "atomBindings": [], "solverProfileRef": "solver.one",
      "localClosePolicyToken": "close.one", "factBindingRefs": [],
      "requiredRefs": {"features": [], "capabilities": []},
      "noteType": "tap",
      "gradeTables": [{"phase": "tap", "gradeTable": "main"}],
      "scoring": []
    }
  ],
  "rankAssignment": {"mode": "explicit", "rows": []}
})JSON";
}

[[nodiscard]] auto chartText(std::string_view framings) -> std::string {
    std::string text = R"JSON({
  "format": "cuexis.chart",
  "version": 5,
  "chartId": "019c0000-0000-7abc-8def-000000000003",
  "metadata": {},
  "timing": {"offsetMs": 0, "defaultBpm": 120, "tempoEvents": [], "stops": []},
  "parameters": [],
  "templates": [],
  "behaviors": [],
  "animationTemplateImports": [],
  "animationClips": [],
  "objects": [],
  "gameplay": )JSON";
    text += gameplayPayload();
    text += R"JSON(,
  "requiredExtensions": [{"id":"cuexis.gameplay.v3","version":3}],
  "extensions": {}
)JSON";
    if (!framings.empty()) {
        text += R"JSON(,
  "framings": )JSON";
        text += std::string{framings};
    }
    text += "\n}\n";
    return text;
}

[[nodiscard]] auto hasDiagnostic(const cuexis::core::Diagnostics& diagnostics,
                                 std::string_view code) -> bool {
    return std::any_of(diagnostics.items().begin(), diagnostics.items().end(),
                       [code](const auto& item) { return item.code() == code; });
}

} // namespace

TEST_CASE("rr_author_prepared_framing", "[playback][author][framing][candidate]") {
    SECTION("indented entry is loaded once and its frames enter the prepare artifact") {
        auto source = PlaybackSource::fromChartText(chartText(
            R"JSON([{"width":1920,"height":1080},{"width":1280,"height":960,"verticalScale":2},{"width":720,"height":1280}])JSON"));
        REQUIRE(source.has_value());

        auto loaded = AuthorSourceAccess::loadAndAttachFramings(*source);
        REQUIRE(loaded.has_value());
        REQUIRE(loaded->document.normalizedFramings.size() == 3);
        REQUIRE(loaded->framings.size() == 3);
        CHECK(loaded->framings[0].aspect.width == 16);
        CHECK(loaded->framings[0].aspect.height == 9);
        CHECK(loaded->framings[1].aspect.width == 4);
        CHECK(loaded->framings[1].aspect.height == 3);
        CHECK(loaded->framings[1].verticalScale == 2.0);
        CHECK(loaded->framings[2].aspect.width == 9);
        CHECK(loaded->framings[2].aspect.height == 16);

        // PlaybackSession::prepare passes PrepareArtifact::framings as this exact sink.
        std::vector<FrameFraming> preparedFramings;
        REQUIRE(AuthorSourceAccess::transferFramings(preparedFramings, *source).has_value());
        REQUIRE(preparedFramings.size() == 3);
        CHECK(preparedFramings[0].aspect.width == 16);
        CHECK(preparedFramings[1].aspect.width == 4);
        CHECK(preparedFramings[1].verticalScale == 2.0);
        CHECK(preparedFramings[2].aspect.height == 16);

        auto prepareSource = PlaybackSource::fromChartText(chartText(
            R"JSON([{"width":1920,"height":1080},{"width":1280,"height":960,"verticalScale":2},{"width":720,"height":1280}])JSON"));
        REQUIRE(prepareSource.has_value());
        REQUIRE(AuthorSourceAccess::loadAndAttachFramings(*prepareSource).has_value());

        PlaybackSession session;
        auto rejected = session.prepareLoad(std::move(*prepareSource), PlaybackMode::ChartClock);
        REQUIRE_FALSE(rejected.has_value());
        CHECK(rejected.error().code() == "playback.chart.load_failed");
        const auto rejectionDiagnostics = session.lastOperationDiagnostics();
        REQUIRE(rejectionDiagnostics.has_value());
        CHECK(hasDiagnostic(*rejectionDiagnostics, "chart.version.unsupported"));
        CHECK(session.state().value() == cuexis::playback::SessionState::Empty);
    }

    SECTION("different legal framing sources do not mix and a failed reload preserves A") {
        const auto framesA = R"JSON([{"width":1920,"height":1080}])JSON";
        const auto framesB = R"JSON([{"width":640,"height":480,"verticalScale":2}])JSON";
        auto sourceA = PlaybackSource::fromChartText(chartText(framesA));
        auto sourceB = PlaybackSource::fromChartText(chartText(framesB));
        REQUIRE(sourceA.has_value());
        REQUIRE(sourceB.has_value());

        auto loadedA = AuthorSourceAccess::loadAndAttachFramings(*sourceA);
        auto loadedB = AuthorSourceAccess::loadAndAttachFramings(*sourceB);
        REQUIRE(loadedA.has_value());
        REQUIRE(loadedB.has_value());
        REQUIRE(loadedA->framings.size() == 1);
        REQUIRE(loadedB->framings.size() == 1);
        CHECK(loadedA->framings[0].aspect.width == 16);
        CHECK(loadedA->framings[0].aspect.height == 9);
        CHECK(loadedB->framings[0].aspect.width == 4);
        CHECK(loadedB->framings[0].aspect.height == 3);
        CHECK(loadedB->framings[0].verticalScale == 2.0);
        CHECK_FALSE((loadedA->framings[0].aspect.width == loadedB->framings[0].aspect.width &&
                     loadedA->framings[0].aspect.height == loadedB->framings[0].aspect.height));

        std::vector<FrameFraming> preparedA;
        std::vector<FrameFraming> preparedB;
        REQUIRE(AuthorSourceAccess::transferFramings(preparedA, *sourceA).has_value());
        REQUIRE(AuthorSourceAccess::transferFramings(preparedB, *sourceB).has_value());
        REQUIRE(preparedA.size() == 1);
        REQUIRE(preparedB.size() == 1);
        CHECK(preparedA[0].aspect.width == 16);
        CHECK(preparedA[0].aspect.height == 9);
        CHECK(preparedB[0].aspect.width == 4);
        CHECK(preparedB[0].aspect.height == 3);
        CHECK(preparedB[0].verticalScale == 2.0);

        auto reloadSource = PlaybackSource::fromChartText(chartText(framesB));
        REQUIRE(reloadSource.has_value());
        REQUIRE(AuthorSourceAccess::loadAndAttachFramings(*reloadSource).has_value());

        const auto fixture = presentation_fixture::loadFixture();
        auto legacy =
            presentation_fixture::typedSource(presentation_fixture::ProviderKind::Memory, fixture);
        REQUIRE(legacy.has_value());
        PlaybackSession session;
        auto prepared = session.prepareLoad(std::move(*legacy), PlaybackMode::ChartClock);
        REQUIRE(prepared.has_value());
        REQUIRE(session.commit(std::move(*prepared)).has_value());
        const auto identityBefore = *session.semanticIdentity();
        const auto contentBefore = *session.contentInfo();
        const auto stateBefore = session.state().value();

        auto rejected = session.prepareReload(std::move(*reloadSource), RuntimeFrame{},
                                              cuexis::playback::ReloadPolicy::KeepChartTime);
        REQUIRE_FALSE(rejected.has_value());
        CHECK(rejected.error().code() == "playback.chart.reload_load_failed");
        CHECK(session.state().value() == stateBefore);
        CHECK(session.semanticIdentity()->sha256 == identityBefore.sha256);
        CHECK(session.contentInfo()->chartId == contentBefore.chartId);
        CHECK(session.contentInfo()->chartFormatVersion == contentBefore.chartFormatVersion);
    }

    SECTION("invalid candidate framing source is rejected before attachment") {
        auto source = PlaybackSource::fromChartText(
            chartText(R"JSON([{"width":1920,"height":1080},{"width":1280,"height":720}])JSON"));
        REQUIRE(source.has_value());
        auto loaded = AuthorSourceAccess::loadAndAttachFramings(*source);
        REQUIRE_FALSE(loaded.has_value());
        CHECK(loaded.error().code() == "playback.source.author_invalid");
        CHECK(loaded.error().context().front().value == "chart.framing.duplicate_aspect");
    }
}
