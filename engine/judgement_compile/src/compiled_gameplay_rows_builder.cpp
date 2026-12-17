#include "compiled_gameplay_rows_builder.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace cuexis::judgement::compile_detail {
namespace {

constexpr std::string_view kAuthorProfile = "gameplay.author.beat-us.v1";

auto refsKey(const RequiredRefs& value) {
    return std::tie(value.features, value.capabilities);
}

auto patternLess(const PatternDeclaration& left, const PatternDeclaration& right) -> bool {
    if (left.patternId != right.patternId) {
        return left.patternId < right.patternId;
    }
    if (refsKey(left.required) != refsKey(right.required)) {
        return refsKey(left.required) < refsKey(right.required);
    }
    std::vector<const PatternNodeDeclaration*> leftNodes{&left.root};
    std::vector<const PatternNodeDeclaration*> rightNodes{&right.root};
    while (!leftNodes.empty() && !rightNodes.empty()) {
        const auto* a = leftNodes.back();
        leftNodes.pop_back();
        const auto* b = rightNodes.back();
        rightNodes.pop_back();
        const auto aKey = std::tuple{a->primitive, a->operands.size(), a->atomRef, a->repeatBounds};
        const auto bKey = std::tuple{b->primitive, b->operands.size(), b->atomRef, b->repeatBounds};
        if (aKey != bKey) {
            return aKey < bKey;
        }
        for (auto operand = a->operands.rbegin(); operand != a->operands.rend(); ++operand) {
            leftNodes.push_back(&*operand);
        }
        for (auto operand = b->operands.rbegin(); operand != b->operands.rend(); ++operand) {
            rightNodes.push_back(&*operand);
        }
    }
    return leftNodes.empty() && !rightNodes.empty();
}

auto measureLess(const BeatMeasureDefinition& left, const BeatMeasureDefinition& right) -> bool {
    if (left.id != right.id) {
        return left.id < right.id;
    }
    if (left.declaration.components != right.declaration.components) {
        return left.declaration.components < right.declaration.components;
    }
    return refsKey(left.declaration.required) < refsKey(right.declaration.required);
}

auto requirementLess(const RequirementRecord& left, const RequirementRecord& right) -> bool {
    return left.identity < right.identity;
}

auto domainLess(const JudgementDomainRecord& left, const JudgementDomainRecord& right) -> bool {
    return left.domainId < right.domainId;
}

auto resourceLess(const ResourceRecord& left, const ResourceRecord& right) -> bool {
    return left.ref < right.ref;
}

auto relationLess(const RelationDeclaration& left, const RelationDeclaration& right) -> bool {
    if (left.resourceRef != right.resourceRef) {
        return left.resourceRef < right.resourceRef;
    }
    if (left.kind != right.kind) {
        return static_cast<unsigned>(left.kind) < static_cast<unsigned>(right.kind);
    }
    if (left.members != right.members) {
        return left.members < right.members;
    }
    return left.policy.policyToken < right.policy.policyToken;
}

auto solverLess(const SolverProfileDeclaration& left, const SolverProfileDeclaration& right)
    -> bool {
    if (left.solverId != right.solverId) {
        return left.solverId < right.solverId;
    }
    return left.revision < right.revision;
}

auto bindingLess(const FactBindingRef& left, const FactBindingRef& right) -> bool {
    return left.bindingId < right.bindingId;
}

template <typename T> void sortUnique(std::vector<T>& values) {
    std::sort(values.begin(), values.end());
    values.erase(std::unique(values.begin(), values.end()), values.end());
}

template <typename T, typename Less> void sortUniqueBy(std::vector<T>& values, Less less) {
    std::sort(values.begin(), values.end(), less);
    values.erase(std::unique(values.begin(), values.end(),
                             [&less](const T& left, const T& right) {
                                 return !less(left, right) && !less(right, left);
                             }),
                 values.end());
}

template <typename T, typename Less>
[[nodiscard]] auto sortAndRequireUnique(std::vector<T>& values, Less less, std::string_view reason,
                                        std::string_view path) -> core::Result<void> {
    std::sort(values.begin(), values.end(), less);
    for (std::size_t index = 1; index < values.size(); ++index) {
        if (!less(values[index - 1], values[index])) {
            return core::unexpected(rowError(
                std::string{reason}, std::string{path},
                "two canonical rows share one ordering key; a key is unique in an assembly"));
        }
    }
    return {};
}

[[nodiscard]] auto findDeclaration(const std::vector<MergedDeclaration>& declarations,
                                   const StableDeclarationId& id) -> const MergedDeclaration* {
    const auto found =
        std::lower_bound(declarations.begin(), declarations.end(), id,
                         [](const MergedDeclaration& declaration, const StableDeclarationId& key) {
                             return declaration.stableId < key;
                         });
    if (found == declarations.end() || !(found->stableId == id)) {
        return nullptr;
    }
    return &*found;
}

//  The P1-02 merge: stable ids and names are unique, a reference resolves only against the whole
//  set, and every required set is a canonical set.
[[nodiscard]] auto mergeDeclarations(const BeatGameplaySourceView& view)
    -> core::Result<std::vector<MergedDeclaration>> {
    struct DeclarationInput final {
        StableDeclarationId stableId;
        DeclarationKind kind;
        std::string name;
        std::vector<DeclarationRef> references;
        RequiredRefs required;
        std::string enclosingDocumentId;
    };
    std::vector<DeclarationInput> inputs;
    std::vector<MergedDeclaration> merged;
    for (const auto& source : view.sources) {
        const auto& document = source.document;
        for (const auto& declaration : document.declarations) {
            if (declaration.stableId.sourceDocumentId.empty()) {
                return core::unexpected(rowError("declaration_incomplete", "/gameplay/declarations",
                                                 "a declaration needs its source document id"));
            }
            if (declaration.stableId.sourceDocumentId != document.sourceDocumentId) {
                return core::unexpected(
                    rowError("declaration_incomplete", "/gameplay/declarations",
                             "a declaration claims another document's stable identity"));
            }
            if (declaration.localName.empty()) {
                return core::unexpected(rowError("declaration_incomplete", "/gameplay/declarations",
                                                 "a declaration needs a local name"));
            }
            if (declaration.stableId.declarationOrdinal == 0) {
                return core::unexpected(rowError(
                    "declaration_ordinal_zero", "/gameplay/declarations",
                    "0 is the unassigned state of a declaration ordinal, not a declaration"));
            }
            inputs.push_back(DeclarationInput{declaration.stableId, declaration.kind,
                                              declaration.localName, declaration.references,
                                              declaration.required, document.sourceDocumentId});
            merged.push_back(MergedDeclaration{
                declaration.stableId, declaration.kind, declaration.localName, {}, {}, {}});
        }
    }
    std::sort(merged.begin(), merged.end(),
              [](const MergedDeclaration& left, const MergedDeclaration& right) {
                  if (left.stableId != right.stableId) {
                      return left.stableId < right.stableId;
                  }
                  return left.name < right.name;
              });
    for (std::size_t index = 1; index < merged.size(); ++index) {
        if (merged[index].stableId == merged[index - 1].stableId) {
            return core::unexpected(rowError("duplicate_declaration", "/gameplay/declarations",
                                             "two declarations share one stable identity"));
        }
    }
    std::vector<std::size_t> byName(merged.size());
    for (std::size_t index = 0; index < byName.size(); ++index) {
        byName[index] = index;
    }
    std::sort(byName.begin(), byName.end(), [&merged](std::size_t left, std::size_t right) {
        return merged[left].name < merged[right].name;
    });
    for (std::size_t index = 1; index < byName.size(); ++index) {
        if (merged[byName[index - 1]].name == merged[byName[index]].name) {
            return core::unexpected(rowError("duplicate_declaration_name", "/gameplay/declarations",
                                             "two declarations share one name; names are never "
                                             "merged"));
        }
    }
    for (const auto& input : inputs) {
        std::vector<StableDeclarationId> resolved;
        for (const auto& reference : input.references) {
            std::string documentId = input.stableId.sourceDocumentId;
            if (reference.scope == ReferenceScope::explicitCrossDocument) {
                if (reference.sourceDocumentId.empty()) {
                    return core::unexpected(
                        rowError("cross_document_reference_implicit", "/gameplay/declarations",
                                 "a cross-document reference must name its document"));
                }
                documentId = reference.sourceDocumentId;
            } else if (!reference.sourceDocumentId.empty() &&
                       reference.sourceDocumentId != input.stableId.sourceDocumentId) {
                return core::unexpected(
                    rowError("declaration_incomplete", "/gameplay/declarations",
                             "a same-document reference names another document"));
            }
            const StableDeclarationId wanted{documentId, reference.declarationOrdinal};
            if (findDeclaration(merged, wanted) == nullptr) {
                return core::unexpected(rowError(
                    "dangling_declaration_reference", "/gameplay/declarations",
                    "a declaration references a declaration outside the merged namespace"));
            }
            resolved.push_back(wanted);
        }
        sortUnique(resolved);
        const auto found = std::lower_bound(
            merged.begin(), merged.end(), input.stableId,
            [](const MergedDeclaration& declaration, const StableDeclarationId& key) {
                return declaration.stableId < key;
            });
        auto& declaration = *found;
        declaration.references = std::move(resolved);
        declaration.requiredFeatureIds.clear();
        for (const auto& feature : input.required.features) {
            declaration.requiredFeatureIds.push_back(feature.featureId);
        }
        sortUnique(declaration.requiredFeatureIds);
        declaration.requiredCapabilityIds.clear();
        for (const auto& capability : input.required.capabilities) {
            declaration.requiredCapabilityIds.push_back(capability.capabilityId);
        }
        sortUnique(declaration.requiredCapabilityIds);
    }
    return merged;
}

[[nodiscard]] auto declarationCount(const std::vector<MergedDeclaration>& declarations,
                                    DeclarationKind kind, std::string_view name) -> std::size_t {
    return static_cast<std::size_t>(
        std::count_if(declarations.begin(), declarations.end(),
                      [kind, name](const MergedDeclaration& declaration) {
                          return declaration.kind == kind && declaration.name == name;
                      }));
}

[[nodiscard]] auto namedDefinitionCount(std::span<const PatternDeclaration> definitions,
                                        std::string_view name) -> std::size_t {
    return static_cast<std::size_t>(
        std::count_if(definitions.begin(), definitions.end(),
                      [name](const PatternDeclaration& row) { return row.patternId == name; }));
}

[[nodiscard]] auto namedMeasureCount(std::span<const BeatMeasureDefinition> definitions,
                                     std::string_view name) -> std::size_t {
    return static_cast<std::size_t>(
        std::count_if(definitions.begin(), definitions.end(),
                      [name](const BeatMeasureDefinition& row) { return row.id == name; }));
}

//  Every named definition and its same-kind, same-name declaration are one-to-one; an unused
//  definition stays in the table, an undeclared one is an orphan and a doubled one is a duplicate.
[[nodiscard]] auto
validateDefinitionDeclarations(const BeatGameplaySourceView& view,
                               const std::vector<MergedDeclaration>& declarations)
    -> core::Result<void> {
    for (const auto& declaration : declarations) {
        if (declaration.kind != DeclarationKind::patternDefinition) {
            continue;
        }
        const auto count = namedDefinitionCount(view.patternDefinitions, declaration.name);
        if (count == 0) {
            return core::unexpected(rowError("missing_pattern_definition",
                                             "/gameplay/common/patternDefinitions",
                                             "a named Pattern declaration has no definition body"));
        }
        if (count != 1) {
            return core::unexpected(rowError("duplicate_pattern_definition",
                                             "/gameplay/common/patternDefinitions",
                                             "a named Pattern declaration matches several bodies"));
        }
    }
    for (const auto& definition : view.patternDefinitions) {
        if (definition.patternId.empty()) {
            continue;
        }
        if (declarationCount(declarations, DeclarationKind::patternDefinition,
                             definition.patternId) != 1) {
            return core::unexpected(rowError("orphan_pattern_definition",
                                             "/gameplay/common/patternDefinitions",
                                             "a named Pattern definition has no declaration"));
        }
    }
    for (const auto& declaration : declarations) {
        if (declaration.kind != DeclarationKind::measureDefinition) {
            continue;
        }
        const auto count = namedMeasureCount(view.measureDefinitions, declaration.name);
        if (count == 0) {
            return core::unexpected(rowError("missing_measure_definition",
                                             "/gameplay/common/measureDefinitions",
                                             "a named Measure declaration has no definition body"));
        }
        if (count != 1) {
            return core::unexpected(rowError("duplicate_measure_definition",
                                             "/gameplay/common/measureDefinitions",
                                             "a named Measure declaration matches several bodies"));
        }
    }
    for (const auto& definition : view.measureDefinitions) {
        if (!definition.id.has_value()) {
            continue;
        }
        if (declarationCount(declarations, DeclarationKind::measureDefinition, *definition.id) !=
            1) {
            return core::unexpected(rowError("orphan_measure_definition",
                                             "/gameplay/common/measureDefinitions",
                                             "a named Measure definition has no declaration"));
        }
    }
    return {};
}

[[nodiscard]] auto namedMeasureId(const std::vector<MergedDeclaration>& declarations,
                                  const RequirementRecord& requirement)
    -> core::Result<std::optional<std::string>> {
    const auto* declaration = findDeclaration(declarations, requirement.stableId);
    if (declaration == nullptr) {
        return std::optional<std::string>{};
    }
    std::optional<std::string> name;
    for (const auto& reference : declaration->references) {
        const auto* target = findDeclaration(declarations, reference);
        if (target == nullptr) {
            return core::unexpected(rowError("dangling_declaration_reference",
                                             "/gameplay/declarations",
                                             "a requirement declaration references no target"));
        }
        if (target->kind != DeclarationKind::measureDefinition) {
            continue;
        }
        if (name.has_value()) {
            return core::unexpected(rowError("multiple_measure_definitions",
                                             "/gameplay/requirements",
                                             "a requirement resolves more than one Measure"));
        }
        name = target->name;
    }
    return name;
}

[[nodiscard]] auto buildPatterns(const BeatGameplaySourceView& view,
                                 const CanonicalGraphTables& tables)
    -> core::Result<std::vector<PatternDeclaration>> {
    std::vector<PatternDeclaration> patterns(view.patternDefinitions.begin(),
                                             view.patternDefinitions.end());
    for (const auto& requirement : tables.requirements) {
        if (requirement.pattern.patternId.empty()) {
            patterns.push_back(requirement.pattern);
            continue;
        }
        const auto found = std::find_if(patterns.begin(), patterns.end(),
                                        [&requirement](const PatternDeclaration& row) {
                                            return row.patternId == requirement.pattern.patternId;
                                        });
        if (found == patterns.end()) {
            return core::unexpected(rowError("missing_pattern_definition",
                                             "/gameplay/common/patternDefinitions",
                                             "a requirement names a Pattern with no body"));
        }
        patterns.push_back(*found);
    }
    sortUniqueBy(patterns, patternLess);
    return patterns;
}

[[nodiscard]] auto buildMeasures(const BeatGameplaySourceView& view,
                                 const CanonicalGraphTables& tables)
    -> core::Result<std::vector<BeatMeasureDefinition>> {
    std::vector<BeatMeasureDefinition> measures(view.measureDefinitions.begin(),
                                                view.measureDefinitions.end());
    for (std::size_t index = 0; index < tables.requirements.size(); ++index) {
        const auto& requirement = tables.requirements[index];
        const auto& name = tables.namedMeasureIds[index];
        if (name.empty()) {
            measures.push_back(BeatMeasureDefinition{std::nullopt, requirement.measure});
            continue;
        }
        const auto found =
            std::find_if(measures.begin(), measures.end(),
                         [&name](const BeatMeasureDefinition& row) { return row.id == name; });
        if (found == measures.end()) {
            return core::unexpected(rowError("missing_measure_definition",
                                             "/gameplay/common/measureDefinitions",
                                             "a requirement names a Measure with no body"));
        }
        if (!(found->declaration == requirement.measure)) {
            return core::unexpected(rowError("measure_definition_mismatch",
                                             "/gameplay/common/measureDefinitions",
                                             "a named Measure body differs from the requirement "
                                             "declaration it resolves"));
        }
    }
    sortUniqueBy(measures, measureLess);
    return measures;
}

[[nodiscard]] auto bindAuthoredRequirements(const BeatGameplaySourceView& view,
                                            CanonicalGraphTables& tables) -> core::Result<void> {
    std::map<RequirementIdentity, std::size_t> authored;
    for (std::size_t i = 0; i < view.requirements.size(); ++i) {
        if (!authored.emplace(view.requirements[i].identity, i).second) {
            return core::unexpected(
                rowError("duplicate_requirement", "/gameplay/requirements/" + std::to_string(i),
                         "a requirement has more than one authored timing row"));
        }
    }
    tables.authoredIndices.reserve(tables.requirements.size());
    for (const auto& requirement : tables.requirements) {
        const auto found = authored.find(requirement.identity);
        if (found == authored.end()) {
            return core::unexpected(rowError("dangling_requirement", "/gameplay/requirements",
                                             "a merged requirement has no authored timing row"));
        }
        tables.authoredIndices.push_back(found->second);
        authored.erase(found);
    }
    if (!authored.empty()) {
        const auto unmatched = std::min_element(
            authored.begin(), authored.end(),
            [](const auto& left, const auto& right) { return left.second < right.second; });
        return core::unexpected(rowError(
            "unmatched_requirement", "/gameplay/requirements/" + std::to_string(unmatched->second),
            "an authored timing row has no merged requirement"));
    }
    return {};
}

template <typename Row, typename Key> auto ordinalIndex(const std::vector<Row>& rows, Key key) {
    using KeyType = decltype(key(rows.front()));
    std::map<KeyType, std::uint32_t> indices;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        indices.emplace(key(rows[i]), static_cast<std::uint32_t>(i));
    }
    return indices;
}

