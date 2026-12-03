#include "compiled_static_identity.hpp"
#include "gameplay_capsule_operations_internal.hpp"

namespace cuexis::gameplay_packed::compiled_detail {
using namespace capsule_detail;
namespace {
#include "compiled_projection.inc"
} // namespace
auto staticIdentityInput(const chart::CanonicalSemanticChart& chart,
                         const judgement::CanonicalGameplayRows& rows,
                         std::span<const chart::CanonicalEntityIdentity> owners,
                         chart::PackedChartLimits limits) -> core::Result<StaticIdentityInput> {
    return boundary<StaticIdentityInput>([&] {
        Model m;
        projectRows(m, chart, rows);
        require(m.indices.size() == owners.size(), "GPR0", "owner count mismatch");
        for (size_t i = 0; i < owners.size(); ++i) {
            const auto ix = m.indices[i].entity;
            require(ix < m.entities.size() && owners[i] == m.entities[ix], "GPR0.owner",
                    "invalid owner index");
        }

        const auto prefix = checked(gp::staticPreimage(chart, owners, 4));
        auto emit = [&](Output& out) {
            out.raw(prefix);
            compiledGlobal(out, m);
            out.count(m.indices.size());
            for (size_t i = 0; i < m.indices.size(); ++i)
                requirementRow(out, m.graph.requirements[i], m.indices[i], m);
            definitions(out, m);
            coordination(out, m);
        };
        Output out;
        out.mode = Mode::hash;
        out.limit = limits.maxPackedDecodedBytes;
        out.sizing = true;
        emit(out);
        out.sizing = false;
        out.size = 0;
        emit(out);
        return StaticIdentityInput{std::move(out.bufferedWriter()).takeBytes(),
                                   std::move(m.graph.sourceClosure.compilerProfileToken),
                                   std::move(m.graph.sourceClosure.sourceDocumentIds)};
    });
}
} // namespace cuexis::gameplay_packed::compiled_detail
