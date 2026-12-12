#pragma once

//  Build-only canonical execution identity of one scene entity.
//
//  The explicit-object case returns the authored object ID. A generated entity returns the
//  `v5g1:` projection: SHA-256 over
//  `cuexis.entity.execution-id.v5.candidate.1` + NUL + canonical Packed identity bytes.
//  Runtime metadata, CXC compiled-entry metadata and source binding target lowering must all use
//  this one helper so their target strings cannot drift apart.
//
//  Canonical identity bytes can only fail for a malformed variant that earlier chart validation
//  already rejects; this helper has no diagnostics channel and returns an empty string in that
//  case. Compile-path callers treat an empty id as "no match" and report their own user-facing
//  error (for example a binding target that resolves to no entity). Error propagation
//  (core::Result) is deferred: it would touch candidate lowering, Source lowering and
//  compiled-directory metadata at once, so it is an API-shape decision, not a bug fix here.

#include <cuexis/chart/canonical_semantic_chart.hpp>

#include <string>

namespace cuexis::chart {

[[nodiscard]] auto candidateExecutionId(const CanonicalEntityIdentity& identity) -> std::string;

} // namespace cuexis::chart
