#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cuexis/chart/chart_v5_document.hpp>
#include <cuexis/chart/execution_identity.hpp>
#include <cuexis/chart/packed_chart_primitives.hpp>
#include <cuexis/gameplay_packed/compiled_source.hpp>
#include <cuexis/gameplay_packed/compiled_writer.hpp>
#include <cuexis/gameplay_packed/detail/compiled_artifact_rows.hpp>
#include <cuexis/gameplay_packed/detail/compiled_payload_wire.hpp>
#include <cuexis/json/parse.hpp>
#include <cuexis/judgement/prepared_gameplay.hpp>
#include <cuexis/playback/compiled_source_access.hpp>
#include <cuexis/playback/experimental/frame_layout.hpp>
#include <cuexis/playback/experimental/gameplay.hpp>
#include <cuexis/playback/experimental/gameplay_realtime.hpp>
#include <cuexis/playback/experimental/gameplay_replay.hpp>
#include <cuexis/playback/frame_digest.hpp>
#include <cuexis/playback/playback_session.hpp>
#include <cuexis/playback/runtime_timeline.hpp>
#include <cuexis/presentation_renderer/draw_command.hpp>
#include <cuexis/project/asset_index_reader.hpp>
#include <cuexis_internal/sha256.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>

#include "../../app/execution_host/session_worker_internal.hpp"
#include "playback_settlement_internal.hpp"
#if defined(CUEXIS_SETTLEMENT_BUFFER_ALLOCATION_PROBE)
#include "../support/f135_allocation_probe.hpp"
#endif

namespace {
using namespace cuexis;
namespace gp = gameplay_packed;
namespace reader = gameplay_packed_read;
namespace pb = playback;
template <class T> T ok(core::Result<T> result) {
    if (!result) {
        std::string details;
        for (const auto& context : result.error().context())
            details += " " + context.key + "=" + context.value;
        FAIL(std::string(result.error().code()) + " " + std::string(result.error().message()) +
             details);
    }
    return std::move(*result);
}
// The authoring provider goes offline once the factory has accepted its snapshot.
class SnapshotProvider final : public content::IContentProvider {
  public:
    explicit SnapshotProvider(std::shared_ptr<content::IContentProvider> source)
        : source_(std::move(source)) {}

    auto readBlob(const content::ContentRequest& request)
        -> core::Result<content::ContentBlob> override {
        ++reads;
        if (!source_)
            return core::unexpected(
                core::Error{"test.provider.offline", "Source snapshot released"});
        return source_->readBlob(request);
    }
    void disconnect() {
        source_.reset();
    }
    std::size_t reads{};

  private:
    std::shared_ptr<content::IContentProvider> source_;
};
using Path = std::filesystem::path;
std::string readFixture(const Path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error(path.string());
    return {std::istreambuf_iterator<char>{in}, {}};
}
auto readAssets(const Path& root, const char* rootId) {
    auto index = project::AssetIndexReader::read(readFixture(root / "cuexis.asset-index.json"));
    if (!index.hasValue())
        throw std::runtime_error("invalid fixture asset index: " + root.string());
    std::vector<gp::CompiledAssetInput> assets;
    for (const auto& entry : index.document->assets) {
        const auto blob = readFixture(root / entry.source);
        gp::ResourceAssetType type{};
        switch (entry.type) {
        case project::AssetType::Mesh:
            type = gp::ResourceAssetType::mesh;
            break;
        case project::AssetType::Material:
            type = gp::ResourceAssetType::material;
            break;
        case project::AssetType::Texture:
            type = gp::ResourceAssetType::texture;
            break;
        default:
            throw std::runtime_error("unexpected fixture asset type");
        }
        assets.push_back({entry.id, type, rootId, entry.source, entry.dependencies, blob.size(),
                          core::detail::sha256(std::as_bytes(std::span{blob}))});
    }
    return assets;
}
constexpr std::array carriers{"Source", "Capsule5", "Graph2"};
auto throughCarrier(gp::CompiledCapsule source, std::size_t carrier,
                    gp::CompiledDecodeContext context, gp::CompiledArtifactLimits limits)
    -> gp::CompiledCapsule {
    context.expectedCompiledDigest = source.compiledDigest;
    if (carrier == 0)
        return source;
    if (carrier == 1) {
        auto bytes = ok(gp::encodeCompiledCapsule(source, limits));
        return ok(reader::decodeCompiledCapsule(bytes, context, limits));
    }
    auto text = ok(gp::encodeCompiledGraph(source, {1 << 22, 1 << 20, 1 << 18, true}, limits));
    return ok(reader::decodeCompiledGraph(
        text, context, {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true}, limits));
}
auto hasCapabilityDiagnostic(const core::Diagnostics& diagnostics, std::string_view id) -> bool {
    return std::ranges::any_of(diagnostics.items(), [&](const auto& diagnostic) {
        return diagnostic.code() == "playback.capability.unsupported" &&
               std::ranges::any_of(diagnostic.context(), [&](const auto& context) {
                   return context.key == "capability" && context.value == id;
               });
    });
}
auto baselineSource() -> pb::PlaybackSource {
    return ok(pb::PlaybackSource::fromChartText(R"({
        "format":"cuexis.chart","version":1,
        "chartId":"019b0000-0000-7abc-8def-000000000001","metadata":{},
        "timing":{"offsetMs":0,"defaultBpm":120,"bpmChanges":[],"stops":[]},
        "camera":{"type":"perspective","fovY":60,"near":0.1,"far":1000,
                  "pitch":0,"yaw":0,"roll":0,"defaultTransform":{"position":[0,0,-10]}},
        "templates":[],"behaviors":[],
        "objects":[{"id":"019b0000-0000-7abc-8def-000000000002","parent":null,
                    "components":{"cuexis.transform":{"version":1,"position":[2,3,4],
                                  "rotation":[0,0,0,1],"scale":[1,1,1]}},"extensions":{}}],
        "requiredExtensions":[],"extensions":{}})"));
}
auto requirementKey(const pb::GameplayRequirementRef& requirement) -> std::string {
    std::string key = requirement.chartEntryId + "\x1f" + requirement.invocationId + "\x1f" +
                      requirement.moduleId + "\x1f" + requirement.exportId + "\x1f" +
                      requirement.requirementLocalId;
    for (const auto& step : requirement.emissionPath)
        key += "\x1f" + step.nodeId + ":" + std::to_string(step.repeatIndex);
    return key;
}

auto requirementKey(const judgement::RequirementIdentity& requirement) -> std::string {
    std::string key = requirement.chartEntryId + "\x1f" + requirement.invocationId + "\x1f" +
                      requirement.moduleId + "\x1f" + requirement.exportId + "\x1f" +
                      requirement.requirementLocalId;
    for (const auto& step : requirement.emissionPath)
        key += "\x1f" + step.nodeId + ":" + std::to_string(step.repeatIndex);
    return key;
}

auto phaseKey(const pb::GameplaySettlementPhase& phase) -> std::string {
    return requirementKey(phase.requirement) + "\x1f" +
           std::to_string(static_cast<unsigned int>(phase.phase));
}

auto phaseKey(const judgement::SettlementPhase& phase) -> std::string {
    return requirementKey(phase.requirement) + "\x1f" +
           std::to_string(static_cast<unsigned int>(phase.phase));
}
auto frameDigest(const pb::PlaybackSession& session) -> std::uint64_t {
    const auto frame =
        ok(pb::experimental::extractLaidOutFrame(session, {{800, 600}, {0, 0, 800, 600}}));
    REQUIRE(frame);
    REQUIRE(frame->source().frame);
    return ok(pb::computeFrameDigest(*frame->source().frame, frame->snapshot())).value;
}
auto jsonValue(std::string_view text) -> json::Value {
    return ok(json::parse(text, {1 << 22, 128, 1 << 20}));
}
auto dynamicSource(std::string_view source) -> json::Value {
    auto result = jsonValue(source);
    for (const auto* key : {"templates", "behaviors", "animationClips", "animationTemplateImports",
                            "cxtImports", "cxtInstances"})
        *result.find(key) = json::Value{json::Value::Array{}};
    *result.find("objects") = jsonValue(R"([{
        "id":"019c0000-0000-5abc-8def-000000000001","parent":null,"extensions":{},
        "components":{
            "cuexis.transform":{"version":1,"position":[0,0,4],"rotation":[0,0,0,1],"scale":[1,1,1]},
            "cuexis.renderable":{"version":1,"mesh":{"domain":"asset","id":"mesh.triangle"},
                "material":{"domain":"asset","id":"material.opaque"},"alpha":128}
        }}])");
    return result;
}
auto findObject(const pb::FrameSnapshot& snapshot, std::string_view id)
    -> const pb::FrameSnapshot::ObjectSnapshot& {
    const auto found =
        std::ranges::find(snapshot.objects, id, &pb::FrameSnapshot::ObjectSnapshot::id);
    REQUIRE(found != snapshot.objects.end());
    return *found;
}
constexpr std::string_view dynamicObjectId = "019c0000-0000-5abc-8def-000000000001";

//  CXT2 Animation module fixture for the RR-F547 acceptance matrix.
constexpr std::string_view kCxt2AnimationModule = R"({
  "format": "cuexis.animation-template", "version": 2,
  "moduleId": "import.one", "moduleKind": "animation", "metadata": {},
  "parameters": [], "prototypes": [], "patterns": [],
  "animations": [
    {"id":"unused", "application":{"coordinateSpace":"local","blendMode":"override",
      "iterations":1,"fillMode":"none"},
      "clip":{"version":2,"durationBeats":{"numerator":1,"denominator":1},"tracks":[],
      "stepTracks":[{"property":"render.material","steps":[
        {"beat":{"numerator":0,"denominator":1},"value":{"domain":"asset","id":"material.unused"}}]}]}},
    {"id":"alpha.export", "application":{"coordinateSpace":"local","blendMode":"override",
      "iterations":2,"fillMode":"hold"},
      "clip":{"version":2,"durationBeats":{"numerator":1,"denominator":1},
      "tracks":[{"property":"render.alpha","segments":[
        {"startBeat":{"numerator":0,"denominator":1},"durationBeats":{"numerator":1,"denominator":1},
         "startValue":128,"endValue":255,"startSlope":1,"endSlope":0.5}]}],"stepTracks":[]}}
  ], "exports":[{"kind":"animation","id":"alpha.export"}],
  "requiredExtensions":[],"extensions":{}
})";

// Authoritative RES1 fixture. Source JSON binding lowering is an independent adapter obligation.
// Re-finalize every typed row and digest before exercising the factory and the two Readers.
auto withCompiledBindings(gp::CompiledCapsule artifact,
                          std::vector<gp::PreparedBindingRow> bindings,
                          gp::CompiledDecodeContext context, gp::CompiledArtifactLimits limits)
    -> gp::CompiledCapsule {
    const auto view = artifact.gameplay.records();
    judgement::BeatGameplayProduct product;
    product.rows = std::move(artifact.rows);
    product.beatKeys = std::move(artifact.beatKeys);
    product.latePolicy = view.latePolicy;
    product.requirements.assign(view.requirements.begin(), view.requirements.end());
    product.resources.assign(view.resources.begin(), view.resources.end());
    product.timers.assign(view.timers.begin(), view.timers.end());
    product.normalizedScore = *view.normalizedScore;
    artifact.resources.bindings = std::move(bindings);
    auto capabilities = std::move(artifact.sourceCapabilityRequirements);
    context.expectedCompiledDigest.reset();
    //  The authoritative RES1 fixture also owns the L221 source-side demand: one phase/graded
    //  mask per GPR0 row, the fact-binding refs taken from the rows themselves, and the GRC0
    //  FactBinding ID set. Requirements with no rows keep empty refs.
    std::vector<std::vector<std::string>> bindingRefStorage(product.requirements.size());
    std::vector<gp::PreparedBindingSource> bindingSources(product.requirements.size());
    std::set<std::string> factBindingIds;
    for (std::size_t i = 0; i < product.requirements.size(); ++i) {
        auto& refs = bindingRefStorage[i];
        for (const auto& row : artifact.resources.bindings)
            if (row.requirement == i)
                refs.push_back(row.id);
        std::ranges::sort(refs);
        refs.erase(std::unique(refs.begin(), refs.end()), refs.end());
        std::uint8_t phaseMask = 0;
        for (const auto& phase : product.requirements[i].phases)
            phaseMask =
                static_cast<std::uint8_t>(phaseMask | (1U << static_cast<unsigned>(phase.kind)));
        std::uint8_t gradedMask = 0;
        for (const auto& component : product.requirements[i].measure)
            if (component.gradeTableIndex)
                gradedMask = static_cast<std::uint8_t>(
                    gradedMask | (1U << static_cast<unsigned>(component.phase)));
        bindingSources[i] = gp::PreparedBindingSource{phaseMask, gradedMask, refs};
    }
    for (const auto& row : artifact.resources.bindings)
        factBindingIds.insert(row.id);
    gp::detail::CompiledArtifactRows rows{
        std::move(artifact.chart), std::move(artifact.presentation), std::move(artifact.timing),
        std::move(product),        std::move(artifact.owners),       std::move(artifact.resources)};
    rows.bindingRefStorage = std::move(bindingRefStorage);
    rows.bindingSources = std::move(bindingSources);
    rows.factBindingIds.assign(factBindingIds.begin(), factBindingIds.end());
    auto finalized = ok(gp::detail::finalizeCompiledArtifact(std::move(rows), context, limits));
    finalized.sourceCapabilityRequirements = std::move(capabilities);
    return finalized;
}

//  PA-03 authoritative fixture migration: write the RES1 rows back into the authored Chart/CXT
//  gamepaly payload and recompile, so GRC0 FactBinding IDs and GPR0 factBindingRefs are produced
//  by the same source adapter instead of being patched into an already-finalized artifact.
constexpr std::array kPhaseNames{"tap", "head", "body", "tail"};
constexpr std::array kOutcomeNames{"hit", "miss"};
constexpr std::array kTimingNames{"any", "early", "exact", "late"};
constexpr std::array kAggregationNames{"any", "all", "groupCommit"};

auto identityMatches(const json::Value& identity, const judgement::RequirementIdentity& requirement)
    -> bool {
    for (const auto* key :
         {"chartEntryId", "invocationId", "moduleId", "exportId", "requirementLocalId"}) {
        const auto* field = identity.find(key);
        if (field == nullptr || field->string() == nullptr) {
            return false;
        }
        const auto* expected = std::string_view{key} == "chartEntryId"   ? &requirement.chartEntryId
                               : std::string_view{key} == "invocationId" ? &requirement.invocationId
                               : std::string_view{key} == "moduleId"     ? &requirement.moduleId
                               : std::string_view{key} == "exportId"
                                   ? &requirement.exportId
                                   : &requirement.requirementLocalId;
        if (*field->string() != *expected) {
            return false;
        }
    }
    const auto* path = identity.find("emissionPath");
    if (path == nullptr || path->array() == nullptr ||
        path->array()->size() != requirement.emissionPath.size()) {
        return false;
    }
    for (std::size_t i = 0; i < requirement.emissionPath.size(); ++i) {
        const auto& step = (*path->array())[i];
        const auto* node = step.find("nodeId");
        const auto* repeat = step.find("repeatIndex");
        if (node == nullptr || node->string() == nullptr || repeat == nullptr ||
            repeat->string() == nullptr || *node->string() != requirement.emissionPath[i].nodeId ||
            *repeat->string() != std::to_string(requirement.emissionPath[i].repeatIndex)) {
            return false;
        }
    }
    return true;
}

auto authorBindingRowsJson(const gp::CompiledCapsule& artifact,
                           const std::vector<gp::PreparedBindingRow>& rows) -> json::Value {
    using V = json::Value;
    using O = V::Object;
    using A = V::Array;
    A result;
    for (const auto& row : rows) {
        const auto& identity = artifact.owners.at(row.requirement).requirement;
        A path;
        for (const auto& step : identity.emissionPath) {
            path.emplace_back(O{{"nodeId", V{step.nodeId}},
                                {"repeatIndex", V{std::to_string(step.repeatIndex)}}});
        }
        V source{O{{"chartEntryId", V{identity.chartEntryId}},
                   {"invocationId", V{identity.invocationId}},
                   {"moduleId", V{identity.moduleId}},
                   {"exportId", V{identity.exportId}},
                   {"requirementLocalId", V{identity.requirementLocalId}},
                   {"emissionPath", V{std::move(path)}}}};
        A members;
        for (const auto& member : row.groupMembers)
            members.emplace_back(member);
        result.emplace_back(O{{"bindingId", V{row.id}},
                              {"source", std::move(source)},
                              {"phase", V{kPhaseNames.at(row.phase)}},
                              {"outcome", V{kOutcomeNames.at(row.outcome)}},
                              {"timing", V{kTimingNames.at(row.timing)}},
                              {"target", V{chart::candidateExecutionId(
                                             artifact.chart.entities.at(row.target).identity)}},
                              {"visible", V{row.visible}},
                              {"start", V{row.start}},
                              {"end", row.end ? V{*row.end} : V{}},
                              {"aggregation", V{kAggregationNames.at(row.aggregation)}},
                              {"groupMembers", V{std::move(members)}}});
    }
    return V{std::move(result)};
}

