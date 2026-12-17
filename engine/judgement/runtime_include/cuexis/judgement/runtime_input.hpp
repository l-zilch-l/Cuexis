#pragma once

// Runtime-side canonical input values. These declarations are shared by the legacy kernel and the
// v3 runtime session, but they depend only on tick values and the standard library. Keeping them
// here prevents a runtime-only JudgementSession consumer from inheriting the legacy ruleset,
// gameplay-prepare, assembler, graph or author-timebase include chain.

#include <cuexis/judgement/timebase_tick.hpp>

#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <tuple>

namespace cuexis::judgement {

// The input-side verb. The two judgement implementations adapt explicitly between this declaration
// and the mirrored runtime::InputAction; no type-punning is permitted.
enum class InputAction : std::uint8_t {
    press,
    release,
    update,
};

// The monotonic in-session ingress ordinal supplied by the host adapter before an event enters the
// session. It is not part of the canonical observation identity.
class IngressSequence final {
  public:
    constexpr IngressSequence() noexcept = default;
    explicit constexpr IngressSequence(std::uint64_t value) noexcept : value_(value) {}

    [[nodiscard]] constexpr auto value() const noexcept -> std::uint64_t {
        return value_;
    }

    friend constexpr auto operator==(IngressSequence, IngressSequence) noexcept -> bool = default;
    friend constexpr auto operator<=>(IngressSequence, IngressSequence) noexcept
        -> std::strong_ordering = default;

  private:
    std::uint64_t value_{0};
};

struct CanonicalObservationKey final {
    ObservationTick observationTick;
    std::string domainToken, sourceClass, channelToken;
    InputAction action;
    std::optional<std::int64_t> amount;
    // Present only in the RPA profile. Position belongs to the original tick/source, not delivery.
    std::optional<std::uint64_t> sourceLocalPosition{};
    friend auto operator==(const CanonicalObservationKey&, const CanonicalObservationKey&)
        -> bool = default;
    friend auto operator<=>(const CanonicalObservationKey& a, const CanonicalObservationKey& b) {
        return std::tie(a.observationTick, a.domainToken, a.sourceClass, a.channelToken,
                        a.sourceLocalPosition, a.action, a.amount) <=>
               std::tie(b.observationTick, b.domainToken, b.sourceClass, b.channelToken,
                        b.sourceLocalPosition, b.action, b.amount);
    }
};

struct CanonicalInput final {
    CanonicalObservationKey key;
    IngressSequence sequence;
    friend auto operator==(const CanonicalInput&, const CanonicalInput&) -> bool = default;
};

struct InputReceiptPending final {
    CanonicalObservationKey observationKey;
    Tick dispatchTick;
    bool wasForwarded;
    std::optional<Tick> admissionFrontier, admissionHorizon;
    friend auto operator==(const InputReceiptPending&, const InputReceiptPending&)
        -> bool = default;
};

} // namespace cuexis::judgement
