// Build-only source reopen credential: the file Project and file CXC carriers record the first
// actually resolved entry and can reopen it against the current bytes. No GPU, window or audio
// device is involved: every identity check compares the recorded credential of the reopened source
// instead of preparing it.

#include <cuexis/content/content_provider.hpp>
#include <cuexis/core/error.hpp>
#include <cuexis/playback/playback_source.hpp>
#include <cuexis/playback/source_credential_access.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using cuexis::playback::detail::SourceCarrierKind;
using cuexis::playback::detail::SourceCredential;
using cuexis::playback::detail::SourceCredentialAccess;

[[nodiscard]] auto readText(const std::filesystem::path& path) -> std::string {
    std::ifstream stream{path, std::ios::binary};
    REQUIRE(stream.good());
    return {std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{}};
}

[[nodiscard]] auto readBytes(const std::filesystem::path& path) -> std::vector<std::byte> {
    const auto text = readText(path);
    std::vector<std::byte> bytes;
    bytes.reserve(text.size());
    for (const unsigned char value : text) {
        bytes.push_back(static_cast<std::byte>(value));
    }
    return bytes;
}

[[nodiscard]] auto unusedProvider() -> std::shared_ptr<cuexis::content::IContentProvider> {
    auto provider = cuexis::content::HostContentProvider::create(
        [](const cuexis::content::ContentRequest&)
            -> cuexis::core::Result<cuexis::content::ContentBlob> {
            return cuexis::core::unexpected(cuexis::core::Error{
                "test.content.unexpected", "The source credential test provider must not be read"});
        });
    REQUIRE(provider.has_value());
    return *provider;
}

class TemporaryDirectory final {
  public:
    TemporaryDirectory() {
        static unsigned int counter = 0;
        path_ = std::filesystem::temp_directory_path() /
                ("cuexis-source-credential-" + std::to_string(++counter));
        std::filesystem::remove_all(path_);
        std::filesystem::create_directories(path_);
    }
    ~TemporaryDirectory() {
        std::filesystem::remove_all(path_);
    }
    TemporaryDirectory(const TemporaryDirectory&) = delete;
    auto operator=(const TemporaryDirectory&) -> TemporaryDirectory& = delete;
    [[nodiscard]] auto path() const -> const std::filesystem::path& {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

[[nodiscard]] auto sourceProject() -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "projects" / "stage1d_project";
}

[[nodiscard]] auto sourceCxc() -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "tests" / "fixtures" / "chart_format_update" /
           "golden" / "cxc_v1_v4_cxt.cxc";
}

[[nodiscard]] auto replacementChart() -> std::filesystem::path {
    return std::filesystem::path{CUEXIS_SOURCE_DIR} / "assets" / "charts" /
           "stage1a_example.cuexis.chart.json";
}

void replaceTextInFile(const std::filesystem::path& file, std::string_view from,
                       std::string_view to) {
    auto text = readText(file);
    const auto position = text.find(from);
    REQUIRE(position != std::string::npos);
    text.replace(position, from.size(), to);
    std::ofstream stream{file, std::ios::binary | std::ios::trunc};
    REQUIRE(stream.good());
    stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    REQUIRE(stream.good());
}

// Copies the checked-in ProjectConfig v1 project and adds one more parsed chart so a bootstrap
// rewrite can select a different entry while the first entry stays valid.
[[nodiscard]] auto copiedProject(const std::filesystem::path& target) -> std::filesystem::path {
    std::filesystem::copy(sourceProject(), target,
                          std::filesystem::copy_options::recursive |
                              std::filesystem::copy_options::overwrite_existing);
    std::filesystem::copy_file(replacementChart(),
                               target / "assets" / "charts" / "other.cuexis.chart.json",
                               std::filesystem::copy_options::overwrite_existing);
    return target;
}

void checkReopenedCredential(const SourceCredential& original) {
    auto reopened = SourceCredentialAccess::reopen(original);
    REQUIRE(reopened.has_value());
    const auto record = SourceCredentialAccess::credential(*reopened);
    REQUIRE(record.has_value());
    CHECK(record->carrier == original.carrier);
    CHECK(record->locator == original.locator);
    CHECK(record->entryPath == original.entryPath);
}

} // namespace

TEST_CASE("File Project source records and reopens its resolved entry",
          "[playback][source][credential]") {
    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(sourceProject());
    REQUIRE(source.has_value());
    const auto credential = SourceCredentialAccess::credential(*source);
    REQUIRE(credential.has_value());
    CHECK(credential->carrier == SourceCarrierKind::Project);
    CHECK(credential->locator == sourceProject().generic_string());
    CHECK(credential->entryPath.ends_with("stage1d_example.cuexis.chart.json"));
    checkReopenedCredential(*credential);
}

