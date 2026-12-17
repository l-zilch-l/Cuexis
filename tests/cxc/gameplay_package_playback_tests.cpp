#include "beat_us_internal.hpp"
#include "cxc_hash_internal.hpp"
#include "cxc_package_test_fixture.hpp"

#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/project/asset_index_reader.hpp>

#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace pb = playback;
using json::Value;
using Bytes = std::vector<std::byte>;
constexpr std::string_view extension = "cuexis.gameplay-entry.v2";
constexpr std::string_view firstPath = "assets/charts/aa-main.cuexis.chart.json";
constexpr std::string_view secondPath = "assets/charts/zz-hard.cuexis.chart.json";
constexpr std::array routes{"CXC memory", "CXC file", "Project"};

template <class T> auto take(core::Result<T> result) -> T {
    if (!result) {
        for (const auto& item : result.error().context())
            UNSCOPED_INFO(item.key << "=" << item.value);
        FAIL(result.error().code() << " " << result.error().message());
    }
    return std::move(*result);
}
auto parse(std::string_view text) -> Value {
    return take(json::parse(text, {1U << 22, 128, 1U << 20}));
}
auto text(const Value& value) -> std::string {
    return take(json::serialize(value));
}
auto context(const core::Error& error, std::string_view key) -> std::string_view {
    const auto item = std::ranges::find(error.context(), key, &core::ErrorContext::key);
    return item == error.context().end() ? std::string_view{} : std::string_view{item->value};
}
auto field(Value& root, std::string_view path) -> Value& {
    auto* value = &root;
    while (!path.empty()) {
        const auto slash = path.find('/');
        value = value->find(path.substr(0, slash));
        REQUIRE(value);
        if (slash == std::string_view::npos)
            break;
        path.remove_prefix(slash + 1);
    }
    return *value;
}
auto configuration(bool rpa = false) -> pb::GameplayConfiguration {
    pb::GameplayConfiguration result{};
    result.engine[4] = rpa ? "gameplay.execution.t4-k4.rpa.v1" : "gameplay.execution.beat-us.v1";
    result.engine[5] = "late.window.batch.v1";
    result.session[2] = "normalization.one";
    if (rpa) {
        result.engine[1] = "fact.semantic.rpa.v1";
        result.enabledCapabilities = {"cuexis.gameplay.rpa.v1"};
    } else {
        for (const auto& capability : take(pb::gameplayCapabilities()))
            result.enabledCapabilities.push_back(capability.id);
    }
    result.testOnly = true;
    return result;
}

auto rpaConfiguration() -> pb::GameplayConfiguration {
    auto result = configuration(true);
    result.calibration = take(pb::RealtimeClock::calibrationIdentity(
        pb::ClockMappingConfiguration{{0, 1}, {0, 1}, {0, 1}, {1, 1}}));
    return result;
}

auto candidateCapabilities() -> pb::PlaybackCapabilitySet {
    return pb::PlaybackCapabilitySet{1,
                                     {"cuexis.chart.v5", "cuexis.behavior.event.v2",
                                      "cuexis.animation.clip.v2", "cuexis.animation.layers.v1",
                                      "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
                                      "cuexis.source.cxc.v1", "cuexis.gameplay.rpa.v1"}};
}
auto admission(const pb::GameplayConfiguration& c) -> gp::CompiledDecodeContext {
    gp::CompiledDecodeContext result{};
    result.identities = {
        {c.engine[0], c.engine[1], c.engine[2], c.engine[3], c.engine[4], c.engine[5]},
        {c.rulesetInterfaceProjection, c.rulesetModuleOrder, c.rulesetBuild},
        {c.session[0], c.session[1], c.session[2], c.session[3]}};
    for (const auto& capability : take(pb::gameplayCapabilities()))
        result.capabilities.recognisedCapabilityIds.push_back(capability.id);
    result.capabilities.enabledCapabilityIds = c.enabledCapabilities;
    return result;
}
auto limits() -> gp::CompiledArtifactLimits {
    gp::CompiledArtifactLimits result{};
    result.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    result.maxPropertyWritesPerFrame = 10000;
    return result;
}
constexpr auto metadataBudget =
    pb::GameplayConfigurationDecodeBudget{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, true};
constexpr auto graphBudget =
    pb::GameplayGraphDecodeBudget{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20};
constexpr auto graphLimits =
    gp::GraphReaderLimits{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true};

struct Carrier {
    std::string path;
    cxc::GameplayEncoding encoding;
    Value metadata;
    Bytes bytes;
    gp::Digest digest;
};

struct Fixture {
    std::vector<chart::ProjectDocument> documents;
    std::vector<gp::CompiledAssetInput> assets;
    std::array<Carrier, 3> first{};

