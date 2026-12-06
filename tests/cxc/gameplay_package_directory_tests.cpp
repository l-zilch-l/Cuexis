#include "cxc_hash_internal.hpp"
#include "cxc_package_test_fixture.hpp"
#include <cuexis/cxc/cxc_gameplay_package.hpp>
#include <cuexis/json/parse.hpp>

#include <charconv>
#include <limits>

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

auto parseValue(std::string_view text) -> Value {
    auto result = cuexis::json::parse(text, {1U << 20, 128, 1U << 20});
    REQUIRE(result);
    return std::move(*result);
}

auto serializeValue(const Value& value) -> std::string {
    auto result = cuexis::json::serialize(value);
    REQUIRE(result);
    return std::move(*result);
}

auto sourceRow(std::string entryPath, std::span<const std::byte> bytes) -> Value {
    return Value{Value::Object{{"format", Value{"cuexis.gameplay-entry"}},
                               {"version", Value{std::uint64_t{2}}},
                               {"path", Value{std::move(entryPath)}},
                               {"playback", Value{true}},
                               {"entryKind", Value{"chart"}},
                               {"encoding", Value{"source-json"}},
                               {"compilerProfile", Value{"gameplay.author.beat-us.v1"}},
                               {"artifactIdentity", Value{detail::sha256Hex(bytes)}}}};
}

auto compiledRow(std::string entryPath, std::span<const std::byte> bytes, bool capsule = false)
    -> Value {
    auto row = sourceRow(std::move(entryPath), bytes);
    *row.find("entryKind") = Value{capsule ? "packed-chart" : "gameplay-graph"};
    *row.find("encoding") = Value{capsule ? "capsule.5" : "graph.2"};
    auto extra = parseValue(
        R"({"expandedEntityCount":0,"expandedRequirementCount":0,"compiledSemanticIdentity":"0000000000000000000000000000000000000000000000000000000000000000","rulesetBinding":{"modeId":"standard","scoreDigest":"0000000000000000000000000000000000000000000000000000000000000000"},"capabilityClosure":{"declared":[],"derived":[],"requiredFeatures":[]},"resourcePresentationClosure":{"gameplayResources":[],"chartResources":[],"assets":[],"bindings":[]},"sourceOf":{"kind":"not-packaged","documentIds":["doc.chart"]}})");
    row.object()->insert(extra.object()->begin(), extra.object()->end());
    return row;
}

auto graphEnvelope() -> std::vector<std::byte> {
    // These cases validate container dispatch only. They do not claim semantic Reader acceptance.
    return support::bytesFromText(
        R"({"format":"cuexis.gameplay-graph","graphFormatRevision":2,"capsuleRevision":5})");
}

auto capsuleEnvelope() -> std::vector<std::byte> {
    std::vector<std::byte> bytes(96);
    const auto magic = support::bytesFromText("CXPK5");
    std::copy(magic.begin(), magic.end(), bytes.begin());
    support::writeU16(bytes, 8, 1);
    support::writeU16(bytes, 10, 96);
    support::writeU32(bytes, 12, 1);
    support::writeU32(bytes, 16, 96);
    support::writeU32(bytes, 20, 96);
    support::writeU32(bytes, 88, 5);
    support::writeU32(bytes, 92, support::crc32(std::span{bytes}.first(92)));
    return bytes;
}

struct DirectoryFixture {
    CxcWriteRequest request{twoRootRequest(emptyIndex(), emptyIndex())};
    Value project{
        parseValue(support::textFromBytes(findRequestEntry(request, "cuexis.project.json").bytes))};
    Value::Array rows;

    explicit DirectoryFixture(bool compiled = true) {
        auto& bytes = findRequestEntry(request, path).bytes;
        bytes = compiled
                    ? graphEnvelope()
                    : support::readBytes(support::sourceRoot() /
                                         "tests/fixtures/gameplay_author/compiled_source.json");
        rows.push_back(compiled ? compiledRow(std::string{path}, bytes)
                                : sourceRow(std::string{path}, bytes));
        request.requiredExtensions.push_back({std::string{ext}, 2});
    }

