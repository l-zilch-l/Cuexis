#include "compiled_sections.hpp"
#include "compiled_static_identity.hpp"
#include <catch2/catch_test_macros.hpp>
#include <cuexis/chart/packed_chart_primitives.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis_internal/sha256.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace reader = gameplay_packed_read;

template <class T> auto take(core::Result<T> result) -> T {
    if (!result) {
        for (const auto& item : result.error().context())
            UNSCOPED_INFO(item.key << "=" << item.value);
        FAIL(std::string{result.error().code()} + ": " + std::string{result.error().message()});
    }
    return std::move(*result);
}

auto contextValue(const core::Error& error, std::string_view key) -> std::string_view {
    for (const auto& item : error.context())
        if (item.key == key)
            return item.value;
    return {};
}

void checkReaderContext(const core::Error& error, std::string_view encoding) {
    const std::pair<std::string_view, std::string_view> expectedContext[]{
        {"encoding", encoding}, {"severity", "error"}, {"faulted", "false"}};
    for (const auto& [key, expected] : expectedContext) {
        const auto count = std::ranges::count(error.context(), key, &core::ErrorContext::key);
        const auto actual = contextValue(error, key);
        CAPTURE(encoding, key, expected, count, actual);
        const bool contextMatches = count == 1 && actual == expected;
        CHECK(contextMatches);
    }
}

auto readText(const std::filesystem::path& file) -> std::string {
    std::ifstream in{file, std::ios::binary};
    REQUIRE(in.good());
    return {std::istreambuf_iterator<char>{in}, {}};
}

struct Fixture {
    gp::CompiledArtifactLimits limits{};
    gp::CompiledDecodeContext context{};
    gp::GraphReaderLimits graphReader{1 << 22, 128,     1 << 20, 1 << 20,
                                      1 << 18, 1 << 17, 1 << 20, true};
    gp::GraphWriterLimits graphWriter{1 << 22, 1 << 20, 1 << 18, true};
    std::string graph;
    std::vector<std::byte> capsule;

    Fixture() {
        limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
        limits.maxPropertyWritesPerFrame = 10000;
        context.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
        const auto tests = std::filesystem::path{__FILE__}.parent_path().parent_path();
        graph = readText(tests / "consumers/gameplay-compiled-reader/source.graph");
        auto bytes = readText(tests / "playback/fixtures/settlement_buffer/source.capsule");
        const auto view = std::as_bytes(std::span{bytes});
        capsule.assign(view.begin(), view.end());
    }

    auto decode() const -> gp::CompiledCapsule {
        return take(reader::decodeCompiledCapsule(capsule, context, limits));
    }
};

void checkIdentityError(const core::Error& error, std::string_view code, std::string_view path) {
    CHECK(error.code() == code);
    CHECK(contextValue(error, "reason") == "compiled_digest_mismatch");
    CHECK(contextValue(error, "fieldPath") == path);
}

using Bytes = std::vector<std::byte>;
auto hex(std::span<const std::byte> bytes) -> std::string {
    std::string result;
    constexpr auto digits = "0123456789abcdef";
    for (auto b : bytes) {
        auto v = std::to_integer<unsigned>(b);
        result += digits[v >> 4];
        result += digits[v & 15];
    }
    return result;
}
auto payloads(const gp::CompiledCapsule& p, const Fixture& f) {
    return take(gp::detail::encodeArtifactPayloads(
        p.presentation, p.resources, p.timing, p.gameplay.requirements(), p.beatKeys,
        *p.gameplay.records().normalizedScore, f.limits, {}));
}
auto digestFor(const gp::CompiledCapsule& p, const Fixture& f,
               std::span<const gp::detail::EncodedSection> sections) -> gp::Digest {
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& owner : p.owners)
        owners.push_back(owner.entity);
    return take(gp::compiled_detail::compiledArtifactDigest(p.chart, p.rows, owners, sections,
                                                            f.limits.packed));
}
auto u32(const Bytes& b, std::size_t at) -> std::uint32_t {
    REQUIRE(at + 4 <= b.size());
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i)
        value |= std::to_integer<std::uint32_t>(b[at + i]) << (8 * i);
    return value;
}
void patch(Bytes& b, std::size_t at, std::uint32_t value) {
    REQUIRE(at + 4 <= b.size());
    for (unsigned i = 0; i < 4; ++i)
        b[at + i] = std::byte((value >> (8 * i)) & 255U);
}

// Repack existing physical sections, independently updating lengths, offsets and CRCs. The
// malformed payload is never passed through a Writer that could normalize or reject it first.
auto repack(const Bytes& base, std::string_view tag, const Bytes& payload, const gp::Digest& digest)
    -> Bytes {
    const auto count = u32(base, 24);
    Bytes result(base.begin(), base.begin() + 96 + count * 32);
    std::uint32_t decoded = 0;
    for (std::size_t i = 0; i < count; ++i) {
        const auto d = 96 + i * 32;
        const auto code = std::string_view{reinterpret_cast<const char*>(base.data() + d), 4};
        const auto offset = u32(base, d + 8), size = u32(base, d + 12);
        REQUIRE(offset + size <= base.size());
        auto bytes = code == tag ? std::span<const std::byte>{payload}
                                 : std::span<const std::byte>{base}.subspan(offset, size);
        patch(result, d + 8, static_cast<std::uint32_t>(result.size()));
        patch(result, d + 12, static_cast<std::uint32_t>(bytes.size()));
        patch(result, d + 16, static_cast<std::uint32_t>(bytes.size()));
        patch(result, d + 24, chart::packed::crc32(bytes));
        result.insert(result.end(), bytes.begin(), bytes.end());
        decoded += static_cast<std::uint32_t>(bytes.size());
    }
    patch(result, 16, static_cast<std::uint32_t>(result.size()));
    patch(result, 76, decoded);
    for (std::size_t i = 0; i < digest.size(); ++i)
        result[32 + i] = std::byte{digest[i]};
    patch(result, 92, chart::packed::crc32(std::span<const std::byte>{result}.first(92)));
    return result;
}

struct Carriers {
    Bytes capsule;
    std::string graph;
};
void replaceGraphMember(std::string& graph, std::string_view key, std::string_view value) {
    const auto prefix = "\"" + std::string{key} + "\":\"";
    const auto begin = graph.find(prefix);
    REQUIRE(begin != std::string::npos);
    const auto start = begin + prefix.size();
    const auto end = graph.find('"', start);
    REQUIRE(end != std::string::npos);
    graph.replace(start, end - start, value);
}

auto replacePayload(const gp::CompiledCapsule& p, const Fixture& f, std::string_view tag,
                    Bytes bytes, bool refreshDigest = true, bool corruptDigest = false)
    -> Carriers {
    auto sections = payloads(p, f);
    auto section = std::ranges::find(sections, tag, &gp::detail::EncodedSection::tag);
    REQUIRE(section != sections.end());
    section->bytes = bytes;
    auto digest = refreshDigest ? digestFor(p, f, sections) : p.compiledDigest;
    if (corruptDigest)
        digest[0] ^= 1;
    const std::map<std::string_view, std::string_view> names{
        {"SCN1", "scenePayload"},  {"BHV1", "behaviorPayload"}, {"ANI1", "animationPayload"},
        {"TIM1", "timingPayload"}, {"JPR1", "preparedPayload"}, {"RES1", "resourcePayload"}};
    auto graph = f.graph;
    replaceGraphMember(graph, names.at(tag), hex(bytes));
    replaceGraphMember(graph, "semanticIdentity", core::detail::sha256Hex(digest));
    return {repack(f.capsule, tag, bytes, digest), std::move(graph)};
}
void checkRejected(const Fixture& f, const Carriers& carriers, std::string_view binaryCode,
                   std::string_view graphCode, std::string_view reason, std::string_view path) {
    auto binary = reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits);
    REQUIRE_FALSE(binary);
    CHECK(binary.error().code() == binaryCode);
    CHECK(contextValue(binary.error(), "reason") == reason);
    CHECK(contextValue(binary.error(), "fieldPath") == path);
    checkReaderContext(binary.error(), "capsule.5");
    auto graph = reader::decodeCompiledGraph(carriers.graph, f.context, f.graphReader, f.limits);
    REQUIRE_FALSE(graph);
    CHECK(graph.error().code() == graphCode);
    CHECK(contextValue(graph.error(), "reason") == reason);
    CHECK(contextValue(graph.error(), "fieldPath") == path);
    checkReaderContext(graph.error(), "graph.2");
}

