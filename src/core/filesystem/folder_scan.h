#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace uf::core {

struct FolderScanResult {
    std::uint64_t request = 0;
    std::wstring folder;
    std::vector<std::wstring> files;
    std::wstring error;
};

[[nodiscard]] FolderScanResult scan_media_folder(const std::wstring& folder,
                                                 std::uint64_t request);

} // namespace uf::core