void patchAuthorRequirementRefs(json::Value& gameplay, const gp::CompiledCapsule& artifact,
                                const std::vector<gp::PreparedBindingRow>& rows) {
    auto* requirements = gameplay.find("requirements");
    if (requirements == nullptr || requirements->array() == nullptr) {
        return;
    }
    for (auto& requirement : *requirements->array()) {
        const auto* identity = requirement.find("identity");
        if (identity == nullptr) {
            continue;
        }
        for (std::size_t i = 0; i < artifact.owners.size(); ++i) {
            if (!identityMatches(*identity, artifact.owners[i].requirement)) {
                continue;
            }
            std::set<std::string> unique;
            for (const auto& row : rows)
                if (row.requirement == i)
                    unique.insert(row.id);
            json::Value::Array refs;
            for (const auto& id : unique)
                refs.emplace_back(id);
            requirement.object()->insert_or_assign("factBindingRefs", json::Value{std::move(refs)});
            break;
        }
    }
}

auto withAuthorBindings(std::string chartText, const std::vector<chart::ProjectDocument>& documents,
                        const gp::CompiledCapsule& artifact,
                        const std::vector<gp::PreparedBindingRow>& rows)
    -> std::pair<std::string, std::vector<chart::ProjectDocument>> {
    auto chart = ok(json::parse(chartText, json::ParseLimits{1U << 22, 128, 1U << 20}));
    auto* gameplay = chart.find("gameplay");
    REQUIRE(gameplay != nullptr);
    auto* common = gameplay->find("common");
    REQUIRE(common != nullptr);
    std::vector<std::string> ids;
    for (const auto& row : rows)
        ids.push_back(row.id);
    std::ranges::sort(ids);
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    json::Value::Array factBindings;
    for (const auto& id : ids)
        factBindings.emplace_back(id);
    common->object()->insert_or_assign("factBindings", json::Value{std::move(factBindings)});
    common->object()->insert_or_assign("presentationBindings",
                                       authorBindingRowsJson(artifact, rows));
    patchAuthorRequirementRefs(*gameplay, artifact, rows);
    std::vector<chart::ProjectDocument> patched;
    patched.reserve(documents.size());
    for (const auto& document : documents) {
        auto parsed =
            ok(json::parse(document.utf8Text, json::ParseLimits{1U << 22, 128, 1U << 20}));
        if (auto* extensions = parsed.find("extensions");
            extensions != nullptr && extensions->object() != nullptr) {
            if (auto* extension = extensions->find("cuexis.gameplay.v3");
                extension != nullptr && extension->object() != nullptr) {
                patchAuthorRequirementRefs(*extension, artifact, rows);
            }
        }
        patched.push_back({document.path, ok(json::serialize(parsed))});
    }
    return {ok(json::serialize(chart)), std::move(patched)};
}

auto readLe32(std::span<const std::byte> bytes, std::size_t offset) -> std::uint32_t {
    auto value = std::uint32_t{};
    for (std::size_t i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(std::to_integer<unsigned>(bytes[offset + i]))
                 << (8 * i);
    return value;
}

void writeLe32(std::span<std::byte> bytes, std::size_t offset, std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i)
        bytes[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 255U);
}

auto encodeHex(std::span<const std::byte> bytes) -> std::string {
    constexpr auto digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        const auto value = std::to_integer<unsigned>(byte);
        hex += digits[value >> 4];
        hex += digits[value & 15];
    }
    return hex;
}

auto decodeHex(std::string_view hex) -> std::vector<std::byte> {
    REQUIRE(hex.size() % 2 == 0);
    const auto nibble = [](char c) -> unsigned {
        if (c >= '0' && c <= '9')
            return static_cast<unsigned>(c - '0');
        if (c >= 'a' && c <= 'f')
            return static_cast<unsigned>(c - 'a' + 10);
        throw std::runtime_error("invalid hex");
    };
    std::vector<std::byte> bytes(hex.size() / 2);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        bytes[i] = static_cast<std::byte>((nibble(hex[2 * i]) << 4) | nibble(hex[2 * i + 1]));
    return bytes;
}

//  Re-encode a valid artifact with one RES1 visibility byte flipped, keeping section and header
//  CRCs consistent so only the binding validator can reject the decoded carrier.
auto capsuleWithAliasConflict(const gp::CompiledCapsule& capsule,
                              const gp::CompiledArtifactLimits& limits) -> std::vector<std::byte> {
    auto bytes = ok(gp::encodeCompiledCapsule(capsule, limits));
    const auto sections = readLe32(bytes, 24);
    std::size_t sectionOffset = 0;
    std::size_t sectionSize = 0;
    std::size_t entry = 0;
    for (std::uint32_t i = 0; i < sections; ++i) {
        const auto candidate = 96 + static_cast<std::size_t>(i) * 32;
        if (std::string_view{reinterpret_cast<const char*>(bytes.data() + candidate), 4} ==
            "RES1") {
            entry = candidate;
            sectionOffset = readLe32(bytes, candidate + 8);
            sectionSize = readLe32(bytes, candidate + 12);
            break;
        }
    }
    REQUIRE(entry != 0);
    auto rows = ok(gp::detail::decodeResourcePayload(
        std::span<const std::byte>{bytes}.subspan(sectionOffset, sectionSize), limits));
    REQUIRE(rows.bindings.size() == 2);
    rows.bindings[1].visible = true;
    auto encoded = ok(gp::detail::encodeResourcePayload(rows, limits));
    REQUIRE(encoded.size() == sectionSize);
    std::ranges::copy(encoded, bytes.begin() + static_cast<std::ptrdiff_t>(sectionOffset));
    writeLe32(bytes, entry + 24, chart::packed::crc32(encoded));
    writeLe32(bytes, 92, chart::packed::crc32(std::span<const std::byte>{bytes}.first(92)));
    return bytes;
}