void checkRequirementBudget(const core::Error& error, std::string_view encoding) {
    CHECK(error.code() == "capability.budget_insufficient");
    CHECK(contextValue(error, "category") == "budget_exceeded");
    CHECK(contextValue(error, "reason") == "limit_exceeded");
    CHECK(contextValue(error, "fieldPath") == "/limits/maxRequirements");
    CHECK(contextValue(error, "budgetId") == "prepare.maxRequirements");
    CHECK(contextValue(error, "limit") == "0");
    CHECK(contextValue(error, "requiredAtLeast") == "1");
    CHECK(contextValue(error, "encoding") == encoding);
    CHECK(contextValue(error, "severity") == "error");
    CHECK(contextValue(error, "faulted") == "false");
}

enum class Gph0Profile { normalization, execution };
constexpr std::string_view normalizationToken = "gameplay.normalization.beat-us.v1";
constexpr std::string_view executionToken = "gameplay.execution.beat-us.v1";
constexpr std::string_view normalizationProjection =
    "cxgp2:042100000067616d65706c61792e6e6f726d616c697a6174696f6e2e626561742d75732e7631";
// Kind 13, subdomain 4, followed by a zero u32 text length.
constexpr auto emptyNormalizationProjection = "cxgp2:0400000000";

void clearProfile(judgement::GraphRow& gph0, Gph0Profile profile) {
    if (profile == Gph0Profile::normalization) {
        gph0.at(4) = std::string{};
        gph0.at(5) = judgement::GraphReference{13, emptyNormalizationProjection};
    } else {
        gph0.back() = std::string{};
    }
}

auto capsuleSection(const Bytes& capsule, std::string_view tag) -> Bytes {
    for (std::size_t i = 0; i < u32(capsule, 24); ++i) {
        const auto d = 96 + i * 32;
        const auto name = std::string_view{reinterpret_cast<const char*>(capsule.data() + d), 4};
        if (name == tag) {
            const auto offset = u32(capsule, d + 8), size = u32(capsule, d + 12);
            REQUIRE(offset + size <= capsule.size());
            return {capsule.begin() + offset, capsule.begin() + offset + size};
        }
    }
    FAIL("Missing Capsule5 fixture section " << tag);
}

void clearCarrierProfile(Carriers& carriers, Gph0Profile profile, const gp::Digest& digest) {
    auto gph0 = capsuleSection(carriers.capsule, "GPH0");
    auto strings = capsuleSection(carriers.capsule, "STR0");
    // The golden dictionary already has an empty STR0 entry at index zero. Both GPH0 token
    // indices fit in a single ULEB byte, so the framed GPH0 length stays the same.
    REQUIRE(u32(strings, 8) == 0);
    REQUIRE(u32(strings, 12) == 0);
    if (profile == Gph0Profile::normalization) {
        constexpr std::size_t normalizationIndexOffset = 20;
        REQUIRE(gph0.at(normalizationIndexOffset) == std::byte{27});
        gph0[normalizationIndexOffset] = std::byte{0};

        // Replace the text behind the existing kind-13/subdomain-4 REF0 entry. The subdomain
        // keeps its sorted position, so the REF0 and STR0 indices stay unchanged.
        constexpr std::size_t projectionIndex = 16;
        const auto count = u32(strings, 0);
        REQUIRE(count > projectionIndex);
        const auto stringData = 8 + 4 * (static_cast<std::size_t>(count) + 1);
        const auto first = stringData + u32(strings, 8 + 4 * projectionIndex);
        const auto last = stringData + u32(strings, 12 + 4 * projectionIndex);
        REQUIRE(first <= last);
        REQUIRE(last <= strings.size());
        REQUIRE(std::string_view(reinterpret_cast<const char*>(strings.data() + first),
                                 last - first) == normalizationProjection);
        const std::string_view emptyProjection = emptyNormalizationProjection;
        const auto removed =
            static_cast<std::uint32_t>(normalizationProjection.size() - emptyProjection.size());
        std::ranges::copy(std::as_bytes(std::span{emptyProjection}), strings.begin() + first);
        strings.erase(strings.begin() + last - removed, strings.begin() + last);
        patch(strings, 4, u32(strings, 4) - removed);
        for (std::size_t i = projectionIndex + 1; i <= count; ++i)
            patch(strings, 8 + 4 * i, u32(strings, 8 + 4 * i) - removed);
        carriers.capsule = repack(carriers.capsule, "STR0", strings, digest);
    } else {
        REQUIRE(gph0.back() == std::byte{26});
        gph0.back() = std::byte{0};
    }
    carriers.capsule = repack(carriers.capsule, "GPH0", gph0, digest);

    const auto replaceToken = [&](std::string_view token, std::string_view replacement) {
        const auto quoted = "\"" + std::string{token} + "\"";
        const auto start = carriers.graph.find("\"GPH0\":[");
        const auto end = carriers.graph.find(']', start);
        const auto at = carriers.graph.find(quoted, start);
        REQUIRE(start != std::string::npos);
        REQUIRE(end != std::string::npos);
        REQUIRE(at < end);
        carriers.graph.replace(at + 1, token.size(), replacement);
    };
    if (profile == Gph0Profile::normalization) {
        replaceToken(normalizationToken, "");
        replaceToken(normalizationProjection, emptyNormalizationProjection);
    } else {
        replaceToken(executionToken, "");
    }
    replaceGraphMember(carriers.graph, "semanticIdentity", core::detail::sha256Hex(digest));
}

struct SourceFixture {
    std::string source;
    std::vector<chart::ProjectDocument> documents;
    std::vector<gp::CompiledAssetInput> assets;

    SourceFixture() {
        const auto tests = std::filesystem::path{__FILE__}.parent_path();
        source = readText(tests / "fixtures/presentation_source_twin.chart.json");
        documents = {
            {"templates/core.cxt", readText(tests / "fixtures/core_twin_module.cxt.json")},
            {"templates/move-y.cxt", readText(tests / "fixtures/presentation_twin.cxt.json")}};
        const auto root =
            tests.parent_path() / "fixtures/chart_format_update/cfu_f_reference_project/assets";
        auto index =
            take(json::parse(readText(root / "cuexis.asset-index.json"), {1 << 20, 64, 1 << 16}));
        for (const auto& entry : *index.find("assets")->array()) {
            const auto& type = *entry.find("type")->string();
            auto kind = type == "mesh"      ? gp::ResourceAssetType::mesh
                        : type == "texture" ? gp::ResourceAssetType::texture
                                            : gp::ResourceAssetType::material;
            std::vector<std::string> dependencies;
            for (const auto& id : *entry.find("dependencies")->array())
                dependencies.push_back(*id.string());
            auto data = readText(root / *entry.find("source")->string());
            assets.push_back({*entry.find("id")->string(), kind, "main",
                              *entry.find("source")->string(), std::move(dependencies), data.size(),
                              core::detail::sha256(std::as_bytes(std::span{data}))});
        }
    }
    auto compile(const Fixture& f) const -> core::Result<gp::CompiledCapsule> {
        return gp::compilePreparedArtifact(source, {f.context, documents, assets, {}}, f.limits);
    }
};

void changeEntryId(gp::CompiledCapsule& p, std::size_t i) {
    const std::string oldId = "chart.entry.one", newId = "chart.entry.two";
    const auto oldHex = hex(std::as_bytes(std::span{oldId}));
    const auto newHex = hex(std::as_bytes(std::span{newId}));
    auto& row = p.rows.gpr0.at(i);
    REQUIRE(std::get<std::string>(row.at(3)) == oldId);
    row[3] = newId;
    unsigned mirrors = 0;
    for (auto& atom : row) {
        if (auto* reference = std::get_if<judgement::GraphReference>(&atom)) {
            const auto offset = reference->token.find(oldHex);
            if (offset != std::string::npos) {
                reference->token.replace(offset, oldHex.size(), newHex);
                ++mirrors;
            }
        }
    }
    REQUIRE(mirrors == 2);
    p.owners.at(i).requirement.chartEntryId = newId;
}

