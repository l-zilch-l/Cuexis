#pragma once

//  Runtime-only recovery inputs for a v3 JudgementSession.
//
//  The legacy RecoveryInputs carrier deliberately keeps the old SessionConfiguration and prepared
//  gameplay handles. A runtime consumer must not be forced to construct either of those merely to
//  recover an in-memory v3 snapshot. This narrow value carries the already-owned runtime prepared
//  handle, the matching runtime configuration and the same-run binding instead. The snapshot keeps
//  its own immutable kernel copy; this input is an identity/continuity check, not a second owner.

#include <cuexis/judgement/advance_kernel.hpp>

#include <optional>

namespace cuexis::judgement {

struct RuntimeRecoveryInputs final {
    runtime::PreparedGameplay prepared;
    runtime::SessionConfiguration configuration;
    //  A v3 recovery must carry the original key. It remains optional so the rejection can use the
    //  same stable `run_missing` diagnostic as the legacy carrier.
    std::optional<RunKey> run{};
    //  Optional caller-known sealed frontier. When present it must equal the snapshot's frontier;
    //  the snapshot remains authoritative when it is omitted.
    std::optional<Tick> frontier{};
};

} // namespace cuexis::judgement