    explicit Fixture(bool rpa = false) {
        const auto twins = support::sourceRoot() / "tests/gameplay_packed/fixtures";
        documents = {
            {"templates/core.cxt", support::readText(twins / "core_twin_module.cxt.json")},
            {"templates/move-y.cxt", support::readText(twins / "presentation_twin.cxt.json")}};
        const auto root = support::sourceRoot() /
                          "tests/fixtures/chart_format_update/cfu_f_reference_project/assets";
        auto index =
            project::AssetIndexReader::read(support::readText(root / "cuexis.asset-index.json"));
        REQUIRE(index.hasValue());
        for (const auto& asset : index.document->assets) {
            const auto bytes = support::readBytes(root / asset.source);
            const auto type = static_cast<gp::ResourceAssetType>(asset.type);
            assets.push_back({asset.id, type, "main", asset.source, asset.dependencies,
                              bytes.size(), cxc::detail::sha256(bytes)});
        }
        auto source = support::readText(twins / "presentation_source_twin.chart.json");
        if (rpa) {
            auto chart = parse(source);
            field(chart, "gameplay/common/executionProfile") =
                Value{"gameplay.execution.t4-k4.rpa.v1"};
            source = text(chart);
            auto module = parse(documents.front().utf8Text);
            field(module, "extensions/cuexis.gameplay.v3/common/executionProfile") =
                Value{"gameplay.execution.t4-k4.rpa.v1"};
            documents.front().utf8Text = text(module);
        }
        first = carriers(std::move(source), firstPath, configuration(rpa));
    }

    auto compile(std::string_view source,
                 const pb::GameplayConfiguration& c = configuration()) const
        -> core::Result<gp::CompiledCapsule> {
        const auto ctx = admission(c);
        return gp::compilePreparedArtifact(source, {ctx, documents, assets, {}}, limits());
    }
    auto carriers(std::string source, std::string_view path,
                  const pb::GameplayConfiguration& c = configuration()) const
        -> std::array<Carrier, 3> {
        const auto compiled = take(compile(source, c));
        const auto capsule = take(gp::encodeCompiledCapsule(compiled, limits()));
        const auto graph = support::bytesFromText(
            take(gp::encodeCompiledGraph(compiled, {1 << 22, 1 << 20, 1 << 18, true}, limits())));
        const auto bytes = support::bytesFromText(source);
        Value sourceMetadata{
            Value::Object{{"format", Value{"cuexis.gameplay-entry"}},
                          {"version", Value{std::uint64_t{2}}},
                          {"path", Value{std::string{path}}},
                          {"playback", Value{true}},
                          {"entryKind", Value{"chart"}},
                          {"encoding", Value{"source-json"}},
                          {"compilerProfile", Value{"gameplay.author.beat-us.v1"}},
                          {"artifactIdentity", Value{cxc::detail::sha256Hex(bytes)}}}};
        const auto capsulePath = std::string{path} + ".capsule.5";
        const auto graphPath = std::string{path} + ".graph.2";
        return {
            {{std::string{path}, cxc::GameplayEncoding::sourceJson, std::move(sourceMetadata),
              bytes, compiled.compiledDigest},
             {capsulePath, cxc::GameplayEncoding::capsule5,
              take(tools::compiledDirectoryRow(compiled, limits(), capsulePath, false, capsule)),
              capsule, compiled.compiledDigest},
             {graphPath, cxc::GameplayEncoding::graph2,
              take(tools::compiledDirectoryRow(compiled, limits(), graphPath, true, graph)), graph,
              compiled.compiledDigest}}};
    }
    auto playbackAssets() const -> std::vector<pb::PlaybackAssetDescriptor> {
        std::vector<pb::PlaybackAssetDescriptor> result;
        for (const auto& asset : assets)
            result.push_back({asset.id, static_cast<pb::PlaybackAssetType>(asset.type),
                              asset.rootId, asset.logicalSource, asset.dependencies});
        return result;
    }
    auto assetProvider() const -> std::shared_ptr<content::IContentProvider> {
        std::vector<content::MemoryContentEntry> files;
        for (const auto& asset : assets)
            files.push_back({"main", asset.logicalSource,
                             support::readBytes(support::sourceRoot() /
                                                "tests/fixtures/chart_format_update/"
                                                "cfu_f_reference_project/assets" /
                                                asset.logicalSource)});
        return take(content::MemoryContentProvider::create(std::move(files)));
    }
    auto second() const -> std::array<Carrier, 3> {
        auto source = parse(support::textFromBytes(first[0].bytes));
        field(source, "timing/defaultBpm") = Value{std::uint64_t{121}};
        auto result = carriers(text(source), secondPath);
        REQUIRE(result[0].digest != first[0].digest);
        return result;
    }
    auto request(std::vector<Carrier> carriers, std::string_view bootstrap) const
        -> cxc::CxcWriteRequest {
        auto result = referenceV4Request();
        eraseRequestEntry(result, "assets/charts/main.cuexis.chart.json");
        if (std::ranges::any_of(carriers, [](const auto& c) {
                return c.encoding == cxc::GameplayEncoding::sourceJson;
            }))
            for (const auto& document : documents)
                result.entries.push_back(support::textEntry(document.path, document.utf8Text));
        std::ranges::sort(carriers, {}, &Carrier::path);
        Value::Array rows;
        for (auto& carrier : carriers) {
            rows.push_back(std::move(carrier.metadata));
            result.entries.push_back({std::move(carrier.path), std::move(carrier.bytes)});
        }
        auto project =
            parse(support::textFromBytes(findRequestEntry(result, "cuexis.project.json").bytes));
        REQUIRE(bootstrap.starts_with("assets/"));
        field(project, "entry/chart/path") = Value{std::string{bootstrap.substr(7)}};
        project.find("extensions")
            ->object()
            ->emplace(std::string{extension},
                      Value{Value::Object{{"entries", Value{std::move(rows)}}}});
        findRequestEntry(result, "cuexis.project.json").bytes =
            support::bytesFromText(text(project));
        result.requiredExtensions.push_back({std::string{extension}, 2});
        return result;
    }
};

