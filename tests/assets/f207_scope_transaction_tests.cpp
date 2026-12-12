#include <cuexis/assets/resource_manager.hpp>
#include <cuexis/content/content_provider.hpp>

#include "f207_scope_faults.hpp"

#include <catch2/catch_test_macros.hpp>

#include <future>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

auto byteVector(std::string_view text) -> std::vector<std::byte> {
    std::vector<std::byte> bytes;
    bytes.reserve(text.size());
    for (const char character : text) {
        bytes.push_back(static_cast<std::byte>(static_cast<unsigned char>(character)));
    }
    return bytes;
}

auto hasDiagnostic(const cuexis::core::Diagnostics& diagnostics, std::string_view code) -> bool {
    for (const auto& diagnostic : diagnostics.items()) {
        if (diagnostic.code() == code) {
            return true;
        }
    }
    return false;
}

auto hasDiagnosticContext(const cuexis::core::Diagnostics& diagnostics, std::string_view code,
                          std::string_view key, std::string_view value) -> bool {
    for (const auto& diagnostic : diagnostics.items()) {
        if (diagnostic.code() != code) {
            continue;
        }
        for (const auto& context : diagnostic.context()) {
            if (context.key == key && context.value == value) {
                return true;
            }
        }
    }
    return false;
}

auto hasErrorContext(const cuexis::core::Error& error, std::string_view key, std::string_view value)
    -> bool {
    for (const auto& context : error.context()) {
        if (context.key == key && context.value == value) {
            return true;
        }
    }
    return false;
}

auto findError(const cuexis::core::Error& root, std::string_view code)
    -> const cuexis::core::Error* {
    for (const auto* error = &root; error != nullptr; error = error->cause()) {
        if (error->code() == code) {
            return error;
        }
    }
    return nullptr;
}

auto errorContextPairs(const cuexis::core::Error& error)
    -> std::vector<std::pair<std::string, std::string>> {
    std::vector<std::pair<std::string, std::string>> pairs;
    pairs.reserve(error.context().size());
    for (const auto& context : error.context()) {
        pairs.emplace_back(context.key, context.value);
    }
    return pairs;
}

auto makeDatabase(std::vector<cuexis::assets::AssetRecord> records)
    -> cuexis::assets::AssetDatabase {
    auto built = cuexis::assets::AssetDatabase::create({
        .roots = {{.root = {.id = "main", .path = {}},
                   .index = {.version = 3, .assets = std::move(records)}}},
        .sourceMode = cuexis::assets::AssetSourceMode::Logical,
    });
    if (!built) {
        throw std::runtime_error{std::string{built.error().message()}};
    }
    return std::move(*built);
}

} // namespace

