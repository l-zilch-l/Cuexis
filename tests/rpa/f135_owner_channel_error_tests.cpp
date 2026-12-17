// F135: OwnerChannel::poll copies optional<Result<Reply>> out of the preallocated slot while the
// slot is retained. An interned Error must survive that copy with zero allocations and without
// throwing while every allocation fails.

#include "../../app/execution_host/owner_channel.hpp"
#include "../support/f135_allocation_probe.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <new>
#include <optional>
#include <string_view>
#include <utility>

namespace {

using cuexis::core::Error;
using cuexis::core::ErrorStage;
using cuexis::core::Result;
using cuexis::playback::detail::OwnerChannel;

auto internedFailure() -> Error {
    return Error::interned(cuexis::core::intern("host.rpa.allocation_failed"),
                           cuexis::core::intern("Reserved owner channel failure"),
                           ErrorStage::query);
}

} // namespace

TEST_CASE("F135 OwnerChannel poll copies interned errors with zero allocations",
          "[rpa][f135][channel]") {
    // OwnerChannel::poll is header-only, but Error copies cross into the shared core DLL. The
    // executable-local replacement cannot observe that boundary, so unsupported topologies skip
    // rather than treating a local zero as cross-module evidence.
    if (!f135_probe::hasReliableAllocationObserver()) {
        SKIP("shared Release/non-MSVC allocation probe cannot inject or observe DLL allocations");
    }

    std::uint64_t controlAttempts = 0;
    std::uint64_t controlSuccesses = 0;
    {
        const f135_probe::CountScope scope;
        void* value = ::operator new(8);
        ::operator delete(value);
        controlAttempts = f135_probe::attemptCount();
        controlSuccesses = f135_probe::successCount();
    }
    REQUIRE(controlAttempts == 1);
    REQUIRE(controlSuccesses == 1);

    bool controlThrew = false;
    std::uint64_t failedControlAttempts = 0;
    std::uint64_t failedControlSuccesses = 1;
    {
        const f135_probe::FailScope scope;
        try {
            void* value = ::operator new(8);
            ::operator delete(value);
        } catch (const std::bad_alloc&) {
            controlThrew = true;
        }
        failedControlAttempts = f135_probe::attemptCount();
        failedControlSuccesses = f135_probe::successCount();
    }
    REQUIRE(controlThrew);
    REQUIRE(failedControlAttempts == 1);
    REQUIRE(failedControlSuccesses == 0);

    // The owning copy executes in core DLL; these controls prove the process hook also observes
    // that module before the zero-allocation OwnerChannel path runs.
    std::uint64_t dllCopyAttempts = 0;
    bool dllCopyMatches = false;
    {
        const Error source{"core.asset.load_failed", "The owning message survives a copy"};
        const f135_probe::CountScope scope;
        const Error copy = source;
        dllCopyMatches = copy.code() == "core.asset.load_failed";
        dllCopyAttempts = f135_probe::attemptCount();
    }
    REQUIRE(dllCopyMatches);
    REQUIRE(dllCopyAttempts > 0);

    bool dllCopyThrew = false;
    std::uint64_t failedDllCopyAttempts = 0;
    std::uint64_t failedDllCopySuccesses = 1;
    {
        const Error source{"core.asset.load_failed", "The owning message survives a copy"};
        const f135_probe::FailScope scope;
        try {
            const Error copy = source;
            static_cast<void>(copy);
        } catch (const std::bad_alloc&) {
            dllCopyThrew = true;
        }
        failedDllCopyAttempts = f135_probe::attemptCount();
        failedDllCopySuccesses = f135_probe::successCount();
    }
    REQUIRE(dllCopyThrew);
    REQUIRE(failedDllCopyAttempts > 0);
    REQUIRE(failedDllCopySuccesses == 0);

    OwnerChannel<int, Result<int>> channel{2, 0};
    const auto posted = channel.post(1, false);
    REQUIRE(posted);
    const auto command = channel.take();
    REQUIRE(command);
    channel.complete(*posted, cuexis::core::unexpected(internedFailure()));

    std::uint64_t totalAttempts = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        bool threw = false;
        bool outerHasValue = false;
        bool innerHasValue = true;
        bool interned = false;
        std::string_view code;
        ErrorStage stage = ErrorStage::none;
        std::uint64_t attempts = 0;
        {
            const f135_probe::FailScope scope;
            try {
                auto polled = channel.poll(*posted);
                outerHasValue = polled.has_value();
                if (outerHasValue && *polled) {
                    innerHasValue = (**polled).has_value();
                    if (!innerHasValue) {
                        code = (**polled).error().code();
                        stage = (**polled).error().stage();
                        interned = (**polled).error().isInterned();
                    }
                }
            } catch (...) {
                threw = true;
            }
            attempts = f135_probe::attemptCount();
        }

        CHECK_FALSE(threw);
        CHECK(attempts == 0);
        CHECK(outerHasValue);
        CHECK_FALSE(innerHasValue);
        CHECK(interned);
        CHECK(code == "host.rpa.allocation_failed");
        CHECK(stage == ErrorStage::query);
        CHECK(channel.fault() == OwnerChannel<int, Result<int>>::Fault::none);
        totalAttempts += attempts;
    }
    CHECK(totalAttempts == 0);

    // The terminal reply stays retained until acknowledgement; polling is repeatable.
    REQUIRE(channel.ack(*posted));
    auto afterAck = channel.poll(*posted);
    REQUIRE_FALSE(afterAck.has_value());
    CHECK(afterAck.error().code() == "host.rpa.context_stale");
}