auto packageFixture() -> const Fixture& {
    static const Fixture fixture;
    return fixture;
}
auto realtimePackageFixture() -> const Fixture& {
    static const Fixture fixture{true};
    return fixture;
}
auto secondCarriers() -> const std::array<Carrier, 3>& {
    static const auto carriers = packageFixture().second();
    return carriers;
}

// Only a directory created exclusively by this instance is ever recursively removed.
class TemporaryProject final {
  public:
    explicit TemporaryProject(const cxc::CxcWriteRequest& request) {
        static std::atomic<unsigned> next{};
        const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
        root_ = std::filesystem::temp_directory_path() /
                ("cuexis-pa05-" + std::to_string(nonce) + "-" + std::to_string(next.fetch_add(1)));
        REQUIRE(std::filesystem::create_directory(root_));
        for (const auto& entry : request.entries) {
            const auto path = root_ / entry.path;
            std::filesystem::create_directories(path.parent_path());
            support::writeBytes(path, entry.bytes);
        }
    }
    ~TemporaryProject() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    TemporaryProject(const TemporaryProject&) = delete;
    auto operator=(const TemporaryProject&) -> TemporaryProject& = delete;
    auto root() const -> const std::filesystem::path& {
        return root_;
    }

  private:
    std::filesystem::path root_;
};

struct NormalEntries {
    Bytes bytes;
    TemporaryProject project;
    std::filesystem::path file;

    explicit NormalEntries(const cxc::CxcWriteRequest& request)
        : bytes(packageBytes(request)), project(request), file(project.root() / "selected.cxc") {
        support::writeBytes(file, bytes);
    }
    static auto packageBytes(const cxc::CxcWriteRequest& request) -> Bytes {
        auto result = cxc::writeGameplayPackage(request);
        INFO(support::diagnosticsText(result.diagnostics));
        REQUIRE(result.hasValue());
        return std::move(*result.bytes);
    }
    auto load(std::size_t route, std::string path,
              const pb::GameplayConfiguration& c = configuration(),
              pb::GameplayPrepareIntent intent = pb::GameplayPrepareIntent::Presentation,
              pb::GameplayConfigurationDecodeBudget budget = metadataBudget) const
        -> core::Result<pb::PlaybackSource> {
        if (route == 0)
            return pb::experimental::fromCxcMemoryGameplayEntry(bytes, std::move(path), c, budget,
                                                                graphBudget, intent);
        if (route == 1)
            return pb::experimental::fromCxcFileGameplayEntry(file, std::move(path), c, budget,
                                                              graphBudget, intent);
        return pb::experimental::fromFilesystemGameplayEntry(project.root(), std::move(path), c,
                                                             budget, graphBudget, intent);
    }
};

