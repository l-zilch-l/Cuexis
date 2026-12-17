#include "chart_project_path_internal.hpp"
#include "chart_v5_core_reader_internal.hpp"
#include "cxt_v2_loader_units_internal.hpp"
#include "diagnostic_limit.hpp"
#include "packed_identity_internal.hpp"
#include <algorithm>
#include <cuexis/chart/chart_v4_resolver.hpp>
#include <cuexis/json/parse.hpp>
#include <map>
#include <set>

namespace cuexis::chart {
// The Chart envelope has passed its v5 schema before this function is reached.
void readCoreInvocations(const Value& root, ChartV5SourceDocument& source,
                         const ChartLimits& limits, core::Diagnostics& diagnostics) {
    const auto* imports = root.find("cxtImports");
    std::set<std::string> ids, paths;
    if (imports) {
        if (imports->array()->size() > limits.maxCxtV2Modules) {
            addCxtError(diagnostics, "cxt.budget.exceeded", "Too many Core module imports",
                        "$/cxtImports");
            return;
        }
        for (const auto& item : *imports->array()) {
            const auto& id = *item.find("id")->string();
            const auto& path = *item.find("source")->string();
            if (!detail::isCxtProjectPath(path) || !ids.insert(id).second ||
                !paths.insert(detail::portableProjectPathCaseKey(path)).second) {
                addCxtError(diagnostics, "cxt.import.duplicate",
                            "Invalid or repeated Core module import", path);
                return;
            }
            source.coreImports.push_back(
                {id, path, "$/cxtImports/" + std::to_string(source.coreImports.size())});
        }
    }
    const auto* instances = root.find("cxtInstances");
    if (!instances) {
        return;
    }
    std::set<std::string> bindings;
    for (const auto& item : *instances->array()) {
        const auto path = "$/cxtInstances/" + std::to_string(source.coreInstances.size());
        ChartCoreInstance record;
        auto& inv = record.invocation;
        inv.chartId = {source.chartId};
        inv.moduleId = *item.find("module")->string();
        inv.bindingId = *item.find("bindingId")->string();
        const auto* exp = item.find("export");
        inv.exportId = *exp->find("id")->string();
        record.exportKind = *exp->find("kind")->string();
        if (!bindings.insert(inv.bindingId).second || !ids.contains(inv.moduleId)) {
            addCxtError(diagnostics, "cxt.v2.module_mismatch",
                        "Duplicate binding or unknown Core module", path);
            return;
        }
        if (auto b = readBeat(*item.find("startBeat"), diagnostics, path + "/startBeat")) {
            inv.startBeat = *b;
        }
        if (auto* id = item.find("parent")->find("id")) {
            inv.parent = ExplicitEntityIdentity{ChartObjectId{*id->string()}};
        }
        const auto bind = [&](const char* array, const char* key, auto& output) {
            std::set<std::string> seen;
            for (const auto& e : *item.find(array)->array()) {
                const auto& id = *e.find(key)->string();
                const auto& v = *e.find("value");
                if (!seen.insert(id).second) {
                    addCxtError(diagnostics, "cxt.v2.parameter_invalid", "Duplicate binding",
                                path + "/" + array);
                    return;
                }
                if (auto i = integer(v)) {
                    output.push_back({id, *i});
                } else if (auto b = readBeat(v, diagnostics, path + "/" + array)) {
                    output.push_back({id, *b});
                }
            }
        };
        bind("parameters", "id", inv.parameters);
        bind("slotBindings", "slot", inv.slotBindings);
        source.coreInstances.push_back(std::move(record));
    }
}

auto resolveCoreScene(ChartV5SourceDocument& source, std::span<const ProjectDocument> docs,
                      const ChartLimits& limits, core::Diagnostics& diagnostics)
    -> std::vector<CanonicalEntity> {
    if (source.coreImports.empty()) {
        return {};
    }
    std::map<std::string_view, const ProjectDocument*> byPath;
    for (const auto& doc : docs) {
        byPath.emplace(doc.path, &doc);
    }
    std::map<std::string, Module> modules;
    std::set<std::string> gameplayIds{source.gameplay.sourceDocumentId};
    for (const auto& import : source.coreImports) {
        const auto it = byPath.find(import.source);
        if (it == byPath.end()) {
            addCxtError(diagnostics, "cxt.import.missing", "Missing Core module", import.source);
            return {};
        }
        auto root = json::parse(it->second->utf8Text,
                                {std::min(limits.maxInputBytes, limits.maxAnimationTemplateBytes),
                                 limits.maxNestingDepth, limits.maxStringBytes});
        if (!root) {
            addCxtError(diagnostics, std::string{root.error().code()},
                        std::string{root.error().message()}, import.source);
            return {};
        }
        constexpr std::string_view token = "cuexis.gameplay.v3";
        auto* extensions = root->find("extensions");
        auto* required = root->find("requiredExtensions");
        if (extensions && extensions->object() && extensions->find(token)) {
            if (!required || !required->array() || required->array()->size() != 1 ||
                !required->array()->front().string() ||
                *required->array()->front().string() != token) {
                addCxtError(diagnostics, "cxt.v2.module_shape_invalid",
                            "Gameplay payload requires its unique extension token", import.source);
                return {};
            }
            const auto& payload = *extensions->find(token);
            if (auto* common = payload.find("common");
                common && common->find("presentationBindings")) {
                addCxtError(diagnostics, "cxt.v2.module_shape_invalid",
                            "Presentation bindings belong to the chart", import.source);
                return {};
            }
            auto gameplay = readCoreGameplayPayload(payload, *root, diagnostics);
            if (!gameplay || diagnostics.hasErrors()) {
                return {};
            }
            if (!gameplayIds.insert(gameplay->sourceDocumentId).second) {
                addCxtError(diagnostics, "cxt.v2.module_shape_invalid",
                            "Duplicate gameplay source document identity", import.source);
                return {};
            }
            source.coreGameplay.push_back({import.id, std::move(*gameplay)});
            extensions->object()->erase(std::string{token});
            required->array()->clear();
        }
        auto module = parseModule(*root, diagnostics, limits);
        if (!module || diagnostics.hasErrors()) {
            return {};
        }
        if (module->id != import.id ||
            std::ranges::any_of(module->prototypes, [](const auto& pair) {
                return !pair.second.requirements.empty();
            })) {
            addCxtError(diagnostics, "cxt.v2.module_shape_invalid",
                        "Core import identity mismatch or legacy prototype requirements",
                        import.source);
            return {};
        }
        modules.emplace(import.id, std::move(*module));
    }
    std::set<std::string> explicitIds;
    for (const auto& object : source.objects) {
        explicitIds.emplace(object.id.value);
    }
    std::map<std::vector<std::byte>, CanonicalEntity, packed::identity_detail::ByteKeyLess> ordered;
    for (const auto& record : source.coreInstances) {
        const auto& inv = record.invocation;
        const auto& module = modules.at(inv.moduleId);
        if (module.moduleKind != record.exportKind ||
            (inv.parent &&
             !explicitIds.contains(std::get<ExplicitEntityIdentity>(*inv.parent).objectId.value))) {
            addCxtError(diagnostics, "cxt.v2.export_mismatch",
                        "Wrong export kind or missing explicit parent", inv.bindingId);
            return {};
        }
        auto remaining = limits;
        remaining.maxCxtV2ExpansionEntities =
            std::min(limits.maxObjects - source.objects.size() - ordered.size(),
                     limits.maxCxtV2ExpansionEntities - ordered.size());
        auto result = expandCoreModule(module, inv, remaining, detail::makeDiagnostics(limits));
        diagnostics.append(std::move(result.diagnostics));
        if (!result.chart || diagnostics.hasErrors()) {
            return {};
        }
        for (auto& entity : result.chart->entities) {
            auto key = packed::identity_detail::canonicalIdentityBytes(entity.identity);
            if (!key || !ordered.emplace(std::move(*key), std::move(entity)).second) {
                addCxtError(diagnostics, "cxt.v2.module_shape_invalid",
                            "Invalid or duplicate generated entity identity", inv.bindingId);
                return {};
            }
        }
    }
    std::vector<CanonicalEntity> result;
    result.reserve(ordered.size());
    for (auto& [key, entity] : ordered) {
        result.push_back(std::move(entity));
    }
    return result;
}
} // namespace cuexis::chart