[[nodiscard]] auto linkCanonicalTables(CanonicalGraphTables& tables) -> core::Result<void> {
    if (std::max({tables.requirements.size(), tables.patterns.size(), tables.measures.size(),
                  tables.domains.size(), tables.resources.size(), tables.solverProfiles.size(),
                  tables.factBindings.size()}) > std::numeric_limits<std::uint32_t>::max()) {
        return core::unexpected(
            rowError("row_count_overflow", "/GPH0", "a canonical table exceeds the u32 frame"));
    }
    const auto domains = ordinalIndex(
        tables.domains, [](const auto& row) { return std::string_view{row.domainId}; });
    const auto resources = ordinalIndex(
        tables.resources, [](const auto& row) { return std::string_view{row.ref.resourceId}; });
    const auto solvers = ordinalIndex(
        tables.solverProfiles, [](const auto& row) { return std::string_view{row.solverId}; });
    const auto namedPatterns = ordinalIndex(
        tables.patterns, [](const auto& row) { return std::string_view{row.patternId}; });
    const auto namedMeasures = ordinalIndex(tables.measures, [](const auto& row) {
        return row.id ? std::string_view{*row.id} : std::string_view{};
    });
    const auto bindings = ordinalIndex(
        tables.factBindings, [](const auto& row) { return std::string_view{row.bindingId}; });
    if (solvers.size() != tables.solverProfiles.size()) {
        return core::unexpected(rowError("duplicate_solver_profile", "/gameplay/solverProfiles",
                                         "a solver id must resolve to one profile"));
    }
    tables.relationResources.reserve(tables.relations.size());
    for (const auto& relation : tables.relations) {
        const auto found = resources.find(relation.resourceRef.resourceId);
        if (found == resources.end()) {
            return core::unexpected(rowError("dangling_resource", "/gameplay/relations",
                                             "a relation names an undeclared resource"));
        }
        tables.relationResources.push_back(found->second);
    }
    std::set<std::pair<std::uint32_t, ClaimPolicyDeclaration::CompetitionKey>> competitionKeys;
    tables.requirementLinks.reserve(tables.requirements.size());
    for (std::size_t i = 0; i < tables.requirements.size(); ++i) {
        const auto& requirement = tables.requirements[i];
        const auto path = "/gameplay/requirements/" + std::to_string(tables.authoredIndices[i]);
        const auto domain = domains.find(requirement.judgementDomainId);
        const auto solver = solvers.find(requirement.solverProfileRef);
        if (domain == domains.end() || solver == solvers.end()) {
            return core::unexpected(rowError(
                "invalid_relation",
                path + (domain == domains.end() ? "/judgementDomainId" : "/solverProfileRef"),
                "a requirement names an undeclared domain or solver"));
        }
        RequirementRowIndices links;
        links.domain = domain->second;
        links.solver = solver->second;
        if (requirement.pattern.patternId.empty()) {
            const auto pattern = std::lower_bound(tables.patterns.begin(), tables.patterns.end(),
                                                  requirement.pattern, patternLess);
            // Every inline Pattern was inserted into this table by buildPatterns.
            links.pattern = static_cast<std::uint32_t>(pattern - tables.patterns.begin());
        } else {
            links.pattern = namedPatterns.find(requirement.pattern.patternId)->second;
        }
        if (tables.namedMeasureIds[i].empty()) {
            const BeatMeasureDefinition inlineMeasure{std::nullopt, requirement.measure};
            const auto measure = std::lower_bound(tables.measures.begin(), tables.measures.end(),
                                                  inlineMeasure, measureLess);
            links.measure = static_cast<std::uint32_t>(measure - tables.measures.begin());
        } else {
            links.measure = namedMeasures.find(tables.namedMeasureIds[i])->second;
        }
        if (requirement.resourceClaims.size() > 1 ||
            (!requirement.resourceClaims.empty() && requirement.independentCompetition)) {
            return core::unexpected(
                rowError("invalid_relation", path + "/resourceClaims",
                         "a requirement may carry one claim or an independent competition key"));
        }
        if (!requirement.resourceClaims.empty()) {
            const auto& claim = requirement.resourceClaims.front();
            const auto resource = resources.find(claim.resourceRef.resourceId);
            if (resource == resources.end()) {
                return core::unexpected(rowError("dangling_resource", path + "/resourceClaims",
                                                 "a resource claim names an undeclared resource"));
            }
            if (claim.intent != ResourceClaimIntent::observe && claim.claimPolicy.competition &&
                !competitionKeys.emplace(resource->second, *claim.claimPolicy.competition).second) {
                return core::unexpected(
                    rowError("invalid_relation", path + "/resourceClaims",
                             "occupying claims on one resource share a K4 key"));
            }
            tables.claims.push_back({static_cast<std::uint32_t>(i), resource->second});
        }
        for (const auto& binding : requirement.factBindingRefs) {
            const auto found = bindings.find(binding);
            if (found == bindings.end()) {
                return core::unexpected(rowError("invalid_relation", path + "/factBindingRefs",
                                                 "a requirement names an undeclared fact binding"));
            }
            links.bindings.push_back(found->second);
        }
        tables.requirementLinks.push_back(std::move(links));
    }
    // Table positions already strictly follow ResourceRef and RequirementIdentity respectively.
    std::sort(tables.claims.begin(), tables.claims.end(), [](const auto& left, const auto& right) {
        return std::tie(left.resource, left.requirement) <
               std::tie(right.resource, right.requirement);
    });
    for (std::size_t i = 0; i < tables.claims.size(); ++i) {
        tables.requirementLinks[tables.claims[i].requirement].claim = static_cast<std::uint32_t>(i);
    }
    return {};
}

} // namespace