TEST_CASE("A changed Project bootstrap does not redirect a locked reopen",
          "[playback][source][credential]") {
    TemporaryDirectory temporary;
    const auto project = copiedProject(temporary.path() / "project");

    auto original = cuexis::playback::PlaybackSource::fromFilesystemProject(project);
    REQUIRE(original.has_value());
    const auto credential = SourceCredentialAccess::credential(*original);
    REQUIRE(credential.has_value());

    replaceTextInFile(project / "cuexis.project.json", "charts/stage1d_example.cuexis.chart.json",
                      "charts/other.cuexis.chart.json");

    auto changed = cuexis::playback::PlaybackSource::fromFilesystemProject(project);
    REQUIRE(changed.has_value());
    const auto changedCredential = SourceCredentialAccess::credential(*changed);
    REQUIRE(changedCredential.has_value());
    CHECK(changedCredential->entryPath != credential->entryPath);

    // The locked reopen selects the previously resolved entry against the current project bytes.
    auto reopened = SourceCredentialAccess::reopen(*credential);
    REQUIRE(reopened.has_value());
    const auto record = SourceCredentialAccess::credential(*reopened);
    REQUIRE(record.has_value());
    CHECK(record->entryPath == credential->entryPath);
}

TEST_CASE("A locked Project entry that disappeared fails instead of following the bootstrap",
          "[playback][source][credential]") {
    TemporaryDirectory temporary;
    const auto project = copiedProject(temporary.path() / "project");

    auto original = cuexis::playback::PlaybackSource::fromFilesystemProject(project);
    REQUIRE(original.has_value());
    const auto credential = SourceCredentialAccess::credential(*original);
    REQUIRE(credential.has_value());

    replaceTextInFile(project / "cuexis.project.json", "charts/stage1d_example.cuexis.chart.json",
                      "charts/other.cuexis.chart.json");
    std::filesystem::remove(project / "assets" / "charts" / "stage1d_example.cuexis.chart.json");

    // The ordinary factory follows the new bootstrap successfully.
    CHECK(cuexis::playback::PlaybackSource::fromFilesystemProject(project).has_value());

    // The locked reopen reports the missing entry instead of silently selecting another one.
    const auto reopened = SourceCredentialAccess::reopen(*credential);
    REQUIRE_FALSE(reopened.has_value());
    CHECK(reopened.error().code() == "playback.chart.open_failed");
}

TEST_CASE("File CXC source records and reopens its resolved entry",
          "[playback][source][credential]") {
    auto source = cuexis::playback::PlaybackSource::fromCxcFile(sourceCxc());
    REQUIRE(source.has_value());
    const auto credential = SourceCredentialAccess::credential(*source);
    REQUIRE(credential.has_value());
    CHECK(credential->carrier == SourceCarrierKind::Cxc);
    CHECK(credential->locator == sourceCxc().generic_string());
    CHECK_FALSE(credential->entryPath.empty());
    checkReopenedCredential(*credential);
}

TEST_CASE("Sources without a file carrier report no reopen credential",
          "[playback][source][credential]") {
    auto chartText = cuexis::playback::PlaybackSource::fromChartText(readText(replacementChart()));
    REQUIRE(chartText.has_value());
    const auto textCredential = SourceCredentialAccess::credential(*chartText);
    REQUIRE(textCredential.has_value());
    CHECK(textCredential->carrier == SourceCarrierKind::None);
    CHECK(textCredential->locator.empty());
    CHECK(textCredential->entryPath.empty());

    auto memoryCxc = cuexis::playback::PlaybackSource::fromCxcMemory(readBytes(sourceCxc()));
    REQUIRE(memoryCxc.has_value());
    const auto memoryCredential = SourceCredentialAccess::credential(*memoryCxc);
    REQUIRE(memoryCredential.has_value());
    CHECK(memoryCredential->carrier == SourceCarrierKind::None);

    const auto typed = cuexis::playback::PlaybackSource::fromTypedProjectSource(
        {.sourceId = "typed-credential",
         .entryChartPath = "charts/main.cuexis.chart.json",
         .projectDocuments = {{.path = "charts/main.cuexis.chart.json",
                               .utf8Text = readText(replacementChart())}},
         .assets = {}},
        unusedProvider());
    REQUIRE(typed.has_value());
    const auto typedCredential = SourceCredentialAccess::credential(*typed);
    REQUIRE(typedCredential.has_value());
    CHECK(typedCredential->carrier == SourceCarrierKind::None);
}

TEST_CASE("An absent or incomplete credential is rejected", "[playback][source][credential]") {
    const cuexis::playback::PlaybackSource emptySource;
    const auto missing = SourceCredentialAccess::credential(emptySource);
    REQUIRE_FALSE(missing.has_value());
    CHECK(missing.error().code() == "playback.source.credential_missing");

    const SourceCredential none;
    const auto reopenedNone = SourceCredentialAccess::reopen(none);
    REQUIRE_FALSE(reopenedNone.has_value());
    CHECK(reopenedNone.error().code() == "playback.source.credential_missing");

    auto source = cuexis::playback::PlaybackSource::fromFilesystemProject(sourceProject());
    REQUIRE(source.has_value());
    auto credential = SourceCredentialAccess::credential(*source);
    REQUIRE(credential.has_value());
    credential->entryPath.clear();
    const auto incomplete = SourceCredentialAccess::reopen(*credential);
    REQUIRE_FALSE(incomplete.has_value());
    CHECK(incomplete.error().code() == "playback.source.credential_invalid");

    credential->carrier = static_cast<SourceCarrierKind>(7);
    const auto unknown = SourceCredentialAccess::reopen(*credential);
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error().code() == "playback.source.credential_missing");
}