// Deliberately write malformed order without using the production validating visitor.
auto uncheckedScore(const judgement::PreparedNormalizedScore& score) -> Bytes {
    chart::packed::ByteWriter w;
    const auto text = [&](std::string_view s) {
        w.writeU32(static_cast<std::uint32_t>(s.size()));
        w.writeBytes(std::as_bytes(std::span{s}));
    };
    const auto count = [&](const auto& values) {
        w.writeU32(static_cast<std::uint32_t>(values.size()));
    };
    text(score.mode.id);
    w.writeU32(score.mode.total);
    w.writeU32(score.mode.mj);
    w.writeU32(score.mode.mc);
    w.writeU8(static_cast<std::uint8_t>(score.mode.onExhausted));
    count(score.mode.comboRewards);
    for (const auto& r : score.mode.comboRewards) {
        w.writeU32(r.from);
        w.writeU64(r.rewardAtFrom);
        w.writeU32(r.slope);
    }
    count(score.mode.rules);
    for (const auto& r : score.mode.rules) {
        w.writeU8(static_cast<std::uint8_t>(r.phase));
        w.writeU8(static_cast<std::uint8_t>(r.outcome));
        w.writeU8(r.grade.has_value());
        if (r.grade)
            text(*r.grade);
        w.writeU8(r.qualifies);
        w.writeU64(r.judgePoints);
        w.writeU8(static_cast<std::uint8_t>(r.combo));
    }
    count(score.gradeTables);
    for (const auto& t : score.gradeTables) {
        text(t.id);
        w.writeU64(static_cast<std::uint64_t>(t.exactStart));
        w.writeU64(static_cast<std::uint64_t>(t.exactEnd));
        count(t.intervals);
        for (const auto& i : t.intervals) {
            w.writeU64(static_cast<std::uint64_t>(i.start));
            w.writeU64(static_cast<std::uint64_t>(i.end));
            text(i.grade);
        }
    }
    count(score.units);
    for (const auto& u : score.units) {
        count(u.phaseIndices);
        for (auto i : u.phaseIndices)
            w.writeU32(i);
    }
    w.writeU64(score.basis.jMax);
    w.writeU64(score.basis.cMax);
    return std::move(w).takeBytes();
}
} // namespace

TEST_CASE("compiled Readers retain early CRC and duplicate-key diagnostics",
          "[compiled-artifact][pa04][rr-f550]") {
    Fixture f;
    SECTION("Capsule header CRC precedes a changed revision") {
        // The revision is covered by the existing CRC. Leave that CRC untouched.
        REQUIRE(f.capsule.at(88) == std::byte{5});
        f.capsule[88] = std::byte{4};
        auto result = reader::decodeCompiledCapsule(f.capsule, f.context, f.limits);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "packed.header.crc");
        checkReaderContext(result.error(), "capsule.5");
    }
    SECTION("Graph duplicate root key preserves the JSON source code") {
        constexpr std::string_view firstMember = R"({"format":"cuexis.gameplay-graph",)";
        REQUIRE(f.graph.starts_with(firstMember));
        f.graph.insert(firstMember.size(), R"("format":"cuexis.gameplay-graph",)");
        auto result = reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "graph.structure.duplicate_key");
        CHECK(contextValue(result.error(), "sourceCode") == "json.parse.duplicate_key");
        checkReaderContext(result.error(), "graph.2");
    }
    SECTION("Graph syntax error retains the parser byte offset") {
        constexpr std::string_view firstMember = R"({"format":"cuexis.gameplay-graph",)";
        REQUIRE(f.graph.starts_with(firstMember));
        f.graph.insert(firstMember.size(), "!");
        auto result = reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "json.parse.syntax_error");
        CHECK(contextValue(result.error(), "byte_offset") ==
              std::to_string(firstMember.size() + 1));
        checkReaderContext(result.error(), "graph.2");
    }
}

TEST_CASE("compiled Readers retain the carrier or external digest failure source",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto product = f.decode();
    auto changed = product.compiledDigest;
    changed[0] ^= 1;
    REQUIRE(take(reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits))
                .compiledDigest == product.compiledDigest);

    SECTION("wrong independent expected digest precedes normalization mismatch") {
        f.context.expectedCompiledDigest = changed;
        f.context.identities.session.normalizationProfileToken = "normalization.other";
        auto packed = reader::decodeCompiledCapsule(f.capsule, f.context, f.limits);
        REQUIRE_FALSE(packed);
        checkIdentityError(packed.error(), "packed.identity.mismatch", "/semanticIdentity");
        checkReaderContext(packed.error(), "capsule.5");
        auto graph = reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(graph);
        checkIdentityError(graph.error(), "graph.identity.mismatch",
                           "/entry/compiledSemanticIdentity");
        checkReaderContext(graph.error(), "graph.2");
    }
    SECTION("wrong carrier digest precedes wrong expected digest and execution mismatch") {
        auto wrongExpected = product.compiledDigest;
        wrongExpected[1] ^= 1;
        f.context.expectedCompiledDigest = wrongExpected;
        f.context.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
        const auto sections = payloads(product, f);
        const auto timing = std::ranges::find(sections, "TIM1", &gp::detail::EncodedSection::tag);
        REQUIRE(timing != sections.end());
        const auto carriers = replacePayload(product, f, "TIM1", timing->bytes, false, true);
        auto packed = reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits);
        REQUIRE_FALSE(packed);
        checkIdentityError(packed.error(), "packed.identity.mismatch", "/header/semanticIdentity");
        checkReaderContext(packed.error(), "capsule.5");
        const auto digest = core::detail::sha256Hex(product.compiledDigest);
        const auto offset = f.graph.find(digest);
        REQUIRE(offset != std::string::npos);
        f.graph.replace(offset, digest.size(), core::detail::sha256Hex(changed));
        auto graph = reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(graph);
        checkIdentityError(graph.error(), "graph.identity.mismatch", "/semanticIdentity");
        checkReaderContext(graph.error(), "graph.2");
    }
}

TEST_CASE("compiled Readers compare host profiles with the authored GPH0",
          "[compiled-artifact][pa06]") {
    Fixture f;
    SourceFixture source;
    f.context.identities.session.normalizationProfileToken = "normalization.one";
    f.context.identities.engine.executionProfileToken = "gameplay.execution.beat-us.v1";
    const auto product = take(source.compile(f));
    REQUIRE(std::get<std::string>(product.rows.gph0.at(4)) == "normalization.one");
    REQUIRE(product.gameplay.records().executionProfile == "gameplay.execution.beat-us.v1");
    const auto capsule = take(gp::encodeCompiledCapsule(product, f.limits));
    const auto graph = take(gp::encodeCompiledGraph(product, f.graphWriter, f.limits));
    f.context.expectedCompiledDigest = product.compiledDigest;

    for (const bool binary : {true, false}) {
        DYNAMIC_SECTION((binary ? "Capsule5" : "Graph2")) {
            const auto read = [&](const gp::CompiledDecodeContext& ctx) {
                return binary ? reader::decodeCompiledCapsule(capsule, ctx, f.limits)
                              : reader::decodeCompiledGraph(graph, ctx, f.graphReader, f.limits);
            };
            const auto matching = take(read(f.context));
            CHECK(matching.gameplay.identity() == product.gameplay.identity());
            CHECK(std::get<std::string>(matching.rows.gph0.at(4)) == "normalization.one");
            CHECK(matching.gameplay.records().executionProfile == "gameplay.execution.beat-us.v1");
            const auto checkMismatch = [&](const auto& result, std::string_view path,
                                           std::string_view expected, std::string_view actual) {
                REQUIRE_FALSE(result);
                CHECK(result.error().code() == "judgement.execution.relation_invalid");
                CHECK(contextValue(result.error(), "reason") == "token_mismatch");
                CHECK(contextValue(result.error(), "fieldPath") == path);
                CHECK(contextValue(result.error(), "expected") == expected);
                CHECK(contextValue(result.error(), "actual") == actual);
            };
            auto wrongNormalization = f.context;
            wrongNormalization.identities.session.normalizationProfileToken =
                "gameplay.normalization.beat-us.v1";
            checkMismatch(read(wrongNormalization), "/GPH0/normalizationProfileToken",
                          "normalization.one", "gameplay.normalization.beat-us.v1");
            auto rpaHost = f.context;
            rpaHost.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
            rpaHost.identities.engine.factSemanticRevision = "fact.semantic.rpa.v1";
            rpaHost.identities.engine.lateAlgorithmToken = "late.window.batch.v1";
            checkMismatch(read(rpaHost), "/GPH0/executionProfile", "gameplay.execution.beat-us.v1",
                          "gameplay.execution.t4-k4.rpa.v1");

            auto emptyExecution = f.context;
            emptyExecution.identities.engine.executionProfileToken = std::string{};
            checkMismatch(read(emptyExecution), "/GPH0/executionProfile",
                          "gameplay.execution.beat-us.v1", "");

            auto offline = f.context;
            offline.identities.engine.executionProfileToken.reset();
            REQUIRE(read(offline));
            auto otherLoadout = f.context;
            otherLoadout.identities.session.loadoutToken = "other-host-loadout";
            const auto loaded = take(read(otherLoadout));
            CHECK(loaded.gameplay.identity() != matching.gameplay.identity());
            CHECK(loaded.compiledDigest == product.compiledDigest);
            CHECK(take(gp::encodeCompiledCapsule(loaded, f.limits)) == capsule);
            CHECK(take(gp::encodeCompiledGraph(loaded, f.graphWriter, f.limits)) == graph);
        }
    }
}

