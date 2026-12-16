#pragma once

// PlaybackSource owns chart text, the logical asset index, and its content provider.
// It is the only public input boundary for indexed Playback content.
// PlaybackSource is an independent owning input value. Its move and destruction operations do not
// enforce the PlaybackSession owner-thread contract. After prepare or load consumes a source,
// the resulting PlaybackSession and PreparedPlayback follow the rules in playback_session.hpp.

#include <cuexis/content/content_provider.hpp>
#include <cuexis/core/abi_warnings.hpp>
#include <cuexis/core/result.hpp>
#include <cuexis/playback/playback_export.hpp>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cuexis::playback {

CUEXIS_ABI_WARNING_PUSH

namespace detail {
// Build-only source credential and locked-entry reopen entry. The declaration is unconditional
// because the ordinary file Project and file CXC carriers need the reopen seam in every build
// flavor; the definition lives in the build-only source access translation unit.
struct SourceCredentialAccess;
struct CandidateAccess;
struct AuthorSourceAccess;
struct CompiledSourceAccess;
} // namespace detail

enum class PlaybackAssetType {
    Mesh,
    Material,
    Texture,
    Audio,
    Shader,
};

struct PlaybackAssetDescriptor final {
    std::string id;
    PlaybackAssetType type{PlaybackAssetType::Mesh};
    std::string rootId;
    std::string logicalSource;
    std::vector<std::string> dependencies;
};

struct TypedPlaybackProject final {
    std::string sourceId;
    std::string chartJson;
    std::vector<PlaybackAssetDescriptor> assets;
};

struct PlaybackProjectDocument final {
    std::string path;
    std::string utf8Text;
};

struct TypedPlaybackProjectSource final {
    std::string sourceId;
    std::string entryChartPath;
    std::vector<PlaybackProjectDocument> projectDocuments;
    std::vector<PlaybackAssetDescriptor> assets;
};

class CUEXIS_PLAYBACK_API PlaybackSource final {
  public:
    PlaybackSource() noexcept;
    ~PlaybackSource();

    PlaybackSource(const PlaybackSource&) = delete;
    auto operator=(const PlaybackSource&) -> PlaybackSource& = delete;
    PlaybackSource(PlaybackSource&& other) noexcept;
    auto operator=(PlaybackSource&& other) noexcept -> PlaybackSource&;

    [[nodiscard]] static auto fromChartText(std::string chartJson) -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromTypedProject(TypedPlaybackProject project,
                                               std::shared_ptr<content::IContentProvider> provider)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromTypedProjectSource(TypedPlaybackProjectSource project,
                           std::shared_ptr<content::IContentProvider> provider)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromFilesystemProject(const std::filesystem::path& locator)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromCxcFile(const std::filesystem::path& locator)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromCxcMemory(std::vector<std::byte> packageBytes)
        -> core::Result<PlaybackSource>;

    [[nodiscard]] static auto fromFilesystemProjectEntry(const std::filesystem::path& locator,
                                                         std::string entryPath)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromCxcFileEntry(const std::filesystem::path& locator,
                                               std::string entryPath)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromCxcMemoryEntry(std::vector<std::byte> packageBytes,
                                                 std::string entryPath)
        -> core::Result<PlaybackSource>;

  private:
    friend class PlaybackSession;
    friend struct detail::CandidateAccess;
    friend struct detail::SourceCredentialAccess;
    friend struct detail::AuthorSourceAccess;
    friend struct detail::CompiledSourceAccess;
    struct State;

    // Build-only reopen seam for the file Project and file CXC carriers. A null locked entry keeps
    // the normal first-resolution behaviour; a locked entry selects that exact portable entry path
    // against the current carrier bytes. The public factories forward here and only the build-only
    // credential entry passes a locked entry; neither member is exported and neither changes the
    // class layout or the installed API surface.
    [[nodiscard]] static auto createFilesystemProjectSource(const std::filesystem::path& locator,
                                                            const std::string* lockedEntry)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto createCxcFileSource(const std::filesystem::path& locator,
                                                  const std::string* lockedEntry)
        -> core::Result<PlaybackSource>;
    explicit PlaybackSource(std::unique_ptr<State> state) noexcept;

    std::unique_ptr<State> state_;
};

CUEXIS_ABI_WARNING_POP

} // namespace cuexis::playback