    auto prepared() -> CxcWriteRequest {
        project.find("extensions")
            ->object()
            ->insert_or_assign(std::string{ext}, Value{Value::Object{{"entries", Value{rows}}}});
        findRequestEntry(request, "cuexis.project.json").bytes =
            support::bytesFromText(serializeValue(project));
        return request;
    }
};

auto uncheckedArchive(CxcWriteRequest request) -> std::vector<std::byte> {
    std::ranges::sort(request.entries, {}, &CxcWriteEntry::path);
    auto manifest = parseValue(
        R"({"format":"cuexis.cxc","version":1,"project":"cuexis.project.json","requiredExtensions":[],"extensions":{},"entries":[]})");
    *manifest.find("extensions") = parseValue(request.extensionsJson);
    for (const auto& required : request.requiredExtensions)
        manifest.find("requiredExtensions")
            ->array()
            ->push_back(Value{Value::Object{{"id", Value{required.id}},
                                            {"version", Value{std::uint64_t{required.version}}}}});
    for (const auto& entry : request.entries)
        manifest.find("entries")->array()->push_back(
            Value{Value::Object{{"path", Value{entry.path}},
                                {"byteCount", Value{std::uint64_t{entry.bytes.size()}}},
                                {"sha256", Value{detail::sha256Hex(entry.bytes)}}}});
    request.entries.insert(request.entries.begin(),
                           support::textEntry("cuexis.cxc.json", serializeValue(manifest)));
    return support::writeRawZip(std::move(request.entries));
}

auto context(const cuexis::core::Diagnostic& item, std::string_view key) -> std::string_view {
    const auto found =
        std::ranges::find(item.context(), key, &cuexis::core::DiagnosticContext::key);
    return found == item.context().end() ? std::string_view{} : std::string_view{found->value};
}

auto errorContext(const cuexis::core::Error& item, std::string_view key) -> std::string_view {
    const auto found = std::ranges::find(item.context(), key, &cuexis::core::ErrorContext::key);
    return found == item.context().end() ? std::string_view{} : std::string_view{found->value};
}

void checkRejection(CxcWriteRequest request, std::string_view code, std::string_view field,
                    std::string_view reason = "entry_shape") {
    INFO("Expected " << code << " at " << field);
    auto written = writeGameplayPackage(request);
    REQUIRE_FALSE(written.hasValue());
    auto loaded = loadGameplayPackage(uncheckedArchive(std::move(request)));
    REQUIRE_FALSE(loaded.package);
    for (const auto* diagnostics : {&written.diagnostics, &loaded.diagnostics}) {
        UNSCOPED_INFO(support::diagnosticsText(*diagnostics));
        const auto found =
            std::ranges::find(diagnostics->items(), code, &cuexis::core::Diagnostic::code);
        REQUIRE(found != diagnostics->items().end());
        if (!field.empty())
            CHECK(found->fieldPath() == field);
        if (!reason.empty())
            CHECK(context(*found, "reason") == reason);
    }
}

auto metadataField(Value& root, std::string_view field) -> Value& {
    auto* value = &root;
    while (!field.empty()) {
        const auto slash = field.find('/');
        const auto segment = field.substr(0, slash);
        if (value->array()) {
            std::size_t index{};
            const auto parsed =
                std::from_chars(segment.data(), segment.data() + segment.size(), index);
            REQUIRE(parsed.ec == std::errc{});
            REQUIRE(index < value->array()->size());
            value = &(*value->array())[index];
        } else {
            value = value->find(segment);
            REQUIRE(value);
        }
        if (slash == std::string_view::npos)
            break;
        field.remove_prefix(slash + 1);
    }
    return *value;
}