auto graphWithAliasConflict(const gp::CompiledCapsule& capsule,
                            const gp::CompiledArtifactLimits& limits) -> std::string {
    auto text = ok(gp::encodeCompiledGraph(capsule, {1 << 22, 1 << 20, 1 << 18, true}, limits));
    //  Edit only the payload hex in place: re-serializing the JSON would reorder keys and trip the
    //  graph wire's ordering checks before the binding validator runs.
    constexpr std::string_view key = "\"resourcePayload\":\"";
    const auto keyAt = text.find(key);
    REQUIRE(keyAt != std::string::npos);
    const auto begin = keyAt + key.size();
    const auto end = text.find('"', begin);
    REQUIRE(end != std::string::npos);
    auto bytes = decodeHex(std::string_view{text}.substr(begin, end - begin));
    auto rows = ok(gp::detail::decodeResourcePayload(bytes, limits));
    REQUIRE(rows.bindings.size() == 2);
    rows.bindings[1].visible = true;
    auto encoded = ok(gp::detail::encodeResourcePayload(rows, limits));
    REQUIRE(encoded.size() == bytes.size());
    text.replace(begin, end - begin, encodeHex(encoded));
    return text;
}
} // namespace
TEST_CASE("cuexis_rr_compiled_capsule_contract", "[playback][candidate][compiled-presentation]") {
    const auto tests = Path{CUEXIS_SOURCE_DIR} / "tests";
    const auto assetsRoot = tests / "fixtures/chart_format_update/cfu_f_reference_project/assets";
    const auto twins = tests / "gameplay_packed/fixtures";
    auto indexed = readAssets(assetsRoot, "main");
    const auto provider = ok(content::FilesystemContentProvider::create({{"main", assetsRoot}}));
    std::vector<pb::PlaybackAssetDescriptor> descriptors;
    for (const auto& row : indexed) {
        const auto type =
            row.type == gp::ResourceAssetType::texture    ? pb::PlaybackAssetType::Texture
            : row.type == gp::ResourceAssetType::material ? pb::PlaybackAssetType::Material
                                                          : pb::PlaybackAssetType::Mesh;
        descriptors.push_back({row.id, type, row.rootId, row.logicalSource, row.dependencies});
    }
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "normalization.one";
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    const std::vector<chart::ProjectDocument> docs{
        {"templates/core.cxt", readFixture(twins / "core_twin_module.cxt.json")},
        {"templates/move-y.cxt", readFixture(twins / "presentation_twin.cxt.json")}};
    const auto sourceText =
        readFixture(tests / "playback/fixtures/compiled_presentation.chart.json");
    const auto compile = [&](std::string_view text,
                             std::span<const chart::ProjectDocument> documents) {
        auto admission = ctx;
        admission.expectedCompiledDigest.reset();
        return ok(gp::compilePreparedArtifact(text, {admission, documents, indexed, {}}, limits));
    };
    const auto compileAdmitted = [&](std::string_view text,
                                     std::span<const chart::ProjectDocument> documents,
                                     gp::CompiledDecodeContext admission) {
        admission.expectedCompiledDigest.reset();
        return ok(gp::compilePreparedArtifact(text, {admission, documents, indexed, {}}, limits));
    };
    auto source = compile(sourceText, docs);
    ctx.expectedCompiledDigest = source.compiledDigest;
    const auto bytes = ok(gp::encodeCompiledCapsule(source, limits));
    auto binary = ok(reader::decodeCompiledCapsule(bytes, ctx, limits));
    const auto graphText =
        ok(gp::encodeCompiledGraph(source, {1 << 22, 1 << 20, 1 << 18, true}, limits));
    auto graph = ok(reader::decodeCompiledGraph(
        graphText, ctx, {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true}, limits));
    pb::PlaybackCapabilitySet caps{1,
                                   {"cuexis.chart.v5", "cuexis.animation.clip.v2",
                                    "cuexis.animation.layers.v1", "cuexis.behavior.event.v2",
                                    "cuexis.material.snapshot.v1", "cuexis.render.visibility.v1",
                                    "cuexis.source.cxt.v2"}};
    const auto loadArtifact = [&](pb::PlaybackSession& session, gp::CompiledCapsule artifact) {
        auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
            "dynamic", "compiled/dynamic", std::move(artifact), descriptors, provider,
            pb::GameplayPrepareIntent::Presentation));
        auto pending = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
        if (!pending) {
            const auto diagnostics = ok(session.lastOperationDiagnostics());
            std::string details;
            for (const auto& d : diagnostics.items())
                details += std::string{d.code()} + " " + std::string{d.message()} + " ";
            FAIL(std::string{pending.error().code()} + " " + details);
        }
        REQUIRE(session.commit(std::move(*pending)));
        std::vector<pb::PortableResourcePtr> resources;
        for (const auto& resource : ok(session.presentationManifest()).entries)
            resources.push_back(ok(session.acquirePresentationResource(resource.reference)));
        return resources;
    };
    SECTION("Three carriers freeze resources and publish real camera and draw state") {
        for (auto* artifact : {&source, &binary, &graph}) {
            CAPTURE(artifact == &source ? "Source" : artifact == &binary ? "Capsule5" : "Graph2");
            auto anchors = artifact->timing.map.boundaries().anchors;
            auto step = std::find_if(anchors.begin(), anchors.end(), [](const auto& anchor) {
                return anchor.beat.numerator() == 1 && anchor.beat.denominator() == 8;
            });
            REQUIRE(step != anchors.end());
            REQUIRE(step->at.value == 62500);
            auto snapshotProvider = std::make_shared<SnapshotProvider>(provider);
            const auto assetCount = artifact->resources.assets.size();
            REQUIRE(assetCount > 0);
            auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
                "three-way", "compiled/main", std::move(*artifact), descriptors, snapshotProvider,
                pb::GameplayPrepareIntent::Presentation));
            REQUIRE(snapshotProvider->reads == assetCount);
            snapshotProvider->disconnect();
            pb::PlaybackSession session{caps};
            auto candidate = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
            if (!candidate) {
                const auto diagnostics = ok(session.lastOperationDiagnostics());
                std::string details;
                for (const auto& item : diagnostics.items())
                    details += std::string{item.code()} + " " + std::string{item.message()} + " " +
                               std::string{item.fieldPath()} + "\n";
                FAIL(std::string{candidate.error().code()} + " " + details);
            }
            REQUIRE(session.commit(std::move(*candidate)));
            REQUIRE(ok(session.semanticIdentity()).sha256 == *ctx.expectedCompiledDigest);
            auto manifest = ok(session.presentationManifest());
            std::vector<pb::PortableResourcePtr> materialized;
            for (const auto& resource : manifest.entries)
                materialized.push_back(ok(session.acquirePresentationResource(resource.reference)));
            for (auto tick : {0, 62499, 62500}) {
                REQUIRE(session.update({tick / 1000.0, 0, 0}));
                for (auto aspect :
                     {pb::experimental::AspectRatio{16, 9}, pb::experimental::AspectRatio{4, 3}}) {
                    auto frame = ok(pb::experimental::extractLaidOutFrame(
                        session, {{800, 600}, {0, 0, 800, 600}}, {},
                        {pb::experimental::FramingSelection::Exact, aspect}));
                    REQUIRE(frame);
                    REQUIRE(frame->framing());
                    CHECK(frame->framing()->aspect.width == aspect.width);
                    auto& snap = frame->snapshot();
                    REQUIRE(snap.camera.active);
                    const auto& view = snap.camera.viewMatrix;
                    CHECK(view[0] == -0.5f);
                    CHECK(view[5] == -0.25f);
                    CHECK(view[10] == 1.f);
                    CHECK(view[12] == 1.f);
                    CHECK(view[13] == 1.f);
                    CHECK(view[14] == -8.f);
                    auto draw = ok(presentation_renderer::buildPresentationCommands(
                        snap, materialized, false, false, nullptr));
                    CHECK(draw.opaque.size() + draw.transparent.size() == (tick < 62500 ? 2 : 0));
                    CHECK(std::abs(draw.projectionMatrix[5] / draw.projectionMatrix[0] -
                                   static_cast<double>(aspect.width) / aspect.height) < 1e-5);
                    if (tick == 0) {
                        REQUIRE_FALSE(draw.transparent.empty());
                        const auto& root = snap.objects.at(draw.transparent.front().objectIndex);
                        auto depth =
                            -(view[2] * root.worldMatrix[12] + view[6] * root.worldMatrix[13] +
                              view[10] * root.worldMatrix[14] + view[14]);
                        CHECK(std::abs(draw.transparent.front().depthMeters - depth) < 1e-5);
                    }
                }
            }
            auto activeFrame =
                ok(pb::experimental::extractLaidOutFrame(session, {{800, 600}, {0, 0, 800, 600}}));
            REQUIRE(activeFrame);
            const auto activeDigest = frameDigest(session);
            const auto checkActive = [&] {
                auto published = ok(
                    pb::experimental::extractLaidOutFrame(session, {{800, 600}, {0, 0, 800, 600}}));
                REQUIRE(published);
                CHECK(published->source().resultVersion == activeFrame->source().resultVersion);
                CHECK(frameDigest(session) == activeDigest);
                CHECK(ok(session.semanticIdentity()).sha256 == *ctx.expectedCompiledDigest);
                CHECK(snapshotProvider->reads == assetCount);
            };
            const auto freshArtifact = [&] {
                return throughCarrier(compile(sourceText, docs),
                                      artifact == &source   ? 0
                                      : artifact == &binary ? 1
                                                            : 2,
                                      ctx, limits);
            };
            auto wrongDescriptors = descriptors;
            const auto checkedId = freshArtifact().resources.assets.front().id;
            auto descriptor = std::find_if(wrongDescriptors.begin(), wrongDescriptors.end(),
                                           [&](const auto& row) { return row.id == checkedId; });
            REQUIRE(descriptor != wrongDescriptors.end());
            descriptor->logicalSource += ".wrong";
            auto badDescriptor = pb::detail::CompiledSourceAccess::fromArtifact(
                "replacement", "compiled/main", freshArtifact(), std::move(wrongDescriptors),
                provider, pb::GameplayPrepareIntent::Presentation);
            REQUIRE_FALSE(badDescriptor);
            CHECK(badDescriptor.error().code() ==
                  "playback.source.compiled_asset_descriptor_mismatch");
            checkActive();
            std::vector<content::MemoryContentEntry> substitutions;
            for (const auto& row : descriptors) {
                const auto data = readFixture(assetsRoot / row.logicalSource);
                const auto raw = std::as_bytes(std::span{data});
                auto& item = substitutions.emplace_back(content::MemoryContentEntry{
                    row.rootId, row.logicalSource, {raw.begin(), raw.end()}});
                if (row.id == checkedId) {
                    REQUIRE_FALSE(item.bytes.empty());
                    item.bytes.front() ^= std::byte{1};
                }
            }
            auto badBytes = pb::detail::CompiledSourceAccess::fromArtifact(
                "replacement", "compiled/main", freshArtifact(), descriptors,
                ok(content::MemoryContentProvider::create(std::move(substitutions))),
                pb::GameplayPrepareIntent::Presentation);
            REQUIRE_FALSE(badBytes);
            CHECK(badBytes.error().code() == "playback.source.compiled_asset_bytes_mismatch");
            checkActive();
            auto replacement = ok(pb::detail::CompiledSourceAccess::fromArtifact(
                "replacement", "compiled/main", freshArtifact(), descriptors, provider,
                pb::GameplayPrepareIntent::Presentation));
            pb::PlaybackPrepareOptions wrong;
            wrong.parameters.values.push_back({"absent", pb::ChartParameterNumber{1.0}});
            auto refused = session.prepareReload(std::move(replacement), {0, 0, 0},
                                                 pb::ReloadPolicy::RestartAtZero, wrong);
            REQUIRE_FALSE(refused);
            CHECK(refused.error().code() == "playback.source.invalid");
            checkActive();
        }
    }
    SECTION("T-13 default local transform keeps published parent relations representable") {
        const auto makeObject = [](std::string_view id, std::string_view parent,
                                   const char* transform) {
            auto value = jsonValue(std::string{"{\"id\":\""} + std::string{id} +
                                   "\",\"parent\":" + std::string{parent} +
                                   ",\"extensions\":{},\"components\":{"
                                   "\"cuexis.element\":{\"version\":1}}}");
            if (transform != nullptr)
                value.find("components")
                    ->object()
                    ->emplace("cuexis.transform", jsonValue(transform));
            return value;
        };
        const auto documentWith = [&](const char* rootTransform, const char* childTransform) {
            auto document = dynamicSource(sourceText);
            json::Value::Array objects;
            objects.push_back(
                makeObject("019c0000-0000-5abc-8def-000000000010", "null", rootTransform));
            objects.push_back(
                makeObject("019c0000-0000-5abc-8def-000000000011",
                           R"({"domain":"object","id":"019c0000-0000-5abc-8def-000000000010"})",
                           childTransform));
            objects.push_back(makeObject("019c0000-0000-5abc-8def-000000000012", "null", nullptr));
            *document.find("objects") = json::Value{json::Value::Array{std::move(objects)}};
            return ok(json::serialize(document));
        };
        const auto run = [&](std::string_view text, const auto& check) {
            for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
                CAPTURE(carriers[carrier]);
                pb::PlaybackSession session{caps};
                loadArtifact(session, throughCarrier(compile(text, {}), carrier, ctx, limits));
                REQUIRE(session.update({0, 0, 0}));
                check(ok(session.extractFrame({800, 600})));
            }
        };
        run(documentWith(nullptr, nullptr), [](const pb::FrameSnapshot& frame) {
            const auto& root = findObject(frame, "019c0000-0000-5abc-8def-000000000010");
            const auto& child = findObject(frame, "019c0000-0000-5abc-8def-000000000011");
            const auto& orphan = findObject(frame, "019c0000-0000-5abc-8def-000000000012");
            CHECK(root.hasTransform);
            CHECK(child.hasTransform);
            CHECK_FALSE(orphan.hasTransform);
            for (const auto axis : {12, 13, 14}) {
                CHECK(root.worldMatrix[axis] == 0.0F);
                CHECK(child.worldMatrix[axis] == 0.0F);
            }
        });
        const auto rootTransform = R"({"version":1,"position":[1,2,3],
            "rotation":[0,0,0,1],"scale":[1,1,1]})";
        const auto childTransform = R"({"version":1,"position":[0,0,4],
            "rotation":[0,0,0,1],"scale":[1,1,1]})";
        run(documentWith(rootTransform, childTransform), [](const pb::FrameSnapshot& frame) {
            const auto& root = findObject(frame, "019c0000-0000-5abc-8def-000000000010");
            const auto& child = findObject(frame, "019c0000-0000-5abc-8def-000000000011");
            const auto& orphan = findObject(frame, "019c0000-0000-5abc-8def-000000000012");
            CHECK(root.hasTransform);
            CHECK(child.hasTransform);
            CHECK_FALSE(orphan.hasTransform);
            CHECK(root.worldMatrix[12] == 1.0F);
            CHECK(root.worldMatrix[13] == 2.0F);
            CHECK(root.worldMatrix[14] == 3.0F);
            CHECK(child.worldMatrix[12] == 1.0F);
            CHECK(child.worldMatrix[13] == 2.0F);
            CHECK(child.worldMatrix[14] == 7.0F);
        });
    }
    SECTION("PA-02 loops Stop and finite fill sample real frames through all carriers") {
        auto document = dynamicSource(sourceText);
        *document.find("timing")->find("stops") = jsonValue(R"([
            {"beat":{"numerator":5,"denominator":4},"durationMs":100}])");
        *document.find("animationClips") = jsonValue(R"([{
            "id":"loop","version":2,"durationBeats":{"numerator":1,"denominator":1},
            "tracks":[{"property":"transform.position.x","segments":[{
                "startBeat":{"numerator":0,"denominator":1},
                "durationBeats":{"numerator":1,"denominator":1},
                "startValue":0,"endValue":2,"startSlope":1,"endSlope":1}]}],
            "stepTracks":[{"property":"render.material","steps":[
                {"beat":{"numerator":0,"denominator":1},"value":{"domain":"asset","id":"material.opaque"}},
                {"beat":{"numerator":1,"denominator":4},"value":{"domain":"asset","id":"material.blend"}}]}]
        }])");
        *document.find("behaviors") = jsonValue(R"([{
            "id":"hide","type":"behavior.event","version":2,"events":[],
            "stepEvents":[{"property":"render.visible","beat":{"numerator":5,"denominator":4},"value":false}]
        }])");
        auto& objects = *document.find("objects")->array();
        auto& components = *objects.front().find("components")->object();
        components.emplace(
            "cuexis.behavior",
            jsonValue(R"({"version":1,"behavior":{"domain":"behavior","id":"hide"}})"));
        components.emplace("cuexis.animator",
                           jsonValue(R"({"version":1,"templateBindings":[],"layers":[{
            "layerId":"layer","priority":0,"weight":1,
            "propertyMask":{"properties":["transform.position.x","render.material"],"prefixes":[]},
            "blendGroups":[{"groupId":"group","mode":"override","weight":1,"instances":[{
                "instanceId":"instance","clip":{"domain":"animation","id":"loop"},
                "startBeat":{"numerator":0,"denominator":1},"iterations":"infinite",
                "fillMode":"none","weight":1,
                "propertyMask":{"properties":["transform.position.x","render.material"],"prefixes":[]}
            }]}]}]})"));
        for (const auto* fill : {"hold", "none"}) {
            auto object = objects.front();
            *object.find("id") = json::Value{fill == std::string_view{"hold"}
                                                 ? "019c0000-0000-5abc-8def-000000000002"
                                                 : "019c0000-0000-5abc-8def-000000000003"};
            object.find("components")->object()->erase("cuexis.behavior");
            *object.find("components")
                 ->find("cuexis.transform")
                 ->find("position")
                 ->array()
                 ->data() = json::Value{3.0};
            auto& instance = object.find("components")
                                 ->find("cuexis.animator")
                                 ->find("layers")
                                 ->array()
                                 ->front()
                                 .find("blendGroups")
                                 ->array()
                                 ->front()
                                 .find("instances")
                                 ->array()
                                 ->front();
            *instance.find("instanceId") = json::Value{std::string{"instance."} + fill};
            *instance.find("iterations") = json::Value{std::uint64_t{2}};
            *instance.find("fillMode") = json::Value{fill};
            objects.push_back(std::move(object));
        }
        const auto text = ok(json::serialize(document));
        struct Expected {
            std::int64_t tick;
            const char* material;
            double x;
            bool visible;
        };
        constexpr Expected expected[]{Expected{124999, "material.opaque", 0.499996, true},
                                      {125000, "material.blend", 0.5, true},
                                      {499999, "material.blend", 1.999996, true},
                                      {500000, "material.opaque", 0, true},
                                      {624999, "material.opaque", 0.499996, true},
                                      {625000, "material.blend", 0.5, false},
                                      {724999, "material.blend", 0.5, false},
                                      {725000, "material.blend", 0.5, false},
                                      {1099999, "material.blend", 1.999996, false},
                                      {1100000, "material.opaque", 0, false},
                                      {1224999, "material.opaque", 0.499996, false},
                                      {1225000, "material.blend", 0.5, false}};
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            for (bool jump : {false, true}) {
                CAPTURE(carriers[carrier], jump);
                pb::PlaybackSession session{caps};
                const auto resources =
                    loadArtifact(session, throughCarrier(compile(text, {}), carrier, ctx, limits));
                for (const auto& row : expected) {
                    if (jump && row.tick != expected[std::size(expected) - 1].tick)
                        continue;
                    CAPTURE(row.tick);
                    REQUIRE(session.update({row.tick / 1000.0, 0, 0}));
                    const auto frame = ok(session.extractFrame({800, 600}));
                    const auto& object = findObject(frame, dynamicObjectId);
                    CHECK(std::abs(object.worldMatrix[12] - row.x) < 1e-5);
                    CHECK(object.materialAssetId == row.material);
                    CHECK(object.visible == row.visible);
                    if (row.tick == 1100000) {
                        const auto& hold =
                            findObject(frame, "019c0000-0000-5abc-8def-000000000002");
                        const auto& none =
                            findObject(frame, "019c0000-0000-5abc-8def-000000000003");
                        CHECK(hold.worldMatrix[12] == 2);
                        CHECK(hold.materialAssetId == "material.blend");
                        CHECK(none.worldMatrix[12] == 3);
                        CHECK(none.materialAssetId == "material.opaque");
                    }
                }
            }
        }
    }
    SECTION("PA-02 BPM 137 uses integer event and animation boundaries") {
        auto document = dynamicSource(sourceText);
        *document.find("timing")->find("defaultBpm") = json::Value{137.0};
        *document.find("behaviors") = jsonValue(R"([{
            "id":"at.one","type":"behavior.event","version":2,"stepEvents":[],"events":[{
                "property":"transform.position.x","startBeat":{"numerator":1,"denominator":1},
                "durationBeats":{"numerator":0,"denominator":1},"startValue":9,"endValue":9,
                "startSlope":0,"endSlope":0}]},
            {"id":"saved.anchor","type":"behavior.event","version":2,"events":[],
             "stepEvents":[{"property":"render.visible",
                "beat":{"numerator":3,"denominator":1},"value":true}]}])");
        *document.find("animationClips") = jsonValue(R"([{
            "id":"quantized","version":2,"durationBeats":{"numerator":3,"denominator":1},
            "tracks":[{"property":"transform.position.y","segments":[{
                "startBeat":{"numerator":1,"denominator":1},
                "durationBeats":{"numerator":1,"denominator":1},
                "startValue":10,"endValue":20,"startSlope":1,"endSlope":1}]}],
            "stepTracks":[{"property":"render.visible","steps":[
                {"beat":{"numerator":0,"denominator":1},"value":true},
                {"beat":{"numerator":1,"denominator":1},"value":false}]},
                {"property":"render.material","steps":[
                {"beat":{"numerator":0,"denominator":1},"value":{"domain":"asset","id":"material.opaque"}},
                {"beat":{"numerator":1,"denominator":1},"value":{"domain":"asset","id":"material.blend"}}]}]}])");
        auto& components = *document.find("objects")->array()->front().find("components")->object();
        components.emplace(
            "cuexis.behavior",
            jsonValue(R"({"version":1,"behavior":{"domain":"behavior","id":"at.one"}})"));
        components.emplace("cuexis.animator",
                           jsonValue(R"({"version":1,"templateBindings":[],"layers":[{
            "layerId":"quantized.layer","priority":0,"weight":1,
            "propertyMask":{"properties":["transform.position.y","render.visible","render.material"],"prefixes":[]},
            "blendGroups":[{"groupId":"quantized.group","mode":"override","weight":1,"instances":[{
                "instanceId":"quantized.instance","clip":{"domain":"animation","id":"quantized"},
                "startBeat":{"numerator":0,"denominator":1},"iterations":"infinite",
                "fillMode":"none","weight":1,
                "propertyMask":{"properties":["transform.position.y","render.visible","render.material"],"prefixes":[]}
            }]}]}]})"));
        const auto text = ok(json::serialize(document));
        // Independent R(beat * 60000000 / 137), not TimingMap output. The second cycle's
        // beats 4, 6 and 7 are deliberately absent from TIM1. Beats 1 and 7 round down.
        struct Expected {
            std::int64_t tick;
            double x, y;
            bool visible;
        };
        constexpr Expected expected[]{{437955, 0, 0, true},    {437956, 9, 10, false},
                                      {875912, 9, 20, false},  {1313869, 9, 0, true},
                                      {1751824, 9, 0, true},   {1751825, 9, 10, false},
                                      {2627736, 9, 20, false}, {2627737, 9, 0, true},
                                      {3065692, 9, 0, true},   {3065693, 9, 10, false}};
        // The unbound BHV Step above declares beat 3 independently of ANI anchor lowering.
        // Saved anchors are authoritative. Delay beat 3 while preserving the legal key set.
        // Dynamic beat 4 clamps to that anchor; continuous progress still comes from 137 BPM.
        constexpr Expected savedExpected[]{{1999999, 9, 20, false},
                                           {2000000, 9, 15.6666666667, false},
                                           {2627737, 9, 0, true},
                                           {3065693, 9, 10, false}};
        for (bool saved : {false, true}) {
            for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
                CAPTURE(carriers[carrier], saved);
                auto artifact = compile(text, {});
                if (saved) {
                    const auto tables = artifact.timing.map.boundaries();
                    std::vector<timing::AnchoredBeat> anchors(tables.anchors.begin(),
                                                              tables.anchors.end());
                    std::vector<timing::RationalBeat> required;
                    bool changed = false;
                    for (auto& anchor : anchors) {
                        required.push_back(anchor.beat);
                        if (anchor.beat.numerator() == 3 && anchor.beat.denominator() == 1) {
                            anchor.at.value = 2000000;
                            changed = true;
                        }
                    }
                    REQUIRE(changed);
                    artifact.timing.map = ok(timing::TimingMap::fromCompiled(
                        {137, {}, {}}, {tables.tempos, tables.stops, anchors}, required));
                    artifact = withCompiledBindings(std::move(artifact), {}, ctx, limits);
                }
                artifact = throughCarrier(std::move(artifact), carrier, ctx, limits);
                const auto anchors = artifact.timing.map.boundaries().anchors;
                REQUIRE(std::ranges::none_of(anchors, [](const auto& anchor) {
                    return (anchor.beat.numerator() == 4 || anchor.beat.numerator() == 6 ||
                            anchor.beat.numerator() == 7) &&
                           anchor.beat.denominator() == 1;
                }));
                pb::PlaybackSession session{caps};
                const auto resources = loadArtifact(session, std::move(artifact));
                for (const auto& row : saved ? std::span<const Expected>{savedExpected}
                                             : std::span<const Expected>{expected}) {
                    CAPTURE(row.tick);
                    REQUIRE(session.update({row.tick / 1000.0, 0, 0}));
                    const auto frame = ok(session.extractFrame({800, 600}));
                    const auto& object = findObject(frame, dynamicObjectId);
                    CHECK(std::abs(object.worldMatrix[12] - row.x) < 1e-5);
                    CHECK(std::abs(object.worldMatrix[13] - row.y) < 1e-5);
                    CHECK(object.visible == row.visible);
                    CHECK(object.materialAssetId ==
                          (row.visible ? "material.opaque" : "material.blend"));
                }
            }
        }
    }
    SECTION("TT-06 zero-duration tempo step and chart offset survive every carrier") {
        auto document = dynamicSource(sourceText);
        *document.find("timing") = jsonValue(R"({
            "offsetMs":20.001,"defaultBpm":120,
            "tempoEvents":[{"startBeat":{"numerator":1,"denominator":1},
                            "durationBeats":{"numerator":0,"denominator":1},
                            "startBpm":120,"endBpm":120,"startSlope":0,"endSlope":0}],
            "stops":[{"beat":{"numerator":2,"denominator":1},"durationMs":20}]})");
        const auto text = ok(json::serialize(document));
        const auto rb = [](std::int64_t numerator, std::int64_t denominator) {
            auto created = timing::RationalBeat::create(numerator, denominator);
            REQUIRE(created);
            return *created;
        };
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            auto artifact = throughCarrier(compile(text, docs), carrier, ctx, limits);
            CHECK(artifact.timing.chartOffsetUs == 20001);
            // The authored offset is quantised once; it does not move any discrete anchor.
            CHECK(artifact.timing.map.beatToTime(rb(1, 1))->value == 500000);
            CHECK(artifact.timing.map.beatToTime(rb(3, 2))->value == 750000);
            REQUIRE(artifact.timing.map.boundaries().stops.size() == 1);
            CHECK(artifact.timing.map.boundaries().stops[0].start.value == 1000000);
            CHECK(artifact.timing.map.boundaries().stops[0].end.value == 1020000);
            CHECK(artifact.timing.map.beatToTime(rb(3, 1))->value == 1520000);
            // An uncorrected source clock at position 0 enters chart time at -20001 us.
            CHECK(0 - artifact.timing.chartOffsetUs == -20001);
            auto timeline = pb::RuntimeTimeline::create(20.001);
            REQUIRE(timeline);
            const audio::SourceClockSample sourceSample{0.0, audio::PlaybackState::Playing, 0};
            const auto runtimeFrame = timeline->advance(sourceSample);
            REQUIRE(runtimeFrame);
            CHECK(std::abs(runtimeFrame->chartTimeMs + 20.001) < 1e-9);
            CHECK(std::llround(runtimeFrame->chartTimeMs * 1000.0) == -20001);
        }
    }
    SECTION("GP-01 the same anchor keys resolve under BPM 120, 240 and 137") {
        const auto rb = [](std::int64_t numerator, std::int64_t denominator) {
            auto created = timing::RationalBeat::create(numerator, denominator);
            REQUIRE(created);
            return *created;
        };
        std::vector<std::vector<timing::RationalBeat>> keySets;
        std::vector<std::int64_t> beatOneTicks;
        std::vector<std::int64_t> beatThreeHalvesTicks;
        const auto expectedTick = [](double bpm, double beats) {
            return static_cast<std::int64_t>(std::llround(60000000.0 * beats / bpm));
        };
        for (const double bpm : {120.0, 240.0, 137.0}) {
            CAPTURE(bpm);
            auto document = dynamicSource(sourceText);
            *document.find("timing")->find("defaultBpm") = json::Value{bpm};
            const auto text = ok(json::serialize(document));
            const auto artifact = compile(text, docs);
            CHECK(artifact.timing.map.beatToTime(rb(1, 1))->value == expectedTick(bpm, 1.0));
            CHECK(artifact.timing.map.beatToTime(rb(3, 2))->value == expectedTick(bpm, 1.5));
            beatOneTicks.push_back(artifact.timing.map.beatToTime(rb(1, 1))->value);
            beatThreeHalvesTicks.push_back(artifact.timing.map.beatToTime(rb(3, 2))->value);
            std::vector<timing::RationalBeat> keys;
            for (const auto& anchor : artifact.timing.map.boundaries().anchors)
                keys.push_back(anchor.beat);
            std::ranges::sort(keys);
            keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
            keySets.push_back(std::move(keys));
        }
        REQUIRE(keySets.size() == 3);
        CHECK(keySets[0] == keySets[1]);
        CHECK(keySets[0] == keySets[2]);
        // The saved anchor keys are BPM-independent; only their resolved ticks scale.
        CHECK(beatOneTicks[1] * 2 == beatOneTicks[0]);
        CHECK(beatOneTicks[2] ==
              static_cast<std::int64_t>(std::llround(beatOneTicks[0] * 120.0 / 137.0)));
        CHECK(beatThreeHalvesTicks[1] * 2 == beatThreeHalvesTicks[0]);
    }
    SECTION("PA-03 authoritative RES1 uses full identity and explicit Exact direction") {
        auto document = dynamicSource(sourceText);
        const auto original = jsonValue(sourceText);
        for (const auto* key : {"cxtImports", "cxtInstances"})
            *document.find(key) = *original.find(key);
        auto& objects = *document.find("objects")->array();
        for (const auto* id :
             {"019c0000-0000-5abc-8def-000000000002", "019c0000-0000-5abc-8def-000000000003"}) {
            auto object = objects.front();
            *object.find("id") = json::Value{std::string{id}};
            objects.push_back(std::move(object));
        }
        const auto text = ok(json::serialize(document));
        constexpr std::array<std::int64_t, 4> errors{-10001, -10000, 14999, 15000};
        constexpr std::array directions{
            pb::GameplayTimingDirection::Early, pb::GameplayTimingDirection::Exact,
            pb::GameplayTimingDirection::Exact, pb::GameplayTimingDirection::Late};
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            for (std::size_t attempt = 0; attempt < errors.size() + 1; ++attempt) {
                const bool timerMiss = attempt == errors.size();
                CAPTURE(carriers[carrier], attempt, timerMiss);
                auto artifact = compile(text, docs);
                const auto requirements = artifact.gameplay.requirements();
                const auto selected = std::ranges::find_if(requirements, [](const auto& row) {
                    return row.identity.invocationId == "core.bind";
                });
                const auto other = std::ranges::find_if(requirements, [](const auto& row) {
                    return row.identity.invocationId == "core.twin";
                });
                REQUIRE(selected != requirements.end());
                REQUIRE(other != requirements.end());
                REQUIRE(selected->identity.requirementLocalId ==
                        other->identity.requirementLocalId);
                // B(2 + 1/3) at 120 BPM, independently rounded, not sampled from TimingMap.
                constexpr std::int64_t target = 1166667;
                REQUIRE(selected->timing.phaseTargets.front().chartTick.value() == target);
                const auto requirement =
                    static_cast<std::uint32_t>(selected - requirements.begin());
                const auto otherRequirement =
                    static_cast<std::uint32_t>(other - requirements.begin());
                const auto entity = [&](std::string_view id) {
                    const auto found =
                        std::ranges::find_if(artifact.chart.entities, [&](const auto& e) {
                            const auto* explicitId =
                                std::get_if<chart::ExplicitEntityIdentity>(&e.identity);
                            return explicitId && explicitId->objectId.value == id;
                        });
                    REQUIRE(found != artifact.chart.entities.end());
                    return static_cast<std::uint32_t>(found - artifact.chart.entities.begin());
                };
                const auto outcome = static_cast<std::uint8_t>(timerMiss ? 1 : 0);
                std::vector<gp::PreparedBindingRow> bindings{
                    {"any",
                     requirement,
                     0,
                     outcome,
                     0,
                     entity("019c0000-0000-5abc-8def-000000000002"),
                     false,
                     0,
                     2000000,
                     0,
                     {}},
                    {"exact",
                     requirement,
                     0,
                     outcome,
                     2,
                     entity(dynamicObjectId),
                     false,
                     0,
                     2000000,
                     0,
                     {}},
                    {"other.identity",
                     otherRequirement,
                     0,
                     0,
                     0,
                     entity("019c0000-0000-5abc-8def-000000000003"),
                     false,
                     0,
                     2000000,
                     0,
                     {}}};
                auto [patchedText, patchedDocs] =
                    withAuthorBindings(text, docs, artifact, bindings);
                auto authoritative = compile(patchedText, patchedDocs);
                artifact = throughCarrier(std::move(authoritative), carrier, ctx, limits);
                REQUIRE(artifact.resources.bindings.size() == 3);
                pb::PlaybackSession session{caps};
                const auto resources = loadArtifact(session, std::move(artifact));
                REQUIRE(session.update({0, 0, 0}));
                CHECK(findObject(ok(session.extractFrame({800, 600})), dynamicObjectId).visible);
                auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
                auto* owner = pb::detail::GameplaySettlementAccess::sessionForTest(session);
                REQUIRE(owner != nullptr);
                const auto run = ok(judgement::detail::SessionAccess::replay(*owner)).run;
                if (!timerMiss) {
                    judgement::CanonicalInput input{
                        {judgement::ObservationTick{judgement::Tick{target + errors[attempt]}},
                         "domain.binding.one", "keyboard", "lane.one",
                         judgement::InputAction::press, std::nullopt, std::nullopt},
                        judgement::IngressSequence{}};
                    REQUIRE(owner->submitCanonical(std::vector{input}));
                }
                const auto horizon = timerMiss ? 1500000 : 1200000;
                const auto advanced = ok(pb::experimental::advanceGameplay(
                    session, {horizon}, {run.sessionScope, run.runEpoch}, buffer));
                REQUIRE(advanced.written > 0);
                const auto event = buffer.at(0);
                REQUIRE(event);
                CHECK(buffer.dictionary().phases[event->phaseIndex].requirement.invocationId ==
                      "core.bind");
                if (timerMiss) {
                    CHECK(event->outcome == pb::GameplayOutcome::Miss);
                    CHECK_FALSE(event->error);
                    CHECK_FALSE(event->direction);
                } else {
                    CHECK(event->outcome == pb::GameplayOutcome::Hit);
                    CHECK(event->error == errors[attempt]);
                    CHECK(event->direction == directions[attempt]);
                    REQUIRE(event->gradeIndex < buffer.dictionary().grades.size());
                    CHECK(buffer.dictionary().grades[event->gradeIndex] ==
                          (attempt == 1 ? "Great" : "Good"));
                }
                REQUIRE(session.update({horizon / 1000.0, 0, 0}));
                const auto frame = ok(session.extractFrame({800, 600}));
                CHECK(findObject(frame, dynamicObjectId).visible ==
                      (timerMiss || attempt == 0 || attempt == 3));
                CHECK_FALSE(findObject(frame, "019c0000-0000-5abc-8def-000000000002").visible);
                CHECK(findObject(frame, "019c0000-0000-5abc-8def-000000000003").visible);
                const auto digest = frameDigest(session);
                const auto version = ok(session.presentationSource()).resultVersion;
                CHECK_FALSE(session.update({-1, 0, 0}));
                CHECK(frameDigest(session) == digest);
                CHECK(ok(session.presentationSource()).resultVersion == version);
                REQUIRE(session.update({2000, 0, 0}));
                const auto expired = ok(session.extractFrame({800, 600}));
                CHECK(findObject(expired, dynamicObjectId).visible);
                CHECK(findObject(expired, "019c0000-0000-5abc-8def-000000000002").visible);
            }
        }
    }
    SECTION("PA-03 settlement history appends without post-seal allocation") {
        auto artifact = compile(sourceText, docs);
        auto phases = artifact.gameplay.settlementDictionary().phases;
        pb::detail::SettlementProjectionHistory history;
        history.phases = std::move(phases);
        history.events.resize(artifact.gameplay.settlementCapacity());
        REQUIRE(history.events.size() >= 2);
        std::array<judgement::SettlementEvent, 2> events{
            judgement::SettlementEvent{judgement::Tick{1000000}, 0, 0, judgement::Outcome::hit,
                                       judgement::TickDelta{-10000},
                                       judgement::TimingDirection::exact},
            judgement::SettlementEvent{judgement::Tick{1100000}, 1, 0, judgement::Outcome::miss,
                                       std::nullopt, std::nullopt}};
#if defined(CUEXIS_SETTLEMENT_BUFFER_ALLOCATION_PROBE)
        {
            f135_probe::CountScope control;
            const std::string allocation(64, 'x');
            (void)allocation;
        }
        REQUIRE(f135_probe::attemptCount() > 0);
        {
            f135_probe::CountScope counting;
            history.append(std::span{events}.first(1), judgement::AdvanceStatus::ongoing);
        }
        CHECK(f135_probe::attemptCount() == 0);
        CHECK(f135_probe::successCount() == 0);
        {
            f135_probe::FailScope failing;
            history.append(std::span{events}.subspan(1), judgement::AdvanceStatus::completed);
        }
        CHECK(f135_probe::attemptCount() == 0);
#else
        history.append(events, judgement::AdvanceStatus::completed);
#endif
        CHECK(history.written == 2);
        CHECK(history.events[0] == events[0]);
        CHECK(history.events[1] == events[1]);
        CHECK(history.mayProject);
    }
    SECTION("PA-02 sub-microsecond loop uses rational phase after rounding") {
        auto document = dynamicSource(sourceText);
        *document.find("animationClips") = jsonValue(R"([{
            "id":"short","version":2,"durationBeats":{"numerator":3,"denominator":2000000},
            "tracks":[{"property":"transform.position.x","segments":[{
                "startBeat":{"numerator":0,"denominator":1},
                "durationBeats":{"numerator":3,"denominator":2000000},
                "startValue":0,"endValue":3,"startSlope":1,"endSlope":1}]}],"stepTracks":[]
        }])");
        document.find("objects")
            ->array()
            ->front()
            .find("components")
            ->object()
            ->emplace("cuexis.animator", jsonValue(R"({"version":1,"templateBindings":[],
                "layers":[{"layerId":"short.layer","priority":0,"weight":1,
                "propertyMask":{"properties":["transform.position.x"],"prefixes":[]},
                "blendGroups":[{"groupId":"short.group","mode":"override","weight":1,"instances":[{
                    "instanceId":"short.instance","clip":{"domain":"animation","id":"short"},
                    "startBeat":{"numerator":0,"denominator":1},"iterations":"infinite",
                    "fillMode":"none","weight":1,
                    "propertyMask":{"properties":["transform.position.x"],"prefixes":[]}
                }]}]}]})"));
        const auto text = ok(json::serialize(document));
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            pb::PlaybackSession session{caps};
            const auto resources =
                loadArtifact(session, throughCarrier(compile(text, {}), carrier, ctx, limits));
            REQUIRE(session.update({0.0, 0, 0}));
            const auto firstFrame = ok(session.extractFrame({800, 600}));
            CHECK(std::abs(findObject(firstFrame, dynamicObjectId).worldMatrix[12]) < 1e-6);
            //  tick 1 is the second round: local 0.25/0.75 of the 0.75 us round, progress 1/3.
            REQUIRE(session.update({0.001, 0, 0}));
            const auto frame = ok(session.extractFrame({800, 600}));
            CHECK(std::abs(findObject(frame, dynamicObjectId).worldMatrix[12] - 1.0) < 1e-6);
        }
    }
    SECTION("PA-02 CXT2 scaled additive Y samples the same imported program") {
        auto document = dynamicSource(sourceText);
        //  The duration scale is an author parameter reference; the chart default (2) must be
        //  frozen into the compiled instance rather than read from a literal.
        document.find("parameters")->array()->push_back(jsonValue(R"(
            {"id":"motion.scale","type":"rational",
             "default":{"numerator":2,"denominator":1},"constraints":{}})"));
        *document.find("timing")->find("stops") = jsonValue(R"([
            {"beat":{"numerator":5,"denominator":4},"durationMs":100}])");
        *document.find("animationTemplateImports") = jsonValue(R"([
            {"id":"import.one","source":"templates/move-y.cxt"}])");
        auto& components = *document.find("objects")->array()->front().find("components")->object();
        components.emplace("cuexis.animator",
                           jsonValue(R"({"version":1,"layers":[],"templateBindings":[{
            "bindingId":"scaled.y","template":{"domain":"animation-template","id":"import.one"},
            "startBeat":{"numerator":8,"denominator":1},
            "durationScale":{"parameter":{"domain":"chart-parameter","id":"motion.scale"}},
            "weight":1,"priority":4}]})"));
        std::vector<chart::ProjectDocument> imported{{"templates/move-y.cxt", R"({
            "format":"cuexis.animation-template","version":2,"moduleId":"import.one","moduleKind":"animation",
            "metadata":{},"parameters":[],"prototypes":[],"patterns":[],
            "animations":[{"id":"different.export","application":{"coordinateSpace":"local","blendMode":"additive",
                "iterations":1,"fillMode":"hold"},"clip":{"version":2,
                "durationBeats":{"numerator":1,"denominator":1},"tracks":[{
                    "property":"transform.position.y","segments":[{
                        "startBeat":{"numerator":0,"denominator":1},"durationBeats":{"numerator":1,"denominator":1},
                        "startValue":0,"endValue":1,"startSlope":1,"endSlope":1}]}],"stepTracks":[]}}],
            "exports":[{"kind":"animation","id":"different.export"}],"requiredExtensions":[],"extensions":{}})"}};
        const auto text = ok(json::serialize(document));
        {
            const auto sourceArtifact = compile(text, imported);
            REQUIRE(sourceArtifact.presentation.animation.objects.size() == 1);
            const auto& layer = sourceArtifact.presentation.animation.objects.front().layers.at(0);
            const auto& instance = layer.groups.at(0).instances.at(0);
            CHECK(instance.scale.numerator() == 2);
            CHECK(instance.scale.denominator() == 1);
            //  The imported Clip2 carries transform.position.y only, so the CXT2 instance mask
            //  holds exactly that bit; no author prefix input exists on this path.
            constexpr auto yBit = static_cast<std::uint16_t>(1U << 1U);
            CHECK(instance.mask == yBit);
            CHECK(layer.mask == yBit);
        }
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            pb::PlaybackSession session{caps};
            const auto resources = loadArtifact(
                session, throughCarrier(compile(text, imported), carrier, ctx, limits));
            for (const auto tick : {4100000, 4600000, 5100000, 5600000}) {
                REQUIRE(session.update({tick / 1000.0, 0, 0}));
                const auto frame = ok(session.extractFrame({800, 600}));
                const auto& object = findObject(frame, dynamicObjectId);
                CHECK(std::abs(object.worldMatrix[13] -
                               std::min(1.0, (tick - 4100000) / 1000000.0)) < 1e-6);
                CHECK(std::abs(object.materialOpacity - 128.0 / 255.0) < 1e-6);
            }
        }
    }
    SECTION("T-13 CXT2 finished source keeps framings and source windows through a real frame") {
        auto document = dynamicSource(sourceText);
        const auto original = jsonValue(sourceText);
        for (const auto* key : {"cxtImports", "cxtInstances"})
            *document.find(key) = *original.find(key);
        *document.find("timing")->find("stops") =
            jsonValue(R"([{"beat":{"numerator":5,"denominator":4},"durationMs":100}])");
        *document.find("animationTemplateImports") =
            jsonValue(R"([{"id":"import.one","source":"templates/move-y.cxt"}])");
        auto& components = *document.find("objects")->array()->front().find("components")->object();
        components.emplace("cuexis.animator", jsonValue(R"({"version":1,"layers":[],
            "templateBindings":[{"bindingId":"cxt2.y",
            "template":{"domain":"animation-template","id":"import.one"},
            "startBeat":{"numerator":8,"denominator":1},
            "durationScale":{"numerator":2,"denominator":1},"weight":1,"priority":4}]})"));
        const std::vector<chart::ProjectDocument> cxt2Docs{
            {"templates/core.cxt", readFixture(twins / "core_twin_module.cxt.json")},
            {"templates/move-y.cxt", R"({
                "format":"cuexis.animation-template","version":2,"moduleId":"import.one",
                "moduleKind":"animation","metadata":{},"parameters":[],"prototypes":[],
                "patterns":[],"animations":[{"id":"different.export",
                "application":{"coordinateSpace":"local","blendMode":"additive",
                "iterations":1,"fillMode":"hold"},"clip":{"version":2,
                "durationBeats":{"numerator":1,"denominator":1},"tracks":[{
                "property":"transform.position.y","segments":[{
                "startBeat":{"numerator":0,"denominator":1},
                "durationBeats":{"numerator":1,"denominator":1},
                "startValue":0,"endValue":1,"startSlope":1,"endSlope":1}]}],
                "stepTracks":[]}}],"exports":[{"kind":"animation","id":"different.export"}],
                "requiredExtensions":[],"extensions":{}})"}};
        const auto text = ok(json::serialize(document));
        const auto sourceArtifact = compile(text, cxt2Docs);
        REQUIRE(sourceArtifact.presentation.scene.framings.size() == 2);
        CHECK(sourceArtifact.presentation.scene.framings[0].width == 16);
        CHECK(sourceArtifact.presentation.scene.framings[0].height == 9);
        CHECK(sourceArtifact.presentation.scene.framings[1].width == 4);
        CHECK(sourceArtifact.presentation.scene.framings[1].height == 3);
        //  The authored source windows are carried through compilation; the runtime receives the
        //  phase declaration ordinal rather than reconstructing it from the phase kind.
        bool hasTapWindow = false;
        for (const auto& requirement : sourceArtifact.gameplay.requirements()) {
            for (const auto& window : requirement.timing.successWindows) {
                hasTapWindow = hasTapWindow || (window.phase.kind == judgement::PhaseKind::tap &&
                                                window.phase.declarationOrdinal == 1);
            }
        }
        CHECK(hasTapWindow);
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            pb::PlaybackSession session{caps};
            loadArtifact(session, throughCarrier(compile(text, cxt2Docs), carrier, ctx, limits));
            for (const auto tick : {4100000, 4600000}) {
                REQUIRE(session.update({tick / 1000.0, 0, 0}));
                for (const auto aspect :
                     {pb::experimental::AspectRatio{16, 9}, pb::experimental::AspectRatio{4, 3}}) {
                    const auto laid = ok(pb::experimental::extractLaidOutFrame(
                        session, {{800, 600}, {0, 0, 800, 600}}, {},
                        {pb::experimental::FramingSelection::Exact, aspect}));
                    REQUIRE(laid);
                    REQUIRE(laid->framing());
                    CHECK(laid->framing()->aspect.width == aspect.width);
                    CHECK(laid->framing()->aspect.height == aspect.height);
                    const auto& object = findObject(laid->snapshot(), dynamicObjectId);
                    CHECK(std::abs(object.worldMatrix[13] -
                                   std::min(1.0, (tick - 4100000) / 1000000.0)) < 1e-6);
                }
            }
        }
    }
    SECTION("RR-F547 CXT2 Animation rejects old syntax and bad references") {
        auto document = dynamicSource(sourceText);
        *document.find("animationTemplateImports") =
            jsonValue(R"([{"id":"import.one","source":"templates/move-y.cxt"}])");
        auto& components = *document.find("objects")->array()->front().find("components")->object();
        components.emplace("cuexis.animator", jsonValue(R"({"version":1,"layers":[],
            "templateBindings":[{"bindingId":"test.bind",
            "template":{"domain":"animation-template","id":"import.one"},
            "startBeat":{"numerator":8,"denominator":1},
            "durationScale":{"numerator":2,"denominator":1},"weight":1,"priority":4}]})"));
        const auto baseText = ok(json::serialize(document));
        const auto replaceOnce = [](std::string text, std::string_view from, std::string_view to) {
            const auto position = text.find(from);
            REQUIRE(position != std::string::npos);
            text.replace(position, from.size(), to);
            return text;
        };
        constexpr std::string_view documentPath = "templates/move-y.cxt";
        const auto module = std::string{kCxt2AnimationModule};
        const auto docsWith = [&](std::string_view text) {
            return std::vector<chart::ProjectDocument>{
                {std::string{documentPath}, std::string{text}}};
        };
        const auto checkReject = [&](std::string_view chartText,
                                     const std::vector<chart::ProjectDocument>& documents,
                                     std::string_view code, std::string_view path,
                                     std::span<const std::string_view> allowedCodes) {
            CAPTURE(code, path);
            const auto resolved = chart::compileChartV5Source(chartText, documents, limits.chart);
            CHECK_FALSE(resolved.value.has_value());
            bool found = false;
            bool unexpectedCode = false;
            for (const auto& item : resolved.diagnostics.items()) {
                const std::string_view fieldPath = item.fieldPath();
                found = found || (item.code() == code && fieldPath == path);
                unexpectedCode = unexpectedCode ||
                                 std::ranges::find(allowedCodes, item.code()) == allowedCodes.end();
            }
            CHECK(found);
            CHECK_FALSE(unexpectedCode);
            auto admission = ctx;
            admission.expectedCompiledDigest.reset();
            const auto rejected =
                gp::compilePreparedArtifact(chartText, {admission, documents, indexed, {}}, limits);
            REQUIRE_FALSE(rejected);
        };
        const auto expectReject = [&](std::string_view chartText,
                                      const std::vector<chart::ProjectDocument>& documents,
                                      std::string_view code, std::string_view path) {
            const std::array<std::string_view, 1> allowed{code};
            checkReject(chartText, documents, code, path, allowed);
        };

        expectReject(baseText, docsWith(replaceOnce(module, R"("version": 2)", R"("version": 1)")),
                     "cxt.version.unsupported", "$/version");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("moduleKind": "animation")",
                                          R"("moduleKind": "pattern")")),
                     "cxt.v2.module_kind_unsupported", "$/moduleKind");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("moduleId": "import.one")",
                                          R"("moduleId": "import.other")")),
                     "cxt.template.id_mismatch", "$/moduleId");
        expectReject(
            baseText,
            docsWith(replaceOnce(module, R"("exports":[{"kind":"animation","id":"alpha.export"}])",
                                 R"("exports":[])")),
            "cxt.v2.exports_invalid", "$/exports");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"({"kind":"animation","id":"alpha.export"})",
                                          R"({"kind":"pattern","id":"alpha.export"})")),
                     "cxt.v2.exports_invalid", "$/exports");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"({"kind":"animation","id":"alpha.export"})",
                                          R"({"kind":"animation","id":"gone"})")),
                     "cxt.v2.exports_invalid", "$/exports/0/id");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("id":"unused")", R"("id":"alpha.export")")),
                     "cxt.v2.id_duplicate", "$/animations/1/id");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("parameters": [])", R"("parameters": [{}])")),
                     "cxt.v2.module_shape_invalid", "$/parameters");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("requiredExtensions":[])",
                                          R"("requiredExtensions":[{}])")),
                     "cxt.v2.extension_unsupported", "$/requiredExtensions");
        expectReject(
            baseText,
            docsWith(replaceOnce(module, R"("clip":{"version":2)", R"("clip":{"version":1)")),
            "chart.version.unsupported", "$/animations/0/clip/version");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("property":"render.alpha")",
                                          R"("property":"material.opacity")")),
                     "chart.animation.clip_invalid", "$/animations/1/clip/tracks/0/property");
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("endSlope":0.5)", R"("endSlope":-0.5)")),
                     "chart.animation.clip_invalid", "$/animations/1/clip/tracks/0/segments/0");
        for (const auto* token : {"-1", "256"}) {
            const auto mutated =
                replaceOnce(module, R"("endValue":255)", R"("endValue":)" + std::string{token});
            expectReject(baseText, docsWith(mutated), "chart.animation.clip_invalid",
                         "$/animations/1/clip/tracks/0/segments/0/endValue");
        }
        {
            //  Integer overflow/negative inputs emit the typed clip diagnostic plus the schema
            //  type diagnostic; the observed contract-relevant leaf is json.type.mismatch.
            const std::array<std::string_view, 2> allowed{"json.type.mismatch",
                                                          "chart.animation.clip_invalid"};
            checkReject(
                baseText, docsWith(replaceOnce(module, R"("endValue":255)", R"("endValue":255.0)")),
                "json.type.mismatch", "$/animations/1/clip/tracks/0/segments/0/endValue", allowed);
        }
        expectReject(baseText,
                     docsWith(replaceOnce(module, R"("coordinateSpace":"local")",
                                          R"("coordinateSpace":"world")")),
                     "cxt.template.invalid", "$/animations/0/application/coordinateSpace");
        expectReject(
            baseText,
            docsWith(replaceOnce(module, R"("blendMode":"override")", R"("blendMode":"additive")")),
            "chart.animation.additive_unsupported", "$/animations/0/clip/stepTracks");
        //  Snapshot failures: a missing module document and a duplicate portable path.
        expectReject(baseText, {}, "cxt.import.missing", "$/animationTemplateImports/0/source");
        {
            auto duplicated = docsWith(module);
            duplicated.push_back({"templates/MOVE-Y.cxt", module});
            expectReject(baseText, duplicated, "cxt.import.duplicate", "$/projectDocuments");
        }
        //  Binding relation failures.
        const auto missingTemplate =
            replaceOnce(baseText, R"("template":{"domain":"animation-template","id":"import.one"})",
                        R"("template":{"domain":"animation-template","id":"missing.one"})");
        expectReject(missingTemplate, docsWith(module),
                     "chart.animation.template_reference_missing",
                     "$/objects/0/components/cuexis.animator/templateBindings/0/template");
        {
            auto duplicateBinding = jsonValue(baseText);
            auto& animator = *duplicateBinding.find("objects")
                                  ->array()
                                  ->front()
                                  .find("components")
                                  ->object()
                                  ->at("cuexis.animator")
                                  .object();
            auto& bindings = *animator.at("templateBindings").array();
            auto copy = bindings.front();
            bindings.push_back(std::move(copy));
            const auto text = ok(json::serialize(duplicateBinding));
            expectReject(text, docsWith(module), "chart.animation.template_binding_conflict",
                         "$/objects/0/components/cuexis.animator/templateBindings/1/bindingId");
        }
        //  Old v2 author syntax (Behavior Event v1 / Keyframe) never substitutes for v5.
        for (const auto* behavior :
             {R"({"id":"b.event","type":"behavior.event","version":1,"events":[]})",
              R"({"id":"b.keys","type":"behavior.keyframe","version":1,"keys":[]})"}) {
            auto old = jsonValue(baseText);
            *old.find("behaviors") = jsonValue(std::string{"["} + behavior + "]");
            expectReject(ok(json::serialize(old)), docsWith(module),
                         "json.schema.validation_failed", "$/behaviors/0");
        }
    }
    SECTION("PA-02 capability admission keeps the active frame for both prepare intents") {
        constexpr std::array requirements{"cuexis.chart.v5",
                                          "cuexis.animation.clip.v2",
                                          "cuexis.animation.layers.v1",
                                          "cuexis.behavior.event.v2",
                                          "cuexis.source.cxt.v2",
                                          "cuexis.material.snapshot.v1",
                                          "cuexis.render.visibility.v1"};
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            for (auto intent : {pb::GameplayPrepareIntent::Presentation,
                                pb::GameplayPrepareIntent::GameplayOnly}) {
                // The positive row supplies only new versions. Old versions appear solely
                // in the negative rows, where they must not substitute for a missing ID.
                for (std::size_t row = 0; row <= requirements.size(); ++row) {
                    const std::string_view missing = row == 0 ? "" : requirements[row - 1];
                    if (carrier != 0 && missing == "cuexis.source.cxt.v2")
                        continue;
                    CAPTURE(carriers[carrier], intent, missing);
                    auto supported = caps;
                    if (carrier != 0)
                        std::erase(supported.ids, "cuexis.source.cxt.v2");
                    if (!missing.empty()) {
                        std::erase(supported.ids, missing);
                        for (const auto* old : {"cuexis.chart.v4", "cuexis.animation.clip.v1",
                                                "cuexis.behavior.event.v1", "cuexis.source.cxt.v1"})
                            supported.ids.emplace_back(old);
                    }
                    pb::PlaybackSession session{std::move(supported)};
                    REQUIRE(session.load(baselineSource(), pb::PlaybackMode::ChartClock));
                    REQUIRE(session.update({17, 0, 0}));
                    const auto active = ok(session.presentationSource());
                    const auto identity = ok(session.semanticIdentity()).sha256;
                    const auto digest = frameDigest(session);
                    auto artifact = throughCarrier(compile(sourceText, docs), carrier, ctx, limits);
                    CHECK(artifact.sourceCapabilityRequirements.empty() == (carrier != 0));
                    auto snapshotProvider = std::make_shared<SnapshotProvider>(provider);
                    const auto assetCount = artifact.resources.assets.size();
                    auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
                        "capabilities", "compiled/main", std::move(artifact), descriptors,
                        snapshotProvider, intent));
                    snapshotProvider->disconnect();
                    auto pending = session.prepareReload(std::move(entry), {17, 0, 0},
                                                         pb::ReloadPolicy::RestartAtZero);
                    if (missing.empty()) {
                        REQUIRE(pending);
                        REQUIRE(session.commit(std::move(*pending)));
                        CHECK(ok(session.semanticIdentity()).sha256 == *ctx.expectedCompiledDigest);
                        REQUIRE(pb::experimental::prepareGameplaySettlementBuffer(session));
                    } else {
                        REQUIRE_FALSE(pending);
                        CHECK(pending.error().code() == "playback.capability.preflight_failed");
                        const auto diagnostics = ok(session.lastOperationDiagnostics());
                        REQUIRE(diagnostics.items().size() == 1);
                        CHECK(hasCapabilityDiagnostic(diagnostics, missing));
                        CHECK(ok(session.presentationSource()).resultVersion ==
                              active.resultVersion);
                        CHECK(ok(session.presentationSource()).contentRevision ==
                              active.contentRevision);
                        CHECK(ok(session.semanticIdentity()).sha256 == identity);
                        CHECK(frameDigest(session) == digest);
                    }
                    CHECK(snapshotProvider->reads == assetCount);
                }
            }
        }
    }
    SECTION("PA-02 minimal v5 and unbound CXT2 imports derive only applicable requirements") {
        const auto original = ok(json::parse(sourceText, {1 << 22, 128, 1 << 20}));
        auto document = original;
        for (const auto* key : {"templates", "behaviors", "animationClips",
                                "animationTemplateImports", "cxtImports", "cxtInstances"})
            *document.find(key) = json::Value{json::Value::Array{}};
        *document.find("objects") = ok(json::parse(R"([{
            "id":"019c0000-0000-5abc-8def-000000000001","parent":null,
            "components":{"cuexis.transform":{"version":1,"position":[0,0,0],
                          "rotation":[0,0,0,1],"scale":[1,1,1]}},"extensions":{}}])",
                                                   {1 << 20, 128, 1 << 20}));
        const auto minimal = ok(json::serialize(document));
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            for (auto intent : {pb::GameplayPrepareIntent::Presentation,
                                pb::GameplayPrepareIntent::GameplayOnly}) {
                for (bool allowV5 : {false, true}) {
                    CAPTURE(carriers[carrier], intent, allowV5);
                    pb::PlaybackSession session{
                        {1, allowV5 ? std::vector<std::string>{"cuexis.chart.v5"}
                                    : std::vector<std::string>{"cuexis.chart.v4"}}};
                    auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
                        "minimal", "compiled/minimal",
                        throughCarrier(compile(minimal, {}), carrier, ctx, limits), {}, nullptr,
                        intent));
                    auto pending =
                        session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
                    if (allowV5) {
                        if (!pending) {
                            const auto diagnostics = ok(session.lastOperationDiagnostics());
                            std::string details;
                            for (const auto& d : diagnostics.items())
                                details +=
                                    std::string{d.code()} + " " + std::string{d.message()} + " ";
                            FAIL(std::string{pending.error().code()} + " " +
                                 std::string{pending.error().message()} + " " + details);
                        }
                        REQUIRE(pending);
                        REQUIRE(session.commit(std::move(*pending)));
                    } else {
                        REQUIRE_FALSE(pending);
                        CHECK(hasCapabilityDiagnostic(ok(session.lastOperationDiagnostics()),
                                                      "cuexis.chart.v5"));
                        CHECK(ok(session.state()) == pb::SessionState::Empty);
                    }
                }
            }
        }
        *document.find("animationTemplateImports") = *original.find("animationTemplateImports");
        const auto unbound = ok(json::serialize(document));
        for (bool allowCxt2 : {false, true}) {
            CAPTURE(allowCxt2);
            auto supported = caps;
            if (!allowCxt2) {
                std::erase(supported.ids, "cuexis.source.cxt.v2");
                supported.ids.emplace_back("cuexis.source.cxt.v1");
            }
            pb::PlaybackSession session{supported};
            auto entry = ok(pb::detail::CompiledSourceAccess::fromArtifact(
                "unbound", "compiled/unbound", compile(unbound, docs), descriptors, provider,
                pb::GameplayPrepareIntent::Presentation));
            auto pending = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
            if (allowCxt2) {
                REQUIRE(pending);
                REQUIRE(session.commit(std::move(*pending)));
            } else {
                REQUIRE_FALSE(pending);
                CHECK(hasCapabilityDiagnostic(ok(session.lastOperationDiagnostics()),
                                              "cuexis.source.cxt.v2"));
            }
        }
        *document.find("requiredExtensions") = json::Value{json::Value::Array{}};
        auto admission = ctx;
        admission.expectedCompiledDigest.reset();
        auto missingExtension = gp::compilePreparedArtifact(ok(json::serialize(document)),
                                                            {admission, docs, indexed, {}}, limits);
        REQUIRE_FALSE(missingExtension);
        CHECK(missingExtension.error().code() == "json.schema.validation_failed");
    }
    SECTION("same-id alias conflicts are rejected on Source, Capsule5 and Graph2") {
        auto base = compile(sourceText, docs);
        REQUIRE(base.owners.size() >= 2);
        const auto target = static_cast<std::uint32_t>(std::distance(
            base.chart.entities.begin(),
            std::find_if(base.chart.entities.begin(), base.chart.entities.end(),
                         [](const auto& entity) {
                             return std::ranges::any_of(entity.components, [](const auto& c) {
                                 return std::holds_alternative<chart::CanonicalRenderable>(c);
                             });
                         })));
        REQUIRE(target < base.chart.entities.size());
        const auto row = [&](std::uint32_t requirement, std::int64_t start,
                             bool visible) -> gp::PreparedBindingRow {
            return {"alias.one", requirement, 0,
                    0,           0,           target,
                    visible,     start,       std::optional<std::int64_t>{start + 2000000},
                    0,           {}};
        };
        const auto expectRejected = [](const auto& rejected, const char* carrier) {
            INFO(carrier);
            REQUIRE_FALSE(rejected);
            CHECK(rejected.error().code() == "packed.requirements.invalid");
            CHECK(rejected.error().message().find("conflicting") != std::string::npos);
        };
        for (const bool sameRequirement : {true, false}) {
            CAPTURE(sameRequirement);
            std::vector<gp::PreparedBindingRow> valid{row(0, 0, false),
                                                      row(sameRequirement ? 0U : 1U, 50, false)};
            auto [validText, validDocs] = withAuthorBindings(sourceText, docs, base, valid);
            auto validArtifact = compile(validText, validDocs);
            REQUIRE(validArtifact.resources.bindings.size() == 2);
            //  Source: the authored payload itself carries the divergent visible flag.
            auto conflicted = valid;
            conflicted[1].visible = true;
            auto [badText, badDocs] = withAuthorBindings(sourceText, docs, base, conflicted);
            auto admission = ctx;
            admission.expectedCompiledDigest.reset();
            expectRejected(
                gp::compilePreparedArtifact(badText, {admission, badDocs, indexed, {}}, limits),
                "Source");
            //  Readers: flip only the RES1 visibility byte of an otherwise valid artifact while
            //  keeping section/header CRCs consistent. Binding validation runs before the
            //  compiled digest comparison, so the stale digest cannot mask the diagnostic.
            const auto binaryBytes = capsuleWithAliasConflict(validArtifact, limits);
            auto readerContext = ctx;
            readerContext.expectedCompiledDigest.reset();
            expectRejected(reader::decodeCompiledCapsule(binaryBytes, readerContext, limits),
                           "Capsule5");
            const auto graphTextInvalid = graphWithAliasConflict(validArtifact, limits);
            expectRejected(reader::decodeCompiledGraph(
                               graphTextInvalid, readerContext,
                               {1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true},
                               limits),
                           "Graph2");
        }
    }
    SECTION("non-empty requirements reject an empty binding source table") {
        auto artifact = compile(sourceText, docs);
        const auto view = artifact.gameplay.records();
        judgement::BeatGameplayProduct product;
        product.rows = std::move(artifact.rows);
        product.beatKeys = std::move(artifact.beatKeys);
        product.latePolicy = view.latePolicy;
        product.requirements.assign(view.requirements.begin(), view.requirements.end());
        product.resources.assign(view.resources.begin(), view.resources.end());
        product.timers.assign(view.timers.begin(), view.timers.end());
        product.normalizedScore = *view.normalizedScore;
        gp::detail::CompiledArtifactRows rows{
            std::move(artifact.chart),  std::move(artifact.presentation),
            std::move(artifact.timing), std::move(product),
            std::move(artifact.owners), std::move(artifact.resources)};
        rows.bindingSources.clear();
        auto admission = ctx;
        admission.expectedCompiledDigest.reset();
        auto rejected = gp::detail::finalizeCompiledArtifact(std::move(rows), admission, limits);
        REQUIRE_FALSE(rejected);
        CHECK(rejected.error().message().find("parallel to GPR0") != std::string::npos);
        CHECK(rejected.error().context().back().value == "/GPR0");
    }
    SECTION("ordinary source JSON lowers RES1 FactBinding rows without prepared-row fixtures") {
        using V = json::Value;
        using O = V::Object;
        using A = V::Array;

        auto chart = jsonValue(sourceText);
        auto* gameplay = chart.find("gameplay");
        REQUIRE(gameplay != nullptr);
        auto* common = gameplay->find("common");
        REQUIRE(common != nullptr);
        common->object()->insert_or_assign("factBindings", V{A{V{"source.binding"}}});
        const std::string targetId = "019c0000-0000-5abc-8def-000000000002";
        auto bindings = jsonValue(R"([{
            "bindingId":"source.binding",
            "source":{
                "chartEntryId":"chart.entry.one",
                "invocationId":"core.bind",
                "moduleId":"module.one",
                "exportId":"export.one",
                "emissionPath":[{"nodeId":"__direct__","repeatIndex":"0"}],
                "requirementLocalId":"req.one"
            },
            "phase":"tap","outcome":"hit","timing":"any",
            "target":"019c0000-0000-5abc-8def-000000000002",
            "visible":false,"start":123456,"end":null,
            "aggregation":"any","groupMembers":[]
        }])");
        common->object()->insert_or_assign("presentationBindings", std::move(bindings));

        const auto hasTargetIdentity = [](const V& requirement) {
            const auto* identity = requirement.find("identity");
            const auto* chartEntry = identity == nullptr ? nullptr : identity->find("chartEntryId");
            const auto* invocation = identity == nullptr ? nullptr : identity->find("invocationId");
            const auto* moduleId = identity == nullptr ? nullptr : identity->find("moduleId");
            const auto* exportId = identity == nullptr ? nullptr : identity->find("exportId");
            const auto* localId =
                identity == nullptr ? nullptr : identity->find("requirementLocalId");
            const auto* emissionPath =
                identity == nullptr ? nullptr : identity->find("emissionPath");
            if (chartEntry == nullptr || chartEntry->string() == nullptr ||
                *chartEntry->string() != "chart.entry.one" || invocation == nullptr ||
                invocation->string() == nullptr || *invocation->string() != "core.bind" ||
                moduleId == nullptr || moduleId->string() == nullptr ||
                *moduleId->string() != "module.one" || exportId == nullptr ||
                exportId->string() == nullptr || *exportId->string() != "export.one" ||
                localId == nullptr || localId->string() == nullptr ||
                *localId->string() != "req.one" || emissionPath == nullptr ||
                emissionPath->array() == nullptr || emissionPath->array()->size() != 1)
                return false;
            const auto& step = emissionPath->array()->front();
            const auto* node = step.find("nodeId");
            const auto* repeat = step.find("repeatIndex");
            return node != nullptr && node->string() != nullptr &&
                   *node->string() == "__direct__" && repeat != nullptr &&
                   repeat->string() != nullptr && *repeat->string() == "0";
        };

        std::size_t patchedRequirementCount = 0;
        std::vector<chart::ProjectDocument> authoredDocuments;
        authoredDocuments.reserve(docs.size());
        for (const auto& document : docs) {
            auto module =
                ok(json::parse(document.utf8Text, json::ParseLimits{1U << 22, 128, 1U << 20}));
            auto* extensions = module.find("extensions");
            auto* gameplayExtension =
                extensions == nullptr ? nullptr : extensions->find("cuexis.gameplay.v3");
            auto* requirements =
                gameplayExtension == nullptr ? nullptr : gameplayExtension->find("requirements");
            if (requirements != nullptr && requirements->array() != nullptr) {
                for (auto& requirement : *requirements->array()) {
                    if (!hasTargetIdentity(requirement))
                        continue;
                    requirement.object()->insert_or_assign("factBindingRefs",
                                                           V{A{V{"source.binding"}}});
                    ++patchedRequirementCount;
                }
            }
            authoredDocuments.push_back({document.path, ok(json::serialize(module))});
        }
        REQUIRE(patchedRequirementCount == 1);

        auto artifact = compile(ok(json::serialize(chart)), authoredDocuments);
        REQUIRE(artifact.resources.bindings.size() == 1);
        const auto& lowered = artifact.resources.bindings.front();
        CHECK(lowered.id == "source.binding");
        CHECK(lowered.phase == 0);
        CHECK(lowered.outcome == 0);
        CHECK(lowered.timing == 0);
        CHECK(lowered.visible == false);
        CHECK(lowered.start == 123456);
        CHECK_FALSE(lowered.end.has_value());
        CHECK(lowered.aggregation == 0);
        CHECK(lowered.groupMembers.empty());

        const auto target = std::ranges::find_if(artifact.chart.entities, [&](const auto& entity) {
            return chart::candidateExecutionId(entity.identity) == targetId;
        });
        REQUIRE(target != artifact.chart.entities.end());
        CHECK(lowered.target ==
              static_cast<std::uint32_t>(target - artifact.chart.entities.begin()));

        const auto owner = std::ranges::find_if(artifact.owners, [](const auto& candidate) {
            const auto& identity = candidate.requirement;
            return identity.chartEntryId == "chart.entry.one" &&
                   identity.invocationId == "core.bind" && identity.moduleId == "module.one" &&
                   identity.exportId == "export.one" &&
                   identity.emissionPath ==
                       std::vector<judgement::EmissionPathStep>{{"__direct__", 0}} &&
                   identity.requirementLocalId == "req.one";
        });
        REQUIRE(owner != artifact.owners.end());
        CHECK(lowered.requirement == static_cast<std::uint32_t>(owner - artifact.owners.begin()));
        REQUIRE(artifact.rows.grc0FactBindings.size() == 1);
        const auto& factBindingRow = artifact.rows.grc0FactBindings.front();
        const auto factBindingId = std::ranges::find_if(factBindingRow, [](const auto& atom) {
            return std::holds_alternative<std::string>(atom);
        });
        REQUIRE(factBindingId != factBindingRow.end());
        CHECK(std::get<std::string>(*factBindingId) == "source.binding");

        std::size_t factBindingReferenceCount = 0;
        for (const auto& document : authoredDocuments) {
            const auto module =
                ok(json::parse(document.utf8Text, json::ParseLimits{1U << 22, 128, 1U << 20}));
            const auto* extension = module.find("extensions");
            const auto* gameplayExtension =
                extension == nullptr ? nullptr : extension->find("cuexis.gameplay.v3");
            const auto* requirements =
                gameplayExtension == nullptr ? nullptr : gameplayExtension->find("requirements");
            if (requirements == nullptr || requirements->array() == nullptr)
                continue;
            factBindingReferenceCount +=
                std::ranges::count_if(*requirements->array(), [&](const auto& requirement) {
                    const auto* refs = requirement.find("factBindingRefs");
                    return hasTargetIdentity(requirement) && refs != nullptr &&
                           refs->array() != nullptr && refs->array()->size() == 1 &&
                           refs->array()->front().string() != nullptr &&
                           *refs->array()->front().string() == "source.binding";
                });
        }
        CHECK(factBindingReferenceCount == 1);
    }

    SECTION("PA-05 non-empty authored bindings are carrier stable") {
        auto base = compile(sourceText, docs);
        REQUIRE(base.owners.size() >= 2);
        const auto target = static_cast<std::uint32_t>(std::distance(
            base.chart.entities.begin(),
            std::find_if(base.chart.entities.begin(), base.chart.entities.end(),
                         [](const auto& entity) {
                             return std::ranges::any_of(entity.components, [](const auto& c) {
                                 return std::holds_alternative<chart::CanonicalRenderable>(c);
                             });
                         })));
        REQUIRE(target < base.chart.entities.size());
        const auto row = [&](std::string id, std::uint32_t requirement,
                             std::int64_t start) -> gp::PreparedBindingRow {
            return {std::move(id),
                    requirement,
                    0,
                    0,
                    0,
                    target,
                    false,
                    start,
                    std::optional<std::int64_t>{start + 2000000},
                    0,
                    {}};
        };
        const std::vector<gp::PreparedBindingRow> authored{row("binding.one", 0, 0),
                                                           row("binding.two", 1, 50)};
        auto [validText, validDocs] = withAuthorBindings(sourceText, docs, base, authored);
        const auto sourceArtifact = compile(validText, validDocs);
        REQUIRE(sourceArtifact.resources.bindings.size() == authored.size());
        const auto bindingText = [](const gp::PreparedBindingRow& binding) {
            std::string text =
                binding.id + "|" + std::to_string(binding.requirement) + "|" +
                std::to_string(binding.phase) + "|" + std::to_string(binding.outcome) + "|" +
                std::to_string(binding.timing) + "|" + std::to_string(binding.target) + "|" +
                std::to_string(binding.visible) + "|" + std::to_string(binding.start) + "|" +
                (binding.end ? std::to_string(*binding.end) : std::string{"-"}) + "|" +
                std::to_string(binding.aggregation);
            for (const auto& member : binding.groupMembers)
                text += "|" + member;
            return text;
        };
        std::vector<std::vector<std::string>> bindingsByCarrier;
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            auto artifact = throughCarrier(compile(validText, validDocs), carrier, ctx, limits);
            REQUIRE(artifact.resources.bindings.size() == authored.size());
            std::vector<std::string> texts;
            for (const auto& binding : artifact.resources.bindings)
                texts.push_back(bindingText(binding));
            bindingsByCarrier.push_back(std::move(texts));
        }
        REQUIRE(bindingsByCarrier.size() == carriers.size());
        for (std::size_t carrier = 1; carrier < bindingsByCarrier.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            CHECK(bindingsByCarrier[carrier] == bindingsByCarrier[0]);
        }
    }
    SECTION("PA-05 coordinator policy mutation stays source-self-consistent") {
        const auto twinSource =
            readFixture(tests / "gameplay_packed/fixtures/presentation_source_twin.chart.json");
        const auto baseline = compile(twinSource, docs);
        CHECK(baseline.owners.size() >= 2);
        auto document = ok(json::parse(twinSource, json::ParseLimits{1U << 22, 128, 1U << 20}));
        auto* gameplay = document.find("gameplay");
        REQUIRE(gameplay != nullptr);
        auto* common = gameplay->find("common");
        REQUIRE(common != nullptr);
        REQUIRE(common->object() != nullptr);
        *common->find("coordinatorPolicy") = jsonValue(R"("coordinator.policy.greedy_v1.changed")");
        auto admission = ctx;
        admission.expectedCompiledDigest.reset();
        const auto mutated = gp::compilePreparedArtifact(ok(json::serialize(document)),
                                                         {admission, docs, indexed, {}}, limits);
        REQUIRE_FALSE(mutated);
        CHECK(mutated.error().code() == "json.schema.validation_failed");
        const auto context = [&mutated](std::string_view key) -> std::string_view {
            for (const auto& item : mutated.error().context())
                if (item.key == key)
                    return item.value;
            return {};
        };
        CHECK(context("fieldPath") == "$/gameplay/common/coordinatorPolicy");
    }
    SECTION("RR-F431 v5 source stops local clip parsing at budget") {
        const auto clipBody = [](std::string_view id) {
            return std::string{R"({"id":")"} + std::string{id} +
                   R"(","version":2,"durationBeats":{"numerator":1,"denominator":1},)"
                   R"("tracks":[{"property":"transform.position.x","segments":[{)"
                   R"("startBeat":{"numerator":0,"denominator":1},)"
                   R"("durationBeats":{"numerator":1,"denominator":1},)"
                   R"("startValue":0,"endValue":1,"startSlope":0,"endSlope":0}]}],)"
                   R"("stepTracks":[]})";
        };
        const auto documentWithClips = [&](std::string_view clips) {
            auto document = dynamicSource(sourceText);
            *document.find("animationClips") =
                jsonValue(std::string{"["} + std::string{clips} + "]");
            return ok(json::serialize(document));
        };
        auto custom = limits;
        custom.chart.maxAnimationClips = 2;
        const auto compileWith = [&](std::string_view text) {
            auto admission = ctx;
            admission.expectedCompiledDigest.reset();
            return gp::compilePreparedArtifact(text, {admission, docs, indexed, {}}, custom);
        };
        const auto first = clipBody("clip.one");
        const auto second = clipBody("clip.two");
        REQUIRE(compileWith(documentWithClips(first)).has_value());
        REQUIRE(compileWith(documentWithClips(first + "," + second)).has_value());
        // N+1: the third entry is a schema-valid duplicate whose typed parse would report
        // chart.animation.clip_invalid; the budget must stop before it is parsed.
        const auto overText = documentWithClips(first + "," + second + "," + first);
        const auto over = compileWith(overText);
        REQUIRE_FALSE(over);
        CHECK(over.error().code() == "chart.animation.generated_limit");
        CHECK(over.error().code() != "chart.animation.clip_invalid");
        const auto hasCode = [](const auto& diagnostics, std::string_view code) {
            return std::ranges::any_of(diagnostics.items(),
                                       [&](const auto& item) { return item.code() == code; });
        };
        const auto resolved = chart::compileChartV5Source(overText, {}, custom.chart);
        CHECK(hasCode(resolved.diagnostics, "chart.animation.generated_limit"));
        CHECK_FALSE(hasCode(resolved.diagnostics, "chart.animation.clip_invalid"));
        // With room for the third entry the same bad tail is parsed and rejected by its own code.
        custom.chart.maxAnimationClips = 3;
        const auto admitted = compileWith(overText);
        REQUIRE_FALSE(admitted);
        CHECK(admitted.error().code() == "chart.animation.clip_invalid");
    }

    SECTION("PA-03 factory-direct three carriers keep records owners transition score and final "
            "statistics") {
        struct EventRow {
            std::int64_t tick{};
            std::uint32_t phaseIndex{}, gradeIndex{};
            std::uint8_t outcome{};
            std::optional<std::int64_t> error;
            std::optional<std::uint8_t> direction;
        };
        struct Observation {
            gp::Digest compiledDigest{};
            std::string preparedIdentity, contentIdentity;
            gp::Digest semanticIdentity{};
            std::vector<std::byte> scorePayload;
            std::vector<gp::RequirementOwner> owners;
            std::vector<std::string> grades;
            std::vector<EventRow> events;
            std::vector<std::string> dictionaryPhases;
            std::size_t written{};
            std::optional<std::uint64_t> processedThrough;
            std::uint8_t status{};
            std::uint8_t faultStage{};
            std::uint8_t faultReason{};
            std::optional<pb::GameplayNormalizedScoreResult> score;
            std::uint64_t frameDigest{};
        };
        std::vector<Observation> observations;
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            auto artifact = throughCarrier(compile(sourceText, docs), carrier, ctx, limits);
            const auto view = artifact.gameplay.records();
            REQUIRE(view.normalizedScore != nullptr);
            Observation observation;
            observation.compiledDigest = artifact.compiledDigest;
            observation.preparedIdentity = std::string{view.preparedIdentity};
            observation.contentIdentity = std::string{view.contentIdentity};
            observation.scorePayload =
                ok(gp::detail::encodeScorePayload(*view.normalizedScore, limits));
            observation.owners = artifact.owners;
            const auto dictionary = artifact.gameplay.settlementDictionary();
            for (const auto& phase : dictionary.phases)
                observation.dictionaryPhases.push_back(phaseKey(phase));
            observation.grades = dictionary.grades;

            pb::PlaybackSession session{caps};
            loadArtifact(session, std::move(artifact));
            REQUIRE(session.update({0, 0, 0}));
            auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
            auto* owner = pb::detail::GameplaySettlementAccess::sessionForTest(session);
            REQUIRE(owner != nullptr);
            const auto run = ok(judgement::detail::SessionAccess::replay(*owner)).run;
            const auto advanced = ok(pb::experimental::advanceGameplay(
                session, {2000000}, {run.sessionScope, run.runEpoch}, buffer));
            observation.written = advanced.written;
            observation.processedThrough =
                advanced.processedThrough
                    ? std::optional<std::uint64_t>{advanced.processedThrough->value}
                    : std::nullopt;
            observation.status = static_cast<std::uint8_t>(advanced.status);
            observation.faultStage = static_cast<std::uint8_t>(advanced.fault.stage);
            observation.faultReason = static_cast<std::uint8_t>(advanced.fault.reason);
            observation.score = advanced.score;
            for (std::size_t i = 0; i < advanced.written; ++i) {
                const auto event = buffer.at(i);
                REQUIRE(event);
                observation.events.push_back(
                    {event->tick.value, event->phaseIndex, event->gradeIndex,
                     static_cast<std::uint8_t>(event->outcome), event->error,
                     event->direction
                         ? std::optional<std::uint8_t>{static_cast<std::uint8_t>(*event->direction)}
                         : std::nullopt});
            }
            REQUIRE(session.update({2000.0, 0, 0}));
            observation.frameDigest = frameDigest(session);
            observation.semanticIdentity = ok(session.semanticIdentity()).sha256;
            observations.push_back(std::move(observation));
        }
        REQUIRE(observations.size() == carriers.size());
        const auto sameEvents = [](const auto& left, const auto& right) {
            if (left.size() != right.size())
                return false;
            for (std::size_t i = 0; i < left.size(); ++i) {
                const auto& a = left[i];
                const auto& b = right[i];
                if (a.tick != b.tick || a.phaseIndex != b.phaseIndex ||
                    a.gradeIndex != b.gradeIndex || a.outcome != b.outcome || a.error != b.error ||
                    a.direction != b.direction)
                    return false;
            }
            return true;
        };
        const auto sameOwners = [](const auto& left, const auto& right) {
            return std::ranges::equal(left, right, [](const auto& a, const auto& b) {
                return a.requirement == b.requirement && chart::candidateExecutionId(a.entity) ==
                                                             chart::candidateExecutionId(b.entity);
            });
        };
        for (std::size_t carrier = 1; carrier < observations.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            const auto& left = observations[carrier];
            const auto& right = observations[0];
            CHECK(left.compiledDigest == right.compiledDigest);
            CHECK(left.preparedIdentity == right.preparedIdentity);
            CHECK(left.contentIdentity == right.contentIdentity);
            CHECK(left.scorePayload == right.scorePayload);
            CHECK(sameOwners(left.owners, right.owners));
            CHECK(left.grades == right.grades);
            CHECK(left.dictionaryPhases == right.dictionaryPhases);
            CHECK(sameEvents(left.events, right.events));
            CHECK(left.written == right.written);
            CHECK(left.processedThrough == right.processedThrough);
            CHECK(left.status == right.status);
            CHECK(left.faultStage == right.faultStage);
            CHECK(left.faultReason == right.faultReason);
            REQUIRE(static_cast<bool>(left.score) == static_cast<bool>(right.score));
            if (left.score && right.score) {
                CHECK(left.score->j == right.score->j);
                CHECK(left.score->jMax == right.score->jMax);
                CHECK(left.score->c == right.score->c);
                CHECK(left.score->cMax == right.score->cMax);
                CHECK(left.score->mj == right.score->mj);
                CHECK(left.score->mc == right.score->mc);
                CHECK(left.score->score == right.score->score);
                CHECK(left.score->combo == right.score->combo);
                CHECK(left.score->maxCombo == right.score->maxCombo);
            }
            CHECK(left.frameDigest == right.frameDigest);
            CHECK(left.semanticIdentity == right.semanticIdentity);
        }
    }
    SECTION("PA-03 Hold phase qualified units source fixture is carrier stable") {
        const auto holdSource =
            readFixture(tests / "playback/fixtures/compiled_hold_units.chart.json");
        struct HoldObservation final {
            std::vector<std::string> requirementPhases;
            std::vector<std::vector<std::uint32_t>> units;
            std::vector<std::string> dictionary;
            std::vector<std::byte> scorePayload;
        };
        auto holdCtx = ctx;
        holdCtx.identities.session.normalizationProfileToken = "gameplay.normalization.v1";
        std::vector<HoldObservation> holdObservations;
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            auto artifact = throughCarrier(compileAdmitted(holdSource, docs, holdCtx), carrier,
                                           holdCtx, limits);
            const auto view = artifact.gameplay.records();
            REQUIRE(view.normalizedScore != nullptr);
            HoldObservation observation;
            for (const auto& requirement : view.requirements)
                for (const auto& phase : requirement.phases)
                    observation.requirementPhases.push_back(
                        std::to_string(static_cast<unsigned int>(phase.kind)) + ":" +
                        std::to_string(phase.declarationOrdinal));
            for (const auto& unit : view.normalizedScore->units)
                observation.units.push_back(unit.phaseIndices);
            const auto dictionary = artifact.gameplay.settlementDictionary();
            for (const auto& phase : dictionary.phases)
                observation.dictionary.push_back(phaseKey(phase));
            observation.scorePayload =
                ok(gp::detail::encodeScorePayload(*view.normalizedScore, limits));
            holdObservations.push_back(std::move(observation));
        }
        REQUIRE(holdObservations.size() == carriers.size());
        CHECK(holdObservations[0].requirementPhases.size() == 3);
        CHECK(holdObservations[0].units.size() == 2);
        for (std::size_t carrier = 1; carrier < holdObservations.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            CHECK(holdObservations[carrier].requirementPhases ==
                  holdObservations[0].requirementPhases);
            CHECK(holdObservations[carrier].units == holdObservations[0].units);
            CHECK(holdObservations[carrier].dictionary == holdObservations[0].dictionary);
            CHECK(holdObservations[carrier].scorePayload == holdObservations[0].scorePayload);
        }
    }
    SECTION("PA-06 pure Reader keeps the full score product bound to the compiled digest") {
        const auto mutateScoreMode = [](json::Value& root) {
            auto* gameplay = root.find("gameplay");
            if (gameplay == nullptr)
                gameplay = root.find("extensions")->find("cuexis.gameplay.v3");
            REQUIRE(gameplay != nullptr);
            auto* common = gameplay->find("common");
            REQUIRE(common != nullptr);
            auto* scoreMode = common->find("scoreMode");
            REQUIRE(scoreMode != nullptr);
            auto* rulesValue = scoreMode->find("rules");
            REQUIRE(rulesValue != nullptr);
            REQUIRE(rulesValue->array() != nullptr);
            auto& rules = *rulesValue->array();
            REQUIRE_FALSE(rules.empty());
            auto* judgePoints = rules.front().find("judgePoints");
            REQUIRE(judgePoints != nullptr);
            *judgePoints = json::Value{std::uint64_t{2}};
        };
        auto document = ok(json::parse(sourceText, json::ParseLimits{1U << 22, 128, 1U << 20}));
        mutateScoreMode(document);
        const auto mutatedText = ok(json::serialize(document));
        auto mutatedDocs = docs;
        for (auto& module : mutatedDocs) {
            if (module.path != "templates/core.cxt")
                continue;
            auto parsed =
                ok(json::parse(module.utf8Text, json::ParseLimits{1U << 22, 128, 1U << 20}));
            mutateScoreMode(parsed);
            module.utf8Text = ok(json::serialize(parsed));
        }
        const auto compileArtifact = [&](std::string_view text,
                                         std::span<const chart::ProjectDocument> documents) {
            auto admission = ctx;
            admission.expectedCompiledDigest.reset();
            return ok(
                gp::compilePreparedArtifact(text, {admission, documents, indexed, {}}, limits));
        };
        const auto baseline = compileArtifact(sourceText, docs);
        const auto mutated = compileArtifact(mutatedText, mutatedDocs);
        const auto baselineView = baseline.gameplay.records();
        const auto mutatedView = mutated.gameplay.records();
        REQUIRE(baselineView.normalizedScore != nullptr);
        REQUIRE(mutatedView.normalizedScore != nullptr);
        REQUIRE_FALSE(baselineView.normalizedScore->mode.rules.empty());
        REQUIRE_FALSE(mutatedView.normalizedScore->mode.rules.empty());
        CHECK(baselineView.normalizedScore->mode.rules.front().judgePoints == 1);
        CHECK(mutatedView.normalizedScore->mode.rules.front().judgePoints == 2);
        const auto baselinePayload =
            ok(gp::detail::encodeScorePayload(*baselineView.normalizedScore, limits));
        const auto mutatedPayload =
            ok(gp::detail::encodeScorePayload(*mutatedView.normalizedScore, limits));
        CHECK(baselinePayload != mutatedPayload);
        CHECK(baseline.compiledDigest != mutated.compiledDigest);
        //  The Reader exposes no writer-only scoreDigest literal. Each carrier must still deliver
        //  the same complete score product and its own compiled digest; changing one rule changes
        //  both together, which is the PA-06 relation the pure Reader can prove.
        for (std::size_t carrier = 0; carrier < carriers.size(); ++carrier) {
            CAPTURE(carriers[carrier]);
            const auto readerBaseline =
                throughCarrier(compileArtifact(sourceText, docs), carrier, ctx, limits);
            const auto readerMutated =
                throughCarrier(compileArtifact(mutatedText, mutatedDocs), carrier, ctx, limits);
            const auto readerBaselineView = readerBaseline.gameplay.records();
            const auto readerMutatedView = readerMutated.gameplay.records();
            REQUIRE(readerBaselineView.normalizedScore != nullptr);
            REQUIRE(readerMutatedView.normalizedScore != nullptr);
            const auto readerBaselinePayload =
                ok(gp::detail::encodeScorePayload(*readerBaselineView.normalizedScore, limits));
            const auto readerMutatedPayload =
                ok(gp::detail::encodeScorePayload(*readerMutatedView.normalizedScore, limits));
            CHECK(readerBaselinePayload == baselinePayload);
            CHECK(readerMutatedPayload == mutatedPayload);
            CHECK(readerBaseline.compiledDigest == baseline.compiledDigest);
            CHECK(readerMutated.compiledDigest == mutated.compiledDigest);
            CHECK(readerBaseline.compiledDigest != readerMutated.compiledDigest);
        }
    }
    SECTION("PA-06 named scene animation behavior and old-static rejects keep the active output") {
        pb::PlaybackSession session{caps};
        loadArtifact(session, compile(sourceText, docs));
        REQUIRE(session.update({17, 0, 0}));
        const auto active = ok(session.presentationSource());
        const auto activeDigest = frameDigest(session);
        const auto checkActive = [&] {
            const auto current = ok(session.presentationSource());
            CHECK(current.resultVersion == active.resultVersion);
            CHECK(current.contentRevision == active.contentRevision);
            CHECK(frameDigest(session) == activeDigest);
        };
        const auto compileResult = [&](std::string_view text) {
            auto admission = ctx;
            admission.expectedCompiledDigest.reset();
            return gp::compilePreparedArtifact(text, {admission, docs, indexed, {}}, limits);
        };
        const auto reject = [&](std::string_view text, std::string_view name, std::string_view code,
                                std::string_view path) {
            CAPTURE(name, code, path);
            const auto compiled = compileResult(text);
            REQUIRE_FALSE(compiled);
            CHECK(compiled.error().code() == code);
            const auto fieldPath = [&compiled]() -> std::string_view {
                for (const auto& context : compiled.error().context())
                    if (context.key == "fieldPath")
                        return context.value;
                return {};
            };
            CHECK(fieldPath() == path);
            checkActive();
        };

        {
            auto document = dynamicSource(sourceText);
            auto& components =
                *document.find("objects")->array()->front().find("components")->object();
            *components.at("cuexis.transform").find("rotation") = jsonValue("[0,0,0,2]");
            reject(ok(json::serialize(document)), "scene-transform-rotation-out-of-profile",
                   "chart.transform.rotation_not_normalized",
                   "$/objects/0/components/cuexis.transform/rotation");
        }
        {
            auto document = dynamicSource(sourceText);
            *document.find("animationClips") = jsonValue(R"([{
                "id":"clip.old","version":1,
                "durationBeats":{"numerator":1,"denominator":1},
                "tracks":[],"stepTracks":[]}])");
            reject(ok(json::serialize(document)), "animation-clip-version-out-of-profile",
                   "json.schema.validation_failed", "$/animationClips/0");
        }
        {
            auto document = dynamicSource(sourceText);
            *document.find("behaviors") = jsonValue(R"([{
                "id":"behavior.old","type":"behavior.event","version":1,
                "events":[],"stepEvents":[]}])");
            reject(ok(json::serialize(document)), "behavior-event-version-out-of-profile",
                   "json.schema.validation_failed", "$/behaviors/0");
        }
        {
            auto document = dynamicSource(sourceText);
            *document.find("version") = json::Value{std::uint64_t{4}};
            reject(ok(json::serialize(document)), "old-static-chart-output-request",
                   "chart.version.unsupported", "$/version");
        }
        checkActive();
    }

    SECTION("real compiled v5 content binds the public realtime settlement facade") {
        auto beatUsCtx = ctx;
        beatUsCtx.identities.session.normalizationProfileToken = "gameplay.normalization.v1";
        auto realtimeCtx = beatUsCtx;
        realtimeCtx.identities.engine.executionProfileToken = "gameplay.execution.t4-k4.rpa.v1";
        realtimeCtx.identities.engine.lateAlgorithmToken = "late.window.batch.v1";
        realtimeCtx.identities.engine.factSemanticRevision = "fact.semantic.rpa.v1";
        realtimeCtx.expectedCompiledDigest.reset();
        const auto realtimeText =
            readFixture(tests / "playback/fixtures/compiled_hold_units.chart.json");
        const auto realtimeArtifact = compileAdmitted(realtimeText, docs, realtimeCtx);
        CHECK(realtimeArtifact.gameplay.records().executionProfile ==
              "gameplay.execution.t4-k4.rpa.v1");
        CHECK(realtimeArtifact.gameplay.identityDeclarations().engine.executionProfileToken ==
              "gameplay.execution.t4-k4.rpa.v1");
        CHECK(realtimeArtifact.gameplay.identityDeclarations().engine.lateAlgorithmToken ==
              "late.window.batch.v1");
        CHECK(realtimeArtifact.gameplay.identityDeclarations().engine.factSemanticRevision ==
              "fact.semantic.rpa.v1");
        auto realtimeBytes = ok(gp::encodeCompiledCapsule(realtimeArtifact, limits));
        const auto decodedRealtime =
            ok(reader::decodeCompiledCapsule(realtimeBytes, realtimeCtx, limits));
        CHECK(decodedRealtime.compiledDigest == realtimeArtifact.compiledDigest);
        CHECK(decodedRealtime.gameplay.records().executionProfile ==
              realtimeArtifact.gameplay.records().executionProfile);
        CHECK(decodedRealtime.gameplay.identityDeclarations().engine.executionProfileToken ==
              realtimeArtifact.gameplay.identityDeclarations().engine.executionProfileToken);
        CHECK(decodedRealtime.gameplay.identity() == realtimeArtifact.gameplay.identity());
        const auto reason = [](const core::Error& error) -> std::string {
            for (const auto& context : error.context())
                if (context.key == "reason")
                    return context.value;
            return {};
        };
        const auto contextValue = [](const core::Error& error,
                                     std::string_view key) -> std::string {
            for (const auto& context : error.context())
                if (context.key == key)
                    return context.value;
            return {};
        };

        const pb::ClockMappingConfiguration mapping{{0, 1}, {0, 1}, {0, 1}, {1, 1}};
        const auto makeConfiguration = [&](const judgement::PreparedIdentityDeclarations& ids) {
            pb::GameplayConfiguration value{};
            value.testOnly = true;
            value.engine = {ids.engine.judgementSemanticRevision,
                            ids.engine.factSemanticRevision,
                            ids.engine.fixedPointTableId,
                            ids.engine.coordinationPhaseOrderToken,
                            ids.engine.executionProfileToken.value_or(""),
                            ids.engine.lateAlgorithmToken.value_or("")};
            value.rulesetInterfaceProjection = ids.ruleset.interfaceProjectionToken;
            value.rulesetBuild = ids.ruleset.buildHash;
            value.rulesetModuleOrder = ids.ruleset.moduleOrder;
            value.session = {ids.session.loadoutToken, ids.session.defaultGraceSourceToken,
                             ids.session.normalizationProfileToken,
                             ids.session.judgementConfigToken};
            value.enabledCapabilities = {"cuexis.gameplay.rpa.v1"};
            value.mappingId = "mapping";
            value.mappingVersion = "v1";
            value.sourceClass = "keyboard";
            value.domains = {{"domain.binding.one", {1, 1}, -100, 100, true}};
            value.calibration = ok(pb::RealtimeClock::calibrationIdentity(mapping));
            return value;
        };
        const auto configuration = makeConfiguration(realtimeCtx.identities);

        auto realtimeCaps = caps;
        realtimeCaps.ids.push_back("cuexis.gameplay.rpa.v1");
        pb::PlaybackSession session{realtimeCaps};
        auto entry = ok(cuexis::playback::experimental::fromGameplayPacked(
            "compiled.realtime", "gameplay/realtime", std::vector<std::byte>{realtimeBytes},
            configuration, descriptors, provider, pb::GameplayPrepareIntent::Presentation));
        auto pending = session.prepareLoad(std::move(entry), pb::PlaybackMode::ChartClock);
        if (!pending) {
            UNSCOPED_INFO(pending.error().code() << ": " << pending.error().message()
                                                 << " reason=" << reason(pending.error()));
            for (const auto& context : pending.error().context())
                UNSCOPED_INFO(context.key << "=" << context.value);
            auto diagnostics = ok(session.lastOperationDiagnostics());
            for (const auto& item : diagnostics.items())
                UNSCOPED_INFO(item.message());
        }
        REQUIRE(pending);
        REQUIRE(session.commit(std::move(*pending)));
        const pb::GameplayExecutionContext execution{1, 1, 1};
        const pb::ClockObservation clock{"test.clock",
                                         1,
                                         1,
                                         0,
                                         1000,
                                         0,
                                         pb::ClockFramePosition{3000000, 1000000},
                                         pb::ClockFramePosition{3000000, 1000000},
                                         {},
                                         pb::ClockPlaybackState::Playing,
                                         pb::ClockQuality::Exact,
                                         false,
                                         false,
                                         false};
        auto started = cuexis::playback::experimental::beginRealtimeGameplay(
            session, {1000, 100, 64, "", true}, mapping, execution, "test.clock");
        if (!started)
            UNSCOPED_INFO(started.error().code() << ": " << started.error().message());
        REQUIRE(started);
        auto buffer = ok(pb::experimental::prepareGameplaySettlementBuffer(session));
        auto lag = cuexis::playback::experimental::gameplayExecutionLag(session,
                                                                        pb::GameplayTick{3000000});
        REQUIRE(lag);
        CHECK(lag->clockHorizon == pb::GameplayTick{3000000});
        auto control =
            cuexis::playback::experimental::controlGameplay(session, pb::GameplayControl::Stop);
        REQUIRE_FALSE(control);
        CHECK(control.error().code() == "playback.gameplay.invalid");
        CHECK(reason(control.error()) == "compiled_control_unsupported");
        auto resetControl =
            cuexis::playback::experimental::controlGameplay(session, pb::GameplayControl::Reset);
        REQUIRE_FALSE(resetControl);
        CHECK(reason(resetControl.error()) == "compiled_control_unsupported");

        auto plainClosed = pb::experimental::deliverGameplayCapture(
            session,
            {execution, 0,
             pb::GameplayClosedBatch{{5},
                                     {6},
                                     0,
                                     0,
                                     1,
                                     1,
                                     {{pb::GameplayInput{{5},
                                                         1,
                                                         pb::GameplayInputAction::Press,
                                                         "lane.one",
                                                         "domain.binding.one",
                                                         "keyboard",
                                                         {}},
                                       0}},
                                     false,
                                     0}},
            clock, 0);
        if (!plainClosed)
            UNSCOPED_INFO(plainClosed.error().code() << ": " << plainClosed.error().message());
        REQUIRE(plainClosed);
        auto prefix = pb::experimental::captureGameplayDelivery(
            session, {execution, 1, pb::GameplayCapturePrefix{{3000000}}}, clock, 0, buffer);
        if (!prefix)
            UNSCOPED_INFO(prefix.error().code() << ": " << prefix.error().message());
        REQUIRE(prefix);
        auto advanced = pb::experimental::requestGameplayAdvanceSettlement(
            session, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, buffer);
        if (!advanced)
            UNSCOPED_INFO(advanced.error().code() << ": " << advanced.error().message());
        REQUIRE(advanced);
        CHECK(advanced->decision.disposition == pb::GameplayAdvanceDisposition::Executed);
        REQUIRE(advanced->settlement);
        CHECK(advanced->settlement->run ==
              pb::GameplayRunKey{execution.sessionScope, execution.runEpoch});
        CHECK(advanced->settlement->outcome.status == pb::GameplayAdvanceStatus::Completed);
        CHECK(advanced->settlement->outcome.score.has_value());
        CHECK(buffer.at(0).has_value());
        // Stop must use a cursor read after the accepted input has been consumed; the empty
        // pre-ingress query is not a StopCut for this run state.
        const auto stopCut = ok(pb::experimental::queryGameplayStopCut(session));
        CHECK(stopCut.run.sessionScope != 0);
        REQUIRE(stopCut.acceptedThrough.has_value());
        CHECK(*stopCut.acceptedThrough == 0);

        auto stopped = pb::experimental::advanceGameplayStopCut(
            session, {stopCut.run, stopCut.acceptedThrough, pb::GameplayTick{3050000}}, buffer);
        REQUIRE(stopped);
        CHECK(stopped->status == pb::GameplayAdvanceStatus::Completed);
        REQUIRE(session.unload());
        auto staleBuffer = pb::experimental::advanceGameplay(session, pb::GameplayTick{3050000},
                                                             stopCut.run, buffer);
        REQUIRE_FALSE(staleBuffer);
        CHECK(staleBuffer.error().code() == "session.mutation_rejected");
        auto afterUnload = pb::experimental::prepareGameplaySettlementBuffer(session);
        REQUIRE_FALSE(afterUnload);
        CHECK(afterUnload.error().code() == "session.mutation_rejected");

        // A native beat-us carrier remains a valid compiled settlement artifact, but its realtime
        // request is rejected with the profile reason rather than being rewritten in prepare.
        auto beatUsSource = jsonValue(realtimeText);
        *beatUsSource.find("gameplay")->find("common")->find("executionProfile") =
            json::Value{"gameplay.execution.t4-k4.v1"};
        const auto beatUsArtifact =
            compileAdmitted(ok(json::serialize(beatUsSource)), docs, beatUsCtx);
        CHECK(beatUsArtifact.gameplay.records().executionProfile ==
              "gameplay.execution.beat-us.v1");
        auto beatUsBytes = ok(gp::encodeCompiledCapsule(beatUsArtifact, limits));
        auto beatUsConfig = makeConfiguration(beatUsCtx.identities);
        beatUsConfig.engine[4] = "gameplay.execution.beat-us.v1";
        auto beatUsCaps = caps;
        beatUsCaps.ids.push_back("cuexis.gameplay.rpa.v1");
        pb::PlaybackSession beatUsSession{std::move(beatUsCaps)};
        auto beatUsEntry = ok(cuexis::playback::experimental::fromGameplayPacked(
            "compiled.beat-us", "gameplay/beat-us", std::vector<std::byte>{beatUsBytes},
            beatUsConfig, descriptors, provider, pb::GameplayPrepareIntent::Presentation));
        auto beatUsPending =
            beatUsSession.prepareLoad(std::move(beatUsEntry), pb::PlaybackMode::ChartClock);
        REQUIRE(beatUsPending);
        REQUIRE(beatUsSession.commit(std::move(*beatUsPending)));
        auto beatUsStart = cuexis::playback::experimental::beginRealtimeGameplay(
            beatUsSession, {1000, 100, 64, "", true}, mapping, execution, "test.clock");
        REQUIRE_FALSE(beatUsStart);
        CHECK(beatUsStart.error().code() == "playback.gameplay.invalid");
        CHECK(reason(beatUsStart.error()) == "execution_profile_mismatch");
        CHECK(contextValue(beatUsStart.error(), "declaredProfile") ==
              "gameplay.execution.beat-us.v1");
        CHECK(contextValue(beatUsStart.error(), "preparedProfile") ==
              "gameplay.execution.beat-us.v1");

        // The reverse declaration mismatch: an RPA configuration over a native beat-us carrier
        // must not be accepted merely because engine[4] names RPA.
        auto mismatchEntry = cuexis::playback::experimental::fromGameplayPacked(
            "compiled.mismatch", "gameplay/mismatch", std::vector<std::byte>{beatUsBytes},
            configuration, descriptors, provider, pb::GameplayPrepareIntent::Presentation);
        REQUIRE_FALSE(mismatchEntry);
        CHECK(mismatchEntry.error().code() == "judgement.execution.relation_invalid");
        CHECK(reason(mismatchEntry.error()) == "token_mismatch");
        CHECK(contextValue(mismatchEntry.error(), "fieldPath") == "/GPH0/executionProfile");
        CHECK(contextValue(mismatchEntry.error(), "actual") == "gameplay.execution.t4-k4.rpa.v1");
        CHECK(contextValue(mismatchEntry.error(), "expected") == "gameplay.execution.beat-us.v1");

        // The same compiled content in the Waiting shape: the first advance has no sealed capture
        // frontier, and the capture that closes the window must publish the settlement instead.
        auto waitingCaps = caps;
        waitingCaps.ids.push_back("cuexis.gameplay.rpa.v1");
        pb::PlaybackSession waitingSession{std::move(waitingCaps)};
        auto waitingEntry = ok(cuexis::playback::experimental::fromGameplayPacked(
            "compiled.waiting", "gameplay/realtime", std::vector<std::byte>{realtimeBytes},
            configuration, descriptors, provider, pb::GameplayPrepareIntent::Presentation));
        auto waitingPending =
            waitingSession.prepareLoad(std::move(waitingEntry), pb::PlaybackMode::ChartClock);
        REQUIRE(waitingPending);
        REQUIRE(waitingSession.commit(std::move(*waitingPending)));
        REQUIRE(cuexis::playback::experimental::beginRealtimeGameplay(
            waitingSession, {1000, 100, 64, "", true}, mapping, execution, "test.clock"));
        auto waitingBuffer = ok(pb::experimental::prepareGameplaySettlementBuffer(waitingSession));
        auto plainResume = cuexis::playback::experimental::resumeRealtimeGameplay(
            waitingSession, pb::GameplayReconciliation{{0}, 0, 0, 0, {}}, execution, clock, 0,
            false, std::nullopt);
        REQUIRE_FALSE(plainResume);
        CHECK(plainResume.error().code() == "playback.gameplay.invalid");
        CHECK(reason(plainResume.error()) == "compiled_resume_unsupported");
        auto wrongRun = pb::experimental::advanceGameplay(
            waitingSession, pb::GameplayTick{3000000},
            pb::GameplayRunKey{execution.sessionScope + 1, execution.runEpoch}, waitingBuffer);
        REQUIRE_FALSE(wrongRun);
        CHECK(wrongRun.error().code() == "session.mutation_rejected");
        auto waiting = pb::experimental::requestGameplayAdvanceSettlement(
            waitingSession, {execution, 1, 0, pb::GameplayTick{3000000}}, clock, 0, waitingBuffer);
        REQUIRE(waiting);
        CHECK(waiting->decision.disposition == pb::GameplayAdvanceDisposition::Waiting);
        CHECK_FALSE(waiting->settlement);
        auto waitingClosed = pb::experimental::captureGameplayDelivery(
            waitingSession,
            {execution, 0,
             pb::GameplayClosedBatch{{5},
                                     {6},
                                     0,
                                     0,
                                     1,
                                     1,
                                     {{pb::GameplayInput{{5},
                                                         1,
                                                         pb::GameplayInputAction::Press,
                                                         "lane.one",
                                                         "domain.binding.one",
                                                         "keyboard",
                                                         {}},
                                       0}},
                                     false,
                                     0}},
            clock, 0, waitingBuffer);
        REQUIRE(waitingClosed);
        auto waitingPrefix = pb::experimental::captureGameplayDelivery(
            waitingSession, {execution, 1, pb::GameplayCapturePrefix{{3000000}}}, clock, 0,
            waitingBuffer);
        REQUIRE(waitingPrefix);
        REQUIRE(waitingPrefix->settlement);
        CHECK(waitingPrefix->settlement->outcome.status == pb::GameplayAdvanceStatus::Completed);

        // T-14: a failed owning-buffer preallocation must not begin or commit the realtime run.
        // The injected failure sits at the preallocation seam before owner state can change.
        pb::detail::SessionWorkerConfiguration ownerConfig{};
        ownerConfig.capacity = 2;
        ownerConfig.controlReserve = 1;
        ownerConfig.stepCapacity = 2;
        ownerConfig.stepReserve = 1;
        ownerConfig.frameCapacity = 1;
        ownerConfig.feedbackCapacity = 1;
        ownerConfig.receiptCapacity = 1;
        ownerConfig.testOnly = true;
        ownerConfig.capabilities = realtimeCaps;
        bool failStartup = true;
        ownerConfig.beforeSettlementForTest = [&](pb::PlaybackSession&,
                                                  const pb::detail::SessionCommand& command) {
            if (failStartup && std::holds_alternative<pb::detail::SessionRealtimeStart>(command)) {
                failStartup = false;
                throw std::runtime_error{"injected settlement preallocation failure"};
            }
        };
        auto ownerDelivery = ok(pb::detail::FrameDelivery::create(ownerConfig.delivery));
        pb::detail::SessionOwner owner{ownerConfig, std::move(ownerDelivery)};
        auto rollbackEntry = ok(cuexis::playback::experimental::fromGameplayPacked(
            "compiled.start.rollback", "gameplay/realtime", std::vector<std::byte>{realtimeBytes},
            configuration, descriptors, provider, pb::GameplayPrepareIntent::Presentation));
        auto rollbackPending =
            owner.session.prepareLoad(std::move(rollbackEntry), pb::PlaybackMode::ChartClock);
        if (!rollbackPending) {
            UNSCOPED_INFO(rollbackPending.error().code()
                          << ": " << rollbackPending.error().message());
        }
        REQUIRE(rollbackPending);
        REQUIRE(owner.session.commit(std::move(*rollbackPending)));
        const pb::detail::SessionRealtimeStart start{
            {1000, 100, 64, "", true}, mapping, execution, "test.clock"};
        REQUIRE_THROWS_AS(owner.dispatch(pb::detail::SessionCommand{start}), std::runtime_error);
        CHECK_FALSE(owner.realtime.has_value());
        CHECK(owner.coherent.empty());
        auto restarted = owner.dispatch(pb::detail::SessionCommand{start});
        REQUIRE(restarted);
        auto* payload = std::get_if<pb::detail::SessionRealtimeStarted>(&*restarted);
        REQUIRE(payload != nullptr);
        REQUIRE(payload->buffer != nullptr);
        CHECK(pb::detail::GameplaySettlementAccess::stateForTest(*payload->buffer).capacity > 0);
        REQUIRE(owner.realtime.has_value());
        CHECK_FALSE(owner.coherent.empty());
    }
}
