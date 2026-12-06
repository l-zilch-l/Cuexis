#include "compiled_wire_read_internal.hpp"
#include <cstring>
namespace cuexis::chart::packed::decoder_detail {
auto readStatic5(std::span<const std::byte>, PackedChartLimits)
    -> core::Result<gameplay_detail::DecodedStatic>;
}
namespace cuexis::gameplay_packed::compiled_detail {
using namespace capsule_detail;
namespace {
#include "compiled_global.inc"

#include "compiled_physical_global.inc"
struct Payload final {
    std::span<const std::byte> bytes;
    std::uint32_t rows;
};
auto payloads(std::span<const std::byte> bytes) -> std::map<std::string, Payload> {
    ByteReader header{bytes.subspan(24, 4)};
    const auto n = checked(header.readU32());
    std::map<std::string, Payload> result;
    for (std::uint32_t i = 0; i < n; ++i) {
        ByteReader row{bytes.subspan(96 + static_cast<std::size_t>(i) * 32, 32)};
        const auto code = checked(row.readBytes(4));
        checked(row.readBytes(4));
        const auto offset = checked(row.readU32()), encoded = checked(row.readU32());
        checked(row.readU32());
        const auto records = checked(row.readU32());
        result.emplace(std::string{reinterpret_cast<const char*>(code.data()), 4},
                       Payload{bytes.subspan(offset, encoded), records});
    }
    return result;
}
template <typename F>
void decodeSection(const Payload& p, std::string path, Model& m, const gp::DecodedStatic& base,
                   F decodeRows) {
    ByteReader framing{p.bytes};
    require(checked(framing.readU16()) == 1 && checked(framing.readU8()) == 1 &&
                checked(framing.readU8()) == 0,
            path, "unknown Gameplay table framing");
    require(checked(framing.readU32()) == p.rows, path, "table count disagrees with directory");
    require(checked(framing.readU64()) == framing.remaining(), path, "payload length mismatch");
    Input in{ByteReader{p.bytes.subspan(16)}, base.strings, base.references, std::move(path)};
    decodeRows(in, m, p.rows);
    require(in.reader.empty(), in.path, "trailing Gameplay bytes");
}

struct AtomSink {
    static constexpr bool reading = false;
    Mode mode{Mode::wire};
    judgement::GraphRow row;
    void tag(uint8_t v) {
        row.emplace_back(uint64_t{v});
    }
    void value(uint32_t v) {
        row.emplace_back(uint64_t{v});
    }
    void value(uint64_t v) {
        row.emplace_back(v);
    }
    void value(int64_t v) {
        row.emplace_back(v);
    }
    void value(bool v) {
        row.emplace_back(v);
    }
    void text(std::string_view v) {
        row.emplace_back(std::string{v});
    }
    void value(const std::string& v) {
        text(v);
    }
    void ref(uint8_t k, std::string_view v) {
        row.emplace_back(judgement::GraphReference{k, std::string(v)});
    }
    void count(size_t n) {
        value(u32(n));
    }
    template <class... T> void fields(T&... v) {
        (value(v), ...);
    }
    template <class T> void value(std::vector<T>& v) {
        count(v.size());
        for (auto& e : v)
            value(e);
    }
    template <class T> void value(std::optional<T>& v) {
        value(v.has_value());
        if (v)
            value(*v);
    }
    template <class T> void value(T& v) {
        if constexpr (std::same_as<T, std::string>)
            text(v);
        else
            visit(*this, v);
    }
    void raw(std::span<const std::byte>) {
        fail("packed.requirements.invalid", "unexpected semantic preimage");
    }
};
auto toRows(Model& m) -> judgement::CanonicalGameplayRows {
    judgement::CanonicalGameplayRows result;
    m.candidateRevision = 3;
    AtomSink global;
    compiledGlobal(global, m);
    result.gph0 = std::move(global.row);
    for (size_t i = 0; i < m.indices.size(); ++i) {
        AtomSink sink;
        requirementRow(sink, m.graph.requirements[i], m.indices[i], m);
        result.gpr0.push_back(std::move(sink.row));
    }
    auto table = [](auto& dst, auto& src, auto write) {
        for (auto& item : src) {
            AtomSink sink;
            write(sink, item);
            dst.push_back(std::move(sink.row));
        }
    };
    table(result.gpd0Patterns, m.patterns, [](auto& a, auto& r) { patternRow(a, r); });
    table(result.gpd0Measures, m.measures, [](auto& a, auto& r) { measureRow(a, r); });
    table(result.gpd0JudgementDomains, m.graph.judgementDomains,
          [](auto& a, auto& r) { domainRow(a, r); });
    table(result.gpd0MergedDeclarations, m.graph.mergedNamespace.declarations,
          [](auto& a, auto& r) { mergedRow(a, r); });
    table(result.grc0Resources, m.graph.resources, [](auto& a, auto& r) { resourceRow(a, r); });
    table(result.grc0Relations, m.graph.relations, [&](auto& a, auto& r) { relationRow(a, r, m); });
    table(result.grc0SolverProfiles, m.graph.solverProfiles,
          [](auto& a, auto& r) { solverRow(a, r); });
    table(result.grc0FactBindings, m.graph.factBindings,
          [](auto& a, auto& r) { bindingRow(a, r); });
    table(result.grc0Claims, m.claims, [&](auto& a, auto& r) { claimRow(a, r, m); });
    return result;
}
CompiledCapsule readBinary(std::span<const std::byte> bytes, const CompiledDecodeContext& ctx,
                           CompiledArtifactLimits limits) {
    auto base = checked(chart::packed::decoder_detail::readStatic5(bytes, limits.packed));
    auto sections = payloads(bytes);
    Model m;
    m.candidateRevision = 4;
    for (auto& e : base.chart.entities)
        m.entities.push_back(e.identity);
    auto section = [&](const char* tag, auto f) {
        decodeSection(sections.at(tag), tag, m, base, f);
    };
    section("GPH0", [](auto& in, auto& model, auto) { physicalGlobal(in, model); });
    section("GPD0", [](auto& in, auto& model, auto) { definitions(in, model); });
    section("GPR0", [](auto& in, auto& model, auto n) {
        require(n <= in.reader.remaining(), "GPR0", "row count exceeds bytes");
        for (unsigned i = 0; i < n; ++i)
            requirementRow(in, model.graph.requirements.emplace_back(),
                           model.indices.emplace_back(), model);
    });
    section("GRC0", [](auto& in, auto& model, auto) { coordination(in, model); });
    const auto declared = m.counts;
    counts(m, base.references.size());
    require(m.counts == declared &&
                sections.at("GPD0").rows == sum(std::span{m.counts}.subspan(1, 4)) &&
                sections.at("GRC0").rows == sum(std::span{m.counts}.subspan(5, 5)),
            "GPH0", "table counts mismatch");
    std::vector<bool> owners(base.chart.entities.size());
    for (const auto& ix : m.indices) {
        require(ix.entity < owners.size(), "GPR0", "invalid owner");
        owners[ix.entity] = true;
    }
    for (size_t i = 0; i < owners.size(); ++i)
        require(owners[i] == bool(base.entityMasks.at(i) & 4), "ENT0", "invalid presence mask");
    detail::GraphWireRows wire;
    wire.chart = std::move(base.chart);
    wire.rows = toRows(m);
    for (const auto& [key, tag] : {std::pair{"scenePayload", "SCN1"},
                                   {"behaviorPayload", "BHV1"},
                                   {"animationPayload", "ANI1"},
                                   {"timingPayload", "TIM1"},
                                   {"resourcePayload", "RES1"},
                                   {"preparedPayload", "JPR1"}}) {
        auto data = sections.at(tag).bytes;
        wire.payloads[key].assign(data.begin(), data.end());
    }
    std::memcpy(wire.carrier.data(), bytes.data() + 32, wire.carrier.size());
    auto result = finishWire(m, wire, ctx, limits);
    require(sections.at("SCN1").rows == result.presentation.scene.entities.size() &&
                sections.at("BHV1").rows == result.presentation.behavior.definitions.size() &&
                sections.at("ANI1").rows == result.presentation.animation.clips.size() &&
                sections.at("TIM1").rows == 1 &&
                sections.at("RES1").rows == result.resources.assets.size() &&
                sections.at("JPR1").rows == result.rows.gpr0.size(),
            "directory.records", "payload record count mismatch");
    return result;
}
} // namespace
} // namespace cuexis::gameplay_packed::compiled_detail
namespace cuexis::gameplay_packed_read {
auto decodeCompiledCapsule(std::span<const std::byte> bytes,
                           const gameplay_packed::CompiledDecodeContext& ctx,
                           gameplay_packed::CompiledArtifactLimits limits)
    -> core::Result<gameplay_packed::CompiledCapsule> {
    return gameplay_packed::capsule_detail::boundary<gameplay_packed::CompiledCapsule>(
        [&] { return gameplay_packed::compiled_detail::readBinary(bytes, ctx, limits); });
}
} // namespace cuexis::gameplay_packed_read