TEST_CASE("rr_cxc_gameplay_directory_matrix", "[cxc][gameplay]") {
    DirectoryFixture fixture;
    SECTION("compiled-only graph bootstrap") {}
    SECTION("compiled-only capsule bootstrap") {
        auto bytes = capsuleEnvelope();
        fixture.rows[0] = compiledRow(std::string{path}, bytes, true);
        findRequestEntry(fixture.request, path).bytes = std::move(bytes);
    }
    SECTION("source-only bootstrap") {
        fixture = DirectoryFixture{false};
    }
    SECTION("mixed directory selects exact non-first carrier") {
        fixture = DirectoryFixture{false};
        auto packed = capsuleEnvelope();
        auto graph = graphEnvelope();
        fixture.rows.push_back(compiledRow("b/hard.capsule.5", packed, true));
        fixture.rows.push_back(compiledRow("b/hard.graph.2", graph));
        fixture.request.entries.push_back({"b/hard.capsule.5", std::move(packed)});
        fixture.request.entries.push_back({"b/hard.graph.2", std::move(graph)});
    }
    SECTION("ordinary bootstrap and a separately declared compiled entry coexist") {
        auto graph = graphEnvelope();
        findRequestEntry(fixture.request, path).bytes =
            support::bytesFromText(support::staticV4Chart());
        fixture.rows = {compiledRow("b/hard.graph.2", graph)};
        fixture.request.entries.push_back({"b/hard.graph.2", std::move(graph)});
    }
    auto written = writeGameplayPackage(fixture.prepared());
    INFO(support::diagnosticsText(written.diagnostics));
    REQUIRE(written.hasValue());
    auto package = loadGameplayPackage(*written.bytes);
    REQUIRE(package.package);
    TemporaryCxcFile file{*written.bytes};
    auto fromFile = loadGameplayPackageFile(file.path());
    REQUIRE(fromFile.package);
    REQUIRE(fromFile.package->package.identity() == package.package->package.identity());
    REQUIRE(package.package->entries.size() == fixture.rows.size());
    for (const auto& row : fixture.rows) {
        auto selected = package.package->select(*row.find("path")->string());
        REQUIRE(selected);
        CHECK(selected->path == *row.find("path")->string());
        CHECK(parseValue(selected->canonicalMetadata) == row);
        CHECK(selected->artifactIdentity == *row.find("artifactIdentity")->string());
    }
    for (const auto bad : {"", "b/hard", "B/hard.graph.2", "b/../hard.graph.2"}) {
        auto selected = package.package->select(bad);
        REQUIRE_FALSE(selected);
        CHECK(selected.error().code() == "playback.gameplay.invalid");
        CHECK(errorContext(selected.error(), "reason") ==
              (std::string_view{bad}.empty() ? "entry_required" : "entry_not_declared"));
        CHECK(errorContext(selected.error(), "fieldPath") == "/entry/path");
    }
}

TEST_CASE("rr_cxc_gameplay_unreachable_entry_reports_reason", "[cxc][gameplay]") {
    DirectoryFixture fixture;
    fixture.request.entries.push_back(support::textEntry("b/unreachable.json", "{}"));
    auto written = writeGameplayPackage(fixture.prepared());
    REQUIRE_FALSE(written.hasValue());
    const auto found = std::ranges::find(written.diagnostics.items(), "cxc.entry.unlisted",
                                         &cuexis::core::Diagnostic::code);
    REQUIRE(found != written.diagnostics.items().end());
    CHECK(context(*found, "reason") == "unreachable_entry");

    auto loaded = loadGameplayPackage(uncheckedArchive(fixture.prepared()));
    REQUIRE_FALSE(loaded.package);
    const auto loadedFound = std::ranges::find(loaded.diagnostics.items(), "cxc.entry.unlisted",
                                               &cuexis::core::Diagnostic::code);
    REQUIRE(loadedFound != loaded.diagnostics.items().end());
    CHECK(context(*loadedFound, "reason") == "unreachable_entry");
}

