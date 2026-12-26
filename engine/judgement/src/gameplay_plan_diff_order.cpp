#include "gameplay_plan_internal.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace cuexis::judgement::ge_a1::detail {

auto diffFailure(std::string_view path, std::string_view summary) -> core::Error {
    return detail::planError("gea1.plan.diff_failed", detail::kInvalidRelation, path, summary);
}

namespace {

auto appendCanonicalField(std::string& output, std::string_view value) -> void {
    output.append(std::to_string(value.size()));
    output.push_back(':');
    output.append(value);
    output.push_back(';');
}

} // namespace

//  Compute a bounded structural signature for every publication sequence along every CFG path.
//  A block node contains its ordered local publication events and the multiset of successor node
//  signatures. Sharing an interner across both plans compares all paths without enumerating an
//  exponential number of root-to-leaf routes or using the host call stack.
auto publicationOrderSignature(const GeA1PreflightSummary& summary,
                               std::unordered_map<std::string, std::size_t>& interner,
                               std::size_t& nextSignature) -> core::Result<std::size_t> {
    std::unordered_map<std::string, std::size_t> blockIndex;
    for (std::size_t index = 0; index < summary.controlFlow.size(); ++index) {
        const auto& block = summary.controlFlow[index];
        if (block.id.empty() || !blockIndex.emplace(block.id, index).second) {
            return core::unexpected(
                diffFailure("/diff/controlFlow",
                            "the prepared control-flow summary contains a duplicate block"));
        }
    }
    const auto entry = blockIndex.find(summary.entryBlockId);
    if (entry == blockIndex.end()) {
        return core::unexpected(diffFailure(
            "/diff/controlFlow/entry", "the prepared control-flow summary has no entry block"));
    }

    std::vector<std::vector<std::string>> localPublications(summary.controlFlow.size());
    for (const auto& action : summary.semanticTrace) {
        if (action.kind != "state.write" && action.kind != "fact.commit" &&
            action.kind != "feedback.emit")
            continue;
        const auto block = blockIndex.find(action.blockId);
        if (block == blockIndex.end()) {
            return core::unexpected(diffFailure(
                "/diff/semanticTrace/block",
                "a prepared publication action names a block outside the control-flow summary"));
        }
        std::string token;
        appendCanonicalField(token, action.kind);
        appendCanonicalField(token, action.semanticId);
        appendCanonicalField(token, action.instructionId);
        appendCanonicalField(token, action.factId);
        appendCanonicalField(token, std::to_string(action.publicationOrdinal));
        appendCanonicalField(token, action.operationId);
        appendCanonicalField(token, action.ruleId);
        appendCanonicalField(token, std::to_string(action.expansionOrdinal));
        localPublications[block->second].push_back(std::move(token));
    }

    struct SignatureFrame final {
        std::size_t index;
        std::size_t nextBranch;
    };
    std::vector<std::uint8_t> state(summary.controlFlow.size(), 0);
    std::vector<std::size_t> signatures(summary.controlFlow.size(), 0);
    std::vector<SignatureFrame> frames;
    frames.push_back(SignatureFrame{entry->second, 0});
    state[entry->second] = 1;
    while (!frames.empty()) {
        auto& frame = frames.back();
        const auto& block = summary.controlFlow[frame.index];
        if (frame.nextBranch < block.branches.size()) {
            const auto& branch = block.branches[frame.nextBranch++];
            if (branch.terminal)
                continue;
            const auto targetBlock = blockIndex.find(branch.targetBlockId);
            if (targetBlock == blockIndex.end()) {
                return core::unexpected(diffFailure(
                    "/diff/controlFlow/branch",
                    "a prepared branch names a block outside the control-flow summary"));
            }
            if (state[targetBlock->second] == 1) {
                return core::unexpected(
                    diffFailure("/diff/controlFlow/cycle",
                                "the prepared control-flow summary contains a cycle"));
            }
            if (state[targetBlock->second] == 0) {
                state[targetBlock->second] = 1;
                frames.push_back(SignatureFrame{targetBlock->second, 0});
            }
            continue;
        }

        std::string key;
        appendCanonicalField(key, "publications");
        for (const auto& publication : localPublications[frame.index])
            appendCanonicalField(key, publication);
        appendCanonicalField(key, "successors");
        std::vector<std::size_t> successorSignatures;
        successorSignatures.reserve(block.branches.size());
        for (const auto& branch : block.branches) {
            if (branch.terminal)
                continue;
            const auto targetBlock = blockIndex.find(branch.targetBlockId);
            if (targetBlock == blockIndex.end() || state[targetBlock->second] != 2) {
                return core::unexpected(diffFailure(
                    "/diff/controlFlow/branch",
                    "the prepared control-flow summary could not order a successor signature"));
            }
            successorSignatures.push_back(signatures[targetBlock->second]);
        }
        std::sort(successorSignatures.begin(), successorSignatures.end());
        for (const auto signature : successorSignatures)
            appendCanonicalField(key, std::to_string(signature));

        const auto inserted = interner.emplace(std::move(key), nextSignature);
        if (inserted.second)
            ++nextSignature;
        signatures[frame.index] = inserted.first->second;
        state[frame.index] = 2;
        frames.pop_back();
    }
    if (state[entry->second] != 2) {
        return core::unexpected(diffFailure(
            "/diff/controlFlow", "the prepared control-flow summary did not resolve its entry"));
    }
    return signatures[entry->second];
}

auto directCxtPublicationOrderAligned(const GeA1PreflightSummary& summary) -> bool {
    struct BlockOrder final {
        std::size_t directCount{0};
        std::size_t cxtCount{0};
        unsigned char firstKind{0};
        unsigned char previousKind{0};
        bool changedKind{false};
        bool interleaved{false};
    };

    std::unordered_map<std::string, BlockOrder> blocks;
    unsigned char globalFirstKind{0};
    for (const auto& action : summary.semanticTrace) {
        if (action.kind != "state.write" && action.kind != "fact.commit" &&
            action.kind != "feedback.emit")
            continue;
        unsigned char kind{0};
        if (action.entityIdentity.starts_with("direct:")) {
            kind = 1;
        } else if (action.entityIdentity.starts_with("cxt:")) {
            kind = 2;
        } else {
            continue;
        }
        if (globalFirstKind == 0)
            globalFirstKind = kind;
        auto& block = blocks[action.blockId];
        if (block.firstKind == 0)
            block.firstKind = kind;
        if (block.previousKind != 0 && block.previousKind != kind) {
            if (block.changedKind)
                block.interleaved = true;
            block.changedKind = true;
        }
        block.previousKind = kind;
        if (kind == 1)
            ++block.directCount;
        else
            ++block.cxtCount;
    }

    for (const auto& [blockId, block] : blocks) {
        (void)blockId;
        if (block.firstKind != globalFirstKind || block.interleaved || block.directCount == 0 ||
            block.cxtCount == 0 || block.directCount != block.cxtCount)
            return false;
    }
    return true;
}

} // namespace cuexis::judgement::ge_a1::detail
