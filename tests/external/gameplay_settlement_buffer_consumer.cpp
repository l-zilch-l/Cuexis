#include <cuexis/playback/content_provider.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/gameplay_candidate.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifndef CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE
#error The settlement buffer facade requires the candidate SDK flavor.
#endif

namespace {
using namespace cuexis::playback;

template <typename T> auto take(cuexis::core::Result<T> result) -> T {
    if (!result) {
        throw std::runtime_error{std::string{result.error().code()} + ": " +
                                 std::string{result.error().message()}};
    }
    return std::move(*result);
}

void take(cuexis::core::Result<void> result) {
    if (!result) {
        throw std::runtime_error{std::string{result.error().code()} + ": " +
                                 std::string{result.error().message()}};
    }
}

void expect(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error{message};
    }
}

} // namespace

int main(int argc, char** argv) try {
    if (argc != 2) {
        throw std::runtime_error{"Expected the compiled settlement Capsule fixture path"};
    }
    std::ifstream file{argv[1], std::ios::binary | std::ios::ate};
    const auto size = file.tellg();
    if (!file || size < 0 || size > 16 * 1024 * 1024) {
        throw std::runtime_error{"Invalid bounded candidate fixture"};
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) {
        throw std::runtime_error{"Candidate fixture read failed"};
    }

    GameplayConfiguration configuration{};
    configuration.testOnly = true;
    configuration.engine[4] = "gameplay.execution.beat-us.v1";
    configuration.session[2] = "gameplay.normalization.beat-us.v1";
    const auto content = take(GameplayContent::fromPacked(bytes, configuration));
    const auto root = std::filesystem::path{argv[1]}.parent_path();
    auto provider = take(FilesystemContentProvider::create({{"test.root", root}}));
    std::vector<PlaybackAssetDescriptor> assets;
    for (const std::string id :
         {"material.note", "material.step", "material.unused", "mesh.note"}) {
        assets.push_back({id,
                          id == "mesh.note" ? PlaybackAssetType::Mesh : PlaybackAssetType::Material,
                          "test.root",
                          id,
                          {}});
    }
    auto source = take(experimental::fromGameplayPacked(
        "installed-settlement-v3", "compiled/main.packed", bytes, configuration, std::move(assets),
        provider, GameplayPrepareIntent::GameplayOnly));
    PlaybackSession session{PlaybackCapabilitySet{
        1,
        {"cuexis.chart.v5", "cuexis.behavior.event.v2", "cuexis.animation.clip.v2",
         "cuexis.animation.layers.v1", "cuexis.material.snapshot.v1"}}};
    auto preparedResult = experimental::prepareGameplayLoad(session, std::move(source),
                                                            PlaybackMode::ChartClock, content);
    if (!preparedResult) {
        const auto diagnostics = take(session.lastOperationDiagnostics());
        for (const auto& diagnostic : diagnostics.items()) {
            std::cerr << diagnostic.code() << ": " << diagnostic.message();
            for (const auto& context : diagnostic.context()) {
                std::cerr << ' ' << context.key << '=' << context.value;
            }
            std::cerr << '\n';
        }
    }
    auto prepared = take(std::move(preparedResult));
    take(session.commit(std::move(prepared)));

    auto buffer = take(experimental::prepareGameplaySettlementBuffer(session));
    const auto phaseCount = buffer.dictionary().phases.size();
    expect(phaseCount != 0, "Installed v3 settlement dictionary is empty");
    expect(!buffer.at(0), "New v3 settlement buffer unexpectedly has an event");
    const GameplaySettlementDictionary ownedDictionary = buffer.dictionary();

    GameplaySettlementBuffer moved{std::move(buffer)};
    expect(moved.dictionary().phases.size() == phaseCount,
           "Moved v3 settlement buffer lost its dictionary");
    buffer = std::move(moved);
    expect(buffer.dictionary().phases.size() == phaseCount,
           "Move-assigned v3 settlement buffer lost its dictionary");

    // Fresh-process fixture: presentation scope consumes 1, session scope is 2, first candidate
    // is 1. This controlled run key matches the isolated installed probe; it is not run-key
    // discovery.
    const GameplayRunKey run{2, 1};
    const auto advanced =
        take(experimental::advanceGameplay(session, GameplayTick{10000000}, run, buffer));
    expect(advanced.run == run && advanced.written == 1 &&
               advanced.status == GameplayAdvanceStatus::Completed,
           "Installed v3 run did not complete with the fixture's one settlement");
    const auto ownedEvent = buffer.at(0);
    expect(ownedEvent && ownedEvent->tick.value == 1024390 && ownedEvent->phaseIndex == 0 &&
               ownedEvent->outcome == GameplayOutcome::Miss &&
               ownedEvent->gradeIndex == std::numeric_limits<std::uint32_t>::max() &&
               !ownedEvent->error && !ownedEvent->direction,
           "Installed v3 no-input settlement differs from the bound Capsule fixture");
    expect(!buffer.at(advanced.written), "Installed v3 buffer exposed an unwritten event");
    std::cout << "Installed v3 advance: scope=" << run.sessionScope << " epoch=" << run.runEpoch
              << " written=" << advanced.written << " tick=" << ownedEvent->tick.value
              << " phase=" << ownedEvent->phaseIndex << " outcome=Miss status=Completed\n";

    take(session.unload());
    expect(!experimental::prepareGameplaySettlementBuffer(session),
           "Unloaded session produced a buffer");
    expect(buffer.dictionary().phases.size() == phaseCount,
           "Settlement buffer expired with the session");
    expect(buffer.at(0) && buffer.at(0)->tick.value == ownedEvent->tick.value,
           "Settlement buffer lost its sealed event at unload");
    // `moved` is empty after the earlier move assignment. Release the buffer's owning storage too.
    buffer = std::move(moved);
    expect(!buffer.at(0), "Cleared settlement buffer retained a readable event");
    expect(ownedDictionary.phases.size() == phaseCount &&
               ownedDictionary.phases.at(ownedEvent->phaseIndex).phase == GameplayPhase::Tap &&
               !ownedDictionary.phases.at(ownedEvent->phaseIndex)
                    .requirement.requirementLocalId.empty() &&
               ownedEvent->tick.value == 1024390 && ownedEvent->outcome == GameplayOutcome::Miss,
           "Host-owned event or dictionary expired after unload and buffer release");

    std::cout << "Installed settlement buffer facade: prepare/commit, move, at/dictionary, "
                 "nonempty advance and host-owned unload lifetime passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 2;
}