void checkPublished(core::Result<pb::PlaybackSource> source, const gp::Digest& expected,
                    pb::GameplayPrepareIntent intent = pb::GameplayPrepareIntent::Presentation) {
    auto accepted = take(std::move(source));
    pb::PlaybackSession session{pb::PlaybackCapabilitySet{
        1,
        {"cuexis.chart.v5", "cuexis.animation.clip.v2", "cuexis.animation.layers.v1",
         "cuexis.behavior.event.v2", "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
         "cuexis.source.cxt.v2", "cuexis.source.cxc.v1"}}};
    auto pending = session.prepareLoad(std::move(accepted), pb::PlaybackMode::ChartClock);
    if (!pending) {
        const auto diagnostics = take(session.lastOperationDiagnostics());
        for (const auto& diagnostic : diagnostics.items())
            UNSCOPED_INFO(diagnostic.code()
                          << " " << diagnostic.fieldPath() << " " << diagnostic.message());
    }
    REQUIRE(pending);
    REQUIRE(session.commit(std::move(*pending)));
    CHECK(take(session.semanticIdentity()).sha256 == expected);
    if (intent == pb::GameplayPrepareIntent::Presentation) {
        auto updated = session.update({0, 0, 0});
        if (!updated)
            UNSCOPED_INFO(updated.error().code() << " " << updated.error().message());
        REQUIRE(updated);
        CHECK_FALSE(take(session.extractFrame({800, 600})).objects.empty());
    }
}

TEST_CASE("rr_cxc_gameplay_normal_entry", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    for (const auto& carrier : fixture.first)
        for (std::size_t route = 0; route < routes.size(); ++route)
            DYNAMIC_SECTION(carrier.path << " via " << routes[route]) {
                const NormalEntries entries{fixture.request({carrier}, carrier.path)};
                for (const auto path :
                     {"", "assets/charts/unknown", "Assets/charts/aa-main.cuexis.chart.json"}) {
                    auto missing = entries.load(route, path);
                    REQUIRE_FALSE(missing);
                    CHECK(missing.error().code() == "playback.gameplay.invalid");
                    CHECK(
                        context(missing.error(), "reason") ==
                        (std::string_view{path}.empty() ? "entry_required" : "entry_not_declared"));
                    CHECK(context(missing.error(), "fieldPath") == "/entry/path");
                }
                checkPublished(entries.load(route, carrier.path), carrier.digest);
            }
}

void checkNonfirst(pb::GameplayPrepareIntent intent) {
    const auto& fixture = packageFixture();
    const auto& second = secondCarriers();
    for (const auto& carrier : second)
        for (std::size_t route = 0; route < routes.size(); ++route)
            DYNAMIC_SECTION(carrier.path << " via " << routes[route]) {
                const NormalEntries entries{
                    fixture.request({fixture.first[0], fixture.first[1], fixture.first[2],
                                     second[0], second[1], second[2]},
                                    firstPath)};
                checkPublished(entries.load(route, carrier.path, configuration(), intent),
                               carrier.digest, intent);
            }
}

TEST_CASE("rr_cxc_gameplay_normal_entry_nonfirst", "[cxc][gameplay][playback][candidate]") {
    checkNonfirst(pb::GameplayPrepareIntent::Presentation);
}

TEST_CASE("rr_cxc_gameplay_normal_entry_nonfirst_gameplay_only",
          "[cxc][gameplay][playback][candidate]") {
    checkNonfirst(pb::GameplayPrepareIntent::GameplayOnly);
}

TEST_CASE("rr_cxc_gameplay_normal_entry_no_retry", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    for (const auto& valid : secondCarriers())
        for (std::size_t route = 0; route < routes.size(); ++route)
            DYNAMIC_SECTION(valid.path << " via " << routes[route]) {
                const NormalEntries baseline{fixture.request({fixture.first[0], valid}, firstPath)};
                REQUIRE(baseline.load(route, std::string{firstPath}));
                REQUIRE(baseline.load(route, valid.path));
                auto carrier = valid;
                const auto expectedError = [&]() -> core::Error {
                    auto ctx = admission(configuration());
                    ctx.expectedCompiledDigest = carrier.digest;
                    if (carrier.encoding == cxc::GameplayEncoding::sourceJson) {
                        auto source = parse(support::textFromBytes(carrier.bytes));
                        field(source, "gameplay/common/chartEntryId") = Value{"chart.entry.wrong"};
                        carrier.bytes = support::bytesFromText(text(source));
                        auto product = fixture.compile(text(source));
                        REQUIRE_FALSE(product);
                        return product.error();
                    }
                    if (carrier.encoding == cxc::GameplayEncoding::capsule5) {
                        // The CXC envelope remains intact; corrupt the first actual section
                        // payload.
                        const auto offset = support::readU32(carrier.bytes, 96 + 8);
                        REQUIRE(offset < carrier.bytes.size());
                        carrier.bytes[offset] ^= std::byte{1};
                        auto product = gameplay_packed_read::decodeCompiledCapsule(carrier.bytes,
                                                                                   ctx, limits());
                        REQUIRE_FALSE(product);
                        return product.error();
                    }
                    auto graph = parse(support::textFromBytes(carrier.bytes));
                    REQUIRE(graph.object()->erase("scenePayload") == 1);
                    carrier.bytes = support::bytesFromText(text(graph));
                    auto product = gameplay_packed_read::decodeCompiledGraph(text(graph), ctx,
                                                                             graphLimits, limits());
                    REQUIRE_FALSE(product);
                    return product.error();
                }();
                *carrier.metadata.find("artifactIdentity") =
                    Value{cxc::detail::sha256Hex(carrier.bytes)};
                const NormalEntries entries{
                    fixture.request({fixture.first[0], carrier}, firstPath)};
                auto rejected = entries.load(route, carrier.path);
                REQUIRE_FALSE(rejected);
                INFO("expected " << expectedError.code() << ", actual " << rejected.error().code()
                                 << " " << rejected.error().message());
                CHECK(rejected.error().code() == expectedError.code());
            }
}