TEST_CASE("compiled Readers reject empty GPH0 profile tokens before digest and timing relations",
          "[compiled-artifact][pa04]") {
    Fixture f;
    f.context.identities.engine.executionProfileToken = executionToken;
    auto product = f.decode();
    const auto originalDigest = product.compiledDigest;
    CHECK(take(reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits))
              .compiledDigest == originalDigest);

    auto profile = Gph0Profile::normalization;
    std::string_view path = "/GPH0/normalizationProfileToken";
    SECTION("normalization with a matching empty projection and host token") {
        f.context.identities.session.normalizationProfileToken.clear();
    }
    SECTION("execution with a matching explicitly empty host token") {
        profile = Gph0Profile::execution;
        path = "/GPH0/executionProfile";
        f.context.identities.engine.executionProfileToken = std::string{};
    }

    auto sections = payloads(product, f);
    auto timingSection =
        std::ranges::find(sections, std::string_view{"TIM1"}, &gp::detail::EncodedSection::tag);
    REQUIRE(timingSection != sections.end());
    auto timing = take(gp::detail::decodeTimingPayload(timingSection->bytes, f.limits));
    timing.offsetUs += 1;
    auto badTiming = take(gp::detail::encodeTimingPayload(timing, f.limits));
    auto withTimingMismatch = replacePayload(product, f, "TIM1", badTiming);

    clearProfile(product.rows.gph0, profile);
    const auto digest = digestFor(product, f, sections);
    REQUIRE(digest != originalDigest);
    Carriers carriers{f.capsule, f.graph};
    clearCarrierProfile(carriers, profile, digest);
    for (const auto& expectedDigest : {digest, originalDigest}) {
        CAPTURE(expectedDigest == digest);
        f.context.expectedCompiledDigest = expectedDigest;
        checkRejected(f, carriers, "packed.requirements.invalid", "graph.structure.invalid",
                      "scalar_invalid", path);
    }

    INFO("TIM1 offset also differs from TIME");
    timingSection->bytes = std::move(badTiming);
    const auto combinedDigest = digestFor(product, f, sections);
    clearCarrierProfile(withTimingMismatch, profile, combinedDigest);
    f.context.expectedCompiledDigest = combinedDigest;
    checkRejected(f, withTimingMismatch, "packed.requirements.invalid", "graph.structure.invalid",
                  "scalar_invalid", path);
}

TEST_CASE("compiled Writers reject empty GPH0 profile tokens with an updated digest",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto product = f.decode();
    const auto originalDigest = product.compiledDigest;
    auto profile = Gph0Profile::normalization;
    std::string_view path = "/GPH0/normalizationProfileToken";
    SECTION("normalization") {}
    SECTION("execution") {
        profile = Gph0Profile::execution;
        path = "/GPH0/executionProfile";
    }
    clearProfile(product.rows.gph0, profile);
    product.compiledDigest = digestFor(product, f, payloads(product, f));
    REQUIRE(product.compiledDigest != originalDigest);

    const auto check = [&](const auto& rejected, std::string_view code) {
        CAPTURE(code);
        CHECK_FALSE(rejected);
        if (!rejected) {
            CHECK(rejected.error().code() == code);
            CHECK(contextValue(rejected.error(), "reason") == "scalar_invalid");
            CHECK(contextValue(rejected.error(), "fieldPath") == path);
        }
    };
    check(gp::encodeCompiledCapsule(product, f.limits), "packed.requirements.invalid");
    check(gp::encodeCompiledGraph(product, f.graphWriter, f.limits), "graph.structure.invalid");
}

TEST_CASE("compiled Writers reject a stale held digest before emitting either carrier",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto product = f.decode();
    REQUIRE(take(gp::encodeCompiledCapsule(product, f.limits)) == f.capsule);
    REQUIRE(take(gp::encodeCompiledGraph(product, f.graphWriter, f.limits)) == f.graph);
    SECTION("held digest changed") {
        product.compiledDigest[0] ^= 1;
    }
    SECTION("legal content changed while held digest stays stale") {
        REQUIRE_FALSE(product.presentation.scene.framings.empty());
        product.presentation.scene.framings.front().verticalScale += 0.25;
    }
    auto packed = gp::encodeCompiledCapsule(product, f.limits);
    CHECK_FALSE(packed);
    if (!packed)
        checkIdentityError(packed.error(), "packed.identity.mismatch", "/header/semanticIdentity");
    auto graph = gp::encodeCompiledGraph(product, f.graphWriter, f.limits);
    CHECK_FALSE(graph);
    if (!graph)
        checkIdentityError(graph.error(), "graph.identity.mismatch", "/semanticIdentity");
}

TEST_CASE("compiled Readers prioritize structural and relation failures over digest failures",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto p = f.decode();
    SECTION("structural enum failure precedes bad carrier and expected") {
        auto sections = payloads(p, f);
        auto bytes =
            std::ranges::find(sections, std::string_view{"BHV1"}, &gp::detail::EncodedSection::tag)
                ->bytes;
        REQUIRE(u32(bytes, 0) > 0);
        const auto kindOffset = 8 + u32(bytes, 4);
        REQUIRE(bytes.at(kindOffset) == std::byte{2});
        bytes[kindOffset] = std::byte{1};
        f.context.expectedCompiledDigest = p.compiledDigest;
        auto carriers = replacePayload(p, f, "BHV1", bytes, true, true);
        checkRejected(f, carriers, "packed.requirements.invalid", "graph.structure.invalid",
                      "invalid_enum", "/BHV1");
    }
    SECTION("missing independent Behavior anchor precedes bad digest") {
        auto sections = payloads(p, f);
        const auto& bytes =
            std::ranges::find(sections, std::string_view{"TIM1"}, &gp::detail::EncodedSection::tag)
                ->bytes;
        auto timing = take(gp::detail::decodeTimingPayload(bytes, f.limits));
        const auto key =
            p.presentation.behavior.definitions.at(0).stepTracks.at(0).steps.at(0).beat;
        REQUIRE(key != timing::RationalBeat::zero());
        REQUIRE(std::erase_if(timing.anchors, [&](const auto& a) { return a.beat == key; }) == 1);
        f.context.expectedCompiledDigest = p.compiledDigest;
        auto carriers = replacePayload(
            p, f, "TIM1", take(gp::detail::encodeTimingPayload(timing, f.limits)), true, true);
        checkRejected(f, carriers, "judgement.execution.relation_invalid",
                      "judgement.execution.relation_invalid", "anchor_missing", "/TIM1/anchors");
    }
    SECTION("Capsule5 TIM1 directory record count precedes explicit host mismatch") {
        const auto count = u32(f.capsule, 24);
        bool patched = false;
        for (std::size_t i = 0; i < count; ++i) {
            const auto directoryOffset = 96 + 32 * i;
            const auto* tag = reinterpret_cast<const char*>(f.capsule.data() + directoryOffset);
            if (std::string_view{tag, 4} == "TIM1") {
                REQUIRE(u32(f.capsule, directoryOffset + 20) == 1);
                patch(f.capsule, directoryOffset + 20, 2);
                patched = true;
                break;
            }
        }
        REQUIRE(patched);
        f.context.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
        auto rejected = reader::decodeCompiledCapsule(f.capsule, f.context, f.limits);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "packed.requirements.invalid");
        CHECK(rejected.error().message() == "payload record count mismatch");
        CHECK(contextValue(rejected.error(), "fieldPath") == "directory.records");
    }
    SECTION("valid content change reaches digest check") {
        auto scene = p.presentation.scene;
        REQUIRE_FALSE(scene.framings.empty());
        scene.framings.front().verticalScale += 0.25;
        auto bytes = take(gp::detail::encodeScenePayload(scene, f.limits));
        auto accepted = replacePayload(p, f, "SCN1", bytes);
        REQUIRE(reader::decodeCompiledCapsule(accepted.capsule, f.context, f.limits));
        REQUIRE(reader::decodeCompiledGraph(accepted.graph, f.context, f.graphReader, f.limits));
        auto stale = replacePayload(p, f, "SCN1", bytes, false);
        auto binary = reader::decodeCompiledCapsule(stale.capsule, f.context, f.limits);
        REQUIRE_FALSE(binary);
        checkIdentityError(binary.error(), "packed.identity.mismatch", "/header/semanticIdentity");
        auto graph = reader::decodeCompiledGraph(stale.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(graph);
        checkIdentityError(graph.error(), "graph.identity.mismatch", "/semanticIdentity");
    }
}

