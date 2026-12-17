#include "beat_us_internal.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis_internal/sha256.hpp>

#include <atomic>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace fs = std::filesystem;
using Bytes = std::vector<std::byte>;
enum class Fault { none, heldDigest, content };
Fault fault = Fault::none;
unsigned compileCalls = 0;

template <class T> auto take(core::Result<T> result) -> T {
    if (!result) {
        for (const auto& item : result.error().context())
            UNSCOPED_INFO(item.key << "=" << item.value);
        FAIL(result.error().code() << ": " << result.error().message());
    }
    if constexpr (!std::is_void_v<T>)
        return std::move(*result);
}
auto bytes(std::string_view text) -> Bytes {
    auto view = std::as_bytes(std::span{text});
    return {view.begin(), view.end()};
}
auto read(const fs::path& path) -> std::string {
    std::ifstream in{path, std::ios::binary};
    REQUIRE(in.good());
    return {std::istreambuf_iterator<char>{in}, {}};
}
void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream out{path, std::ios::binary};
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    REQUIRE(out.good());
}
auto package() -> cxc::GameplayPackage {
    using V = json::Value;
    const auto tests = fs::path{__FILE__}.parent_path().parent_path();
    const auto root = tests / "fixtures/chart_format_update/cfu_f_reference_project";
    const auto source =
        read(tests / "gameplay_packed/fixtures/presentation_source_twin.chart.json");
    const std::string path = "assets/charts/main.cuexis.chart.json";
    auto project = take(json::parse(read(root / "cuexis.project.json"), {1 << 20, 128, 1 << 20}));
    V row{V::Object{{"format", V{"cuexis.gameplay-entry"}},
                    {"version", V{std::uint64_t{2}}},
                    {"path", V{path}},
                    {"playback", V{true}},
                    {"entryKind", V{"chart"}},
                    {"encoding", V{"source-json"}},
                    {"compilerProfile", V{"gameplay.author.beat-us.v1"}},
                    {"artifactIdentity", V{core::detail::sha256Hex(bytes(source))}}}};
    project.find("extensions")
        ->object()
        ->emplace("cuexis.gameplay-entry.v2",
                  V{V::Object{{"entries", V{V::Array{std::move(row)}}}}});
    cxc::CxcWriteRequest request;
    request.requiredExtensions.push_back({"cuexis.gameplay-entry.v2", 2});
    request.entries = {
        {"cuexis.project.json", bytes(take(json::serialize(project)))},
        {path, bytes(source)},
        {"templates/core.cxt",
         bytes(read(tests / "gameplay_packed/fixtures/core_twin_module.cxt.json"))},
        {"templates/move-y.cxt",
         bytes(read(tests / "gameplay_packed/fixtures/presentation_twin.cxt.json"))},
        {"assets/cuexis.asset-index.json", bytes(read(root / "assets/cuexis.asset-index.json"))}};
    const auto index =
        take(json::parse(read(root / "assets/cuexis.asset-index.json"), {1 << 20, 128, 1 << 20}));
    for (const auto& entry : *index.find("assets")->array()) {
        const auto name = "assets/" + *entry.find("source")->string();
        request.entries.push_back({name, bytes(read(root / name))});
    }
    auto written = cxc::writeGameplayPackage(std::move(request));
    for (const auto& diagnostic : written.diagnostics.items())
        UNSCOPED_INFO(diagnostic.code() << " " << diagnostic.message());
    REQUIRE(written.hasValue());
    auto loaded = cxc::loadGameplayPackage(std::move(*written.bytes));
    REQUIRE(loaded.package);
    return std::move(*loaded.package);
}
struct Scratch {
    fs::path root;
    Scratch() {
        static std::atomic<unsigned> next{};
        root = fs::current_path() /
               ("pa04-publication-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" +
                std::to_string(next++));
        REQUIRE(fs::create_directory(root));
    }
    ~Scratch() {
        std::error_code error;
        fs::remove_all(root, error);
    }
};
auto snapshot(const fs::path& root) {
    std::map<fs::path, std::optional<std::string>> result;
    for (const auto& entry : fs::recursive_directory_iterator(root))
        result.emplace(entry.path().lexically_relative(root),
                       entry.is_directory() ? std::nullopt : std::optional{read(entry.path())});
    return result;
}
struct CaptureOutput {
    std::ostringstream text;
    std::streambuf* previous{std::cout.rdbuf(text.rdbuf())};
    ~CaptureOutput() {
        std::cout.rdbuf(previous);
    }
};
} // namespace

namespace cuexis::gameplay_packed {
// The test builds the real workflow with only its compiler call renamed to this injection.
// Compilation itself remains real; the resulting owning value is changed just before encoding.
auto compiledArtifactForPublicationTest(std::string_view text, const CompiledSourceContext& ctx,
                                        CompiledArtifactLimits limits)
    -> core::Result<CompiledCapsule> {
    ++compileCalls;
    auto result = compilePreparedArtifact(text, ctx, limits);
    if (result) {
        if (fault == Fault::heldDigest)
            result->compiledDigest[0] ^= 1;
        if (fault == Fault::content)
            result->presentation.scene.framings.at(0).verticalScale += 0.25;
    }
    return result;
}
} // namespace cuexis::gameplay_packed

TEST_CASE("compiled Writers preserve actual file publication on stale held digest",
          "[compiled-artifact][pa04][publication]") {
    auto base = package();
    REQUIRE(base.entries.size() == 1);
    for (const bool filesystem : {false, true}) {
        for (const int encoding : {0, 1, 2}) {
            INFO("filesystem=" << filesystem << " encoding=" << encoding);
            Scratch scratch;
            const auto output = scratch.root / (filesystem ? "generation" : "output.cxc");
            write(scratch.root / "adjacent.sentinel", std::string_view{"keep\0\xff", 6});
            const bool capsule = encoding != 1;
            const auto graph =
                encoding != 0
                    ? std::optional{gp::GraphReaderLimits{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18,
                                                          1 << 17, 1 << 20, true}}
                    : std::nullopt;
            fault = Fault::none;
            compileCalls = 0;
            {
                CaptureOutput capture;
                take(tools::publishBeatUs(base, base.entries.front(), output, filesystem, capsule,
                                          graph));
                REQUIRE_FALSE(capture.text.str().empty());
            }
            REQUIRE(compileCalls == 1);
            REQUIRE(fs::exists(output));
            if (!filesystem)
                REQUIRE(cxc::loadGameplayPackageFile(output).package);
            const auto before = snapshot(scratch.root);
            for (const auto injected : {Fault::heldDigest, Fault::content}) {
                INFO("injected=" << static_cast<int>(injected));
                fault = injected;
                compileCalls = 0;
                CaptureOutput capture;
                const auto result = tools::publishBeatUs(base, base.entries.front(), output,
                                                         filesystem, capsule, graph);
                REQUIRE_FALSE(result);
                CHECK(result.error().code() ==
                      (capsule ? "packed.identity.mismatch" : "graph.identity.mismatch"));
                CHECK(compileCalls == 1);
                CHECK(capture.text.str().empty());
                CHECK(snapshot(scratch.root) == before);
            }
        }
    }
    fault = Fault::none;
}
