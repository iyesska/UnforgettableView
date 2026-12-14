#include "platform/windows/shell_integration.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_set>

namespace {

int g_failures = 0;

void check(bool condition, const char* expression, int line) {
    if (!condition) {
        std::printf("FAILED line %d: %s\n", line, expression);
        ++g_failures;
    }
}

#define CHECK(expression) check((expression), #expression, __LINE__)

} // namespace

int main() {
    using namespace uf::platform;

    CHECK(!kFileProgId.empty());
    CHECK(kFileProgId.find(L'.') != std::wstring_view::npos);

    const auto extensions = supported_extensions();
    CHECK(extensions.size() >= 30);

    std::unordered_set<std::wstring> seen;
    for (const std::wstring_view extension : extensions) {
        CHECK(!extension.empty());
        CHECK(extension.size() > 1);
        CHECK(extension.size() <= 8);
        CHECK(extension.front() == L'.');
        CHECK(std::all_of(extension.begin(), extension.end(), [](wchar_t character) {
            return (character >= L'a' && character <= L'z') ||
                   (character >= L'0' && character <= L'9') || character == L'.';
        }));
        CHECK(seen.insert(std::wstring(extension)).second);
    }

    for (const wchar_t* required : { L".jpg", L".png", L".gif", L".mp4", L".mkv", L".mp3",
                                     L".wav", L".flac" }) {
        CHECK(seen.count(required) == 1);
    }

    // The ProgID is written as a value name under OpenWithProgids, so it must
    // never coincide with an extension key.
    CHECK(seen.count(std::wstring(kFileProgId)) == 0);

    if (g_failures == 0) {
        std::printf("association tests passed (%zu extensions)\n", extensions.size());
    }
    return g_failures == 0 ? 0 : 1;
}
