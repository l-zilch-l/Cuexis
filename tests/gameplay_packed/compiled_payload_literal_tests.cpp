#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>

#include <catch2/catch_test_macros.hpp>
#include <initializer_list>

#include <string_view>

namespace gp = cuexis::gameplay_packed;
namespace wire = gp::detail;
namespace timing = cuexis::timing;

namespace {

void check(bool condition, std::string_view rule) {
    INFO(rule);
    REQUIRE(condition);
}
auto bytes(std::string_view hex) -> std::vector<std::byte> {
    std::vector<std::byte> output;
    unsigned value = 0;
    bool high = true;
    for (const char c : hex) {
        if (c == ' ') {
            continue;
        }
        const unsigned nibble = static_cast<unsigned>(c >= 'a' ? c - 'a' + 10 : c - '0');
        if (high) {
            value = nibble << 4U;
        } else {
            output.push_back(static_cast<std::byte>(value | nibble));
        }
        high = !high;
    }
    return output;
}
auto reason(const cuexis::core::Error& error) -> std::string_view {
    for (const auto& item : error.context()) {
        if (item.key == "reason") {
            return item.value;
        }
    }
    return {};
}
} // namespace

TEST_CASE("compiled payloads match independent literal byte oracles", "[compiled-artifact][pa01]") {
    gp::CompiledArtifactLimits limits;
    limits.maxPropertyWritesPerFrame = 100;
    const auto blankScene = bytes("000000000000000000");
    const auto blankAnimation = bytes("0000000000000000");
    const auto blankResource = bytes("000000000000000000000000");
    const auto timeZero = bytes("0000000000000000 00000000 00000000 01000000 "
                                "0000000000000000 0100000000000000 0000000000000000");
    check(wire::encodeScenePayload({}, limits).value() == blankScene, "empty SCN1 bytes");
    check(wire::decodeScenePayload(blankScene, limits).value().entities.empty(), "empty SCN1 read");
    check(wire::encodeAnimationPayload({}, limits).value() == blankAnimation, "empty ANI1 bytes");
    check(wire::decodeAnimationPayload(blankAnimation, limits).value().clips.empty(),
          "empty ANI1 read");
    check(wire::encodeResourcePayload({}, limits).value() == blankResource, "empty RES1 bytes");
    check(wire::decodeResourcePayload(blankResource, limits).value().bindings.empty(),
          "empty RES1 read");
    auto time = wire::decodeTimingPayload(timeZero, limits);
    check(time && time->offsetUs == 0 && time->tempos.empty() && time->stops.empty() &&
              time->anchors.size() == 1 && time->anchors[0].beat == timing::RationalBeat::zero() &&
              time->anchors[0].at.value == 0,
          "TIM1 typed zero anchor");
    check(wire::encodeTimingPayload(*time, limits).value() == timeZero, "TIM1 bytes");
    auto sceneHex = bytes("00 02000000 1000000009000000000000000000f03f "
                          "04000000030000000000000000000040 01000000 0000");
    const gp::SceneRows authoredScene{
        std::nullopt, {{16, 9, 1.0}, {4, 3, 2.0}}, {{false, std::nullopt}}};
    auto scene = wire::decodeScenePayload(sceneHex, limits);
    check(scene && scene->framings.size() == 2 && scene->framings[0].width == 16 &&
              scene->framings[1].height == 3 && scene->framings[1].verticalScale == 2.0 &&
              scene->entities.size() == 1 && !scene->entities[0].element,
          "SCN1 typed order and values");
    check(wire::encodeScenePayload(authoredScene, limits).value() == sceneHex,
          "SCN1 framing bytes");

    const auto behaviorHex =
        bytes("01000000 0100000062 02 00000000 00000000 01000000 08 01000000 "
              "0100000000000000 0400000000000000 00 01000000 00000000 00000000");
    const gp::BehaviorRows authoredBehavior{
        {{"b",
          2,
          {},
          {},
          {{gp::PresentationProperty::renderVisible,
            {{timing::RationalBeat::create(1, 4).value(), {false}}}}}}},
        {{0, 0}}};
    auto behavior = wire::decodeBehaviorPayload(behaviorHex, limits);
    check(behavior && behavior->definitions.size() == 1 && behavior->definitions[0].id == "b" &&
              behavior->definitions[0].stepTracks[0].steps[0].beat ==
                  timing::RationalBeat::create(1, 4).value() &&
              !std::get<bool>(behavior->definitions[0].stepTracks[0].steps[0].value.value) &&
              behavior->bindings.size() == 1 && behavior->bindings[0].owner == 0 &&
              behavior->bindings[0].definition == 0,
          "BHV1 decoded v2 Step and edge");
    check(behaviorHex.size() == 56 &&
              wire::encodeBehaviorPayload(authoredBehavior, limits).value() == behaviorHex,
          "BHV1 literal 56-byte golden");
    auto twoBehaviors = authoredBehavior;
    auto laterBehavior = authoredBehavior.definitions[0];
    laterBehavior.id = "c";
    twoBehaviors.definitions.push_back(std::move(laterBehavior));
    const auto twoBytes = wire::encodeBehaviorPayload(twoBehaviors, limits);
    check(twoBytes &&
              wire::decodeBehaviorPayload(*twoBytes, limits).value().definitions.size() == 2,
          "BHV1 sorted distinct small-string IDs across decoded rows");

    auto invalid = behaviorHex;
    invalid[9] = std::byte{1};
    auto old = wire::decodeBehaviorPayload(invalid, limits);
    check(!old && reason(old.error()) == "invalid_enum", "BHV1 old kind rejected");
    invalid = behaviorHex;
    invalid[27] = std::byte{2};
    auto fraction = wire::decodeBehaviorPayload(invalid, limits);
    check(!fraction && reason(fraction.error()) == "scalar_invalid", "unreduced beat rejected");
    invalid = sceneHex;
    invalid[20] = std::byte{0x80};
    for (std::size_t i = 13; i < 20; ++i) {
        invalid[i] = std::byte{0};
    }
    const auto minusZero = wire::decodeScenePayload(invalid, limits);
    check(!minusZero && reason(minusZero.error()) == "scalar_invalid", "negative zero rejected");
    invalid = behaviorHex;
    invalid.back() = std::byte{0};
    invalid[52] = std::byte{1};
    const auto dangling = wire::decodeBehaviorPayload(invalid, limits);
    check(!dangling && reason(dangling.error()) == "reference_dangling",
          "dangling behavior ordinal");
    const auto trailing = wire::decodeScenePayload(bytes("00000000000000000000"), limits);
    check(!trailing && reason(trailing.error()) == "length_invalid", "trailing bytes rejected");
    const auto truncated = wire::decodeTimingPayload(std::span{timeZero}.first(43), limits);
    check(!truncated && reason(truncated.error()) == "length_invalid", "truncated row rejected");
    // Literal JPR1 vectors, with a disabled score and a one-row executable program.
    const auto scoreOnly = bytes("010000006d 00000000 00000000 00000000 00 "
                                 "01000000 01000000 0000000000000000 00000000 "
                                 "00000000 00000000 00000000 0000000000000000 0000000000000000");
    auto emptyPrepared = scoreOnly;
    const auto emptyRequirements = bytes("00000000");
    emptyPrepared.insert(emptyPrepared.end(), emptyRequirements.begin(), emptyRequirements.end());
    const auto empty = wire::decodePreparedPayload(emptyPrepared, limits, {});
    check(empty && empty->requirements.empty() && empty->score.mode.id == "m",
          "JPR1 empty typed records");
    check(wire::encodeScorePayload(empty->score, limits).value() == scoreOnly,
          "score payload excludes the JPR1 requirements frame");
    check(wire::encodePreparedPayload(*empty, limits, {}).value() == emptyPrepared,
          "empty JPR1 bytes");
    const auto requirementFrame =
        bytes("01000000 "                                      // one requirement
              "0100000000000000 0100000000000000 00 "          // end beat 1, no body
              "01000000 00 0100000000000000 0100000000000000 " // Tap at beat 1
              "20a1070000000000 00000000 0200000000000000 " // deadline 500000, no grade selections,
                                                            // 2 nodes
              "01000000 0100000061 00000000 "               // one atom: a, start state 0
              "02000000 0001 02000000 0101 "                // accepting 0/1, both live
              "02000000 01000000 ffffffff");                // 0 -> 1, 1 has no edge
    auto preparedHex = scoreOnly;
    preparedHex.insert(preparedHex.end(), requirementFrame.begin(), requirementFrame.end());
    const wire::PreparedPayloadBounds oneRequirement{1, 1, 2, 2};
    auto decoded = wire::decodePreparedPayload(preparedHex, limits, oneRequirement);
    check(decoded && decoded->requirements.size() == 1 &&
              decoded->requirements[0].deadline == 500000 &&
              decoded->requirements[0].beats.phaseTargets.size() == 1 &&
              decoded->requirements[0].beats.phaseTargets[0].second == timing::RationalBeat::one(),
          "JPR1 keeps beat keys and the separately stored deadline");
    check(decoded->requirements[0].program.transitions ==
              std::vector<std::optional<std::size_t>>{1, std::nullopt},
          "JPR1 exact automaton transition and absent edge");
    check(wire::encodePreparedPayload(*decoded, limits, oneRequirement).value() == preparedHex,
          "JPR1 program re-encodes to the literal bytes");
    auto dead = preparedHex;
    dead[dead.size() - 14] = std::byte{0};
    const auto invalidLive = wire::decodePreparedPayload(dead, limits, oneRequirement);
    check(!invalidLive && reason(invalidLive.error()) == "program_invalid",
          "JPR1 false liveness rejected");
    auto outside = preparedHex;
    outside[outside.size() - 8] = std::byte{2};
    const auto invalidTransition = wire::decodePreparedPayload(outside, limits, oneRequirement);
    check(!invalidTransition && reason(invalidTransition.error()) == "program_invalid",
          "JPR1 out-of-range state rejected");
    const auto overState = wire::decodePreparedPayload(preparedHex, limits, {1, 1, 2, 1});
    check(!overState && reason(overState.error()) == "limit_exceeded", "JPR1 state allocation cap");
    const auto overExpansion = wire::decodePreparedPayload(preparedHex, limits, {1, 1, 1, 2});
    check(!overExpansion && reason(overExpansion.error()) == "limit_exceeded",
          "JPR1 expansion cap");
    const auto missingRequirement =
        wire::decodePreparedPayload(emptyPrepared, limits, oneRequirement);
    check(!missingRequirement && reason(missingRequirement.error()) == "length_invalid",
          "JPR1 cannot omit a GPR0 parallel record");

    limits.chart.maxBehaviors = 0;
    const auto overLimit = wire::decodeBehaviorPayload(behaviorHex, limits);
    check(!overLimit && reason(overLimit.error()) == "limit_exceeded",
          "zero caller row cap enforced");
}
