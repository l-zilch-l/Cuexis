#include <cuexis/chart/chart_migrator.hpp>
#include <cuexis/chart/limits.hpp>
#include <cuexis/core/diagnostic.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace {

struct Arguments final {
    std::filesystem::path input;
    std::filesystem::path output;
    std::filesystem::path report;
    std::uint32_t targetVersion{3};
};

void printHelp() {
    std::cout
        << "Usage: cuexis_chart_migrator --input <chart> "
           "--output <chart> --report <report-json> [--target 3|4]\n"
           "\n"
           "Migrate a canonical Cuexis Chart v1/v2 source to v3, or lift a v3 chart to v4.\n"
           "The migration never overwrites the input and refuses to publish a lossy result.\n"
           "\n"
           "Options:\n"
           "  --input <chart>    source chart JSON; required\n"
           "  --output <chart>   migrated chart JSON; required, distinct from input/report\n"
           "  --report <json>    migration report JSON; required, distinct from input/output\n"
           "  --target 3|4       target format version; default 3\n"
           "  --help             print this help to stdout and exit 0\n"
           "\n"
           "Exit codes: 0 success, 1 migration produced no result (including loss rejection),\n"
           "2 usage, input, path conflict, or output commit failure.\n";
}

void printUsage() {
    std::cerr << "Usage: cuexis_chart_migrator --input <chart> "
                 "--output <chart> --report <report-json> [--target 3|4]\n";
}

[[nodiscard]] auto hasHelpArgument(int argc, char** argv) -> bool {
    for (int index = 1; index < argc; ++index) {
        if (std::string_view{argv[index]} == "--help") {
            return true;
        }
    }
    return false;
}

void printDiagnostics(const cuexis::core::Diagnostics& diagnostics) {
    for (const auto& diagnostic : diagnostics.items()) {
        std::cerr << diagnostic.code();
        if (!diagnostic.fieldPath().empty()) {
            std::cerr << " " << diagnostic.fieldPath();
        }
        for (const auto& context : diagnostic.context()) {
            std::cerr << ' ' << context.key << '=' << context.value;
        }
        std::cerr << ": " << diagnostic.message() << '\n';
    }
}

[[nodiscard]] auto parseArguments(int argc, char** argv) -> std::optional<Arguments> {
    Arguments result;
    bool hasInput = false;
    bool hasOutput = false;
    bool hasReport = false;
    bool hasTarget = false;
    for (int index = 1; index < argc; index += 2) {
        if (index + 1 >= argc || std::string_view{argv[index + 1]}.empty()) {
            return std::nullopt;
        }
        const std::string_view option{argv[index]};
        if (option == "--input" && !hasInput) {
            result.input = argv[index + 1];
            hasInput = true;
        } else if (option == "--output" && !hasOutput) {
            result.output = argv[index + 1];
            hasOutput = true;
        } else if (option == "--report" && !hasReport) {
            result.report = argv[index + 1];
            hasReport = true;
        } else if (option == "--target" && !hasTarget) {
            const std::string_view target{argv[index + 1]};
            if (target == "3") {
                result.targetVersion = 3;
            } else if (target == "4") {
                result.targetVersion = 4;
            } else {
                return std::nullopt;
            }
            hasTarget = true;
        } else {
            return std::nullopt;
        }
    }
    if (!hasInput || !hasOutput || !hasReport) {
        return std::nullopt;
    }
    return result;
}

[[nodiscard]] auto normalizedPath(const std::filesystem::path& path)
    -> std::optional<std::filesystem::path> {
    std::error_code error;
    auto absolute = std::filesystem::absolute(path, error);
    if (error) {
        return std::nullopt;
    }
    return absolute.lexically_normal();
}

[[nodiscard]] bool samePath(const std::filesystem::path& left, const std::filesystem::path& right) {
    const auto normalizedLeft = normalizedPath(left);
    const auto normalizedRight = normalizedPath(right);
    if (!normalizedLeft || !normalizedRight) {
        return false;
    }
    if (*normalizedLeft == *normalizedRight) {
        return true;
    }
    std::error_code error;
    const bool equivalent = std::filesystem::equivalent(*normalizedLeft, *normalizedRight, error);
    return !error && equivalent;
}

