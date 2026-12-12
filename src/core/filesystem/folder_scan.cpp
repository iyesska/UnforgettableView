#include "core/filesystem/folder_scan.h"

#include "core/filesystem/media_types.h"
#include "core/text/localization.h"

#include <windows.h>
#include <shlwapi.h>

#include <algorithm>
#include <string>

namespace uf::core {

FolderScanResult scan_media_folder(const std::wstring& folder, std::uint64_t request) {
    FolderScanResult result;
    result.request = request;
    result.folder = folder;
    if (folder.empty()) {
        result.error = tr(L"The folder could not be found");
        return result;
    }

    std::wstring pattern = folder;
    if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') {
        pattern.push_back(L'\\');
    }
    pattern.push_back(L'*');

    WIN32_FIND_DATAW data{};
    HANDLE search = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &data, FindExSearchNameMatch,
                                     nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (search == INVALID_HANDLE_VALUE) {
        result.error = tr(L"The folder could not be found");
        return result;
    }

    do {
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;
        }
        const std::wstring name = data.cFileName;
        if (!is_supported_media(name)) {
            continue;
        }
        std::wstring full = folder;
        if (!full.empty() && full.back() != L'\\' && full.back() != L'/') {
            full.push_back(L'\\');
        }
        full += name;
        result.files.push_back(std::move(full));
    } while (FindNextFileW(search, &data) != FALSE);

    FindClose(search);

    std::sort(result.files.begin(), result.files.end(),
              [](const std::wstring& left, const std::wstring& right) {
                  return StrCmpLogicalW(left.c_str(), right.c_str()) < 0;
              });
    return result;
}

} // namespace uf::core