auto buildCanonicalGraphTables(const BeatGameplaySourceView& view)
    -> core::Result<CanonicalGraphTables> {
    CanonicalGraphTables tables;
    for (const auto& source : view.sources) {
        tables.requirements.insert(tables.requirements.end(), source.document.requirements.begin(),
                                   source.document.requirements.end());
        tables.domains.insert(tables.domains.end(), source.document.judgementDomains.begin(),
                              source.document.judgementDomains.end());
        tables.resources.insert(tables.resources.end(), source.document.resources.begin(),
                                source.document.resources.end());
        tables.relations.insert(tables.relations.end(), source.document.relations.begin(),
                                source.document.relations.end());
        tables.solverProfiles.insert(tables.solverProfiles.end(),
                                     source.document.solverProfiles.begin(),
                                     source.document.solverProfiles.end());
        tables.factBindings.insert(tables.factBindings.end(), source.document.factBindings.begin(),
                                   source.document.factBindings.end());
        tables.sourceDocumentIds.push_back(source.document.sourceDocumentId);
    }
    sortUnique(tables.sourceDocumentIds);
    auto declarations = mergeDeclarations(view);
    if (!declarations) {
        return core::unexpected(std::move(declarations.error()));
    }
    tables.declarations = std::move(*declarations);
    if (auto valid = validateDefinitionDeclarations(view, tables.declarations); !valid) {
        return core::unexpected(std::move(valid.error()));
    }
    if (auto unique = sortAndRequireUnique(tables.requirements, requirementLess,
                                           "duplicate_requirement", "/gameplay/requirements");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    if (auto matched = bindAuthoredRequirements(view, tables); !matched) {
        return core::unexpected(std::move(matched.error()));
    }
    for (auto& requirement : tables.requirements) {
        // Match the canonical graph's typed traversal without changing any declaration ordinal.
        std::sort(requirement.phases.begin(), requirement.phases.end());
        std::sort(requirement.requiredActions.begin(), requirement.requiredActions.end());
        std::sort(requirement.patternArmRefs.begin(), requirement.patternArmRefs.end());
        std::sort(requirement.factBindingRefs.begin(), requirement.factBindingRefs.end());
        std::sort(requirement.atomBindings.begin(), requirement.atomBindings.end(),
                  [](const auto& left, const auto& right) { return left.atomRef < right.atomRef; });
        sortUnique(requirement.required.features);
        sortUnique(requirement.required.capabilities);
        sortUnique(requirement.pattern.required.features);
        sortUnique(requirement.pattern.required.capabilities);
        sortUnique(requirement.measure.required.features);
        sortUnique(requirement.measure.required.capabilities);
    }
    tables.namedMeasureIds.reserve(tables.requirements.size());
    for (const auto& requirement : tables.requirements) {
        auto name = namedMeasureId(tables.declarations, requirement);
        if (!name) {
            return core::unexpected(std::move(name.error()));
        }
        tables.namedMeasureIds.push_back(std::move(*name).value_or(""));
    }
    auto patterns = buildPatterns(view, tables);
    if (!patterns) {
        return core::unexpected(std::move(patterns.error()));
    }
    tables.patterns = std::move(*patterns);
    auto measures = buildMeasures(view, tables);
    if (!measures) {
        return core::unexpected(std::move(measures.error()));
    }
    tables.measures = std::move(*measures);
    for (auto& domain : tables.domains) {
        std::sort(domain.axes.begin(), domain.axes.end(),
                  [](const JudgementAxisRange& left, const JudgementAxisRange& right) {
                      return left.axisToken < right.axisToken;
                  });
        if (domain.axes.empty()) {
            return core::unexpected(
                rowError("invalid_relation", "/gameplay/judgementDomains",
                         "a judgement domain needs at least one declared axis"));
        }
        sortUnique(domain.required.features);
        sortUnique(domain.required.capabilities);
    }
    if (auto unique = sortAndRequireUnique(tables.domains, domainLess, "duplicate_judgement_domain",
                                           "/gameplay/judgementDomains");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    for (auto& resource : tables.resources) {
        sortUnique(resource.required.features);
        sortUnique(resource.required.capabilities);
    }
    if (auto unique = sortAndRequireUnique(tables.resources, resourceLess, "duplicate_resource",
                                           "/gameplay/resources");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    for (auto& relation : tables.relations) {
        std::sort(relation.members.begin(), relation.members.end());
        sortUnique(relation.required.features);
        sortUnique(relation.required.capabilities);
    }
    if (auto unique = sortAndRequireUnique(tables.relations, relationLess, "duplicate_relation",
                                           "/gameplay/relations");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    for (auto& profile : tables.solverProfiles) {
        sortUnique(profile.required.features);
        sortUnique(profile.required.capabilities);
    }
    if (auto unique = sortAndRequireUnique(tables.solverProfiles, solverLess,
                                           "duplicate_solver_profile", "/gameplay/solverProfiles");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    if (auto unique = sortAndRequireUnique(tables.factBindings, bindingLess,
                                           "duplicate_fact_binding", "/gameplay/factBindings");
        !unique) {
        return core::unexpected(std::move(unique.error()));
    }
    if (auto linked = linkCanonicalTables(tables); !linked) {
        return core::unexpected(std::move(linked.error()));
    }
    return tables;
}

auto buildCanonicalRows(const BeatGameplaySourceView& view, const CanonicalGraphTables& tables,
                        std::span<const runtime::PreparedRequirement> prepared)
    -> core::Result<CanonicalGameplayRows> {
    CanonicalGameplayRows rows;
    rows.gpd0Patterns.reserve(tables.patterns.size());
    for (const auto& pattern : tables.patterns) {
        auto row = writePatternRow(pattern);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.gpd0Patterns.push_back(std::move(*row));
    }
    rows.gpd0Measures.reserve(tables.measures.size());
    for (const auto& measure : tables.measures) {
        auto row = writeMeasureRow(measure.id, measure.declaration);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.gpd0Measures.push_back(std::move(*row));
    }
    rows.gpd0JudgementDomains.reserve(tables.domains.size());
    for (const auto& domain : tables.domains) {
        auto row = writeDomainRow(domain);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.gpd0JudgementDomains.push_back(std::move(*row));
    }
    rows.gpd0MergedDeclarations.reserve(tables.declarations.size());
    for (const auto& declaration : tables.declarations) {
        auto row = writeMergedRow(declaration);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.gpd0MergedDeclarations.push_back(std::move(*row));
    }

    rows.gpr0.reserve(tables.requirements.size());
    for (std::size_t i = 0; i < tables.requirements.size(); ++i) {
        auto row = writeRequirementRow(tables.requirements[i], prepared[i],
                                       view.requirements[tables.authoredIndices[i]].entityOrdinal,
                                       tables.requirementLinks[i]);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.gpr0.push_back(std::move(*row));
    }
    for (const auto& resource : tables.resources) {
        auto row = writeResourceRow(resource);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.grc0Resources.push_back(std::move(*row));
    }
    for (std::size_t i = 0; i < tables.relations.size(); ++i) {
        auto row = writeRelationRow(tables.relations[i], tables.relationResources[i]);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.grc0Relations.push_back(std::move(*row));
    }
    for (const auto& solver : tables.solverProfiles) {
        auto row = writeSolverRow(solver);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.grc0SolverProfiles.push_back(std::move(*row));
    }
    for (const auto& binding : tables.factBindings) {
        auto row = writeBindingRow(binding);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.grc0FactBindings.push_back(std::move(*row));
    }
    rows.grc0Claims.reserve(tables.claims.size());
    for (const auto& link : tables.claims) {
        const auto& owner = tables.requirements[link.requirement];
        auto row = writeClaimRow(owner.resourceClaims.front(), owner.identity, link.requirement,
                                 link.resource);
        if (!row) {
            return core::unexpected(std::move(row.error()));
        }
        rows.grc0Claims.push_back(std::move(*row));
    }

    GlobalRowValues values;
    values.rulesetRef = view.scoreMode.id;
    values.normalizationProfileToken = std::string{view.normalizationProfileToken};
    values.coordinatorPolicyToken = std::string{view.coordinatorPolicyToken};
    values.executionProfile = std::string{view.executionProfile};
    values.compilerProfileToken = std::string{kAuthorProfile};
    values.sourceDocumentIds = tables.sourceDocumentIds;
    values.declaredFeatures = view.declaredFeatures;
    values.declaredCapabilities = view.declaredCapabilities;
    values.closureContributions = view.closureContributions;
    values.latePolicy = &view.latePolicy;
    sortUnique(values.declaredFeatures.features);
    sortUnique(values.declaredCapabilities.capabilities);
    sortUnique(values.closureContributions.features);
    sortUnique(values.closureContributions.capabilities);
    std::vector<FeatureRef> derivedFeatures(values.closureContributions.features.begin(),
                                            values.closureContributions.features.end());
    std::vector<CapabilityRef> derivedCapabilities(values.closureContributions.capabilities.begin(),
                                                   values.closureContributions.capabilities.end());
    std::vector<ResourceRef> resourceClosure;
    const auto collectRequirements = [&derivedFeatures, &derivedCapabilities](const auto& list) {
        for (const auto& requirement : list) {
            derivedFeatures.insert(derivedFeatures.end(), requirement.required.features.begin(),
                                   requirement.required.features.end());
            derivedCapabilities.insert(derivedCapabilities.end(),
                                       requirement.required.capabilities.begin(),
                                       requirement.required.capabilities.end());
            derivedFeatures.insert(derivedFeatures.end(),
                                   requirement.pattern.required.features.begin(),
                                   requirement.pattern.required.features.end());
            derivedCapabilities.insert(derivedCapabilities.end(),
                                       requirement.pattern.required.capabilities.begin(),
                                       requirement.pattern.required.capabilities.end());
            derivedFeatures.insert(derivedFeatures.end(),
                                   requirement.measure.required.features.begin(),
                                   requirement.measure.required.features.end());
            derivedCapabilities.insert(derivedCapabilities.end(),
                                       requirement.measure.required.capabilities.begin(),
                                       requirement.measure.required.capabilities.end());
        }
    };
    collectRequirements(tables.requirements);
    const auto collectRequired = [&derivedFeatures,
                                  &derivedCapabilities](const RequiredRefs& refs) {
        derivedFeatures.insert(derivedFeatures.end(), refs.features.begin(), refs.features.end());
        derivedCapabilities.insert(derivedCapabilities.end(), refs.capabilities.begin(),
                                   refs.capabilities.end());
    };
    for (const auto& resource : tables.resources) {
        collectRequired(resource.required);
    }
    for (const auto& relation : tables.relations) {
        collectRequired(relation.required);
    }
    for (const auto& profile : tables.solverProfiles) {
        collectRequired(profile.required);
    }
    for (const auto& domain : tables.domains) {
        collectRequired(domain.required);
    }
    for (const auto& declaration : tables.declarations) {
        for (const auto& feature : declaration.requiredFeatureIds) {
            derivedFeatures.push_back(FeatureRef{.featureId = feature});
        }
        for (const auto& capability : declaration.requiredCapabilityIds) {
            derivedCapabilities.push_back(
                CapabilityRef{.capabilityId = capability, .revision = {}});
        }
    }
    for (const auto& requirement : tables.requirements) {
        for (const auto& claim : requirement.resourceClaims) {
            resourceClosure.push_back(claim.resourceRef);
        }
    }
    for (const auto& relation : tables.relations) {
        resourceClosure.push_back(relation.resourceRef);
    }
    sortUnique(derivedFeatures);
    sortUnique(derivedCapabilities);
    sortUnique(resourceClosure);
    values.derivedFeatures.features = std::move(derivedFeatures);
    values.derivedCapabilities.capabilities = std::move(derivedCapabilities);
    values.resourceClosure.resources = std::move(resourceClosure);
    values.counts = {rows.gpr0.size(),
                     rows.gpd0Patterns.size(),
                     rows.gpd0Measures.size(),
                     rows.gpd0JudgementDomains.size(),
                     rows.gpd0MergedDeclarations.size(),
                     rows.grc0Resources.size(),
                     rows.grc0Relations.size(),
                     rows.grc0SolverProfiles.size(),
                     rows.grc0FactBindings.size(),
                     rows.grc0Claims.size()};
    auto gph0 = writeGlobalRow(values);
    if (!gph0) {
        return core::unexpected(std::move(gph0.error()));
    }
    rows.gph0 = std::move(*gph0);
    return rows;
}

} // namespace cuexis::judgement::compile_detail