TEST_CASE("rr_cxc_gameplay_declared_unselected_source_only_is_accepted", "[cxc][gameplay]") {
    DirectoryFixture fixture{false};
    const std::vector<std::byte> bytes = findRequestEntry(fixture.request, path).bytes;
    const std::string secondPath{"b/second.json"};
    fixture.rows.push_back(sourceRow(secondPath, bytes));
    fixture.request.entries.push_back({secondPath, bytes});

    auto written = writeGameplayPackage(fixture.prepared());
    INFO(support::diagnosticsText(written.diagnostics));
    REQUIRE(written.hasValue());
    auto loaded = loadGameplayPackage(*written.bytes);
    REQUIRE(loaded.package);
    auto selected = loaded.package->select(path);
    REQUIRE(selected);
    CHECK(selected->encoding == GameplayEncoding::sourceJson);
    auto unselected = loaded.package->select(secondPath);
    REQUIRE(unselected);
    CHECK(unselected->encoding == GameplayEncoding::sourceJson);
    CHECK(loaded.package->package.entryBytes(secondPath).has_value());
}

TEST_CASE("rr_cxc_gameplay_directory_metadata", "[cxc][gameplay]") {
    const std::vector<std::pair<std::string, Value>> mutations{
        {"rulesetBinding/modeId", Value{}},
        {"rulesetBinding/scoreDigest", Value{std::string(64, 'A')}},
        {"expandedEntityCount", Value{1.0}},
        {"expandedRequirementCount", Value{std::int64_t{-1}}},
        {"compiledSemanticIdentity", Value{"bad"}},
        {"capabilityClosure/declared", parseValue(R"([["","1"]])")},
        {"capabilityClosure/derived", parseValue(R"([["feature",1]])")},
        {"resourcePresentationClosure/chartResources", parseValue(R"([["mesh.one",5]])")},
        {"resourcePresentationClosure/bindings", parseValue("[{}]")},
        {"sourceOf/kind", Value{"packaged"}},
        {"sourceOf/documentIds", parseValue("[null]")}};
    for (const auto& [field, value] : mutations) {
        DYNAMIC_SECTION(field) {
            DirectoryFixture fixture;
            metadataField(fixture.rows[0], field) = value;
            auto expected = field;
            if (field == "resourcePresentationClosure/chartResources" ||
                field == "resourcePresentationClosure/bindings")
                expected += "/0";
            checkRejection(fixture.prepared(), "cxc.project.invalid",
                           "$/project/extensions/cuexis.gameplay-entry.v2/entries/0/" + expected);
        }
    }
}

TEST_CASE("rr_cxc_gameplay_directory_binding_shape", "[cxc][gameplay]") {
    const auto binding = parseValue(
        R"({"bindingId":"binding.one","source":{"chartEntryId":"chart.one","invocationId":"invocation.one","moduleId":"__chart__","exportId":"__object__","requirementLocalId":"tap.one","emissionPath":[{"nodeId":"emit.one","repeatIndex":"0"}]},"phase":"tap","outcome":"hit","timing":"exact","target":"object.one","visible":false,"start":-1,"end":null,"aggregation":"any","groupMembers":[]})");
    const std::vector<std::pair<std::string, Value>> mutations{
        {"bindingId", Value{""}},
        {"source/emissionPath/0/repeatIndex", Value{1.5}},
        {"source/chartEntryId", Value{false}},
        {"phase", Value{"unknown"}},
        {"outcome", Value{"unknown"}},
        {"timing", Value{"unknown"}},
        {"target", Value{}},
        {"visible", Value{std::uint64_t{1}}},
        {"start", Value{1.0}},
        {"end", Value{std::uint64_t{1} << 63}},
        {"aggregation", Value{"unknown"}},
        {"groupMembers", parseValue("[1]")}};
    SECTION("complete primitive row is preserved for the selected Reader") {
        DirectoryFixture fixture;
        auto complete = binding;
        metadataField(complete, "source/emissionPath/0/repeatIndex") =
            Value{std::to_string((std::numeric_limits<std::uint64_t>::max)())};
        fixture.rows[0]
            .find("resourcePresentationClosure")
            ->find("bindings")
            ->array()
            ->push_back(complete);
        auto written = writeGameplayPackage(fixture.prepared());
        INFO(support::diagnosticsText(written.diagnostics));
        REQUIRE(written.hasValue());
        auto package = loadGameplayPackage(*written.bytes);
        REQUIRE(package.package);
        auto selected = package.package->select(path);
        REQUIRE(selected);
        auto metadata = parseValue(selected->canonicalMetadata);
        CHECK(metadataField(metadata, "resourcePresentationClosure/bindings/0") == complete);
    }
    for (const auto& [field, value] : mutations) {
        DYNAMIC_SECTION(field) {
            DirectoryFixture fixture;
            auto changed = binding;
            metadataField(changed, field) = value;
            fixture.rows[0]
                .find("resourcePresentationClosure")
                ->find("bindings")
                ->array()
                ->push_back(changed);
            checkRejection(fixture.prepared(), "cxc.project.invalid",
                           "$/project/extensions/cuexis.gameplay-entry.v2/entries/0/"
                           "resourcePresentationClosure/bindings/0/" +
                               field);
        }
    }
}