[[nodiscard]] auto readInput(const std::filesystem::path& path, std::size_t maxBytes)
    -> std::optional<std::string> {
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size > maxBytes) {
        std::cerr << "chart.migration.input_unreadable: input is missing, unreadable, or exceeds "
                  << maxBytes << " bytes\n";
        return std::nullopt;
    }
    std::ifstream input{path, std::ios::binary};
    if (!input) {
        std::cerr << "chart.migration.input_unreadable: could not open input\n";
        return std::nullopt;
    }
    std::string contents(static_cast<std::size_t>(size), '\0');
    input.read(contents.data(), static_cast<std::streamsize>(contents.size()));
    if (!input || input.peek() != std::char_traits<char>::eof()) {
        std::cerr << "chart.migration.input_unreadable: could not read input\n";
        return std::nullopt;
    }
    return contents;
}

[[nodiscard]] auto temporaryPath(const std::filesystem::path& target, std::string_view suffix)
    -> std::filesystem::path {
    return target.parent_path() / (target.filename().string() + ".cuexis-" + std::string{suffix});
}

[[nodiscard]] bool writeTemporary(const std::filesystem::path& path, std::string_view contents) {
    std::ofstream output{path, std::ios::binary | std::ios::trunc};
    output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    output.close();
    return output.good();
}

void removeIfPresent(const std::filesystem::path& path) noexcept {
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

enum class CommitStage : std::uint8_t {
    WriteTemporary,
    BackupOutput,
    BackupReport,
    PublishOutput,
    PublishReport,
    RemoveNewOutput,
    RestoreOutput,
    RestoreReport,
};

[[nodiscard]] auto commitStageName(CommitStage stage) -> const char* {
    switch (stage) {
    case CommitStage::WriteTemporary:
        return "write_temporary";
    case CommitStage::BackupOutput:
        return "backup_output";
    case CommitStage::BackupReport:
        return "backup_report";
    case CommitStage::PublishOutput:
        return "publish_output";
    case CommitStage::PublishReport:
        return "publish_report";
    case CommitStage::RemoveNewOutput:
        return "remove_new_output";
    case CommitStage::RestoreOutput:
        return "restore_output";
    case CommitStage::RestoreReport:
        return "restore_report";
    }
    return "unknown";
}

struct CommitFailure final {
    CommitStage stage{CommitStage::WriteTemporary};
    std::filesystem::path path;
    std::filesystem::path backupPath;
    std::string systemMessage;
};

[[nodiscard]] auto environmentValue(const char* name) -> std::string {
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, name) != 0 || buffer == nullptr) {
        return {};
    }
    std::string value{buffer};
    std::free(buffer);
    return value;
#else
    const char* value = std::getenv(name);
    return value != nullptr ? std::string{value} : std::string{};
#endif
}

[[nodiscard]] auto testInjectedFailure(std::string_view stage) -> bool {
#if defined(CUEXIS_CHART_MIGRATOR_TEST_ACCESS)
    const std::string injected = environmentValue("CUEXIS_CHART_MIGRATOR_TEST_FAIL");
    if (injected.empty()) {
        return false;
    }
    const std::string_view list{injected};
    std::size_t begin = 0;
    while (begin <= list.size()) {
        const auto end = list.find(',', begin);
        const auto token =
            list.substr(begin, end == std::string_view::npos ? list.size() - begin : end - begin);
        if (!token.empty() && token == stage) {
            return true;
        }
        if (end == std::string_view::npos) {
            break;
        }
        begin = end + 1;
    }
    return false;
#else
    static_cast<void>(stage);
    return false;
#endif
}

void printCommitFailure(const CommitFailure& failure) {
    std::cerr << "chart.migration.output_commit_failed stage=" << commitStageName(failure.stage)
              << " path=" << failure.path.string();
    if (!failure.backupPath.empty()) {
        std::cerr << " backup=" << failure.backupPath.string();
    }
    if (!failure.systemMessage.empty()) {
        std::cerr << " system=" << failure.systemMessage;
    }
    std::cerr << '\n';
}

