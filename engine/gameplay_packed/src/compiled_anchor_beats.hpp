#pragma once

//  Shared TIM1 anchor collection for the compiled artifact Writer and both Readers.
//
//  The anchor key union is defined by the prepared-artifact contract (shared timing section):
//  zero/tempo/Stop keys are added by the timing compile itself; this header adds the declared
//  presentation keys. Both sides call the same function so a saved TIM1 can be verified against
//  decoded declaration rows without re-deriving them from TIM1.
//
//  ANI1 keys use the contract formula B(k,l) = start + scale*(k*duration + l): only the first
//  round (k=0) is collected, plus the finite total end B(iterations,0) when iterations is finite.
//  A finite instance carries `iterations` in 1..65535; zero means infinite.

#include <cuexis/core/result.hpp>
#include <cuexis/gameplay_packed/compiled_rows.hpp>
#include <cuexis/timing/rational_beat.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace cuexis::gameplay_packed::compiled_detail {
namespace anchor_detail {

inline auto anchorError(std::string_view reason, std::string fieldPath) -> core::Error {
    return core::Error{"judgement.execution.relation_invalid",
                       "cannot derive the declared TIM1 anchor key"}
        .withContext("category", "invalid_relation")
        .withContext("reason", std::string{reason})
        .withContext("fieldPath", std::move(fieldPath));
}

inline auto scaledBeat(const timing::RationalBeat& start, const timing::RationalBeat& scale,
                       const timing::RationalBeat& local, std::string fieldPath)
    -> core::Result<timing::RationalBeat> {
    auto scaled = timing::multiplyRationalBeats(scale, local);
    if (!scaled)
        return core::unexpected(anchorError("time_range", std::move(fieldPath)));
    auto result = timing::addRationalBeats(start, *scaled);
    if (!result)
        return core::unexpected(anchorError("time_range", std::move(fieldPath)));
    return result;
}

} // namespace anchor_detail

//  Append the declared presentation anchor keys from SCN1/BHV1/ANI1 to `out`. Duplicates are
//  allowed; the caller feeds the value to the timing compile, which normalizes the key union.
inline auto appendPresentationAnchorBeats(const PresentationRows& presentation,
                                          std::vector<timing::RationalBeat>& out)
    -> core::Result<void> {
    // SCN1: every declared note beat.
    for (const auto& entity : presentation.scene.entities) {
        if (entity.noteBeat)
            out.push_back(*entity.noteBeat);
    }
    // BHV1: every key/step beat and every event start/end, including unbound definitions.
    for (const auto& definition : presentation.behavior.definitions) {
        for (const auto& track : definition.keyTracks)
            for (const auto& key : track.keys)
                out.push_back(key.beat);
        for (const auto& track : definition.eventTracks) {
            for (const auto& event : track.events) {
                out.push_back(event.start);
                out.push_back(event.end);
            }
        }
        for (const auto& track : definition.stepTracks)
            for (const auto& step : track.steps)
                out.push_back(step.beat);
    }
    // ANI1: instance start, first-round segment start/end, first-round step beats, first-round
    // end, and the finite total end. Clip-local beats not bound to an instance stay local.
    const auto& animation = presentation.animation;
    for (std::size_t o = 0; o < animation.objects.size(); ++o) {
        const auto& object = animation.objects[o];
        for (std::size_t l = 0; l < object.layers.size(); ++l) {
            const auto& layer = object.layers[l];
            for (std::size_t g = 0; g < layer.groups.size(); ++g) {
                const auto& group = layer.groups[g];
                for (std::size_t i = 0; i < group.instances.size(); ++i) {
                    const auto& instance = group.instances[i];
                    const auto base = "/ANI1/objects/" + std::to_string(o) + "/layers/" +
                                      std::to_string(l) + "/groups/" + std::to_string(g) +
                                      "/instances/" + std::to_string(i);
                    if (instance.clip >= animation.clips.size()) {
                        return core::unexpected(
                            anchor_detail::anchorError("dangling_reference", base + "/clip"));
                    }
                    const auto& clip = animation.clips[instance.clip];
                    out.push_back(instance.start);
                    for (std::size_t t = 0; t < clip.tracks.size(); ++t) {
                        const auto& track = clip.tracks[t];
                        for (std::size_t s = 0; s < track.segments.size(); ++s) {
                            const auto segmentPath = base + "/tracks/" + std::to_string(t) +
                                                     "/segments/" + std::to_string(s);
                            const auto& segment = track.segments[s];
                            auto start =
                                anchor_detail::scaledBeat(instance.start, instance.scale,
                                                          segment.start, segmentPath + "/start");
                            if (!start)
                                return core::unexpected(start.error());
                            auto end = anchor_detail::scaledBeat(instance.start, instance.scale,
                                                                 segment.end, segmentPath + "/end");
                            if (!end)
                                return core::unexpected(end.error());
                            out.push_back(*start);
                            out.push_back(*end);
                        }
                    }
                    for (std::size_t t = 0; t < clip.stepTracks.size(); ++t) {
                        const auto& track = clip.stepTracks[t];
                        for (std::size_t s = 0; s < track.steps.size(); ++s) {
                            const auto stepPath = base + "/stepTracks/" + std::to_string(t) +
                                                  "/steps/" + std::to_string(s) + "/beat";
                            auto beat = anchor_detail::scaledBeat(instance.start, instance.scale,
                                                                  track.steps[s].beat, stepPath);
                            if (!beat)
                                return core::unexpected(beat.error());
                            out.push_back(*beat);
                        }
                    }
                    auto firstRoundEnd = anchor_detail::scaledBeat(
                        instance.start, instance.scale, clip.duration, base + "/duration");
                    if (!firstRoundEnd)
                        return core::unexpected(firstRoundEnd.error());
                    out.push_back(*firstRoundEnd);
                    if (instance.iterations != 0) {
                        auto count = timing::RationalBeat::create(
                            static_cast<std::int64_t>(instance.iterations), 1);
                        if (!count)
                            return core::unexpected(
                                anchor_detail::anchorError("time_range", base + "/iterations"));
                        auto totalDuration = timing::multiplyRationalBeats(clip.duration, *count);
                        if (!totalDuration)
                            return core::unexpected(
                                anchor_detail::anchorError("time_range", base + "/iterations"));
                        auto finiteEnd = anchor_detail::scaledBeat(
                            instance.start, instance.scale, *totalDuration, base + "/iterations");
                        if (!finiteEnd)
                            return core::unexpected(finiteEnd.error());
                        out.push_back(*finiteEnd);
                    }
                }
            }
        }
    }
    return {};
}

} // namespace cuexis::gameplay_packed::compiled_detail
