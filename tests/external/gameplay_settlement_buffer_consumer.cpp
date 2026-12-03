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
    PlaybackSession session{
        PlaybackCapabilitySet{1,
                              {"cuexis.chart.v5", "cuexis.behavior.event.v2",
                               "cuexis.animation.clip.v2", "cuexis.animation.layers.v1"}}};
    auto prepared = take(experimental::prepareGameplayLoad(session, std::move(source),
                                                           PlaybackMode::ChartClock, content));
    take(session.commit(std::move(prepared)));

    auto buffer = take(experimental::prepareGameplaySettlementBuffer(session));
    const auto phaseCount = buffer.dictionary().phases.size();
    expect(phaseCount != 0, "Installed v3 settlement dictionary is empty");
    expect(!buffer.at(0), "New v3 settlement buffer unexpectedly has an event");

    GameplaySettlementBuffer moved{std::move(buffer)};
    expect(moved.dictionary().phases.size() == phaseCount,
           "Moved v3 settlement buffer lost its dictionary");
    buffer = std::move(moved);
    expect(buffer.dictionary().phases.size() == phaseCount,
           "Move-assigned v3 settlement buffer lost its dictionary");

    take(session.unload());
    expect(!experimental::prepareGameplaySettlementBuffer(session),
           "Unloaded session produced a buffer");
    expect(buffer.dictionary().phases.size() == phaseCount,
           "Settlement buffer expired with the session");
    expect(!buffer.at(0), "Moved settlement buffer gained an event");

    std::cout << "Installed settlement buffer facade: prepare/commit, move, at/dictionary, "
                 "unload lifetime passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 2;
}