// Restores one target from its backup. A failed restore keeps the backup file, returns the failed
// stage to the caller, and lets the CLI report that the previous bytes could not be restored.
[[nodiscard]] auto restoreBackup(const std::filesystem::path& backupPath,
                                 const std::filesystem::path& targetPath, bool hadBackup,
                                 CommitStage stage, CommitFailure& failure) -> bool {
    if (!hadBackup) {
        std::error_code removeError;
        std::filesystem::remove(targetPath, removeError);
        return !removeError;
    }
    if (testInjectedFailure(commitStageName(stage))) {
        failure = CommitFailure{stage, targetPath, backupPath,
                                "injected restore failure for the CLI process test"};
        return false;
    }
    std::error_code error;
    std::filesystem::remove(targetPath, error);
    error.clear();
    std::filesystem::rename(backupPath, targetPath, error);
    if (error) {
        failure = CommitFailure{stage, targetPath, backupPath, error.message()};
        return false;
    }
    return true;
}

// Commits the two outputs with the existing temporary/backup/rename order. On failure the published
// bytes are withdrawn and both backups are restored; a restore failure keeps the backup and is
// reported with its own stage so the operator can recover manually.
[[nodiscard]] auto commitOutputs(const std::filesystem::path& outputPath,
                                 std::string_view outputContents,
                                 const std::filesystem::path& reportPath,
                                 std::string_view reportContents) -> std::optional<CommitFailure> {
    const auto outputTemp = temporaryPath(outputPath, "output-tmp");
    const auto reportTemp = temporaryPath(reportPath, "report-tmp");
    const auto outputBackup = temporaryPath(outputPath, "output-backup");
    const auto reportBackup = temporaryPath(reportPath, "report-backup");
    removeIfPresent(outputTemp);
    removeIfPresent(reportTemp);
    removeIfPresent(outputBackup);
    removeIfPresent(reportBackup);

    if (testInjectedFailure("write_temporary") || !writeTemporary(outputTemp, outputContents) ||
        !writeTemporary(reportTemp, reportContents)) {
        removeIfPresent(outputTemp);
        removeIfPresent(reportTemp);
        return CommitFailure{CommitStage::WriteTemporary, outputPath, std::filesystem::path{},
                             testInjectedFailure("write_temporary")
                                 ? "injected temporary write failure for the CLI process test"
                                 : "could not write a temporary output file"};
    }

    std::error_code error;
    const bool hadOutput = std::filesystem::exists(outputPath, error) && !error;
    error.clear();
    const bool hadReport = std::filesystem::exists(reportPath, error) && !error;
    if (error) {
        removeIfPresent(outputTemp);
        removeIfPresent(reportTemp);
        return CommitFailure{CommitStage::WriteTemporary, reportPath, std::filesystem::path{},
                             error.message()};
    }

    if (hadOutput) {
        if (testInjectedFailure("backup_output")) {
            removeIfPresent(outputTemp);
            removeIfPresent(reportTemp);
            return CommitFailure{CommitStage::BackupOutput, outputPath, outputBackup,
                                 "injected backup failure for the CLI process test"};
        }
        std::filesystem::rename(outputPath, outputBackup, error);
        if (error) {
            removeIfPresent(outputTemp);
            removeIfPresent(reportTemp);
            return CommitFailure{CommitStage::BackupOutput, outputPath, outputBackup,
                                 error.message()};
        }
    }
    if (hadReport) {
        if (testInjectedFailure("backup_report")) {
            CommitFailure failure{CommitStage::BackupReport, reportPath, reportBackup,
                                  "injected backup failure for the CLI process test"};
            CommitFailure restoreFailure;
            if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                               restoreFailure)) {
                failure = restoreFailure;
            }
            removeIfPresent(outputTemp);
            removeIfPresent(reportTemp);
            return failure;
        }
        std::filesystem::rename(reportPath, reportBackup, error);
        if (error) {
            CommitFailure failure{CommitStage::BackupReport, reportPath, reportBackup,
                                  error.message()};
            CommitFailure restoreFailure;
            if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                               restoreFailure)) {
                failure = restoreFailure;
            }
            removeIfPresent(outputTemp);
            removeIfPresent(reportTemp);
            return failure;
        }
    }

    if (testInjectedFailure("publish_output")) {
        CommitFailure failure{CommitStage::PublishOutput, outputPath, outputBackup,
                              "injected publish failure for the CLI process test"};
        CommitFailure restoreFailure;
        if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                           restoreFailure)) {
            failure = restoreFailure;
        } else if (!restoreBackup(reportBackup, reportPath, hadReport, CommitStage::RestoreReport,
                                  restoreFailure)) {
            failure = restoreFailure;
        }
        removeIfPresent(outputTemp);
        removeIfPresent(reportTemp);
        return failure;
    }
    std::filesystem::rename(outputTemp, outputPath, error);
    if (error) {
        CommitFailure failure{CommitStage::PublishOutput, outputPath, outputBackup,
                              error.message()};
        CommitFailure restoreFailure;
        if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                           restoreFailure)) {
            failure = restoreFailure;
        } else if (!restoreBackup(reportBackup, reportPath, hadReport, CommitStage::RestoreReport,
                                  restoreFailure)) {
            failure = restoreFailure;
        }
        removeIfPresent(outputTemp);
        removeIfPresent(reportTemp);
        return failure;
    }

    if (testInjectedFailure("publish_report")) {
        CommitFailure failure{CommitStage::PublishReport, reportPath, reportBackup,
                              "injected publish failure for the CLI process test"};
        CommitFailure restoreFailure;
        removeIfPresent(outputPath);
        if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                           restoreFailure)) {
            failure = restoreFailure;
        } else if (!restoreBackup(reportBackup, reportPath, hadReport, CommitStage::RestoreReport,
                                  restoreFailure)) {
            failure = restoreFailure;
        }
        removeIfPresent(reportTemp);
        return failure;
    }
    std::filesystem::rename(reportTemp, reportPath, error);
    if (error) {
        CommitFailure failure{CommitStage::PublishReport, reportPath, reportBackup,
                              error.message()};
        CommitFailure restoreFailure;
        std::error_code removeError;
        std::filesystem::remove(outputPath, removeError);
        if (removeError) {
            failure = CommitFailure{CommitStage::RemoveNewOutput, outputPath,
                                    std::filesystem::path{}, removeError.message()};
        } else if (!restoreBackup(outputBackup, outputPath, hadOutput, CommitStage::RestoreOutput,
                                  restoreFailure)) {
            failure = restoreFailure;
        } else if (!restoreBackup(reportBackup, reportPath, hadReport, CommitStage::RestoreReport,
                                  restoreFailure)) {
            failure = restoreFailure;
        }
        removeIfPresent(reportTemp);
        return failure;
    }

    removeIfPresent(outputBackup);
    removeIfPresent(reportBackup);
    return std::nullopt;
}

} // namespace

