#include "cxc_hash_internal.hpp"
#include "cxc_package_test_fixture.hpp"
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis/json/parse.hpp>

namespace {
using cuexis::json::Value;
using namespace cuexis::cxc;
constexpr std::string_view path = "a/charts/main.cuexis.chart.json";
constexpr std::string_view ext = "cuexis.gameplay-entry.v2";

TEST_CASE("rr_cxc_gameplay_directory", "[cxc][gameplay]") {
    auto request = twoRootRequest(emptyIndex(), emptyIndex());
    request.entries.reserve(request.entries.size() + 1);
    auto& projectEntry = findRequestEntry(request, "cuexis.project.json");
    auto project =
        cuexis::json::parse(support::textFromBytes(projectEntry.bytes), {65536, 64, 65536});
    REQUIRE(project);
    auto& payload = findRequestEntry(request, path);
    payload.bytes = support::readBytes(support::sourceRoot() /
                                       "tests/fixtures/gameplay_author/compiled_source.json");
    Value row{Value::Object{{"format", Value{"cuexis.gameplay-entry"}},
                            {"version", Value{std::uint64_t{2}}},
                            {"path", Value{std::string{path}}},
                            {"encoding", Value{"source-json"}},
                            {"playback", Value{true}},
                            {"entryKind", Value{"chart"}},
                            {"compilerProfile", Value{"gameplay.author.beat-us.v1"}},
                            {"artifactIdentity", Value{detail::sha256Hex(payload.bytes)}}}};
    request.requiredExtensions.push_back({std::string{ext}, 2});
    bool accept = true;
    GameplayEncoding expected = GameplayEncoding::sourceJson;
    std::optional<Value> second;
    SECTION("source bootstrap") {}
    SECTION("every declared source is validated before selection") {
        constexpr std::string_view alternate = "b/second.json";
        second = row;
        *second->find("path") = Value{std::string{alternate}};
        auto content = payload.bytes;
        SECTION("select a second entry explicitly") {}
        SECTION("invalid non-bootstrap source with valid artifact hash") {
            content = support::bytesFromText("{}");
            accept = false;
        }
        *second->find("artifactIdentity") = Value{detail::sha256Hex(content)};
        request.entries.push_back({std::string{alternate}, std::move(content)});
    }
    SECTION("unreachable extra archive entry") {
        request.entries.push_back(support::textEntry("b/unreachable.json", "{}"));
        accept = false;
    }
    SECTION("duplicate path in directory") {
        second = row;
        accept = false;
    }
    SECTION("missing manifest declaration") {
        request.requiredExtensions.clear();
        accept = false;
    }
    SECTION("incorrect artifact hash") {
        *row.find("artifactIdentity") = Value{std::string(64, '1')};
        accept = false;
    }
    SECTION("source metadata contains compiled fields") {
        row.object()->emplace("expandedEntityCount", Value{std::uint64_t{3}});
        accept = false;
    }
    SECTION("compiled bootstrap dispatches by encoding") {
        // Container-only envelope. The selected Reader owns the semantic tables.
        payload.bytes = support::bytesFromText(
            R"({"format":"cuexis.gameplay-graph","graphFormatRevision":2,"capsuleRevision":5})");
        *row.find("encoding") = Value{"graph.2"};
        *row.find("entryKind") = Value{"gameplay-graph"};
        *row.find("artifactIdentity") = Value{detail::sha256Hex(payload.bytes)};
        const auto extra = cuexis::json::parse(
            R"({"expandedEntityCount":0,"expandedRequirementCount":0,"compiledSemanticIdentity":"0000000000000000000000000000000000000000000000000000000000000000","rulesetBinding":{"modeId":"standard","scoreDigest":"0000000000000000000000000000000000000000000000000000000000000000"},"capabilityClosure":{"declared":[],"derived":[],"requiredFeatures":[]},"resourcePresentationClosure":{"gameplayResources":[],"chartResources":[],"assets":[],"bindings":[]},"sourceOf":{"kind":"not-packaged","documentIds":["doc.chart"]}})",
            {65536, 64, 65536});
        REQUIRE(extra);
        row.object()->insert(extra->object()->begin(), extra->object()->end());
        expected = GameplayEncoding::graph2;
        SECTION("matching graph envelope") {}
        SECTION("revision-five capsule bootstrap") {
            payload.bytes.assign(96, std::byte{});
            const auto magic = support::bytesFromText("CXPK5");
            std::copy(magic.begin(), magic.end(), payload.bytes.begin());
            support::writeU16(payload.bytes, 8, 1);
            support::writeU16(payload.bytes, 10, 96);
            support::writeU32(payload.bytes, 12, 1);
            support::writeU32(payload.bytes, 16, 96);
            support::writeU32(payload.bytes, 20, 96);
            support::writeU32(payload.bytes, 88, 5);
            support::writeU32(payload.bytes, 92,
                              support::crc32(std::span{payload.bytes}.first(92)));
            SECTION("valid dispatch header") {}
            SECTION("invalid header CRC with matching manifest hash") {
                payload.bytes[92] ^= std::byte{1};
                accept = false;
            }
            *row.find("encoding") = Value{"capsule.5"};
            *row.find("entryKind") = Value{"packed-chart"};
            *row.find("artifactIdentity") = Value{detail::sha256Hex(payload.bytes)};
            expected = GameplayEncoding::capsule5;
        }
        SECTION("claimed capsule has graph bytes") {
            *row.find("encoding") = Value{"capsule.5"};
            *row.find("entryKind") = Value{"packed-chart"};
            accept = false;
        }
    }
    Value::Array rows{row};
    if (second)
        rows.push_back(*second);
    project->find("extensions")
        ->object()
        ->emplace(std::string{ext}, Value{Value::Object{{"entries", Value{std::move(rows)}}}});
    auto text = cuexis::json::serialize(*project);
    REQUIRE(text);
    projectEntry.bytes = support::bytesFromText(*text);
    auto result = writeGameplayPackage(std::move(request));
    for (const auto& item : result.diagnostics.items())
        UNSCOPED_INFO(item.code() << " " << item.fieldPath() << " " << item.message());
    REQUIRE(result.hasValue() == accept);
    if (accept) {
        REQUIRE_FALSE(CxcPackageLoader::loadMemory(*result.bytes).hasValue());
        auto validated = loadGameplayPackage(std::move(*result.bytes));
        REQUIRE(validated.package);
        CHECK_FALSE(validated.package->select(""));
        CHECK_FALSE(validated.package->select("main"));
        auto selected = validated.package->select(path);
        REQUIRE(selected);
        CHECK(selected->encoding == expected);
        if (second) {
            auto alternate = validated.package->select("b/second.json");
            REQUIRE(alternate);
            CHECK(alternate->path == "b/second.json");
            CHECK(alternate->encoding == GameplayEncoding::sourceJson);
            CHECK(validated.package->package.entryBytes(alternate->path).has_value());
        }
        CHECK(selected->artifactIdentity == *row.find("artifactIdentity")->string());
    }
}
} // namespace
