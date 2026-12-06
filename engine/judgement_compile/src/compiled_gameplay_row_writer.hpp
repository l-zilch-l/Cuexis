#pragma once

//  Beat-us compile side - canonical graph row atoms.
//
//  Build-only helper of `cuexis_judgement_compile`. It mirrors the typed field sequence of the old
//  capsule visitors (`gameplay_capsule_visit_internal.hpp::visitFields`, the row functions and
//  `gameplay_graph_writer_internal.hpp::GraphOutput`) into the self-contained Graph2 atom form:
//
//    * every string atom owns its bytes;
//    * every table index is the canonical u32 ordinal;
//    * every projection is the complete structural key token (kind + `cxgp2:` hex);
//    * enums are the wire ordinal of the frozen registry, never a host enum value.
//
//  The writer never chooses an order or a value by itself. A caller builds the canonical tables and
//  passes typed values; a field sequence that disagrees with the old traversal is a defect, not a
//  variant.

#include <cuexis/core/result.hpp>
#include <cuexis/judgement/beat_us_compile.hpp>
#include <cuexis/judgement/compiled_gameplay_rows.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cuexis::judgement::compile_detail {

//  The typed input of the GPH0 row. Values the compile entry fixes are defaults; values the source
//  supplies are copied in by the caller.
struct GlobalRowValues final {
    std::string rulesetRef;
    std::string normalizationProfileToken;
    std::string coordinatorPolicyToken;
    std::string executionProfile;
    std::string compilerProfileToken;
    std::vector<std::string> sourceDocumentIds;
    DeclaredCapabilitySet declaredCapabilities;
    FeatureClosure declaredFeatures;
    ClosureContributions closureContributions;
    DerivedCapabilityClosure derivedCapabilities;
    FeatureClosure derivedFeatures;
    ResourceClosure resourceClosure;
    const LatePolicyParameters* latePolicy{};
    std::array<std::size_t, 10> counts{};
};

//  One owning row writer. A failed registry lookup or an unrepresentable count records the first
//  error and leaves the row unusable; row builders return the recorded error instead of a partial
//  row.
class RowWriter final {
  public:
    void boolean(bool value);
    void integer(std::int64_t value);
    void unsignedValue(std::uint64_t value);
    void text(std::string_view value);
    void reference(std::uint8_t kind, std::string_view token);
    void count(std::size_t value);
    //  A structural projection: the full key token of `subdomain`/`tokens`/`identity`.
    void projected(std::uint8_t kind, std::uint8_t subdomain,
                   std::initializer_list<std::string_view> tokens,
                   const RequirementIdentity* identity = nullptr);
    //  The capsule kind-11 claim key: namespace plus the owning emission identity.
    void claimProjection(std::string_view explicitNamespace, const RequirementIdentity& identity);

    void write(const PhaseDeclaration& value);
    void write(const PhaseTarget& value);
    void write(const Tick& value);
    void write(const TickSpan& value);
    void write(const RationalBeat& value);
    void write(const RationalDuration& value);
    void write(const StableDeclarationId& value);
    void write(const RequirementIdentity& value);
    void write(const RequiredRefs& value);
    void write(const FeatureRef& value);
    void write(const CapabilityRef& value);
    void write(const ResourceRef& value);
    void write(const AtomBinding& value);
    void write(const AmountMatchRange& value);
    void write(const TimeInterval& value);
    void write(const bool& value) {
        boolean(value);
    }
    void write(const std::int64_t& value) {
        integer(value);
    }
    void write(const std::uint32_t& value) {
        unsignedValue(value);
    }
    void write(const std::uint64_t& value) {
        unsignedValue(value);
    }
    void write(std::string_view value) {
        text(value);
    }
    void write(const std::string& value) {
        text(value);
    }
    void write(const char* value) {
        text(value);
    }
    template <typename T> void write(const std::vector<T>& values) {
        count(values.size());
        for (const auto& value : values) {
            write(value);
        }
    }
    template <typename T> void write(const std::optional<T>& value) {
        boolean(value.has_value());
        if (value.has_value()) {
            write(*value);
        }
    }
    template <typename... T> void fields(const T&... values) {
        (write(values), ...);
    }

    //  The frozen wire ordinals. A value outside the registry is a row-emission failure.
    void enumeration(PhaseKind value);
    void enumeration(DeclarationKind value);
    void enumeration(ResourceClaimIntent value);
    void enumeration(LateEventPolicy value);
    void enumeration(InputAction value);
    void enumeration(PatternPrimitive value);
    void enumeration(GraceResolutionPolicy value);
    void measured(const MeasuredParameter<TickSpan>& value);
    void measured(const MeasuredParameter<std::uint64_t>& value);
    //  Records the first emission failure. A failed writer never yields a partial row.
    void fail(std::string reason);

    [[nodiscard]] auto ok() const noexcept -> bool {
        return error_.empty();
    }
    [[nodiscard]] auto error() const noexcept -> const std::string& {
        return error_;
    }
    [[nodiscard]] auto take() && -> GraphRow;

  private:
    GraphRow row_;
    std::string error_;
};

//  One error shape for every row-emission failure. `reason` is the stable diagnostic reason.
[[nodiscard]] auto rowError(std::string reason, std::string path, std::string message)
    -> core::Error;

struct RequirementRowIndices final {
    std::uint32_t domain{};
    std::uint32_t pattern{};
    std::uint32_t measure{};
    std::uint32_t solver{};
    std::optional<std::uint32_t> claim;
    std::vector<std::uint32_t> bindings;
};

[[nodiscard]] auto writeRequirementRow(const RequirementRecord& source,
                                       const runtime::PreparedRequirement& prepared,
                                       std::uint32_t entity, const RequirementRowIndices& indices)
    -> core::Result<GraphRow>;
[[nodiscard]] auto writeClaimRow(const ResourceClaimDeclaration& claim,
                                 const RequirementIdentity& identity,
                                 std::uint32_t requirementIndex, std::uint32_t resourceIndex)
    -> core::Result<GraphRow>;
[[nodiscard]] auto writeGlobalRow(const GlobalRowValues& values) -> core::Result<GraphRow>;
[[nodiscard]] auto writePatternRow(const PatternDeclaration& pattern) -> core::Result<GraphRow>;
[[nodiscard]] auto writeMeasureRow(const std::optional<std::string>& id,
                                   const MeasureSpecDeclaration& declaration)
    -> core::Result<GraphRow>;
[[nodiscard]] auto writeDomainRow(const JudgementDomainRecord& domain) -> core::Result<GraphRow>;
[[nodiscard]] auto writeMergedRow(const MergedDeclaration& declaration) -> core::Result<GraphRow>;
[[nodiscard]] auto writeResourceRow(const ResourceRecord& resource) -> core::Result<GraphRow>;
[[nodiscard]] auto writeRelationRow(const RelationDeclaration& relation,
                                    std::uint32_t resourceIndex) -> core::Result<GraphRow>;
[[nodiscard]] auto writeSolverRow(const SolverProfileDeclaration& profile)
    -> core::Result<GraphRow>;
[[nodiscard]] auto writeBindingRow(const FactBindingRef& binding) -> core::Result<GraphRow>;

} // namespace cuexis::judgement::compile_detail