int main(int argc, char** argv) {
    if (hasHelpArgument(argc, argv)) {
        if (argc == 2) {
            printHelp();
            return 0;
        }
        printUsage();
        return 2;
    }
    const auto arguments = parseArguments(argc, argv);
    if (!arguments) {
        printUsage();
        return 2;
    }
    if (samePath(arguments->input, arguments->output) ||
        samePath(arguments->input, arguments->report) ||
        samePath(arguments->output, arguments->report)) {
        std::cerr << "chart.migration.path_conflict: input, output, and report paths must be "
                     "distinct\n";
        return 2;
    }

    const cuexis::chart::ChartLimits limits;
    const auto source = readInput(arguments->input, limits.maxInputBytes);
    if (!source) {
        return 2;
    }

    auto migrated = arguments->targetVersion == 4
                        ? cuexis::chart::ChartMigrator::migrateToV4(*source, limits)
                        : cuexis::chart::ChartMigrator::migrateToV3(*source, limits);
    printDiagnostics(migrated.diagnostics);
    if (!migrated.hasValue()) {
        return 1;
    }

    if (const auto failure = commitOutputs(arguments->output, migrated.artifact->chartJson,
                                           arguments->report, migrated.artifact->reportJson)) {
        printCommitFailure(*failure);
        return 2;
    }

    std::cout << "Migrated Cuexis Chart v" << migrated.artifact->report.sourceVersion << " to v"
              << migrated.artifact->report.targetVersion << '\n';
    return 0;
}
