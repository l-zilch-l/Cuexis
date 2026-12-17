#pragma once

// Build-only source reopen credential. This header is not installed and carries no SDK stability
// promise. The file Project and file CXC factories record the carrier and the first actually
// resolved entry at resolution time; the in-repo Player reads that credential through this entry to
// lock every later Reload to the same carrier and entry. Chart text, typed project and CXC memory
// sources have no reopenable carrier and report None.
#include <cuexis/core/result.hpp>
#include <cuexis/playback/playback_export.hpp>
#include <cuexis/playback/playback_source.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/gameplay_candidate.hpp>
#endif

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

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

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
// Build-only result of one candidate CXC resolution. The source is absent only when the selected
// entry is a pure source-json successor; the Player projects that selection into its stable
// encoding rejection without reopening the carrier. A gameplay-packed fallback is represented by
// a source and never by a second carrier read.
struct CandidateCxcFileResolution final {
    std::optional<PlaybackSource> source;
    std::string entryPath;
    bool sourceJsonEntry{};
    bool compiledGameplayEntry{};
};
#endif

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
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    // On the next load preparation, select CuexisAudio or ChartClock from the validated
    // Chart runtime. The request applies only to this source and is consumed by that preparation.
    static CUEXIS_PLAYBACK_API void selectModeOnNextLoad(PlaybackSource& source) noexcept;

    // Candidate-only file resolution. A null configuration resolves the ordinary candidate CXC
    // entry; a configuration selects the exact v2 gameplay entry. Both branches consume the same
    // loaded package snapshot. For the gameplay branch, a source-json selection is returned as a
    // successful resolution with no source so the caller can keep the stable rejection semantics.
    // The ordinary candidate fallback is used only when selection fails and the caller explicitly
    // admits --gameplay-packed fallback.
    [[nodiscard]] static CUEXIS_PLAYBACK_API auto
    resolveCxcFileCandidate(const std::filesystem::path& locator, std::string_view entryPath,
                            const GameplayConfiguration* gameplayConfiguration,
                            GameplayConfigurationDecodeBudget metadataBudget,
                            GameplayGraphDecodeBudget graphBudget, GameplayPrepareIntent intent,
                            bool admitPackedCandidateFallback)
        -> core::Result<CandidateCxcFileResolution>;
#endif
};

} // namespace detail
} // namespace cuexis::playback