TEST_CASE("compiled Readers quantify row budgets before reserve and accept the exact cap",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto p = f.decode();
    const auto count = p.presentation.behavior.definitions.size();
    REQUIRE(count > 0);
    f.limits.chart.maxBehaviors = count;
    REQUIRE(reader::decodeCompiledCapsule(f.capsule, f.context, f.limits));
    REQUIRE(reader::decodeCompiledGraph(f.graph, f.context, f.graphReader, f.limits));
    auto sections = payloads(p, f);
    auto bytes =
        std::ranges::find(sections, std::string_view{"BHV1"}, &gp::detail::EncodedSection::tag)
            ->bytes;
    std::uint32_t required{};
    SECTION("UINT32_MAX count with short payload") {
        required = UINT32_MAX;
    }
    SECTION("first count beyond effective cap") {
        required = static_cast<std::uint32_t>(count + 1);
    }
    patch(bytes, 0, required);
    auto carriers = replacePayload(p, f, "BHV1", bytes);
    const auto verify = [&](const core::Error& error) {
        CHECK(error.code() == "capability.budget_insufficient");
        CHECK(contextValue(error, "reason") == "limit_exceeded");
        CHECK(contextValue(error, "fieldPath") == "/BHV1/definitions");
        CHECK(contextValue(error, "budgetId") == "chart.maxBehaviors");
        CHECK(contextValue(error, "limit") == std::to_string(count));
        CHECK(contextValue(error, "requiredAtLeast") == std::to_string(required));
    };
    auto binary = reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits);
    REQUIRE_FALSE(binary);
    verify(binary.error());
    checkReaderContext(binary.error(), "capsule.5");
    auto graph = reader::decodeCompiledGraph(carriers.graph, f.context, f.graphReader, f.limits);
    REQUIRE_FALSE(graph);
    verify(graph.error());
    checkReaderContext(graph.error(), "graph.2");
}

TEST_CASE("compiled Readers enforce measured maxRequirements before relations and identity",
          "[compiled-artifact][pa04][rr-f549]") {
    Fixture f;
    f.context.identities.engine.executionProfileToken = executionToken;
    const auto product = f.decode();
    REQUIRE(product.gameplay.requirements().size() == 1);

    for (const bool binary : {true, false}) {
        DYNAMIC_SECTION((binary ? "Capsule5" : "Graph2")) {
            Carriers carriers{f.capsule, f.graph};
            std::string_view controlCode, controlReason, controlPath;
            SECTION("capacity alone and exact cap") {}
            SECTION("independent host execution profile mismatch") {
                f.context.identities.engine.executionProfileToken =
                    "gameplay.execution.t4-k4.rpa.v1";
                controlCode = "judgement.execution.relation_invalid";
                controlReason = "token_mismatch";
                controlPath = "/GPH0/executionProfile";
            }
            SECTION("independent carrier digest mismatch") {
                auto digest = product.compiledDigest;
                digest.front() ^= 1;
                for (std::size_t i = 0; i < digest.size(); ++i)
                    carriers.capsule[32 + i] = std::byte{digest[i]};
                patch(carriers.capsule, 92,
                      chart::packed::crc32(std::span<const std::byte>{carriers.capsule}.first(92)));
                replaceGraphMember(carriers.graph, "semanticIdentity",
                                   core::detail::sha256Hex(digest));
                controlCode = binary ? "packed.identity.mismatch" : "graph.identity.mismatch";
                controlReason = "compiled_digest_mismatch";
                controlPath = binary ? "/header/semanticIdentity" : "/semanticIdentity";
            }
            SECTION("independent TIM1 offset mismatch") {
                auto timing = take(
                    gp::detail::decodeTimingPayload(capsuleSection(f.capsule, "TIM1"), f.limits));
                ++timing.offsetUs;
                carriers = replacePayload(product, f, "TIM1",
                                          take(gp::detail::encodeTimingPayload(timing, f.limits)));
                controlCode = "judgement.execution.relation_invalid";
                controlReason = "timing_source_mismatch";
                controlPath = "/TIM1/offsetUs";
            }

            const auto read = [&] {
                return binary ? reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits)
                              : reader::decodeCompiledGraph(carriers.graph, f.context,
                                                            f.graphReader, f.limits);
            };
            using RequirementLimit = decltype(f.context.prepareLimits.maxRequirements);
            f.context.prepareLimits.maxRequirements = RequirementLimit::measured(1);
            const auto control = read();
            if (controlCode.empty()) {
                REQUIRE(control);
                CHECK(control->gameplay.requirements().size() == 1);
            } else {
                REQUIRE_FALSE(control);
                CHECK(control.error().code() == controlCode);
                CHECK(contextValue(control.error(), "reason") == controlReason);
                CHECK(contextValue(control.error(), "fieldPath") == controlPath);
            }

            f.context.prepareLimits.maxRequirements = RequirementLimit::measured(0);
            const auto rejected = read();
            REQUIRE_FALSE(rejected);
            checkRequirementBudget(rejected.error(), binary ? "capsule.5" : "graph.2");
        }
    }
}

TEST_CASE("compiled Readers check payload structure before measured maxRequirements",
          "[compiled-artifact][pa04][rr-f549][rr-f549-order]") {
    Fixture f;
    const auto product = f.decode();
    Carriers carriers;
    std::string_view reason = "length_invalid";
    std::string_view path;
    SECTION("JPR1 trailing bytes win over reversed RES1 uses") {
        auto res = capsuleSection(f.capsule, "RES1");
        REQUIRE(u32(res, 0) >= 2);
        constexpr std::size_t first = 4;
        const auto second = first + 4 + u32(res, first) + 1;
        const auto end = second + 4 + u32(res, second) + 1;
        REQUIRE(end <= res.size());
        std::rotate(res.begin() + first, res.begin() + second, res.begin() + end);
        carriers = replacePayload(product, f, "RES1", std::move(res), false);
        auto bytes = capsuleSection(f.capsule, "JPR1");
        bytes.push_back(std::byte{});
        carriers.capsule = repack(carriers.capsule, "JPR1", bytes, product.compiledDigest);
        replaceGraphMember(carriers.graph, "preparedPayload", hex(bytes));
        path = "/JPR1";
    }
    SECTION("SCN1 flag count differs from canonical entities") {
        auto bytes = capsuleSection(f.capsule, "SCN1");
        const auto& scene = product.presentation.scene;
        REQUIRE(scene.entities.size() == product.chart.entities.size());
        REQUIRE_FALSE(scene.entities.empty());
        REQUIRE_FALSE(scene.entities.back().noteBeat);
        const auto entityCount =
            1 + (scene.defaultTransform ? 28 : 0) + 4 + 16 * scene.framings.size();
        REQUIRE(u32(bytes, entityCount) == scene.entities.size());
        const auto reducedCount = u32(bytes, entityCount) - 1;
        patch(bytes, entityCount, reducedCount);
        bytes.resize(bytes.size() - 2); // Remove the last flag row with no optional beat.
        carriers = replacePayload(product, f, "SCN1", std::move(bytes));
        // Keep the Capsule directory consistent with the encoded flag count.
        auto& capsule = carriers.capsule;
        const auto count = u32(capsule, 24);
        std::size_t i = 0;
        for (; i < count; ++i) {
            const auto offset = 96 + 32 * i;
            const auto* tag = reinterpret_cast<const char*>(capsule.data() + offset);
            if (std::string_view{tag, 4} == "SCN1") {
                patch(capsule, offset + 20, reducedCount);
                break;
            }
        }
        REQUIRE(i < count);
        path = "/SCN1/entities";
    }
    SECTION("ANI1 object owners are reversed") {
        auto animation = product.presentation.animation;
        REQUIRE(animation.objects.size() == 2);
        const auto first = animation.objects[0].owner;
        const auto second = animation.objects[1].owner;
        REQUIRE(first < second);
        REQUIRE(second < product.chart.entities.size());
        animation.objects.resize(1);
        const auto secondOwner =
            take(gp::detail::encodeAnimationPayload(animation, f.limits)).size();
        animation.objects.clear();
        const auto firstOwner =
            take(gp::detail::encodeAnimationPayload(animation, f.limits)).size();
        auto bytes = capsuleSection(f.capsule, "ANI1");
        REQUIRE(u32(bytes, firstOwner) == first);
        REQUIRE(u32(bytes, secondOwner) == second);
        // Keep the same programs, clips and valid ordinals. Only the owner order changes.
        patch(bytes, firstOwner, second);
        patch(bytes, secondOwner, first);
        carriers = replacePayload(product, f, "ANI1", std::move(bytes));
        reason = "row_order";
        path = "/ANI1/objects/1/owner";
    }
    using RequirementLimit = decltype(f.context.prepareLimits.maxRequirements);
    for (const auto cap : {1, 0}) {
        CAPTURE(cap);
        f.context.prepareLimits.maxRequirements = RequirementLimit::measured(cap);
        checkRejected(f, carriers, "packed.requirements.invalid", "graph.structure.invalid", reason,
                      path);
    }
}

