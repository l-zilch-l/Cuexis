#pragma once

// Build-only source reopen credential. This header is not installed and carries no SDK stability
// promise. The file Project and file CXC factories record the carrier and the first actually
// resolved entry at resolution time; the in-repo Player reads that credential through this entry to
// lock every later Reload to the same carrier and entry. Chart text, typed project and CXC memory
// sources have no reopenable carrier and report None.
#include <cuexis/core/result.hpp>
#include <cuexis/playback/playback_export.hpp>
#include <cuexis/playback/playback_source.hpp>

#include <cstdint>
#include <string>

namespace cuexis::playback {
namespace detail {

// Carrier of a file-backed source. None marks a source without a reopenable file carrier.
enum class SourceCarrierKind : std::uint8_t {
    None = 0,
    Project = 1,
    Cxc = 2,
};

struct SourceCredential final {
    SourceCarrierKind carrier{SourceCarrierKind::None};
    // Original carrier locator as resolved by the file factory; empty when the carrier is None.
    std::string locator;
    // First actual entry Chart path resolved by the factory; empty when the carrier is None.
    std::string entryPath;
};

struct SourceCredentialAccess final {
    // Recorded credential of the source. Reading a default-constructed source fails with the stable
    // playback.source.credential_missing code; sources without a reopenable carrier return carrier
    // None with empty fields.
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto credential(const PlaybackSource& source)
        -> core::Result<SourceCredential>;
    // Re-opens the same carrier and the same entry path from current bytes. Project and CXC content
    // validation and diagnostics stay with the ordinary factories; this entry only selects the
    // recorded entry instead of resolving the bootstrap again. A missing or now-invalid entry
    // returns the ordinary validation error, so callers keep the previous prepared content.
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto reopen(const SourceCredential& credential)
        -> core::Result<PlaybackSource>;
};

} // namespace detail
} // namespace cuexis::playback
