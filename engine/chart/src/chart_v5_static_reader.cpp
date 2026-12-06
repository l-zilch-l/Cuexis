#include "chart_v5_static_reader_internal.hpp"

#include "canonical_chart_loader_units_internal.hpp"
#include "canonical_chart_template_internal.hpp"
#include "chart_v4_animation_reader_values_internal.hpp"
#include "chart_v4_common_reader_internal.hpp"

#include <cmath>
#include <cstddef>
#include <map>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

namespace cuexis::chart::detail {
namespace {

[[nodiscard]] auto readStaticAlpha(const json::Reader& renderable, core::Diagnostics& diagnostics)
    -> std::optional<std::uint8_t> {
    if (!renderable.readObject()) {
        return std::nullopt;
    }
    const auto alpha = renderable.optionalField("alpha");
    return alpha ? readAuthorAlphaByte(*alpha, diagnostics, "chart.renderable.alpha_invalid")
                 : std::optional<std::uint8_t>{255};
}

// Freeze the numeric positions permitted by the v5 schema before the shared component
// readers check their concrete ranges. Animator weights/scales are resolved by buildProgram.
using ParameterDefaults = std::map<std::string, const ChartParameterDeclaration*, std::less<>>;
void bindNumber(json::Value* value, const std::string& path, const ParameterDefaults& defaults,
                const ChartLimits& limits, core::Diagnostics& diagnostics) {
    if (!value || !value->object()) {
        return;
    }
    auto ref = readParameterReference(json::Reader{*value, diagnostics, path}, limits, diagnostics,
                                      ChartParameterType::Number, nullptr);
    if (!ref) {
        return;
    }
    const auto it = defaults.find(ref->id);
    if (it == defaults.end() || !it->second->defaultValue) {
        addV4Error(diagnostics, "chart.parameter.missing", "Chart parameter has no resolved value",
                   path);
        return;
    }
    const auto* number = std::get_if<double>(&*it->second->defaultValue);
    if (!number || it->second->type != ChartParameterType::Number) {
        addV4Error(diagnostics, "chart.parameter.type_mismatch",
                   "Numeric component requires a number parameter", path);
        return;
    }
    *value = json::Value{*number};
}

// The shared inheritance walker returns the expanded component map alongside its legacy
// projection. Here only the component map is consumed, and unused templates are still checked.
[[nodiscard]] auto checkTemplateAlpha(const json::Value& components, std::string path,
                                      const ChartLimits&, core::Diagnostics& diagnostics, bool)
    -> std::optional<ObjectComponents> {
    const json::Reader reader{components, diagnostics, std::move(path)};
    if (const auto renderable = reader.optionalField("cuexis.renderable");
        renderable && !readStaticAlpha(*renderable, diagnostics)) {
        return std::nullopt;
    }
    return ObjectComponents{};
}

} // namespace

void readV5StaticRenderables(const json::Reader& root, const ChartLimits& limits,
                             core::Diagnostics& diagnostics, ChartV5SourceDocument& source) {
    ParameterDefaults defaults;
    for (const auto& parameter : source.parameters) {
        defaults.emplace(parameter.id, &parameter);
    }
    if (auto camera = root.optionalField("camera")) {
        auto concrete = camera->value();
        bindNumber(concrete.find("fovY"), std::string{camera->fieldPath()} + "/fovY", defaults,
                   limits, diagnostics);
        source.camera =
            readCamera(json::Reader{concrete, diagnostics, std::string{camera->fieldPath()}},
                       diagnostics, true);
        auto& c = source.camera;
        if (c.pitch != 0 || c.yaw != 0 || c.roll != 0) {
            if (!c.defaultTransform) {
                c.defaultTransform.emplace();
            }
            const auto half = [](double a) {
                return static_cast<float>(a * (std::numbers::pi / 180.0)) * 0.5F;
            };
            const auto p = half(c.pitch), y = half(c.yaw), r = half(c.roll);
            const auto sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y),
                       sr = std::sin(r), cr = std::cos(r);
            c.defaultTransform->rotation = {
                sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy,
                cr * cp * sy - sr * sp * cy, cr * cp * cy + sr * sp * sy};
        }
        c.pitch = c.yaw = c.roll = 0;
        if (c.defaultTransform) {
            const auto& tr = *c.defaultTransform;
            const auto matrix = core::composeTransform(tr.position, tr.rotation, tr.scale);
            const auto usable = [&] {
                if (!matrix || !core::isFinite(*matrix)) {
                    return false;
                }
                auto inverse = core::inverse(*matrix);
                return inverse && core::isFinite(*inverse);
            };
            if (tr.scale.x <= 0 || tr.scale.y <= 0 || tr.scale.z <= 0 || !usable()) {
                diagnostics.add(core::Diagnostic{core::DiagnosticSeverity::Error,
                                                 "chart.v5.behavior_candidate.invalid",
                                                 "Default camera transform has no usable inverse",
                                                 std::string{camera->fieldPath()}}
                                    .withContext("reason", "scalar_invalid"));
            }
        }
    }
    if (auto audio = root.optionalField("audio")) {
        source.audio = readChartAudio(*audio, limits, diagnostics);
    }
    const auto templatesReader = root.requiredField("templates");
    const auto objectsReader = root.requiredField("objects");
    const auto* objects = objectsReader ? objectsReader->readArray() : nullptr;
    if (!templatesReader || !objects) {
        return;
    }
    if (objects->size() > limits.maxObjects) {
        addV4Error(diagnostics, "chart.limit.objects", "Object count exceeds the configured limit",
                   std::string{objectsReader->fieldPath()});
        return;
    }
    const auto [unused, templates] =
        parseTemplates(*templatesReader, limits, diagnostics,
                       TemplateParserCallbacks{readIdentifier, readReference, readNullableName,
                                               opaqueJson, checkTemplateAlpha, true});
    for (std::size_t index = 0; index < objects->size() && !diagnostics.limitReached(); ++index) {
        const auto item = objectsReader->element(index);
        if (!item) {
            continue;
        }
        const auto idReader = item->requiredField("id");
        const auto id = idReader ? idReader->readString() : std::nullopt;
        if (!id) {
            continue;
        }
        const auto append = [&](const json::Reader& components) {
            auto concrete = components.value();
            const std::string path{components.fieldPath()};
            if (auto* camera = concrete.find("cuexis.camera")) {
                bindNumber(camera->find("fovY"), path + "/cuexis.camera/fovY", defaults, limits,
                           diagnostics);
            }
            if (auto* transform = concrete.find("cuexis.transform")) {
                for (const auto* name : {"position", "scale"}) {
                    auto* vector = transform->find(name);
                    if (!vector || !vector->array()) {
                        continue;
                    }
                    for (std::size_t i = 0; i < vector->array()->size(); ++i) {
                        bindNumber(&vector->array()->at(i),
                                   path + "/cuexis.transform/" + name + "/" + std::to_string(i),
                                   defaults, limits, diagnostics);
                    }
                }
            }
            auto typed = parseStaticComponents(concrete, path, limits, diagnostics, true, true);
            if (!typed) {
                return;
            }
            ChartObject object;
            object.id = ChartObjectId{std::string{*id}};
            if (const auto parent = item->requiredField("parent");
                parent && !parent->value().isNull()) {
                if (auto parentId = readReference(*parent, "object", limits, diagnostics)) {
                    object.parent = ChartObjectId{std::move(*parentId)};
                }
            }
            object.components = std::move(*typed);
            source.objects.push_back(std::move(object));
            if (auto animator = components.optionalField("cuexis.animator")) {
                std::vector<ParameterUse> uses;
                if (auto animatorValue = readAnimatorComponent(*animator, limits, diagnostics, uses,
                                                               AnimationAuthorSyntax::v5)) {
                    source.effectiveAnimators.push_back(
                        {AnimatorOwnerKind::Object, std::string{*id}, std::move(*animatorValue),
                         std::string{animator->fieldPath()}});
                }
            }
            if (const auto renderable = components.optionalField("cuexis.renderable")) {
                if (const auto alpha = readStaticAlpha(*renderable, diagnostics)) {
                    source.staticRenderables.push_back(ChartV5StaticRenderable{
                        std::string{*id}, *alpha,
                        json::appendFieldPath(renderable->fieldPath(), "alpha")});
                }
            }
        };
        if (const auto components = item->optionalField("components")) {
            append(*components);
            continue;
        }
        const auto base = item->requiredField("template");
        const auto overrides = item->requiredField("overrides");
        if (!base || !overrides) {
            continue;
        }
        const auto templateId = readReference(*base, "template", limits, diagnostics);
        const auto* patches = overrides->readArray();
        if (!templateId || !patches) {
            continue;
        }
        const auto found = templates.find(*templateId);
        if (found == templates.end()) {
            addV4Error(diagnostics, "chart.reference.template_missing",
                       "Object refers to a missing or invalid template",
                       std::string{base->fieldPath()});
            continue;
        }
        auto expanded = found->second;
        applyPatches(expanded, *patches, overrides->fieldPath(), limits, diagnostics, true);
        append(json::Reader{expanded, diagnostics,
                            json::appendFieldPath(item->fieldPath(), "components")});
    }
}

} // namespace cuexis::chart::detail