TEST_CASE("ResourceScope request rolls back fallback failure for all five kinds and recovers",
          "[assets][resource][scope][f207][fallback]") {
    using namespace cuexis::assets;
    auto database =
        makeDatabase({{.id = {"mesh.good"}, .type = AssetType::Mesh, .source = "good.bin"}});
    auto provider = cuexis::content::MemoryContentProvider::create({{
        .rootId = "main",
        .source = "good.bin",
        .bytes = byteVector("good"),
        .revision = 1,
    }});
    REQUIRE(provider.has_value());
    ResourceManager manager{std::move(database), *provider};
    auto scope = manager.createScope();

    const auto held = scope.requestMesh({"mesh.good"});
    REQUIRE(held.hasValue());
    const auto heldHandle = *held.handle;
    const auto before = manager.metrics();

    auto fallbackState = std::make_shared<detail::ResourceManagerState>(AssetDatabase{}, nullptr,
                                                                        ResourceManagerLimits{});
    auto realFallback = std::async(std::launch::async, [fallbackState] {
                            return fallbackState->fallback<MeshTag>();
                        }).get();
    REQUIRE_FALSE(realFallback.has_value());
    REQUIRE(realFallback.error().code() == "assets.resource.not_owner_thread");

    const std::vector<AssetRecord> injectedRecords{
        {.id = {"mesh.missing"}, .type = AssetType::Mesh, .source = "missing.bin"},
        {.id = {"material.missing"}, .type = AssetType::Material, .source = "missing.bin"},
        {.id = {"texture.missing"}, .type = AssetType::Texture, .source = "missing.bin"},
        {.id = {"audio.missing"}, .type = AssetType::Audio, .source = "missing.bin"},
        {.id = {"shader.missing"}, .type = AssetType::Shader, .source = "missing.bin"},
    };
    std::vector<AssetId> lookups;
    std::size_t fallbackCalls{};
    std::vector<cuexis::core::Error> observedErrors;
    detail::f207_test::Injection injection{
        .records = injectedRecords,
        .fallbackError = std::move(realFallback.error()),
        .lookups = &lookups,
        .fallbackCalls = &fallbackCalls,
        .observedErrors = &observedErrors,
    };
    detail::f207_test::ScopedInjection scoped{injection};

    const auto checkFailure = [](const auto& result, std::string_view assetId) {
        CHECK_FALSE(result.hasValue());
        CHECK_FALSE(result.succeeded());
        REQUIRE(result.diagnostics.size() == 1);
        const auto& diagnostic = result.diagnostics.items().front();
        CHECK(diagnostic.severity() == cuexis::core::DiagnosticSeverity::Error);
        CHECK(diagnostic.fieldPath() == "$");
        CHECK(diagnostic.code() == "assets.resource.fallback_failed");
        CHECK(hasDiagnosticContext(result.diagnostics, "assets.resource.fallback_failed", "assetId",
                                   assetId));
        CHECK(hasDiagnosticContext(result.diagnostics, "assets.resource.fallback_failed", "cause",
                                   "assets.resource.not_owner_thread"));
    };

    const auto mesh = scope.requestMesh({"mesh.missing"}, ResourcePolicy::Fallback);
    const auto material = scope.requestMaterial({"material.missing"}, ResourcePolicy::Fallback);
    const auto texture = scope.requestTexture({"texture.missing"}, ResourcePolicy::Fallback);
    const auto audio = scope.requestAudioSource({"audio.missing"}, ResourcePolicy::Fallback);
    const auto shader = scope.requestShader({"shader.missing"}, ResourcePolicy::Fallback);
    checkFailure(mesh, "mesh.missing");
    checkFailure(material, "material.missing");
    checkFailure(texture, "texture.missing");
    checkFailure(audio, "audio.missing");
    checkFailure(shader, "shader.missing");
    CHECK(fallbackCalls == 5);
    REQUIRE(observedErrors.size() == 5);
    for (const auto& error : observedErrors) {
        CHECK(error.code() == "assets.resource.not_owner_thread");
    }
    CHECK(scope.size() == 1);
    CHECK(scope.contains(heldHandle));
    CHECK(manager.get(heldHandle).has_value());
    const auto afterFailure = manager.metrics();
    CHECK(afterFailure.slots == before.slots);
    CHECK(afterFailure.ready == before.ready);
    CHECK(afterFailure.failed == before.failed);
    CHECK(afterFailure.strongReferences == before.strongReferences);
    CHECK(afterFailure.loadedBytes == before.loadedBytes);

    injection.fallbackError.reset();
    const auto recovered = scope.requestMesh({"mesh.missing"}, ResourcePolicy::Fallback);
    REQUIRE(recovered.hasValue());
    CHECK(hasDiagnostic(recovered.diagnostics, "assets.resource.fallback_used"));
    CHECK(fallbackCalls == 6);
    CHECK(scope.size() == 2);
    CHECK(scope.contains(heldHandle));
    CHECK(manager.get(heldHandle).has_value());
}

