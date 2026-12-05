// Direct self-containment probe: this translation unit includes no other project header.
#include <cuexis/judgement/phase_types.hpp>

static_assert(sizeof(cuexis::judgement::StableDeclarationId) > 0);
static_assert(sizeof(cuexis::judgement::PhaseDeclaration) > 0);
