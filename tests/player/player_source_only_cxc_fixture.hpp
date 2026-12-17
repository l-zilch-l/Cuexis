#pragma once

//  Reusable Player startup fixture: a valid source-only successor CXC package whose sole
//  selectable entry is chart/source-json. The reference Player must project the disabled
//  encoding before compiling it, so this fixture never carries a compiled fallback row.

#include <catch2/catch_test_macros.hpp>
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis_internal/sha256.hpp>

#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace player_source_only_fixture {

using cuexis::cxc::CxcWriteEntry;
using cuexis::cxc::CxcWriteRequest;
inline constexpr std::string_view entryPath = "assets/charts/main.cuexis.chart.json";
inline constexpr std::string_view bootstrapPath = "charts/main.cuexis.chart.json";

[[nodiscard]] inline auto readText(const std::filesystem::path& path) -> std::string {
    std::ifstream stream{path, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, {}};
}

[[nodiscard]] inline auto textBytes(std::string_view text) -> std::vector<std::byte> {
    std::vector<std::byte> bytes(text.size());
    if (!text.empty()) {
        std::memcpy(bytes.data(), text.data(), text.size());
    }
    return bytes;
}

class SourceOnlyPackage final {
  public:
    explicit SourceOnlyPackage() {
        const auto source = readText(std::filesystem::path{CUEXIS_SOURCE_DIR} /
                                     "tests/fixtures/gameplay_author/compiled_source.json");
        auto sourceBytes = textBytes(source);
        const auto identity = cuexis::core::detail::sha256Hex(sourceBytes);
        std::string project;
        project += "{\"format\":\"cuexis.project\",\"version\":1,";
        project += "\"projectId\":\"019f0000-0000-7abc-8def-000000000c90\",";
        project += "\"assetRoots\":[{\"id\":\"main\",\"path\":\"assets\"}],";
        project += "\"entry\":{\"chart\":{\"root\":\"main\",\"path\":\"";
        project += bootstrapPath;
        project += "\"}},\"extensions\":{\"cuexis.gameplay-entry.v2\":{\"entries\":[";
        project += "{\"format\":\"cuexis.gameplay-entry\",\"version\":2,\"path\":\"";
        project += entryPath;
        project += "\",\"playback\":true,\"entryKind\":\"chart\",\"encoding\":\"source-json\",";
        project += "\"compilerProfile\":\"gameplay.author.beat-us.v1\",";
        project += "\"artifactIdentity\":\"";
        project += identity;
        project += "\"}]}}}";
        const auto emptyIndex = std::string{"{\"format\":\"cuexis.asset-index\",\"version\":1,"
                                            "\"assets\":[],\"extensions\":{}}"};
        CxcWriteRequest request;
        request.entries = {
            CxcWriteEntry{"assets/charts/main.cuexis.chart.json", std::move(sourceBytes)},
            CxcWriteEntry{"assets/cuexis.asset-index.json", textBytes(emptyIndex)},
            CxcWriteEntry{"cuexis.project.json", textBytes(project)},
        };
        request.requiredExtensions.push_back({"cuexis.gameplay-entry.v2", 2});
        auto written = cuexis::cxc::writeGameplayPackage(std::move(request));
        if (!written.hasValue()) {
            for (const auto& item : written.diagnostics.items()) {
                INFO(item.code() << " " << item.message() << " " << item.fieldPath());
            }
            FAIL("source-only successor package was rejected by its own writer");
        }

        static std::atomic<unsigned int> next{1};
        path_ = std::filesystem::temp_directory_path() /
                ("cuexis-player-source-only-" + std::to_string(next.fetch_add(1)) + ".cxc");
        std::ofstream stream{path_, std::ios::binary | std::ios::trunc};
        const auto& bytes = *written.bytes;
        stream.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<std::streamsize>(bytes.size()));
        REQUIRE(static_cast<bool>(stream));
    }

    ~SourceOnlyPackage() {
        std::error_code error;
        std::filesystem::remove(path_, error);
    }

    SourceOnlyPackage(const SourceOnlyPackage&) = delete;
    auto operator=(const SourceOnlyPackage&) -> SourceOnlyPackage& = delete;

    [[nodiscard]] auto path() const noexcept -> const std::filesystem::path& {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

} // namespace player_source_only_fixture
