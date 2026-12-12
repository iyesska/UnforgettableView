#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace uf::media {

struct MetadataItem {
    std::wstring label;
    std::wstring value;
};

struct Metadata {
    std::uint64_t request = 0;
    bool ok = false;
    std::wstring error;
    std::wstring title;
    std::wstring kind;
    std::vector<MetadataItem> items;
};

/// Reads the Windows property store for the file. Safe on a worker thread.
[[nodiscard]] Metadata read_metadata(const std::wstring& path, std::uint64_t request);

} // namespace uf::media