TEST_CASE("compiled Readers reject RES1 row order before measured maxRequirements",
          "[compiled-artifact][pa04][rr-f549][rr-f549-order]") {
    Fixture f;
    const auto product = f.decode();
    REQUIRE(product.gameplay.requirements().size() == 1);
    auto bytes = capsuleSection(f.capsule, "RES1");
    const auto stringEnd = [&](std::size_t at) { return at + 4 + u32(bytes, at); };
    const auto useEnd = [&](std::size_t at) { return stringEnd(at) + 1; };
    constexpr std::size_t firstUse = 4;
    const auto useCount = u32(bytes, 0);
    REQUIRE(useCount >= 2);
    auto assetTable = firstUse;
    for (std::size_t i = 0; i < useCount; ++i)
        assetTable = useEnd(assetTable);
    const auto firstAsset = assetTable + 4;
    const auto dependencyTable = [&](std::size_t at) {
        return stringEnd(stringEnd(stringEnd(at) + 1)); // id, type, rootId, logicalSource
    };
    const auto assetEnd = [&](std::size_t at) {
        const auto deps = dependencyTable(at);
        auto afterDeps = deps + 4;
        for (std::size_t i = 0; i < u32(bytes, deps); ++i)
            afterDeps = stringEnd(afterDeps);
        return afterDeps + 8 + 32; // byteCount and SHA-256
    };
    const auto swapRows = [&](std::size_t first, std::size_t second, std::size_t end) {
        REQUIRE(end <= bytes.size());
        std::rotate(bytes.begin() + first, bytes.begin() + second, bytes.begin() + end);
    };
    using RequirementLimit = decltype(f.context.prepareLimits.maxRequirements);
    std::string_view path;
    SECTION("uses") {
        const auto secondUse = useEnd(firstUse);
        swapRows(firstUse, secondUse, useEnd(secondUse));
        path = "/RES1/uses/1/assetId";
    }
    SECTION("assets") {
        REQUIRE(u32(bytes, assetTable) >= 2);
        const auto secondAsset = assetEnd(firstAsset);
        swapRows(firstAsset, secondAsset, assetEnd(secondAsset));
        path = "/RES1/assets/1/id";
    }
    SECTION("dependencies") {
        auto resources = product.resources;
        REQUIRE(resources.assets.size() >= 3);
        resources.assets[0].dependencies = {resources.assets[1].id, resources.assets[2].id};
        // Add canonical dependencies in a valid control, then swap only their wire rows.
        bytes = take(gp::detail::encodeResourcePayload(resources, f.limits));
        const auto control = replacePayload(product, f, "RES1", bytes);
        f.context.prepareLimits.maxRequirements = RequirementLimit::measured(1);
        REQUIRE(reader::decodeCompiledCapsule(control.capsule, f.context, f.limits));
        REQUIRE(reader::decodeCompiledGraph(control.graph, f.context, f.graphReader, f.limits));
        const auto deps = dependencyTable(firstAsset);
        REQUIRE(u32(bytes, deps) == 2);
        const auto first = deps + 4;
        const auto second = stringEnd(first);
        swapRows(first, second, stringEnd(second));
        path = "/RES1/assets/0/dependencies/1";
    }
    const auto carriers = replacePayload(product, f, "RES1", std::move(bytes));
    for (const auto cap : {1, 0}) {
        CAPTURE(cap);
        f.context.prepareLimits.maxRequirements = RequirementLimit::measured(cap);
        checkRejected(f, carriers, "packed.requirements.invalid", "graph.structure.invalid",
                      "row_order", path);
    }
}

TEST_CASE("compiled Readers check JPR1 relations after measured maxRequirements and TIM1",
          "[compiled-artifact][pa04][rr-f549][rr-f549-order]") {
    Fixture f;
    const auto product = f.decode();
    REQUIRE(product.gameplay.requirements().size() == 1);
    auto bytes = capsuleSection(f.capsule, "JPR1");
    const auto& row = product.gameplay.requirements().front();
    const gp::detail::PreparedPayloadBounds bounds{1, row.phases.size(), UINT64_MAX, UINT64_MAX};
    auto writerRows = take(gp::detail::decodePreparedPayload(bytes, f.limits, bounds));
    std::string_view code = "packed.requirements.invalid";
    std::string_view path = "/JPR1";
    std::string_view reason;
    SECTION("legal Bool disagrees with calculated liveness") {
        REQUIRE(row.executionProgram);
        const auto& program = *row.executionProgram;
        // The only program ends JPR1. Its live flags precede the transition count and entries.
        const auto suffix = 4 + 4 * program.transitions.size() + program.live.size();
        REQUIRE_FALSE(program.live.empty());
        REQUIRE(suffix <= bytes.size());
        const auto live = bytes.size() - suffix;
        REQUIRE(u32(bytes, live + program.live.size()) == program.transitions.size());
        REQUIRE(bytes.at(live) == std::byte{program.live.front()});
        bytes.at(live) ^= std::byte{1};
        writerRows.requirements.front().program.live.front() ^= 1;
        reason = "program_invalid";
    }
    SECTION("canonical u32 total disagrees with mj and mc") {
        const auto total = 4 + u32(bytes, 0);
        REQUIRE(u32(bytes, total) == u32(bytes, total + 4) + u32(bytes, total + 8));
        patch(bytes, total, u32(bytes, total) + 1);
        ++writerRows.score.mode.total;
        code = "judgement.execution.relation_invalid";
        reason = "score_weight_split";
        path = "";
    }
    SECTION("canonical u32 grade-table ordinal has no target") {
        const auto& score = *product.gameplay.records().normalizedScore;
        const auto count = take(gp::detail::encodeScorePayload(score, f.limits)).size();
        REQUIRE(u32(bytes, count) == 1);
        const auto body = count + 4 + 16;
        const auto phases = body + 1 + (bytes.at(body) == std::byte{1} ? 32 : 0);
        const auto measures = phases + 4 + 17 * u32(bytes, phases) + 8;
        REQUIRE(u32(bytes, measures) == 1);
        const auto presence = measures + 4 + 1;
        if (bytes.at(presence) == std::byte{}) {
            bytes.at(presence) = std::byte{1};
            bytes.insert(bytes.begin() + presence + 1, 4, std::byte{});
        }
        const auto index = static_cast<std::uint32_t>(score.gradeTables.size());
        patch(bytes, presence + 1, index);
        writerRows.requirements.front().measureTables.front().gradeTable = index;
        reason = "reference_dangling";
    }
    SECTION("canonical u32 unit phase ordinal equals the phase count") {
        auto& units = writerRows.score.units;
        REQUIRE(units.size() == 1);
        REQUIRE(units.front().phaseIndices.size() == 1);
        const auto scoreSize =
            take(gp::detail::encodeScorePayload(writerRows.score, f.limits)).size();
        // The last phase ordinal precedes the two u64 score basis fields.
        REQUIRE(scoreSize >= 28);
        const auto ordinal = scoreSize - 16 - 4;
        auto& index = units.front().phaseIndices.front();
        REQUIRE(u32(bytes, ordinal) == index);
        REQUIRE(index < bounds.phases);
        index = static_cast<std::uint32_t>(bounds.phases);
        patch(bytes, ordinal, index);
        reason = "reference_dangling";
    }
    const auto checkEagerError = [&](const auto& result) {
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == code);
        CHECK(contextValue(result.error(), "reason") == reason);
        CHECK(contextValue(result.error(), "fieldPath") == path);
    };
    checkEagerError(gp::detail::decodePreparedPayload(bytes, f.limits, bounds));
    checkEagerError(gp::detail::encodePreparedPayload(writerRows, f.limits, bounds));

    auto carriers = replacePayload(product, f, "JPR1", bytes);
    using RequirementLimit = decltype(f.context.prepareLimits.maxRequirements);
    f.context.prepareLimits.maxRequirements = RequirementLimit::measured(1);
    checkRejected(f, carriers, code, code, reason, path);

    f.context.prepareLimits.maxRequirements = RequirementLimit::measured(0);
    const auto capsule = reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits);
    REQUIRE_FALSE(capsule);
    checkRequirementBudget(capsule.error(), "capsule.5");
    const auto graph =
        reader::decodeCompiledGraph(carriers.graph, f.context, f.graphReader, f.limits);
    REQUIRE_FALSE(graph);
    checkRequirementBudget(graph.error(), "graph.2");

    f.context.prepareLimits.maxRequirements = RequirementLimit::measured(1);
    auto timing =
        take(gp::detail::decodeTimingPayload(capsuleSection(f.capsule, "TIM1"), f.limits));
    ++timing.offsetUs;
    const auto badTiming = take(gp::detail::encodeTimingPayload(timing, f.limits));
    auto sections = payloads(product, f);
    std::ranges::find(sections, "JPR1", &gp::detail::EncodedSection::tag)->bytes = bytes;
    std::ranges::find(sections, "TIM1", &gp::detail::EncodedSection::tag)->bytes = badTiming;
    const auto digest = digestFor(product, f, sections);
    carriers.capsule = repack(carriers.capsule, "TIM1", badTiming, digest);
    replaceGraphMember(carriers.graph, "timingPayload", hex(badTiming));
    replaceGraphMember(carriers.graph, "semanticIdentity", core::detail::sha256Hex(digest));
    checkRejected(f, carriers, "judgement.execution.relation_invalid",
                  "judgement.execution.relation_invalid", "timing_source_mismatch",
                  "/TIM1/offsetUs");
}