TEST_CASE("rr_cxc_gameplay_metadata_score_digest_is_score_payload_sha256",
          "[cxc][gameplay][playback][candidate]") {
    Fixture fixture;
    const auto source =
        support::readText(support::sourceRoot() /
                          "tests/gameplay_packed/fixtures/presentation_source_twin.chart.json");
    const auto compiled = take(fixture.compile(source));
    const auto* score = compiled.gameplay.records().normalizedScore;
    REQUIRE(score != nullptr);
    const auto payload = take(gp::detail::encodeScorePayload(*score, limits()));
    const auto expected = cxc::detail::sha256Hex(payload);

    CHECK(*field(fixture.first[1].metadata, "rulesetBinding/scoreDigest").string() == expected);
    CHECK(*field(fixture.first[2].metadata, "rulesetBinding/scoreDigest").string() == expected);

    auto changed = *score;
    changed.mode.total += 1;
    changed.mode.mj += 1;
    const auto changedPayload = take(gp::detail::encodeScorePayload(changed, limits()));
    CHECK(cxc::detail::sha256Hex(changedPayload) != expected);
}

TEST_CASE("rr_cxc_gameplay_normal_entry_metadata", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    const auto& second = secondCarriers();
    const auto forgedBinding = parse(
        R"([{"bindingId":"forged","source":{"chartEntryId":"chart.entry.one","invocationId":"invocation.one","moduleId":"__chart__","exportId":"__object__","requirementLocalId":"req.one","emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"any","target":"019c0000-0000-5abc-8def-000000000001","visible":false,"start":0,"end":null,"aggregation":"any","groupMembers":[]}])");
    const std::vector<std::pair<std::string, Value>> mutations{
        {"expandedEntityCount", Value{std::uint64_t{123}}},
        {"expandedRequirementCount", Value{std::uint64_t{123}}},
        {"rulesetBinding/modeId", Value{"forged"}},
        {"rulesetBinding/scoreDigest", Value{std::string(64, '1')}},
        {"capabilityClosure/declared", parse(R"([["forged","1"]])")},
        {"capabilityClosure/derived", parse(R"([["forged","1"]])")},
        {"capabilityClosure/requiredFeatures", parse(R"(["forged"])")},
        {"resourcePresentationClosure/gameplayResources", parse(R"(["forged"])")},
        {"resourcePresentationClosure/chartResources", parse("[]")},
        {"resourcePresentationClosure/assets", parse("[]")},
        {"resourcePresentationClosure/bindings", forgedBinding},
        {"sourceOf/documentIds", parse(R"(["forged"])")}};
    for (std::size_t carrier = 1; carrier < second.size(); ++carrier)
        for (const auto& [path, value] : mutations)
            for (std::size_t route = 0; route < routes.size(); ++route)
                DYNAMIC_SECTION(second[carrier].path << " " << path << " via " << routes[route]) {
                    auto selected = second[carrier];
                    REQUIRE(field(selected.metadata, path) != value);
                    field(selected.metadata, path) = value;
                    const NormalEntries entries{
                        fixture.request({fixture.first[0], selected}, firstPath)};
                    auto rejected = entries.load(route, selected.path);
                    REQUIRE_FALSE(rejected); // Factory rejection, before any session prepare.
                    CHECK(rejected.error().code() == "playback.gameplay.invalid");
                    CHECK(context(rejected.error(), "reason") == "closure_mismatch");
                    CHECK(context(rejected.error(), "fieldPath").starts_with("/entry/" + path));
                }
}