TEST_CASE("rr_cxc_gameplay_directory_order_and_closure", "[cxc][gameplay]") {
    DirectoryFixture fixture;
    std::string field = "$/project/extensions/cuexis.gameplay-entry.v2";
    std::string code = "cxc.project.invalid";
    std::string reason = "entry_shape";
    SECTION("empty directory") {
        fixture.rows.clear();
    }
    SECTION("missing required extension") {
        fixture.request.requiredExtensions.clear();
    }
    SECTION("wrong required extension revision") {
        fixture.request.requiredExtensions[0].version = 1;
    }
    SECTION("source row has an extra compiled field") {
        fixture = DirectoryFixture{false};
        fixture.rows[0].object()->emplace("expandedEntityCount", Value{std::uint64_t{0}});
        field += "/entries/0";
    }
    SECTION("directory path duplicates legacy project directory") {
        fixture.project.find("extensions")
            ->object()
            ->emplace("cuexis.gameplay-entry.v1",
                      Value{Value::Object{{"entries", Value{Value::Array{fixture.rows[0]}}}}});
        field += "/entries/0/path";
    }
    SECTION("directory path duplicates legacy manifest directory") {
        fixture.request.extensionsJson = serializeValue(Value{Value::Object{
            {"cuexis.chart-entry.v1",
             Value{Value::Object{{"entries", Value{Value::Array{fixture.rows[0]}}}}}}}});
        field += "/entries/0/path";
    }
    SECTION("shape of later entry precedes missing file on first entry") {
        fixture.rows.push_back(fixture.rows[0]);
        *fixture.rows[0].find("path") = Value{"a/absent.graph.2"};
        *fixture.rows[1].find("encoding") = Value{"capsule.5"};
        field += "/entries/1/encoding";
    }
    SECTION("directory entry file is missing") {
        *fixture.rows[0].find("path") = Value{"a/absent.graph.2"};
        code = "cxc.entry.missing";
        reason = "missing_entry";
        field += "/entries/0/path";
    }
    SECTION("artifact digest mismatch is reported at actual field") {
        *fixture.rows[0].find("artifactIdentity") = Value{std::string(64, '1')};
        code = "cxc.entry.hash_mismatch";
        reason = "artifact_digest_mismatch";
        field += "/entries/0/artifactIdentity";
    }
    SECTION("encoding is not guessed from carrier bytes") {
        *fixture.rows[0].find("entryKind") = Value{"packed-chart"};
        *fixture.rows[0].find("encoding") = Value{"capsule.5"};
        field += "/entries/0/encoding";
    }
    SECTION("invalid non-first envelope rejects entire package") {
        auto bytes = support::bytesFromText("{}");
        fixture.rows.push_back(compiledRow("b/broken.graph.2", bytes));
        fixture.request.entries.push_back({"b/broken.graph.2", std::move(bytes)});
        field += "/entries/1/encoding";
    }
    SECTION("directory order is strict") {
        fixture.rows.push_back(fixture.rows[0]);
        *fixture.rows[1].find("path") = Value{"a/aaaa.graph.2"};
        field += "/entries/1/path";
    }
    SECTION("unknown top level field is rejected") {
        fixture.rows[0].object()->emplace("unknown", Value{});
        field += "/entries/0";
    }
    checkRejection(fixture.prepared(), code, field, reason);
}