TEST_CASE("ResourceScope request rolls back a dependency cycle and recovers",
          "[assets][resource][scope][f207][cycle]") {
    using namespace cuexis::assets;
    auto database = makeDatabase({
        {.id = {"mesh.good"}, .type = AssetType::Mesh, .source = "good.bin"},
        {.id = {"texture.partial"}, .type = AssetType::Texture, .source = "partial.bin"},
    });
    auto provider = cuexis::content::MemoryContentProvider::create({
        {.rootId = "main", .source = "good.bin", .bytes = byteVector("good"), .revision = 1},
        {.rootId = "main", .source = "partial.bin", .bytes = byteVector("partial"), .revision = 1},
    });
    REQUIRE(provider.has_value());
    ResourceManager manager{std::move(database), *provider};
    auto scope = manager.createScope();

    const auto held = scope.requestMesh({"mesh.good"});
    REQUIRE(held.hasValue());
    const auto heldHandle = *held.handle;
    const auto before = manager.metrics();

    const std::vector<AssetRecord> injectedRecords{
        {.id = {"mesh.cycle-root"},
         .type = AssetType::Mesh,
         .source = "root.bin",
         .dependencies = {{"texture.partial"}, {"mesh.cycle-a"}}},
        {.id = {"mesh.cycle-a"},
         .type = AssetType::Mesh,
         .source = "a.bin",
         .dependencies = {{"material.cycle-b"}}},
        {.id = {"material.cycle-b"},
         .type = AssetType::Material,
         .source = "b.bin",
         .dependencies = {{"mesh.cycle-a"}}},
    };
    std::vector<AssetId> lookups;
    std::vector<cuexis::core::Error> observedErrors;
    detail::f207_test::Injection injection{
        .records = injectedRecords,
        .fallbackError = std::nullopt,
        .lookups = &lookups,
        .fallbackCalls = nullptr,
        .observedErrors = &observedErrors,
    };

    {
        detail::f207_test::ScopedInjection scoped{injection};
        const auto failed = scope.requestMesh({"mesh.cycle-root"});
        CHECK_FALSE(failed.hasValue());
        REQUIRE(failed.diagnostics.size() == 1);
        const auto& diagnostic = failed.diagnostics.items().front();
        CHECK(diagnostic.severity() == cuexis::core::DiagnosticSeverity::Error);
        CHECK(diagnostic.fieldPath() == "$");
        CHECK(diagnostic.code() == "assets.resource.required_failed");
        CHECK(hasDiagnosticContext(failed.diagnostics, "assets.resource.required_failed", "assetId",
                                   "mesh.cycle-root"));
        CHECK(hasDiagnosticContext(failed.diagnostics, "assets.resource.required_failed", "cause",
                                   "assets.resource.dependency_failed"));
        CHECK(scope.size() == 1);
        CHECK(scope.contains(heldHandle));
        CHECK_FALSE(scope.contains(AssetType::Texture, {"texture.partial"}));
        CHECK(manager.get(heldHandle).has_value());
        const auto after = manager.metrics();
        // The partial texture load leaves one unloaded slot in the current manager accounting,
        // but rollback releases its lease and all active resource metrics return to baseline.
        CHECK(after.slots == before.slots + 1);
        CHECK(after.ready == before.ready);
        CHECK(after.failed == before.failed);
        CHECK(after.strongReferences == before.strongReferences);
        CHECK(after.loadedBytes == before.loadedBytes);
    }

    REQUIRE(observedErrors.size() == 1);
    const auto* cycleError = findError(observedErrors.front(), "assets.resource.dependency_cycle");
    REQUIRE(cycleError != nullptr);
    CHECK(cycleError->message() == "Resource dependency graph contains a cycle");
    CHECK(hasErrorContext(*cycleError, "cycle",
                          "mesh:mesh.cycle-root -> mesh:mesh.cycle-a -> material:material.cycle-b "
                          "-> mesh:mesh.cycle-a"));

    struct ExpectedErrorLayer final {
        std::string_view code;
        std::string_view message;
        std::vector<std::pair<std::string, std::string>> context;
    };
    const std::vector<ExpectedErrorLayer> expectedLayers{
        {.code = "assets.resource.dependency_failed",
         .message = "Resource dependency could not be loaded",
         .context = {{"assetId", "mesh.cycle-root"}, {"dependency", "mesh.cycle-a"}}},
        {.code = "assets.resource.dependency_failed",
         .message = "Resource dependency could not be loaded",
         .context = {{"assetId", "mesh.cycle-a"}, {"dependency", "material.cycle-b"}}},
        {.code = "assets.resource.dependency_failed",
         .message = "Resource dependency could not be loaded",
         .context = {{"assetId", "material.cycle-b"}, {"dependency", "mesh.cycle-a"}}},
        {.code = "assets.resource.dependency_cycle",
         .message = "Resource dependency graph contains a cycle",
         .context = {{"cycle", "mesh:mesh.cycle-root -> mesh:mesh.cycle-a -> "
                               "material:material.cycle-b -> mesh:mesh.cycle-a"}}},
    };
    const auto* layer = &observedErrors.front();
    for (const auto& expected : expectedLayers) {
        REQUIRE(layer != nullptr);
        CHECK(layer->code() == expected.code);
        CHECK(layer->message() == expected.message);
        CHECK(errorContextPairs(*layer) == expected.context);
        layer = layer->cause();
    }
    CHECK(layer == nullptr);

    const std::vector<std::string> lookupValues = [&lookups] {
        std::vector<std::string> values;
        values.reserve(lookups.size());
        for (const auto& id : lookups) {
            values.push_back(id.value);
        }
        return values;
    }();
    CHECK(lookupValues == std::vector<std::string>{
                              "mesh.cycle-root",
                              "texture.partial",
                              "texture.partial",
                              "mesh.cycle-a",
                              "mesh.cycle-a",
                              "material.cycle-b",
                              "material.cycle-b",
                              "mesh.cycle-a",
                          });

    const auto repeated = scope.requestMesh({"mesh.good"});
    REQUIRE(repeated.hasValue());
    CHECK(*repeated.handle == heldHandle);
    const auto recovered = scope.requestTexture({"texture.partial"});
    REQUIRE(recovered.hasValue());
    CHECK(scope.size() == 2);
    CHECK(scope.contains(heldHandle));
}