TEST_CASE("compiled logical IDs distinguish source truth from bare Reader consistency",
          "[compiled-artifact][pa04]") {
    Fixture f;
    SourceFixture source;
    f.context.identities.session.normalizationProfileToken = "normalization.one";
    SECTION("source common A with K4 B is rejected") {
        auto module = take(json::parse(source.documents.front().utf8Text, {1 << 20, 128, 1 << 16}));
        *module.find("extensions")
             ->find("cuexis.gameplay.v3")
             ->find("requirements")
             ->array()
             ->front()
             .find("identity")
             ->find("chartEntryId") = json::Value{"chart.entry.two"};
        source.documents.front().utf8Text = take(json::serialize(module));
        auto result = source.compile(f);
        REQUIRE_FALSE(result);
        CHECK(result.error().code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(result.error(), "reason") == "dangling_reference");
        CHECK(contextValue(result.error(), "fieldPath").ends_with("/identity/chartEntryId"));
    }
    SECTION("mixed self-consistent K4 IDs are a relation failure in both Readers") {
        auto p = take(source.compile(f));
        REQUIRE(p.rows.gpr0.size() == 2);
        changeEntryId(p, 1);
        p.compiledDigest = digestFor(p, f, payloads(p, f));
        auto binary = take(gp::encodeCompiledCapsule(p, f.limits));
        auto graph = take(gp::encodeCompiledGraph(p, f.graphWriter, f.limits));
        checkRejected(f, {std::move(binary), std::move(graph)},
                      "judgement.execution.relation_invalid",
                      "judgement.execution.relation_invalid", "binding_conflict",
                      "/GPR0/1/identity/chartEntryId");
    }
    SECTION("all IDs changed accepts bare reads but rejects independent original expected") {
        auto p = take(source.compile(f));
        const auto independentExpected = p.compiledDigest;
        for (std::size_t i = 0; i < p.rows.gpr0.size(); ++i)
            changeEntryId(p, i);
        p.compiledDigest = digestFor(p, f, payloads(p, f));
        REQUIRE(p.compiledDigest != independentExpected);
        auto binary = take(gp::encodeCompiledCapsule(p, f.limits));
        auto graph = take(gp::encodeCompiledGraph(p, f.graphWriter, f.limits));
        auto bareBinary = take(reader::decodeCompiledCapsule(binary, f.context, f.limits));
        auto bareGraph =
            take(reader::decodeCompiledGraph(graph, f.context, f.graphReader, f.limits));
        for (auto* decoded : {&bareBinary, &bareGraph}) {
            REQUIRE(decoded->gameplay.requirements().size() == 2);
            for (const auto& row : decoded->gameplay.requirements())
                CHECK(row.identity.chartEntryId == "chart.entry.two");
            CHECK(decoded->compiledDigest == p.compiledDigest);
        }
        f.context.expectedCompiledDigest = independentExpected;
        auto rejectedBinary = reader::decodeCompiledCapsule(binary, f.context, f.limits);
        REQUIRE_FALSE(rejectedBinary);
        checkIdentityError(rejectedBinary.error(), "packed.identity.mismatch", "/semanticIdentity");
        auto rejectedGraph = reader::decodeCompiledGraph(graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(rejectedGraph);
        checkIdentityError(rejectedGraph.error(), "graph.identity.mismatch",
                           "/entry/compiledSemanticIdentity");
    }
    SECTION("legal zero requirements need no logical ID") {
        auto value = take(json::parse(source.source, {1 << 20, 128, 1 << 16}));
        value.find("cxtInstances")->array()->clear();
        value.find("cxtImports")->array()->clear();
        source.source = take(json::serialize(value));
        auto p = take(source.compile(f));
        REQUIRE(p.rows.gpr0.empty());
        auto binary = take(gp::encodeCompiledCapsule(p, f.limits));
        auto graph = take(gp::encodeCompiledGraph(p, f.graphWriter, f.limits));
        CHECK(take(reader::decodeCompiledCapsule(binary, f.context, f.limits))
                  .gameplay.requirements()
                  .empty());
        CHECK(take(reader::decodeCompiledGraph(graph, f.context, f.graphReader, f.limits))
                  .gameplay.requirements()
                  .empty());
    }
}

TEST_CASE("compiled score payload rejects unsorted and duplicate canonical keys as row_order",
          "[compiled-artifact][pa04]") {
    Fixture f;
    auto p = f.decode();
    const auto& original = *p.gameplay.records().normalizedScore;
    const auto originalPrefix = take(gp::detail::encodeScorePayload(original, f.limits));
    REQUIRE(uncheckedScore(original) == originalPrefix);
    auto sections = payloads(p, f);
    const auto& prepared =
        std::ranges::find(sections, std::string_view{"JPR1"}, &gp::detail::EncodedSection::tag)
            ->bytes;
    const auto replaceScore = [&](const auto& score) {
        auto bytes = uncheckedScore(score);
        bytes.insert(bytes.end(), prepared.begin() + originalPrefix.size(), prepared.end());
        return replacePayload(p, f, "JPR1", std::move(bytes));
    };
    auto score = original;
    std::string_view path;
    SECTION("grade table order") {
        auto extra = score.gradeTables.at(0);
        extra.id = "zz";
        score.gradeTables.push_back(extra);
        auto control = replaceScore(score);
        REQUIRE(reader::decodeCompiledCapsule(control.capsule, f.context, f.limits));
        REQUIRE(reader::decodeCompiledGraph(control.graph, f.context, f.graphReader, f.limits));
        std::swap(score.gradeTables[0], score.gradeTables[1]);
        path = "/JPR1/score/gradeTables";
    }
    SECTION("duplicate grade table ID") {
        score.gradeTables.push_back(score.gradeTables.at(0));
        path = "/JPR1/score/gradeTables";
    }
    SECTION("interval order") {
        auto& intervals = score.gradeTables.at(0).intervals;
        REQUIRE(intervals.size() > 1);
        std::swap(intervals.front(), intervals.back());
        path = "/JPR1/score/gradeTables/intervals";
    }
    SECTION("duplicate interval start") {
        auto& intervals = score.gradeTables.at(0).intervals;
        REQUIRE(intervals.size() > 1);
        intervals[1] = intervals[0];
        path = "/JPR1/score/gradeTables/intervals";
    }
    SECTION("rule order") {
        REQUIRE(score.mode.rules.size() > 1);
        std::swap(score.mode.rules.front(), score.mode.rules.back());
        path = "/JPR1/score/rules";
    }
    SECTION("duplicate rule key") {
        REQUIRE(score.mode.rules.size() > 1);
        score.mode.rules[1] = score.mode.rules[0];
        path = "/JPR1/score/rules";
    }
    auto malformed = replaceScore(score);
    checkRejected(f, malformed, "packed.requirements.invalid", "graph.structure.invalid",
                  "row_order", path);
}

TEST_CASE("gameplay static chart rejects a non-empty REQ0 table",
          "[gameplay_packed][compiled][rr-f502]") {
    Fixture f;
    const auto canonical = f.decode();
    const auto count = u32(f.capsule, 24);
    std::size_t reqEntry = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto d = 96 + static_cast<std::size_t>(i) * 32;
        if (std::string_view{reinterpret_cast<const char*>(f.capsule.data() + d), 4} == "REQ0") {
            reqEntry = d;
            break;
        }
    }
    REQUIRE(reqEntry != 0);
    // Canonical gameplay static chart: zero records and the empty two-byte payload.
    CHECK(u32(f.capsule, reqEntry + 20) == 0U);
    CHECK(u32(f.capsule, reqEntry + 12) == 2U);
    const Bytes nonEmptyPayload{std::byte{0}, std::byte{0}, std::byte{0}};
    const auto malformed = repack(f.capsule, "REQ0", nonEmptyPayload, canonical.compiledDigest);
    const auto rejected = reader::decodeCompiledCapsule(malformed, f.context, f.limits);
    REQUIRE_FALSE(rejected);
    // The header counter gate owns this contract rule and runs before the decoder-side guard.
    CHECK(rejected.error().code() == "packed.header.invalid");
    CHECK(rejected.error().code() != "packed.identity.mismatch");
}