TEST_CASE("rr_cxc_gameplay_directory_count_limits", "[cxc][gameplay]") {
    for (const auto& [key, limit] :
         {std::pair{"expandedEntityCount", cuexis::chart::PackedChartLimits{}.maxPackedEntities},
          std::pair{"expandedRequirementCount",
                    cuexis::chart::PackedChartLimits{}.maxPackedRequirements}}) {
        DYNAMIC_SECTION(key) {
            DirectoryFixture fixture;
            *fixture.rows[0].find(key) = Value{std::uint64_t{limit}};
            auto written = writeGameplayPackage(fixture.prepared());
            INFO(support::diagnosticsText(written.diagnostics));
            REQUIRE(written.hasValue());
            *fixture.rows[0].find(key) = Value{std::uint64_t{limit} + 1};
            checkRejection(fixture.prepared(), "cxc.budget.exceeded",
                           "$/project/extensions/cuexis.gameplay-entry.v2/entries/0/" +
                               std::string{key},
                           "limit_exceeded");
        }
    }
}

auto assetFixture() -> DirectoryFixture {
    DirectoryFixture fixture;
    findRequestEntry(fixture.request, "a/cuexis.asset-index.json").bytes = support::bytesFromText(
        R"({"format":"cuexis.asset-index","version":1,"assets":[{"id":"material.one","type":"material","source":"material.bin","dependencies":["texture.one"]},{"id":"texture.one","type":"texture","source":"texture.bin","dependencies":[]}],"extensions":{}})");
    auto material = support::bytesFromText("material bytes");
    auto asset = parseValue(
        R"({"id":"material.one","type":1,"rootId":"first","logicalSource":"material.bin","dependencies":["texture.one"],"byteCount":0,"sha256":""})");
    *asset.find("byteCount") = Value{std::uint64_t{material.size()}};
    *asset.find("sha256") = Value{detail::sha256Hex(material)};
    fixture.rows[0].find("resourcePresentationClosure")->find("assets")->array()->push_back(asset);
    fixture.request.entries.push_back({"a/material.bin", std::move(material)});
    fixture.request.entries.push_back(support::textEntry("a/texture.bin", "texture bytes"));
    return fixture;
}

TEST_CASE("rr_cxc_gameplay_directory_asset_fields", "[cxc][gameplay]") {
    SECTION("matching asset descriptor agrees with index and verified manifest") {
        auto fixture = assetFixture();
        auto written = writeGameplayPackage(fixture.prepared());
        INFO(support::diagnosticsText(written.diagnostics));
        REQUIRE(written.hasValue());
        REQUIRE(loadGameplayPackage(*written.bytes).package);
    }
    const std::vector<std::pair<std::string, Value>> mutations{
        {"id", Value{"material.unknown"}},
        {"type", Value{std::uint64_t{0}}},
        {"rootId", Value{"second"}},
        {"logicalSource", Value{"texture.bin"}},
        {"dependencies", Value{Value::Array{}}},
        {"byteCount", Value{std::uint64_t{1}}},
        {"sha256", Value{std::string(64, '1')}}};
    for (const auto& [field, value] : mutations) {
        DYNAMIC_SECTION(field) {
            auto fixture = assetFixture();
            auto& asset = metadataField(fixture.rows[0], "resourcePresentationClosure/assets/0");
            metadataField(asset, field) = value;
            checkRejection(fixture.prepared(), "cxc.project.invalid",
                           "$/project/extensions/cuexis.gameplay-entry.v2/entries/0/"
                           "resourcePresentationClosure/assets/0/" +
                               field);
        }
    }
    SECTION("portable asset path is checked before descriptor lookup") {
        auto fixture = assetFixture();
        metadataField(fixture.rows[0], "resourcePresentationClosure/assets/0/logicalSource") =
            Value{"../material.bin"};
        checkRejection(fixture.prepared(), "cxc.project.invalid",
                       "$/project/extensions/cuexis.gameplay-entry.v2/entries/0/"
                       "resourcePresentationClosure/assets/0/logicalSource");
    }
}

