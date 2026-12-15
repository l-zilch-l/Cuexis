#include <cuexis/playback/source_credential_access.hpp>

#include "playback_source_state.hpp"

#include <cuexis/core/error.hpp>

#include <filesystem>
#include <utility>

namespace cuexis::playback::detail {

auto SourceCredentialAccess::credential(const PlaybackSource& source)
    -> core::Result<SourceCredential> {
    if (!source.state_) {
        return core::unexpected(core::Error{"playback.source.credential_missing",
                                            "The PlaybackSource has no resolved source state"});
    }
    SourceCredential credential;
    credential.carrier = source.state_->credentialCarrier;
    credential.locator = source.state_->credentialLocator;
    credential.entryPath = source.state_->credentialEntryPath;
    return credential;
}

auto SourceCredentialAccess::reopen(const SourceCredential& credential)
    -> core::Result<PlaybackSource> {
    switch (credential.carrier) {
    case SourceCarrierKind::Project:
        if (credential.locator.empty() || credential.entryPath.empty()) {
            return core::unexpected(core::Error{"playback.source.credential_invalid",
                                                "The project reopen credential is incomplete"});
        }
        return PlaybackSource::createFilesystemProjectSource(
            std::filesystem::path{credential.locator}, &credential.entryPath);
    case SourceCarrierKind::Cxc:
        if (credential.locator.empty() || credential.entryPath.empty()) {
            return core::unexpected(core::Error{"playback.source.credential_invalid",
                                                "The CXC reopen credential is incomplete"});
        }
        return PlaybackSource::createCxcFileSource(std::filesystem::path{credential.locator},
                                                   &credential.entryPath);
    case SourceCarrierKind::None:
        break;
    }
    return core::unexpected(core::Error{"playback.source.credential_missing",
                                        "The source has no reopenable file carrier"});
}

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
void SourceCredentialAccess::selectModeOnNextLoad(PlaybackSource& source) noexcept {
    if (source.state_)
        source.state_->selectModeOnNextLoad = true;
}
#endif

} // namespace cuexis::playback::detail
