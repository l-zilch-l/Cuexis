// RR-F143 probe: reports the argv it receives as UTF-8 so the media import test can compare what a
// real Windows child process parsed from the worker command line.

#include <cstdio>

#if defined(_WIN32)
#include <windows.h>

#include <string>

namespace {

[[nodiscard]] auto toUtf8(const wchar_t* text) -> std::string {
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) {
        return {};
    }
    std::string result(static_cast<std::size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length - 1, nullptr, nullptr);
    return result;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::printf("argc=%d\n", argc);
    for (int index = 0; index < argc; ++index) {
        const auto utf8 = toUtf8(argv[index]);
        std::printf("%d:%s\n", index, utf8.c_str());
    }
    return 0;
}
#else
int main() {
    std::printf("argc=0\n");
    return 0;
}
#endif