auto presentationSourceFixture() -> DirectoryFixture {
    DirectoryFixture fixture{false};
    fixture.request = referenceV4Request();
    fixture.request.requiredExtensions.push_back({std::string{ext}, 2});
    fixture.project = parseValue(
        support::textFromBytes(findRequestEntry(fixture.request, "cuexis.project.json").bytes));
    constexpr std::string_view sourcePath = "assets/charts/main.cuexis.chart.json";
    const auto root = support::sourceRoot() / "tests/gameplay_packed/fixtures";
    auto& source = findRequestEntry(fixture.request, sourcePath).bytes;
    source = support::readBytes(root / "presentation_source_twin.chart.json");
    fixture.rows = {sourceRow(std::string{sourcePath}, source)};
    fixture.request.entries.push_back(
        {"templates/core.cxt", support::readBytes(root / "core_twin_module.cxt.json")});
    fixture.request.entries.push_back(
        {"templates/move-y.cxt", support::readBytes(root / "presentation_twin.cxt.json")});
    return fixture;
}

TEST_CASE("rr_cxc_gameplay_source_closure", "[cxc][gameplay]") {
    SECTION("source documents and both imported module kinds are reachable") {
        auto fixture = presentationSourceFixture();
        auto written = writeGameplayPackage(fixture.prepared());
        INFO(support::diagnosticsText(written.diagnostics));
        REQUIRE(written.hasValue());
        auto package = loadGameplayPackage(*written.bytes);
        REQUIRE(package.package);
        CHECK(package.package->package.projectDocuments().size() == 3);
    }
    for (const auto missing :
         {"assets/charts/main.cuexis.chart.json", "templates/core.cxt", "templates/move-y.cxt",
          "assets/materials/blend.material.bin", "assets/textures/checker.texture.bin"}) {
        DYNAMIC_SECTION("missing " << missing) {
            auto fixture = presentationSourceFixture();
            eraseRequestEntry(fixture.request, missing);
            checkRejection(fixture.prepared(), "cxc.entry.missing", "", "");
        }
    }
    SECTION("oversized existing CXT is a budget failure") {
        auto fixture = presentationSourceFixture();
        auto written = writeGameplayPackage(fixture.prepared());
        INFO(support::diagnosticsText(written.diagnostics));
        REQUIRE(written.hasValue());
        CxcPackageLimits limits;
        limits.chart.maxAnimationTemplateBytes = 1;
        auto package = loadGameplayPackage(*written.bytes, limits);
        REQUIRE_FALSE(package.package);
        const auto found =
            std::ranges::find(package.diagnostics.items(), std::string_view{"cxc.budget.exceeded"},
                              &cuexis::core::Diagnostic::code);
        REQUIRE(found != package.diagnostics.items().end());
        CHECK(context(*found, "reason") == "limit_exceeded");
        CHECK_FALSE(support::hasDiagnostic(package.diagnostics, "cxc.entry.missing"));
    }
    SECTION("replaced file retains physical hash mismatch before directory shape") {
        DirectoryFixture fixture;
        auto bytes = uncheckedArchive(fixture.prepared());
        const auto layout = support::parseZip(bytes);
        const auto& entry = support::findEntry(layout, path);
        bytes[entry.dataOffset] ^= std::byte{1};
        support::refreshEntryCrc(bytes, path);
        auto package = loadGameplayPackage(std::move(bytes));
        REQUIRE_FALSE(package.package);
        CHECK(support::hasDiagnostic(package.diagnostics, "cxc.entry.hash_mismatch"));
        CHECK_FALSE(support::hasDiagnostic(package.diagnostics, "cxc.project.invalid"));
    }
    SECTION("unreferenced compiled file is rejected before selection") {
        DirectoryFixture fixture{false};
        fixture.request.entries.push_back({"b/unreachable.capsule.5", capsuleEnvelope()});
        checkRejection(fixture.prepared(), "cxc.entry.unlisted", "", "");
    }
}
} // namespace