TEST_CASE("rr_cxc_gameplay_normal_entry_digest", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    const auto& second = secondCarriers();
    for (std::size_t carrier = 1; carrier < second.size(); ++carrier)
        for (std::size_t route = 0; route < routes.size(); ++route)
            DYNAMIC_SECTION(second[carrier].path << " via " << routes[route]) {
                auto selected = second[carrier];
                *selected.metadata.find("compiledSemanticIdentity") = Value{std::string(64, '0')};
                const NormalEntries entries{
                    fixture.request({fixture.first[0], selected}, firstPath)};
                auto rejected = entries.load(route, selected.path);
                REQUIRE_FALSE(rejected);
                CHECK(rejected.error().code() ==
                      (carrier == 1 ? "packed.identity.mismatch" : "graph.identity.mismatch"));
                CHECK(context(rejected.error(), "reason") == "compiled_digest_mismatch");
                CHECK(context(rejected.error(), "encoding") ==
                      (carrier == 1 ? "capsule.5" : "graph.2"));
                CHECK(context(rejected.error(), "severity") == "error");
                CHECK(context(rejected.error(), "faulted") == "false");
                CHECK_FALSE(context(rejected.error(), "fieldPath").empty());
            }
}

TEST_CASE("rr_cxc_gameplay_normal_entry_tokens", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    for (const auto& carrier : secondCarriers())
        for (const std::string_view token : {"normalization", "execution", "rpa"})
            for (std::size_t route = 0; route < routes.size(); ++route)
                DYNAMIC_SECTION(carrier.path << " " << token << " via " << routes[route]) {
                    const NormalEntries entries{
                        fixture.request({fixture.first[0], carrier}, firstPath)};
                    auto c = token == "rpa" ? rpaConfiguration() : configuration();
                    if (token == "normalization")
                        c.session[2] = "gameplay.normalization.beat-us.v1";
                    if (token == "execution")
                        c.engine[4] = "forged";
                    REQUIRE(entries.load(route, carrier.path));
                    auto rejected = entries.load(route, carrier.path, c);
                    REQUIRE_FALSE(rejected);
                    CHECK(rejected.error().code() == "judgement.execution.relation_invalid");
                    CHECK(context(rejected.error(), "reason") == "token_mismatch");
                    if (token == "normalization") {
                        CHECK(context(rejected.error(), "fieldPath") ==
                              "/GPH0/normalizationProfileToken");
                        CHECK(context(rejected.error(), "expected") == "normalization.one");
                        CHECK(context(rejected.error(), "actual") == c.session[2]);
                    } else {
                        CHECK(context(rejected.error(), "fieldPath") == "/GPH0/executionProfile");
                        CHECK(context(rejected.error(), "expected") ==
                              "gameplay.execution.beat-us.v1");
                        CHECK(context(rejected.error(), "actual") == c.engine[4]);
                    }
                }
}

TEST_CASE("rr_cxc_gameplay_normal_entry_budget", "[cxc][gameplay][playback][candidate]") {
    const auto& fixture = packageFixture();
    for (const auto& carrier : fixture.first)
        for (std::size_t route = 0; route < routes.size(); ++route)
            for (const bool missing : {false, true})
                DYNAMIC_SECTION(carrier.path << " via " << routes[route] << " missing "
                                             << missing) {
                    const NormalEntries entries{fixture.request({carrier}, carrier.path)};
                    auto budget = metadataBudget;
                    if (missing)
                        budget.testOnly = false;
                    else
                        budget.maxBytes = 1;
                    auto rejected = entries.load(route, carrier.path, configuration(),
                                                 pb::GameplayPrepareIntent::Presentation, budget);
                    REQUIRE_FALSE(rejected);
                    CHECK(rejected.error().code() == "capability.budget_insufficient");
                    CHECK(context(rejected.error(), "reason") == "limit_exceeded");
                    CHECK(context(rejected.error(), "fieldPath") == "/entry/budget");
                }
}

