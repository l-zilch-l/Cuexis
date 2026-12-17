#pragma once

#include <cuexis/judgement/gameplay_prepare.hpp>

#include <optional>
#include <string>
#include <vector>

namespace cuexis::judgement::detail {

// Shared storage layout for the compile-side producer and runtime-only legacy queries. Neither
// the owning public handle nor its stored fields change when author entry points change archive.
class PreparedGameplayStorage final {
  public:
    PreparedGameplayStorage(const TimebaseProfile& profile, const LatePolicyParameters& policy)
        : profileId(profile.profileId), unitToken(profile.unitToken), timebase(profile),
          latePolicy(policy) {
        timebase.profileId = profileId;
        timebase.unitToken = unitToken;
    }
    std::string profileId;
    std::string unitToken;
    TimebaseProfile timebase;
    LatePolicyParameters latePolicy;
    std::optional<AssembledGameplay> assembled;
    std::vector<PreparedRequirement> requirements;
    std::vector<PreparedResource> resources;
    std::vector<PreparedTimerKey> timers;
    PreparedIdentityDeclarations identities;
};

} // namespace cuexis::judgement::detail
