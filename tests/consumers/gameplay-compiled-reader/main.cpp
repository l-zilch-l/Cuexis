#include <algorithm>
#include <cuexis/gameplay_packed/compiled_capsule.hpp>
#include <cuexis/judgement/normalized_score.hpp>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace gp = cuexis::gameplay_packed;
namespace read = cuexis::gameplay_packed_read;

namespace {

//  PA-06: the host token may change only the prepared identity. The pure Reader compares the
//  complete score product, not just its basis, so a token-dependent score change cannot pass.
bool sameScore(const cuexis::judgement::PreparedNormalizedScore& left,
               const cuexis::judgement::PreparedNormalizedScore& right) {
    if (left.mode.id != right.mode.id || left.mode.total != right.mode.total ||
        left.mode.mj != right.mode.mj || left.mode.mc != right.mode.mc ||
        left.mode.onExhausted != right.mode.onExhausted ||
        left.mode.comboRewards.size() != right.mode.comboRewards.size() ||
        left.mode.rules.size() != right.mode.rules.size() ||
        left.gradeTables.size() != right.gradeTables.size() ||
        left.units.size() != right.units.size() || left.basis.jMax != right.basis.jMax ||
        left.basis.cMax != right.basis.cMax)
        return false;
    for (std::size_t i = 0; i < left.mode.comboRewards.size(); ++i) {
        const auto& a = left.mode.comboRewards[i];
        const auto& b = right.mode.comboRewards[i];
        if (a.from != b.from || a.rewardAtFrom != b.rewardAtFrom || a.slope != b.slope)
            return false;
    }
    for (std::size_t i = 0; i < left.mode.rules.size(); ++i) {
        const auto& a = left.mode.rules[i];
        const auto& b = right.mode.rules[i];
        if (a.phase != b.phase || a.outcome != b.outcome || a.grade != b.grade ||
            a.qualifies != b.qualifies || a.judgePoints != b.judgePoints || a.combo != b.combo)
            return false;
    }
    for (std::size_t i = 0; i < left.gradeTables.size(); ++i) {
        const auto& a = left.gradeTables[i];
        const auto& b = right.gradeTables[i];
        if (a.id != b.id || a.exactStart != b.exactStart || a.exactEnd != b.exactEnd ||
            a.intervals.size() != b.intervals.size())
            return false;
        for (std::size_t j = 0; j < a.intervals.size(); ++j) {
            const auto& x = a.intervals[j];
            const auto& y = b.intervals[j];
            if (x.start != y.start || x.end != y.end || x.grade != y.grade)
                return false;
        }
    }
    for (std::size_t i = 0; i < left.units.size(); ++i) {
        if (left.units[i].phaseIndices != right.units[i].phaseIndices)
            return false;
    }
    return true;
}
gp::CompiledCapsule load(const char* path, bool binary, const gp::CompiledDecodeContext& context) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        throw std::runtime_error(path);
    const std::string bytes{std::istreambuf_iterator<char>(input), {}};
    gp::CompiledArtifactLimits limits{};
    limits.resources = {1 << 20, 16 << 20, 16, 1000, 1000, 256, 1024};
    limits.maxPropertyWritesPerFrame = 10000;
    gp::GraphReaderLimits graph{1 << 22, 128, 1 << 20, 1 << 20, 1 << 18, 1 << 17, 1 << 20, true};
    auto value = binary
                     ? read::decodeCompiledCapsule(std::as_bytes(std::span{bytes}), context, limits)
                     : read::decodeCompiledGraph(bytes, context, graph, limits);
    if (!value)
        throw std::runtime_error(std::string(value.error().code()) + " " +
                                 std::string(value.error().message()));
    return std::move(*value);
}
} // namespace
int main(int argc, char** argv) try {
    if (argc != 3)
        return 2;
    gp::CompiledDecodeContext ctx{};
    ctx.identities.session.normalizationProfileToken = "gameplay.normalization.beat-us.v1";
    const auto capsule = load(argv[1], true, ctx);
    ctx.expectedCompiledDigest = capsule.compiledDigest;
    const auto graph = load(argv[2], false, ctx);
    ctx.identities.session.loadoutToken = "different-host-loadout";
    const auto changed = load(argv[2], false, ctx);
    const auto changedCapsule = load(argv[1], true, ctx);
    const auto reference = capsule.gameplay.records();
    for (const auto* artifact : {&capsule, &graph, &changed, &changedCapsule}) {
        const auto view = artifact->gameplay.records();
        if (artifact->chart.entities.size() != 3 || artifact->owners.size() != 1 ||
            !view.normalizedScore || artifact->gameplay.requirements().size() != 1 ||
            artifact->resources.assets.empty() ||
            artifact->compiledDigest != capsule.compiledDigest ||
            !artifact->sourceCapabilityRequirements.empty() ||
            view.contentIdentity != reference.contentIdentity ||
            !std::ranges::equal(view.chartProjection, reference.chartProjection) ||
            view.normalizedScore->basis.jMax != reference.normalizedScore->basis.jMax ||
            view.normalizedScore->basis.cMax != reference.normalizedScore->basis.cMax)
            return 3;
        if (!sameScore(*view.normalizedScore, *reference.normalizedScore))
            return 5;
    }
    if (graph.gameplay.identity() != capsule.gameplay.identity() ||
        changed.gameplay.identity() == graph.gameplay.identity() ||
        changedCapsule.gameplay.identity() != changed.gameplay.identity())
        return 4;
    std::cout << "Both Readers own their data after releasing input; host token changes only "
                 "prepared identity, preserving content/projection and score bases.\n";
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
