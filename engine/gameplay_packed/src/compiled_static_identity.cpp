#include "compiled_static_identity.hpp"
#include "compiled_sections.hpp"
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

auto compiledArtifactDigest(const chart::CanonicalSemanticChart& chart,
                            const judgement::CanonicalGameplayRows& rows,
                            std::span<const chart::CanonicalEntityIdentity> owners,
                            std::span<const detail::EncodedSection> sections,
                            chart::PackedChartLimits limits) -> core::Result<Digest> {
    return boundary<Digest>([&] {
        auto semantic = checked(staticIdentityInput(chart, rows, owners, limits));
        require(std::ranges::is_sorted(semantic.sourceDocumentIds) &&
                    std::ranges::adjacent_find(semantic.sourceDocumentIds) ==
                        semantic.sourceDocumentIds.end(),
                "GPH0", "unordered source documents");
        core::detail::Sha256 hash;
        const auto rawText = [&](std::string_view text) {
            hash.update(std::as_bytes(std::span{text}));
        };
        rawText("cuexis.compiled-gameplay.v3\n");
        hash.update(semantic.staticGraph);
        const auto frame = [&](std::string_view tag, std::span<const std::byte> bytes) {
            rawText(tag);
            ByteWriter length;
            length.writeU64(bytes.size());
            hash.update(length.bytes());
            hash.update(bytes);
        };
        for (const auto& section : sections)
            frame(section.tag, section.bytes);
        ByteWriter provenance;
        const auto text = [&](std::string_view value) {
            provenance.writeU32(u32(value.size()));
            provenance.writeBytes(std::as_bytes(std::span{value}));
        };
        text(semantic.compilerProfile);
        provenance.writeU32(u32(semantic.sourceDocumentIds.size()));
        for (const auto& id : semantic.sourceDocumentIds)
            text(id);
        frame("SRC1", provenance.bytes());
        return hash.finish();
    });
}
} // namespace cuexis::gameplay_packed::compiled_detail
