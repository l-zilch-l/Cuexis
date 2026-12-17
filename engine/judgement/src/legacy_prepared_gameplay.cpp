#include "identity_factory.hpp"
#include "legacy_prepared_gameplay_internal.hpp"

#include <algorithm>

namespace cuexis::judgement {

auto PreparedGameplay::assembled() const noexcept -> const AssembledGameplay& {
    return *storage_->assembled;
}

auto PreparedGameplay::requirements() const noexcept -> std::span<const PreparedRequirement> {
    return storage_->requirements;
}

auto PreparedGameplay::resources() const noexcept -> std::span<const PreparedResource> {
    return storage_->resources;
}

auto PreparedGameplay::timers() const noexcept -> std::span<const PreparedTimerKey> {
    return storage_->timers;
}

auto PreparedGameplay::identityDeclarations() const noexcept
    -> const PreparedIdentityDeclarations& {
    return storage_->identities;
}

auto PreparedGameplay::admitsSuccess(std::size_t index, Tick tick) const noexcept -> bool {
    if (index >= storage_->requirements.size() || tick >= storage_->requirements[index].deadline) {
        return false;
    }
    const auto& windows = storage_->assembled->graph.requirements[index].timing->successWindows;
    return std::any_of(windows.begin(), windows.end(), [tick](const auto& window) {
        return tick >= window.start && tick < window.end;
    });
}

auto detail::IdentityFactory::fromBytes(std::vector<std::byte> bytes) -> PreparedIdentity {
    return PreparedIdentity{CanonicalIdentityBytes{std::move(bytes)}};
}

} // namespace cuexis::judgement
