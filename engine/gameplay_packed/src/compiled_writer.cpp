#include "compiled_profile_validation.hpp"
#include "compiled_sections.hpp"
#include "compiled_static_identity.hpp"
#include "gameplay_capsule_operations_internal.hpp"
#include <cuexis/gameplay_packed/compiled_writer.hpp>
namespace cuexis::gameplay_packed::compiled_detail {
using namespace capsule_detail;
namespace {
#include "compiled_physical_global.inc"

#include "compiled_projection.inc"
} // namespace
} // namespace cuexis::gameplay_packed::compiled_detail
namespace cuexis::gameplay_packed::compiled_detail {
namespace {
auto framed(std::array<char, 4> code, Bytes payload, std::uint32_t rows,
            chart::PackedChartLimits limits) -> gp::Section {
    bound(16 + payload.size(), limits.maxPackedSectionBytes, "packed.budget.section_bytes");
    ByteWriter out;
    out.writeU16(1);
    out.writeU8(1);
    out.writeU8(0);
    out.writeU32(rows);
    out.writeU64(payload.size());
    out.writeBytes(payload);
    return {code, std::move(out).takeBytes(), rows};
}

void patchU32(Bytes& bytes, std::size_t offset, std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        bytes[offset + i] = static_cast<std::byte>((value >> (8 * i)) & 255U);
    }
}
template <typename F>
auto output(Mode mode, Model& m, chart::PackedChartLimits limits,
            const std::vector<std::string>* strings, const std::vector<Ref>* references,
            F visitRows) -> Bytes {
    Output sizing;
    sizing.mode = mode;
    sizing.sizing = true;
    sizing.limit = mode == Mode::hash ? limits.maxPackedDecodedBytes : limits.maxPackedSectionBytes;
    sizing.strings = strings;
    sizing.references = references;
    visitRows(sizing, m);
    Output out;
    out.mode = mode;
    out.limit = sizing.limit;
    out.strings = strings;
    out.references = references;
    visitRows(out, m);
    return std::move(out.bufferedWriter()).takeBytes();
}
auto compiledPhysicalTables(Model& m, gp::StaticTables tables, chart::PackedChartLimits limits)
    -> gp::StaticTables {
    const auto rows = [&](auto f) {
        return output(Mode::wire, m, limits, &tables.strings, &tables.references, f);
    };
    tables.sections.push_back(framed({'G', 'P', 'H', '0'},
                                     rows([](auto& a, auto& model) { physicalGlobal(a, model); }),
                                     1, limits));
    tables.sections.push_back(
        framed({'G', 'P', 'R', '0'}, rows([](auto& a, auto& model) {
                   for (std::size_t i = 0; i < model.graph.requirements.size(); ++i) {
                       requirementRow(a, model.graph.requirements[i], model.indices[i], model);
                   }
               }),
               m.counts[0], limits));
    tables.sections.push_back(framed({'G', 'P', 'D', '0'},
                                     rows([](auto& a, auto& model) { definitions(a, model); }),
                                     sum(std::span{m.counts}.subspan(1, 4)), limits));
    tables.sections.push_back(framed({'G', 'R', 'C', '0'},
                                     rows([](auto& a, auto& model) { coordination(a, model); }),
                                     sum(std::span{m.counts}.subspan(5, 5)), limits));
    std::sort(tables.sections.begin(), tables.sections.end(),
              [](const auto& l, const auto& r) { return l.code < r.code; });
    std::uint64_t decoded = 0;
    for (const auto& section : tables.sections) {
        bound(section.bytes.size(), limits.maxPackedSectionBytes, "packed.budget.section_bytes");
        decoded += section.bytes.size();
    }
    bound(static_cast<std::size_t>(decoded), limits.maxPackedDecodedBytes,
          "packed.budget.decoded_bytes");
    const auto directoryBytes = tables.sections.size() * 32;
    const auto total = 96 + directoryBytes + static_cast<std::size_t>(decoded);
    bound(total, limits.maxPackedFileBytes, "packed.budget.file_bytes");
    return tables;
}
void compiledAllRows(Output& a, Model& m) {
    physicalGlobal(a, m);
    for (std::size_t i = 0; i < m.graph.requirements.size(); ++i) {
        requirementRow(a, m.graph.requirements[i], m.indices[i], m);
    }
    definitions(a, m);
    coordination(a, m);
}
auto compiledStaticTables(Model& m, chart::PackedChartLimits limits) -> gp::StaticTables {
    std::set<std::string> strings;
    std::set<Ref> references;
    Output collect;
    collect.mode = Mode::collect;
    collect.collected = &strings;
    collect.collectedRefs = &references;
    compiledAllRows(collect, m);
    std::vector<std::string> s{strings.begin(), strings.end()};
    std::vector<Ref> r{references.begin(), references.end()};
    auto result = checked(gp::encodeStatic(m.chart, m.owners, s, r, limits));
    counts(m, result.references.size());
    return result;
}
#include "gameplay_graph_writer_internal.hpp"
auto emitEnvelope(Model& m, gp::StaticTables& tables, const Digest& digest) -> Bytes {
    size_t decoded = 0;
    for (const auto& section : tables.sections)
        decoded += section.bytes.size();
    const size_t directoryBytes = tables.sections.size() * 32;
    const size_t total = 96 + directoryBytes + decoded;
    ByteWriter out;
    constexpr std::array magic{std::byte{'C'}, std::byte{'X'}, std::byte{'P'}, std::byte{'K'},
                               std::byte{'5'}, std::byte{0},   std::byte{0},   std::byte{0}};
    out.writeBytes(magic);
    out.writeU16(1);
    out.writeU16(96);
    out.writeU32(1);
    out.writeU32(u32(total));
    out.writeU32(96);
    out.writeU32(u32(tables.sections.size()));
    out.writeU32(u32(directoryBytes));
    for (auto b : digest) {
        out.writeU8(b);
    }
    out.writeU32(u32(m.entities.size()));
    out.writeU32(m.counts[0]);
    out.writeU32(0);
    out.writeU32(u32(static_cast<std::size_t>(decoded)));
    out.writeU32(u32(tables.strings.size()));
    out.writeU32(u32(tables.references.size()));
    out.writeU32(5);
    out.writeU32(0);
    auto offset = 96 + directoryBytes;
    for (const auto& s : tables.sections) {
        out.writeBytes(std::as_bytes(std::span{s.code}));
        out.writeU8(0);
        out.writeU8(0);
        out.writeU16(0);
        out.writeU32(u32(offset));
        out.writeU32(u32(s.bytes.size()));
        out.writeU32(u32(s.bytes.size()));
        out.writeU32(s.records);
        out.writeU32(crc32(s.bytes));
        out.writeU32(0);
        offset += s.bytes.size();
    }
    for (const auto& s : tables.sections) {
        out.writeBytes(s.bytes);
    }
    auto bytes = std::move(out).takeBytes();
    patchU32(bytes, 92, crc32(std::span<const std::byte>{bytes}.first(92)));
    return bytes;
}
auto payloadsFor(const CompiledCapsule& c, const CompiledArtifactLimits& limits) {
    const auto view = c.gameplay.records();
    require(view.normalizedScore != nullptr, "JPR1", "missing normalized score");
    return checked(detail::encodeArtifactPayloads(c.presentation, c.resources, c.timing,
                                                  c.gameplay.requirements(), c.beatKeys,
                                                  *view.normalizedScore, limits, {}));
}
void verifyForWrite(const CompiledCapsule& c, std::span<const detail::EncodedSection> sections,
                    const CompiledArtifactLimits& limits, bool graph) {
    checked(detail::validateCompiledProfileTokens(
        c.rows.gph0, graph ? "graph.structure.invalid" : "packed.requirements.invalid"));
    std::vector<chart::CanonicalEntityIdentity> owners;
    for (const auto& owner : c.owners)
        owners.push_back(owner.entity);
    const auto computed =
        checked(compiledArtifactDigest(c.chart, c.rows, owners, sections, limits.packed));
    if (computed != c.compiledDigest)
        throw Failure{core::Error{graph ? "graph.identity.mismatch" : "packed.identity.mismatch",
                                  "compiled digest differs from held content"}
                          .withContext("reason", "compiled_digest_mismatch")
                          .withContext("fieldPath",
                                       graph ? "/semanticIdentity" : "/header/semanticIdentity")};
}
void writeRow(GraphText& out, const judgement::GraphRow& row) {
    bound(row.size(), out.limits().maxRowAtoms, "graph.budget.exceeded");
    out.array([&] {
        for (const auto& atom : row)
            std::visit(
                [&](const auto& v) {
                    using T = std::decay_t<decltype(v)>;
                    if constexpr (std::is_same_v<T, judgement::GraphReference>)
                        out.object([&] {
                            out.key("kind");
                            out.integer(v.kind);
                            out.key("token");
                            out.string(v.token);
                        });
                    else if constexpr (std::is_same_v<T, std::string>)
                        out.string(v);
                    else if constexpr (std::is_same_v<T, bool>)
                        out.boolean(v);
                    else
                        out.integer(v);
                },
                atom);
    });
}
} // namespace
auto binary(const CompiledCapsule& c, CompiledArtifactLimits limits) -> core::Result<Bytes> {
    return boundary<Bytes>([&] {
        Model m;
        for (const auto& owner : c.owners)
            m.owners.push_back(owner.entity);
        projectRows(m, c.chart, c.rows);
        m.candidateRevision = 4;
        m.chart = c.chart;
        auto tables = compiledStaticTables(m, limits.packed);
        auto sections = payloadsFor(c, limits);
        verifyForWrite(c, sections, limits, false);
        for (auto&& s : sections) {
            gp::Section section{};
            std::copy(s.tag.begin(), s.tag.end(), section.code.begin());
            section.records = s.records;
            section.bytes = std::move(s.bytes);
            tables.sections.push_back(std::move(section));
        }
        tables = compiledPhysicalTables(m, std::move(tables), limits.packed);
        return emitEnvelope(m, tables, c.compiledDigest);
    });
}
auto graph(const CompiledCapsule& c, GraphWriterLimits gl, CompiledArtifactLimits limits)
    -> core::Result<std::string> {
    return boundary<std::string>([&] {
        if (!gl.testOnly || !gl.maxBytes || !gl.maxStringBytes || !gl.maxRowAtoms)
            fail("capability.budget_insufficient",
                 "Explicit test-only Graph Writer bounds required");
        auto sections = payloadsFor(c, limits);
        verifyForWrite(c, sections, limits, true);
        GraphText out{gl};
        out.object([&] {
            out.key("format");
            out.string("cuexis.gameplay-graph");
            out.key("graphFormatRevision");
            out.integer(2);
            out.key("capsuleRevision");
            out.integer(5);
            out.key("semanticIdentity");
            out.string(core::detail::sha256Hex(c.compiledDigest));
            out.key("staticChart");
            graphStaticChart(out, c.chart);
            out.key("GPH0");
            writeRow(out, c.rows.gph0);
            auto table = [&](std::string_view name, const auto& rows) {
                out.key(name);
                out.array([&] {
                    for (const auto& row : rows)
                        writeRow(out, row);
                });
            };
            table("GPR0", c.rows.gpr0);
            out.key("GPD0");
            out.object([&] {
                table("patterns", c.rows.gpd0Patterns);
                table("measures", c.rows.gpd0Measures);
                table("judgementDomains", c.rows.gpd0JudgementDomains);
                table("mergedDeclarations", c.rows.gpd0MergedDeclarations);
            });
            out.key("GRC0");
            out.object([&] {
                table("resources", c.rows.grc0Resources);
                table("relations", c.rows.grc0Relations);
                table("solverProfiles", c.rows.grc0SolverProfiles);
                table("factBindings", c.rows.grc0FactBindings);
                table("claims", c.rows.grc0Claims);
            });
            auto payload = [&](std::string_view name, std::string_view tag) {
                const auto i = std::ranges::find(sections, tag, &detail::EncodedSection::tag);
                const auto& bytes = i->bytes;
                if (bytes.size() > std::min(gl.maxBytes, gl.maxStringBytes) / 2)
                    fail("graph.budget.exceeded", "Graph payload exceeds text limit");
                std::string hex;
                hex.reserve(bytes.size() * 2);
                constexpr auto digits = "0123456789abcdef";
                for (auto byte : bytes) {
                    auto v = std::to_integer<unsigned>(byte);
                    hex += digits[v >> 4];
                    hex += digits[v & 15];
                }
                out.key(name);
                out.string(hex);
            };
            payload("scenePayload", "SCN1");
            payload("behaviorPayload", "BHV1");
            payload("animationPayload", "ANI1");
            payload("timingPayload", "TIM1");
            payload("preparedPayload", "JPR1");
            payload("resourcePayload", "RES1");
        });
        return out.take();
    });
}
} // namespace cuexis::gameplay_packed::compiled_detail
namespace cuexis::gameplay_packed {
auto encodeCompiledCapsule(const CompiledCapsule& c, CompiledArtifactLimits limits)
    -> core::Result<std::vector<std::byte>> {
    return compiled_detail::binary(c, limits);
}
auto encodeCompiledGraph(const CompiledCapsule& c, GraphWriterLimits gl,
                         CompiledArtifactLimits limits) -> core::Result<std::string> {
    return compiled_detail::graph(c, gl, limits);
}
} // namespace cuexis::gameplay_packed