TEST_CASE("TT-06 TIM1 offset mutation is rejected by both carriers", "[compiled-artifact][tt06]") {
    Fixture f;
    auto product = f.decode();
    SECTION("TIM1 offset mutation") {
        auto sections = payloads(product, f);
        auto timingSection =
            std::ranges::find(sections, std::string_view{"TIM1"}, &gp::detail::EncodedSection::tag);
        REQUIRE(timingSection != sections.end());
        auto timing = take(gp::detail::decodeTimingPayload(timingSection->bytes, f.limits));
        timing.offsetUs = 20000;
        auto carriers = replacePayload(product, f, "TIM1",
                                       take(gp::detail::encodeTimingPayload(timing, f.limits)));
        const auto check = [](const auto& rejected) {
            REQUIRE_FALSE(rejected);
            CHECK(rejected.error().code() == "judgement.execution.relation_invalid");
            CHECK(contextValue(rejected.error(), "reason") == "timing_source_mismatch");
            CHECK(contextValue(rejected.error(), "fieldPath") == "/TIM1/offsetUs");
            CHECK(contextValue(rejected.error(), "relatedFieldPath") == "/TIME/offsetMs");
        };
        check(reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits));
        check(reader::decodeCompiledGraph(carriers.graph, f.context, f.graphReader, f.limits));
    }
}

TEST_CASE("PA-04 an unexpected TIM1 key and a deleted BHV key are rejected",
          "[compiled-artifact][pa04]") {
    Fixture f;
    const auto product = f.decode();
    const auto expect = [&](const Carriers& carriers, std::string_view reason) {
        auto capsule = reader::decodeCompiledCapsule(carriers.capsule, f.context, f.limits);
        REQUIRE_FALSE(capsule);
        CHECK(capsule.error().code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(capsule.error(), "reason") == reason);
        CHECK(contextValue(capsule.error(), "fieldPath") == "/TIM1/anchors");
        auto graph =
            reader::decodeCompiledGraph(carriers.graph, f.context, f.graphReader, f.limits);
        REQUIRE_FALSE(graph);
        CHECK(graph.error().code() == "judgement.execution.relation_invalid");
        CHECK(contextValue(graph.error(), "reason") == reason);
        CHECK(contextValue(graph.error(), "fieldPath") == "/TIM1/anchors");
    };
    SECTION("adding the authored 9/4 key to saved TIM1 is anchor_unexpected") {
        auto sections = payloads(product, f);
        auto timingSection =
            std::ranges::find(sections, std::string_view{"TIM1"}, &gp::detail::EncodedSection::tag);
        REQUIRE(timingSection != sections.end());
        auto timing = take(gp::detail::decodeTimingPayload(timingSection->bytes, f.limits));
        auto extra = timing::RationalBeat::create(9, 4);
        REQUIRE(extra);
        timing.anchors.push_back({*extra, 1000000});
        std::ranges::sort(timing.anchors,
                          [](const auto& a, const auto& b) { return a.beat < b.beat; });
        auto carriers = replacePayload(product, f, "TIM1",
                                       take(gp::detail::encodeTimingPayload(timing, f.limits)));
        expect(carriers, "anchor_unexpected");
    }
    SECTION("deleting the BHV-only step key keeps the saved TIM1 anchor") {
        auto sections = payloads(product, f);
        auto behaviorSection =
            std::ranges::find(sections, std::string_view{"BHV1"}, &gp::detail::EncodedSection::tag);
        REQUIRE(behaviorSection != sections.end());
        auto behavior = take(gp::detail::decodeBehaviorPayload(behaviorSection->bytes, f.limits));
        bool removed = false;
        for (auto& definition : behavior.definitions) {
            for (auto& track : definition.stepTracks) {
                if (!track.steps.empty()) {
                    if (track.steps.size() == 1)
                        definition.stepTracks.clear();
                    else
                        track.steps.erase(track.steps.begin());
                    removed = true;
                }
            }
        }
        REQUIRE(removed);
        auto carriers = replacePayload(product, f, "BHV1",
                                       take(gp::detail::encodeBehaviorPayload(behavior, f.limits)));
        expect(carriers, "anchor_unexpected");
    }
}

TEST_CASE("TT-06 GPH0 initialTempo presence mutation is rejected", "[compiled-artifact][tt06]") {
    // The contract fixes the legacy GPH0 timebase frame to initialTempo absent; a true presence
    // plus a legal rational must be rejected on both carriers.
    Fixture f;
    auto product = f.decode();
    auto& row = product.rows.gph0;
    const auto presence = std::ranges::find_if(row, [](const auto& atom) {
        const auto* value = std::get_if<bool>(&atom);
        return value != nullptr && !*value;
    });
    REQUIRE(presence != row.end());
    *std::get_if<bool>(&*presence) = true;
    row.insert(presence + 1, judgement::GraphAtom{std::int64_t{1}});
    row.insert(presence + 2, judgement::GraphAtom{std::int64_t{1}});
    product.compiledDigest = digestFor(product, f, payloads(product, f));
    auto capsule = gp::encodeCompiledCapsule(product, f.limits);
    REQUIRE(capsule);
    auto graph = gp::encodeCompiledGraph(product, f.graphWriter, f.limits);
    REQUIRE(graph);
    const auto check = [](const auto& rejected) {
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "packed.requirements.invalid");
        CHECK(contextValue(rejected.error(), "fieldPath") == "/GPH0/timebase/initialTempo");
    };
    check(reader::decodeCompiledCapsule(*capsule, f.context, f.limits));
    check(reader::decodeCompiledGraph(*graph, f.context, f.graphReader, f.limits));
}

TEST_CASE("TT-06 GPH0 non-empty legacy tempo and stop sections are rejected",
          "[compiled-artifact][tt06]") {
    const auto check = [](const auto& rejected, std::string_view path) {
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().code() == "packed.requirements.invalid");
        if (path.empty())
            return;
        CHECK(contextValue(rejected.error(), "fieldPath") == path);
    };
    const auto run = [&](bool tempoSection, bool stopSection) {
        Fixture f;
        auto product = f.decode();
        auto& row = product.rows.gph0;
        const auto presence = std::ranges::find_if(row, [](const auto& atom) {
            const auto* value = std::get_if<bool>(&atom);
            return value != nullptr && !*value;
        });
        REQUIRE(presence != row.end());
        const auto presenceIndex = static_cast<std::size_t>(std::distance(row.begin(), presence));
        auto& tempoCount = *std::get_if<std::uint64_t>(&row.at(presenceIndex + 1));
        auto& stopCount = *std::get_if<std::uint64_t>(&row.at(presenceIndex + 2));
        REQUIRE(tempoCount == 0);
        REQUIRE(stopCount == 0);
        if (tempoSection) {
            tempoCount = 1;
            // TempoSection: startBeat 0/1, durationPerBeat 1/1.
            row.insert(
                row.begin() + static_cast<std::ptrdiff_t>(presenceIndex + 2),
                {judgement::GraphAtom{std::int64_t{0}}, judgement::GraphAtom{std::int64_t{1}},
                 judgement::GraphAtom{std::int64_t{1}}, judgement::GraphAtom{std::int64_t{1}}});
        }
        if (stopSection) {
            const auto stopIndex =
                presenceIndex + 2 + (tempoSection ? std::size_t{4} : std::size_t{0});
            auto& count = *std::get_if<std::uint64_t>(&row.at(stopIndex));
            count = 1;
            // StopSection: startBeat 0/1, endBeat 1/1, duration 1/1.
            row.insert(
                row.begin() + static_cast<std::ptrdiff_t>(stopIndex + 1),
                {judgement::GraphAtom{std::int64_t{0}}, judgement::GraphAtom{std::int64_t{1}},
                 judgement::GraphAtom{std::int64_t{1}}, judgement::GraphAtom{std::int64_t{1}},
                 judgement::GraphAtom{std::int64_t{1}}, judgement::GraphAtom{std::int64_t{1}}});
        }
        product.compiledDigest = digestFor(product, f, payloads(product, f));
        auto capsule = gp::encodeCompiledCapsule(product, f.limits);
        REQUIRE(capsule);
        auto graph = gp::encodeCompiledGraph(product, f.graphWriter, f.limits);
        REQUIRE(graph);
        if (tempoSection)
            check(reader::decodeCompiledCapsule(*capsule, f.context, f.limits),
                  "/GPH0/timebase/tempoSections");
        else
            check(reader::decodeCompiledCapsule(*capsule, f.context, f.limits),
                  "/GPH0/timebase/stopSections");
        if (tempoSection)
            check(reader::decodeCompiledGraph(*graph, f.context, f.graphReader, f.limits),
                  "/GPH0/timebase/tempoSections");
        else
            check(reader::decodeCompiledGraph(*graph, f.context, f.graphReader, f.limits),
                  "/GPH0/timebase/stopSections");
    };
    SECTION("non-empty tempoSections") {
        run(true, false);
    }
    SECTION("non-empty stopSections") {
        run(false, true);
    }
}
