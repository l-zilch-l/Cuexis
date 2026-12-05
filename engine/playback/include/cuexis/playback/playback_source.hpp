#pragma once

// PlaybackSource owns chart text, the logical asset index, and its content provider.
// It is the only public input boundary for indexed Playback content.
// PlaybackSource is an independent owning input value. Its move and destruction operations do not
// enforce the PlaybackSession owner-thread contract. After prepare or load consumes a source,
// the resulting PlaybackSession and PreparedPlayback follow the rules in playback_session.hpp.

#include <cuexis/content/content_provider.hpp>
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
#include <cuexis/playback/gameplay_candidate.hpp>
#endif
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
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
struct AuthorSourceAccess;
struct CompiledSourceAccess;
#endif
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

#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] static auto
    fromCxcFileGameplayEntry(const std::filesystem::path&, std::string entryPath,
                             const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                             GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromCxcMemoryGameplayEntry(std::vector<std::byte>, std::string entryPath,
                               const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                               GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromFilesystemGameplayEntry(const std::filesystem::path&, std::string entryPath,
                                const GameplayConfiguration&, GameplayConfigurationDecodeBudget,
                                GameplayGraphDecodeBudget, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto fromGameplayEntry(
        std::string sourceId, std::string metadataJson, std::vector<std::byte> entryBytes,
        const GameplayConfiguration&, GameplayConfigurationDecodeBudget metadataBudget,
        GameplayGraphDecodeBudget graphBudget, std::vector<PlaybackAssetDescriptor> assets,
        std::shared_ptr<content::IContentProvider>, GameplayPrepareIntent)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromGameplayPacked(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                       const GameplayConfiguration& configuration,
                       std::vector<PlaybackAssetDescriptor> assets,
                       std::shared_ptr<content::IContentProvider> provider,
                       GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
        -> core::Result<PlaybackSource>;
    [[nodiscard]] static auto
    fromGameplayGraph(std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
                      const GameplayConfiguration& configuration, GameplayGraphDecodeBudget budget,
                      std::vector<PlaybackAssetDescriptor> assets,
                      std::shared_ptr<content::IContentProvider> provider,
                      GameplayPrepareIntent intent = GameplayPrepareIntent::Presentation)
        -> core::Result<PlaybackSource>;
#endif

  private:
    friend class PlaybackSession;
    friend struct detail::SourceCredentialAccess;
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    friend struct detail::AuthorSourceAccess;
    friend struct detail::CompiledSourceAccess;
#endif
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
#if defined(CUEXIS_PLAYBACK_GAMEPLAY_CANDIDATE)
    [[nodiscard]] static auto fromGameplayEncoded(
        std::string sourceId, std::string entryPath, std::vector<std::byte> bytes,
        const GameplayConfiguration& configuration, std::vector<PlaybackAssetDescriptor> assets,
        std::shared_ptr<content::IContentProvider> provider, GameplayPrepareIntent intent,
        std::optional<GameplayGraphDecodeBudget> graphBudget,
        std::optional<std::string_view> expectedCompiledSemanticIdentity = {})
        -> core::Result<PlaybackSource>;
#endif
    explicit PlaybackSource(std::unique_ptr<State> state) noexcept;

    std::unique_ptr<State> state_;
};

CUEXIS_ABI_WARNING_POP

} // namespace cuexis::playback
