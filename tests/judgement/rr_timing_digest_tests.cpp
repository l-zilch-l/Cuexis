#include "../gameplay_packed/capsule_fixture.hpp"
#include <array>
#include <cuexis_internal/sha256.hpp>

TEST_CASE("TT-04 adjacent zero-connected legacy Stops preserve revision-2 digest",
          "[judgement][timebase][capsule]") {
    using namespace cuexis::gameplay_packed::testing;
    CapsuleFixture fixture;
    auto& profile = fixture.base.timebase;
    profile.initialTempo = makeDuration(1, 1);
    profile.stopSections = {{makeBeat(-1, 1), makeBeat(0, 1), makeDuration(4, 1)},
                            {makeBeat(0, 1), makeBeat(1, 1), makeDuration(4, 1)}};
    const auto prepared = fixture.prepare();
    const auto bytes = fixture.encode(prepared);
    const auto decoded = cuexis::gameplay_packed::decode(bytes, fixture.context());
    REQUIRE(decoded);
    REQUIRE(decoded->candidateRevision == 2);
    REQUIRE(decoded->verifiedSemanticDigest);
    CHECK(cuexis::core::detail::sha256Hex(*decoded->verifiedSemanticDigest) ==
          "7d724ea98e7a940a293880e678626426039b829c70da221ac1a0c8ecb8e54e6c");
}
