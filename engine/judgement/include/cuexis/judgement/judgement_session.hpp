#pragma once

// Compatibility umbrella for historical JudgementSession callers. The runtime-only declaration
// boundary is judgement_session_runtime.hpp; including this header additionally exposes the legacy
// recovery/kernel/author types used by the historical overload definitions.
#include <cuexis/judgement/judgement_session_runtime.hpp>
#include <cuexis/judgement/recovery.hpp>