// Test-only generator for the S2 process carrier. The compiled capsule is produced by the real
// T-13 compile + Writer path; no production API or acceptance set is changed.
TEST_CASE("s2_carrier_generate", "[s2-carrier][generator]") {
    const char* output = std::getenv("CUEXIS_S2_CARRIER_DIR");
    if (output == nullptr || *output == '\0')
        SKIP("CUEXIS_S2_CARRIER_DIR is not set");
    // Existing A and the runtime configuration use the beat-us normalization token. Apply it and
    // recompile A/B from the source with calibration empty, then attach calibration only to the
    // runtime configuration encoded below.
    auto compileConfiguration = configuration(true);
    compileConfiguration.session[2] = "gameplay.normalization.beat-us.v1";
    auto rpa = compileConfiguration;
    rpa.calibration = take(pb::RealtimeClock::calibrationIdentity(
        pb::ClockMappingConfiguration{{0, 1}, {0, 1}, {0, 1}, {1, 1}}));
    CHECK(compileConfiguration.calibration.empty());
    CHECK_FALSE(rpa.calibration.empty());
    // The shared realtime fixture still declares normalization.one in its chart and core module.
    // Patch only a local copy to the historical A token before compiling; the shared fixture and
    // its files remain untouched.
    auto fixture = realtimePackageFixture();
    auto sourceDocument = parse(support::textFromBytes(fixture.first[0].bytes));
    field(sourceDocument, "gameplay/common/normalizationProfileToken") =
        Value{"gameplay.normalization.beat-us.v1"};
    auto coreModule = parse(fixture.documents.front().utf8Text);
    field(coreModule, "extensions/cuexis.gameplay.v3/common/normalizationProfileToken") =
        Value{"gameplay.normalization.beat-us.v1"};
    fixture.documents.front().utf8Text = text(coreModule);
    const auto originalSource = text(sourceDocument);
    const auto& sourceCarrier = fixture.first[0];
    const auto compiledCarriers =
        fixture.carriers(originalSource, sourceCarrier.path, compileConfiguration);
    const auto& capsule = compiledCarriers[1];
    REQUIRE(capsule.metadata.find("encoding")->string() != nullptr);
    CHECK(*capsule.metadata.find("encoding")->string() == "capsule.5");
    CHECK(*capsule.metadata.find("compiledSemanticIdentity")->string() ==
          cxc::detail::sha256Hex(capsule.digest));

    const NormalEntries entries{fixture.request({capsule}, std::string{capsule.path})};
    // The replacement uses the same real compile/Writer path, entry path and RPA configuration as
    // A; only the chart default tempo changes, so its compiled semantic identity is distinct.
    auto replacementSource = parse(originalSource);
    field(replacementSource, "timing/defaultBpm") = Value{std::uint64_t{121}};
    const auto replacementCarriers =
        fixture.carriers(text(replacementSource), sourceCarrier.path, compileConfiguration);
    const auto& replacementCapsule = replacementCarriers[1];
    REQUIRE(replacementCapsule.path == capsule.path);
    CHECK(replacementCapsule.encoding == cxc::GameplayEncoding::capsule5);
    CHECK(replacementCapsule.digest != capsule.digest);
    CHECK(replacementCapsule.bytes != capsule.bytes);
    REQUIRE(replacementCapsule.metadata.find("compiledSemanticIdentity") != nullptr);
    REQUIRE(replacementCapsule.metadata.find("compiledSemanticIdentity")->string() != nullptr);
    CHECK(*replacementCapsule.metadata.find("compiledSemanticIdentity")->string() ==
          cxc::detail::sha256Hex(replacementCapsule.digest));
    CHECK(*replacementCapsule.metadata.find("compiledSemanticIdentity")->string() !=
          *capsule.metadata.find("compiledSemanticIdentity")->string());
    const NormalEntries replacementEntries{
        fixture.request({replacementCapsule}, std::string{replacementCapsule.path})};

    const auto root = std::filesystem::path{output};
    std::filesystem::create_directories(root);
    support::writeBytes(root / "gameplay.capsule.5", capsule.bytes);
    support::writeBytes(root / "gameplay-packed.capsule.5", capsule.bytes);
    support::writeBytes(root / "candidate.cxc", entries.bytes);
    support::writeBytes(root / "gameplay-b.capsule.5", replacementCapsule.bytes);
    support::writeBytes(root / "candidate-b.cxc", replacementEntries.bytes);

    auto encoded = take(pb::encodeGameplayConfiguration(rpa));
    std::ofstream configurationFile{root / "gameplay-configuration.json",
                                    std::ios::binary | std::ios::trunc};
    REQUIRE(configurationFile.good());
    configurationFile << encoded;
    configurationFile.close();
    REQUIRE(configurationFile.good());

    std::ofstream hashes{root / "hashes.txt", std::ios::binary | std::ios::trunc};
    REQUIRE(hashes.good());
    hashes << "gameplay.capsule.5 " << cxc::detail::sha256Hex(capsule.bytes) << "\n";
    hashes << "candidate.cxc " << cxc::detail::sha256Hex(entries.bytes) << "\n";
    hashes << "gameplay-b.capsule.5 " << cxc::detail::sha256Hex(replacementCapsule.bytes) << "\n";
    hashes << "candidate-b.cxc " << cxc::detail::sha256Hex(replacementEntries.bytes) << "\n";
    hashes << "gameplay-configuration.json "
           << cxc::detail::sha256Hex(support::bytesFromText(encoded)) << "\n";

    // Library-level process smoke: the generated CXC must prepare and enter the runtime v3
    // realtime path with an explicit candidate capability set. This is the same facade the
    // Player calls; it isolates carrier validity from the Player's default capability set.
    const pb::PlaybackCapabilitySet capabilities{
        1,
        {"cuexis.chart.v5", "cuexis.behavior.event.v2", "cuexis.animation.clip.v2",
         "cuexis.animation.layers.v1", "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
         "cuexis.source.cxc.v1", "cuexis.gameplay.rpa.v1"}};
    pb::PlaybackSession session{capabilities};
    auto candidateSource = take(pb::experimental::fromGameplayPacked(
        "s2-carrier", "compiled/gameplay.packed", capsule.bytes, rpa,
        packageFixture().playbackAssets(), packageFixture().assetProvider(),
        pb::GameplayPrepareIntent::Presentation));
    auto pending = session.prepareLoad(std::move(candidateSource), pb::PlaybackMode::ChartClock);
    if (!pending) {
        for (const auto& item : take(session.lastOperationDiagnostics()).items())
            UNSCOPED_INFO(item.code() << " " << item.fieldPath() << " " << item.message());
    }
    REQUIRE(pending);
    REQUIRE(session.commit(std::move(*pending)));
    const pb::ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
    auto started = pb::experimental::beginRealtimeGameplay(
        session, {1000, 100, 64, "", true}, mapping, pb::GameplayExecutionContext{1, 1, 1},
        "test.clock");
    if (!started)
        UNSCOPED_INFO(started.error().code() << " " << started.error().message());
    REQUIRE(started);
    CHECK(take(pb::experimental::queryGameplayStopCut(session)).run.sessionScope != 0);

    // The CXC gameplay-entry.v2 route loads and prepares; the selected compiled entry must also
    // retain the realtime configuration and enter the same realtime path as the packed carrier.
    pb::PlaybackSession cxcSession{candidateCapabilities()};
    auto cxcSource = take(entries.load(1, capsule.path, rpa));
    auto cxcPending = cxcSession.prepareLoad(std::move(cxcSource), pb::PlaybackMode::ChartClock);
    REQUIRE(cxcPending);
    const auto cxcIdentity = cxcPending->semanticIdentity();
    REQUIRE(cxcIdentity.has_value());
    REQUIRE(cxcSession.commit(std::move(*cxcPending)));
    auto cxcStarted = pb::experimental::beginRealtimeGameplay(
        cxcSession, {1000, 100, 64, "", true}, mapping, pb::GameplayExecutionContext{1, 1, 1},
        "test.clock");
    REQUIRE(cxcStarted);
    CHECK(take(pb::experimental::queryGameplayStopCut(cxcSession)).run.sessionScope != 0);

    // The replacement CXC must also load through the selected-entry v2 route, prepare to a
    // distinct semantic identity, and enter the same RPA realtime path as A.
    pb::PlaybackSession replacementSession{candidateCapabilities()};
    auto replacementSourceLoad = take(replacementEntries.load(1, replacementCapsule.path, rpa));
    auto replacementPending = replacementSession.prepareLoad(std::move(replacementSourceLoad),
                                                             pb::PlaybackMode::ChartClock);
    REQUIRE(replacementPending);
    const auto replacementIdentity = replacementPending->semanticIdentity();
    REQUIRE(replacementIdentity.has_value());
    CHECK_FALSE(*replacementIdentity == *cxcIdentity);
    REQUIRE(replacementSession.commit(std::move(*replacementPending)));
    auto replacementStarted = pb::experimental::beginRealtimeGameplay(
        replacementSession, {1000, 100, 64, "", true}, mapping,
        pb::GameplayExecutionContext{1, 1, 1}, "test.clock");
    REQUIRE(replacementStarted);
    CHECK(take(pb::experimental::queryGameplayStopCut(replacementSession)).run.sessionScope != 0);
}

TEST_CASE("rr_cxc_gameplay_selected_compiled_entry_begins_realtime",
          "[cxc][gameplay][playback][candidate]") {
    const auto rpa = rpaConfiguration();
    const auto& fixture = realtimePackageFixture();
    const auto& carriers = fixture.first;
    for (const auto carrier : std::span{carriers}.subspan(1)) {
        DYNAMIC_SECTION("selected " << carrier.path) {
            const NormalEntries entries{fixture.request({carrier}, std::string{carrier.path})};
            pb::PlaybackSession session{candidateCapabilities()};
            auto selected = take(entries.load(1, carrier.path, rpa));
            auto pending = session.prepareLoad(std::move(selected), pb::PlaybackMode::ChartClock);
            REQUIRE(pending);
            REQUIRE(session.commit(std::move(*pending)));
            const pb::ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
            auto started = pb::experimental::beginRealtimeGameplay(
                session, {1000, 100, 64, "", true}, mapping, pb::GameplayExecutionContext{1, 1, 1},
                "test.clock");
            REQUIRE(started);
            CHECK(take(pb::experimental::queryGameplayStopCut(session)).run.sessionScope != 0);
        }
    }
}
} // namespace
