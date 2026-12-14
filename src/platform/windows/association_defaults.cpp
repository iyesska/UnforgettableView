#include "platform/windows/association_defaults.h"

#include "core/text/localization.h"
#include "platform/windows/shell_integration.h"

#include <windows.h>
#include <bcrypt.h>
#include <sddl.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace uf::platform {
namespace {

constexpr wchar_t kFileExtsRoot[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts";
constexpr wchar_t kUserChoice[] = L"UserChoice";
constexpr wchar_t kUserChoiceLatest[] = L"UserChoiceLatest";
constexpr wchar_t kProgIdValue[] = L"ProgId";
constexpr wchar_t kHashValue[] = L"Hash";
constexpr wchar_t kBackupFileName[] = L"defaults-backup.ini";
constexpr wchar_t kBackupVersion[] = L"1";

// The exact string the shell writes into the legacy UserChoice hash. It is
// stable across Windows 10 and 11; a future change makes the write fail, which
// the per-write verification below reports instead of leaving a bad default.
constexpr wchar_t kUserExperience[] =
    L"User Choice set via Windows User Experience "
    L"{D18B6DD5-6124-4341-9318-804003BAFA0B}";

constexpr uint64_t kMillisecondTicks = 10000ULL;
constexpr uint64_t kMinuteTicks = 600000000ULL;
constexpr size_t kMaxEncodedWords = 1U << 20;

constexpr wchar_t kSaltGuid[3][39] = {
    L"{3822B7CA-C2F4-4889-B8CC-4CE39A8FB81C}",
    L"{D185E0A1-E265-4724-AA21-3A17B038D72E}",
    L"{97B6BCF4-C367-4577-95BE-73BD3053A5E0}",
};

struct EncodeOutput {
    void* data;
    std::int64_t count;
    std::int64_t reserved;
};

using EncodeFunction = void (*)(const wchar_t*, int, EncodeOutput*);

struct MachineContext {
    int scheme_version = 0;
    bool latest_ready = false;
    std::wstring sid;
    std::wstring machine_id;
    int machine_class = 0;
    std::wstring salt;
    EncodeFunction encode = nullptr;
    std::wstring reason;
};

struct BackupEntry {
    std::wstring extension;
    std::wstring latest;
    std::wstring legacy;
};

bool write_string(HKEY key, const wchar_t* name, const std::wstring& value) {
    const DWORD bytes =
        value.empty() ? 0 : static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(key, name, 0, REG_SZ,
                          value.empty() ? nullptr
                                        : reinterpret_cast<const BYTE*>(value.c_str()),
                          bytes) == ERROR_SUCCESS;
}

bool create_key(const std::wstring& path, HKEY& key) {
    return RegCreateKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0,
                           KEY_READ | KEY_WRITE, nullptr, &key, nullptr) == ERROR_SUCCESS;
}

bool read_string(HKEY root, const std::wstring& path, const wchar_t* name,
                 std::wstring& value) {
    value.clear();
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LSTATUS status = RegQueryValueExW(key, name, nullptr, &type, nullptr, &size);
    bool found = false;
    if (status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
        status = RegQueryValueExW(key, name, nullptr, &type,
                                  reinterpret_cast<BYTE*>(buffer.data()), &size);
        if (status == ERROR_SUCCESS) {
            buffer.resize(size / sizeof(wchar_t));
            while (!buffer.empty() && buffer.back() == L'\0') {
                buffer.pop_back();
            }
            value.assign(buffer.begin(), buffer.end());
            found = true;
        }
    }
    RegCloseKey(key);
    return found;
}

bool read_string(HKEY root, const std::wstring& path, const wchar_t* name) {
    std::wstring ignored;
    return read_string(root, path, name, ignored);
}

bool read_dword(HKEY root, const std::wstring& path, const wchar_t* name, DWORD& value) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = sizeof(value);
    const bool found = RegQueryValueExW(key, name, nullptr, &type,
                                        reinterpret_cast<BYTE*>(&value), &size) ==
                           ERROR_SUCCESS &&
                       type == REG_DWORD;
    RegCloseKey(key);
    return found;
}

bool query_write_time(const std::wstring& path, FILETIME& time) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    const LSTATUS status =
        RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                         nullptr, nullptr, nullptr, &time);
    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

bool delete_tree(const std::wstring& path) {
    const LSTATUS status = RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

bool key_exists(const std::wstring& path) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, path.c_str(), 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(key);
    return true;
}

std::uint64_t filetime_ticks(FILETIME time) {
    ULARGE_INTEGER value{};
    value.LowPart = time.dwLowDateTime;
    value.HighPart = time.dwHighDateTime;
    return value.QuadPart;
}

std::wstring timestamp_text(std::uint64_t ticks) {
    wchar_t buffer[32] = {};
    swprintf_s(buffer, L"%08x%08x", static_cast<unsigned>(ticks >> 32),
               static_cast<unsigned>(ticks & 0xFFFFFFFFULL));
    return buffer;
}

void ascii_lower(std::wstring& text) {
    for (wchar_t& character : text) {
        if (character >= L'A' && character <= L'Z') {
            character = static_cast<wchar_t>(character + 32);
        }
    }
}

std::wstring current_sid() {
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) == FALSE) {
        return {};
    }
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    std::wstring result;
    if (size > 0 &&
        GetTokenInformation(token, TokenUser, buffer.data(), size, &size) != FALSE) {
        const auto* user = reinterpret_cast<const TOKEN_USER*>(buffer.data());
        LPWSTR text = nullptr;
        if (ConvertSidToStringSidW(user->User.Sid, &text) != FALSE) {
            result = text;
            LocalFree(text);
        }
    }
    CloseHandle(token);
    return result;
}

bool md5_available() {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_MD5_ALGORITHM, nullptr, 0) < 0) {
        return false;
    }
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return true;
}

bool md5_words(const std::vector<BYTE>& bytes, std::uint32_t words[4]) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_MD5_ALGORITHM, nullptr, 0) < 0) {
        return false;
    }
    BYTE digest[16] = {};
    const NTSTATUS status =
        BCryptHash(algorithm, nullptr, 0, const_cast<PUCHAR>(bytes.data()),
                   static_cast<ULONG>(bytes.size()), digest, static_cast<ULONG>(sizeof(digest)));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) {
        return false;
    }
    std::memcpy(words, digest, sizeof(digest));
    return true;
}

void mix_a(const std::vector<std::uint32_t>& values, int count,
           const std::uint32_t md5[4], const std::uint32_t seed[4],
           std::uint32_t out[2]) {
    const std::uint32_t md0 = md5[0] | 1U;
    const std::uint32_t md1 = (md5[1] | 1U) + 0x13DB0000U;
    std::uint32_t sum = 0;
    std::uint32_t acc = 0;
    int index = 0;
    std::uint32_t loops = ((static_cast<std::uint32_t>(count) - 2U) >> 1) + 1U;
    const std::uint32_t multiplier = md0 + seed[0];
    while (loops-- != 0) {
        acc += values[static_cast<size_t>(index)];
        const std::uint32_t high = acc >> 16;
        index += 2;
        const std::uint32_t mixed = acc * multiplier - high * seed[3];
        const std::uint32_t stage =
            mixed * seed[1] + (mixed >> 16) * 0x689B6B9FU;
        const std::uint32_t part = stage * 0xEA970001U - (stage >> 16) * 0x3C101569U;
        const std::uint32_t word = values[static_cast<size_t>(index - 1)] + part;
        const std::uint32_t second = word * md1 - (word >> 16) * seed[2];
        const std::uint32_t temp =
            second * 0x59C3AF2DU - (second >> 16) * 0x2232E0F1U;
        acc = (temp >> 16) * 0x35BD1EC9U + temp * 0x1EC90001U;
        sum += part + acc;
    }
    out[0] = acc;
    out[1] = sum;
}

void mix_b(const std::vector<std::uint32_t>& values, int count,
           const std::uint32_t md5[4], const std::uint32_t seed[4],
           std::uint32_t out[2]) {
    const std::uint32_t md1 = md5[1] | 1U;
    const std::uint32_t md0 = md5[0] | 1U;
    std::uint32_t sum = 0;
    std::uint32_t acc = 0;
    int index = 0;
    std::uint32_t loops = ((static_cast<std::uint32_t>(count) - 2U) >> 1) + 1U;
    while (loops-- != 0) {
        const std::uint32_t first = values[static_cast<size_t>(index)] + acc;
        index += 2;
        const std::uint32_t t = first * md0;
        const std::uint32_t a = t * 0xB1110000U - (t >> 16) * 0x30674EEFU;
        const std::uint32_t b = a * seed[2];
        std::uint32_t c = b - (a >> 16) * 0x78F7A461U;
        c = (c >> 16) * seed[0] - (a >> 16) * 0x164D0000U - b * 0x46930000U;
        const std::uint32_t d = (c >> 16) * 0x257E1D83U + c * 0x1D830000U;
        const std::uint32_t e = values[static_cast<size_t>(index - 1)] + d;
        const std::uint32_t f = e * md1;
        const std::uint32_t g = f * 0x16F50000U - (f >> 16) * 0x5D8BE90BU;
        const std::uint32_t h = (g >> 16) * seed[3];
        const std::uint32_t i = g * 0x69010000U + h;
        const std::uint32_t j = i * seed[1];
        const std::uint32_t k = ((0U - h) - g * 0x69010000U) >> 16;
        const std::uint32_t m = k * 0x7C932B89U - j;
        std::uint32_t n = k * 0xF2310000U - (m >> 16) * 0x405B6097U;
        n += j * 0x60970000U;
        acc = n;
        sum += d + acc;
    }
    out[0] = acc;
    out[1] = sum;
}

std::wstring base64_bytes(const BYTE* data, size_t size) {
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring result;
    result.reserve(((size + 2) / 3) * 4);
    for (size_t index = 0; index < size; index += 3) {
        std::uint32_t value = static_cast<std::uint32_t>(data[index]) << 16;
        if (index + 1 < size) {
            value |= static_cast<std::uint32_t>(data[index + 1]) << 8;
        }
        if (index + 2 < size) {
            value |= data[index + 2];
        }
        result.push_back(static_cast<wchar_t>(alphabet[(value >> 18) & 63]));
        result.push_back(static_cast<wchar_t>(alphabet[(value >> 12) & 63]));
        result.push_back(index + 1 < size
                             ? static_cast<wchar_t>(alphabet[(value >> 6) & 63])
                             : L'=');
        result.push_back(index + 2 < size
                             ? static_cast<wchar_t>(alphabet[value & 63])
                             : L'=');
    }
    return result;
}

std::wstring hash_from_words(const std::vector<std::uint16_t>& words) {
    if (words.empty()) {
        return {};
    }
    std::vector<BYTE> bytes(words.size() * 2);
    for (size_t index = 0; index < words.size(); ++index) {
        bytes[index * 2] = static_cast<BYTE>(words[index]);
        bytes[index * 2 + 1] = static_cast<BYTE>(words[index] >> 8);
    }

    std::uint32_t md5[4] = {};
    if (!md5_words(bytes, md5)) {
        return {};
    }

    const int byte_length = static_cast<int>(bytes.size());
    const int dword_length = byte_length >> 2;
    const int mix_count = (byte_length & 4) == 0 ? dword_length : dword_length - 1;

    std::vector<std::uint32_t> dwords((words.size() + 1) / 2);
    for (size_t index = 0; index < dwords.size(); ++index) {
        const std::uint32_t low = words[index * 2];
        const std::uint32_t high =
            index * 2 + 1 < words.size() ? words[index * 2 + 1] : 0U;
        dwords[index] = low | (high << 16);
    }

    std::uint32_t first_pair[2] = {};
    std::uint32_t second_pair[2] = {};
    if (mix_count >= 2) {
        constexpr std::uint32_t seed_a[4] = { 0x69FB0000U, 0x79F8A395U, 0x3CE8EC25U,
                                              0x10FA9605U };
        constexpr std::uint32_t seed_b[4] = { 0x12CEB96DU, 0x2B890000U, 0x5B9F0000U,
                                              0x2C7C6901U };
        mix_a(dwords, mix_count, md5, seed_a, first_pair);
        mix_b(dwords, mix_count, md5, seed_b, second_pair);
    }

    BYTE result[8] = {};
    const std::uint32_t low = first_pair[0] ^ second_pair[0];
    const std::uint32_t high = first_pair[1] ^ second_pair[1];
    std::memcpy(result, &low, sizeof(low));
    std::memcpy(result + 4, &high, sizeof(high));
    return base64_bytes(result, sizeof(result));
}

int machine_class_for(const std::wstring& machine_id) {
    if (machine_id.empty()) {
        return 0;
    }
    return static_cast<int>(machine_id.back()) % 3;
}

std::wstring read_windows_file_string(const std::wstring& path, const wchar_t* needle) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    LARGE_INTEGER length{};
    if (GetFileSizeEx(file, &length) == FALSE || length.QuadPart <= 0) {
        CloseHandle(file);
        return {};
    }
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (mapping == nullptr) {
        CloseHandle(file);
        return {};
    }
    const auto* view = static_cast<const wchar_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    std::wstring result;
    if (view != nullptr) {
        const size_t count = static_cast<size_t>(length.QuadPart) / sizeof(wchar_t);
        const size_t needle_length = wcslen(needle);
        for (size_t start = 0; start + needle_length <= count; ++start) {
            bool matches = true;
            for (size_t offset = 0; offset < needle_length; ++offset) {
                wchar_t left = view[start + offset];
                wchar_t right = needle[offset];
                if (left >= L'a' && left <= L'z') {
                    left = static_cast<wchar_t>(left - 32);
                }
                if (right >= L'a' && right <= L'z') {
                    right = static_cast<wchar_t>(right - 32);
                }
                if (left != right) {
                    matches = false;
                    break;
                }
            }
            if (!matches) {
                continue;
            }
            size_t begin = start;
            while (begin > 0 && view[begin - 1] != L'\0') {
                --begin;
            }
            size_t end = start;
            while (end < count && view[end] != L'\0') {
                ++end;
            }
            if (end > begin && end - begin <= 512 && end - begin >= 40) {
                result.assign(view + begin, view + end);
            }
            break;
        }
        UnmapViewOfFile(view);
    }
    CloseHandle(mapping);
    CloseHandle(file);
    return result;
}

std::wstring find_salt(int machine_class) {
    const int clamped = machine_class < 0 || machine_class > 2 ? 0 : machine_class;
    wchar_t windows_directory[MAX_PATH] = {};
    if (GetWindowsDirectoryW(windows_directory, MAX_PATH) == 0) {
        return {};
    }
    const std::wstring base(windows_directory);
    for (const wchar_t* name : { L"\\System32\\windows.storage.dll",
                                 L"\\System32\\shell32.dll" }) {
        const std::wstring salt =
            read_windows_file_string(base + name, kSaltGuid[clamped]);
        if (!salt.empty()) {
            return salt;
        }
    }
    return {};
}

EncodeFunction find_encoder() {
#if !defined(_M_X64)
    return nullptr;
#else
    wchar_t system_directory[MAX_PATH] = {};
    if (GetSystemDirectoryW(system_directory, MAX_PATH) == 0) {
        return nullptr;
    }
    const std::wstring path =
        std::wstring(system_directory) + L"\\Windows.Internal.OpenWithHost.dll";
    HMODULE module = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module == nullptr) {
        return nullptr;
    }
    const auto* base = reinterpret_cast<const BYTE*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) {
        return nullptr;
    }
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) {
        return nullptr;
    }
    const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
    const BYTE* text = nullptr;
    size_t text_size = 0;
    for (WORD index = 0; index < nt->FileHeader.NumberOfSections; ++index) {
        if (std::memcmp(section[index].Name, ".text", 5) == 0) {
            text = base + section[index].VirtualAddress;
            text_size = section[index].Misc.VirtualSize;
            break;
        }
    }
    if (text == nullptr) {
        return nullptr;
    }
    static constexpr BYTE signature[] = {
        0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
        0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24, 0x90, 0xD8, 0xFF, 0xFF,
    };
    for (size_t index = 0; index + sizeof(signature) <= text_size; ++index) {
        if (std::memcmp(text + index, signature, sizeof(signature)) == 0) {
            return reinterpret_cast<EncodeFunction>(
                const_cast<BYTE*>(text + index));
        }
    }
    return nullptr;
#endif
}

bool encode_words(const MachineContext& context, const std::wstring& canonical,
                  std::vector<std::uint16_t>& words) {
    if (context.encode == nullptr) {
        return false;
    }
    std::wstring lowered = canonical;
    ascii_lower(lowered);
    EncodeOutput output{ nullptr, -1, -1 };
    context.encode(lowered.c_str(), static_cast<int>(lowered.size()), &output);
    if (output.data == nullptr) {
        return false;
    }
    const auto* data = static_cast<const std::uint16_t*>(output.data);
    if (output.count >= 0) {
        if (static_cast<size_t>(output.count) > kMaxEncodedWords) {
            CoTaskMemFree(output.data);
            return false;
        }
        words.assign(data, data + static_cast<size_t>(output.count) + 1);
    } else {
        for (size_t index = 0; index < kMaxEncodedWords; ++index) {
            words.push_back(data[index]);
            if (data[index] == 0) {
                break;
            }
        }
    }
    CoTaskMemFree(output.data);
    return !words.empty();
}

std::wstring compute_latest_hash(const MachineContext& context, const std::wstring& extension,
                                 const std::wstring& prog_id, FILETIME write_time) {
    if (!context.latest_ready) {
        return {};
    }
    std::uint64_t ticks = filetime_ticks(write_time);
    ticks -= ticks % kMillisecondTicks;
    const std::wstring timestamp = timestamp_text(ticks);
    std::wstring canonical;
    switch (context.machine_class) {
    case 0:
        canonical = context.salt + extension + timestamp + context.machine_id + prog_id +
                    context.sid;
        break;
    case 1:
        canonical = context.salt + timestamp + extension + context.sid + context.machine_id +
                    prog_id;
        break;
    default:
        canonical = context.sid + timestamp + context.salt + extension + context.machine_id +
                    prog_id;
        break;
    }
    std::vector<std::uint16_t> words;
    if (!encode_words(context, canonical, words)) {
        return {};
    }
    return hash_from_words(words);
}

std::wstring compute_legacy_hash(const MachineContext& context, const std::wstring& extension,
                                 const std::wstring& prog_id, std::uint64_t minute) {
    std::wstring canonical = extension + context.sid + prog_id + timestamp_text(minute) +
                             kUserExperience;
    ascii_lower(canonical);
    std::vector<std::uint16_t> words;
    words.reserve(canonical.size() + 1);
    for (const wchar_t character : canonical) {
        words.push_back(static_cast<std::uint16_t>(character));
    }
    words.push_back(0);
    return hash_from_words(words);
}

bool latest_entry_matches(const MachineContext& context, const std::wstring& extension) {
    const std::wstring latest =
        std::wstring(kFileExtsRoot) + L"\\" + extension + L"\\" + kUserChoiceLatest;
    std::wstring prog_id;
    std::wstring hash;
    if (!read_string(HKEY_CURRENT_USER, latest + L"\\ProgId", kProgIdValue, prog_id) ||
        prog_id.empty() || !read_string(HKEY_CURRENT_USER, latest, kHashValue, hash) ||
        hash.empty()) {
        return false;
    }
    FILETIME write_time{};
    if (!query_write_time(latest + L"\\ProgId", write_time)) {
        return false;
    }
    return compute_latest_hash(context, extension, prog_id, write_time) == hash;
}

bool verify_existing_hashes(MachineContext& context, std::wstring& reason) {
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kFileExtsRoot, 0, KEY_READ, &root) !=
        ERROR_SUCCESS) {
        reason = core::tr(L"Windows has no existing file association choices to verify.");
        return false;
    }
    int checked = 0;
    int matched = 0;
    for (DWORD index = 0;; ++index) {
        wchar_t extension[256] = {};
        DWORD length = static_cast<DWORD>(std::size(extension));
        const LSTATUS status =
            RegEnumKeyExW(root, index, extension, &length, nullptr, nullptr, nullptr, nullptr);
        if (status == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (status != ERROR_SUCCESS) {
            break;
        }
        const std::wstring latest =
            std::wstring(kFileExtsRoot) + L"\\" + extension + L"\\" + kUserChoiceLatest;
        std::wstring prog_id;
        std::wstring hash;
        if (!read_string(HKEY_CURRENT_USER, latest + L"\\ProgId", kProgIdValue, prog_id) ||
            prog_id.empty() || !read_string(HKEY_CURRENT_USER, latest, kHashValue, hash) ||
            hash.empty()) {
            continue;
        }
        FILETIME write_time{};
        if (!query_write_time(latest + L"\\ProgId", write_time)) {
            continue;
        }
        ++checked;
        if (compute_latest_hash(context, extension, prog_id, write_time) == hash) {
            ++matched;
        }
    }
    RegCloseKey(root);
    if (checked == 0) {
        reason = core::tr(L"Windows has no existing file association choices to verify.");
        return false;
    }
    if (matched == 0) {
        reason = core::tr(L"Windows uses a file association format this build cannot verify.");
        return false;
    }
    return true;
}

int read_hash_version(const std::wstring& sid) {
    const std::wstring path =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\SystemProtectedUserData\\" + sid +
        L"\\AnyoneRead\\AppDefaults";
    DWORD version = 0;
    if (!read_dword(HKEY_LOCAL_MACHINE, path, L"HashVersion", version)) {
        return 0;
    }
    return static_cast<int>(version);
}

void initialize_context(MachineContext& context) {
    context.sid = current_sid();
    if (context.sid.empty()) {
        context.reason = core::tr(L"Windows did not provide the current user identity.");
        return;
    }
    context.scheme_version = read_hash_version(context.sid);
    if (context.scheme_version > 1) {
        context.reason =
            core::tr(L"This Windows build uses a newer file association format.");
        return;
    }
    if (!md5_available()) {
        context.reason = core::tr(L"Windows did not provide the association hash support.");
        return;
    }
    if (context.scheme_version == 0) {
        return;
    }

    std::wstring machine_id;
    if (!read_string(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\SQMClient", L"MachineId",
                     machine_id) ||
        machine_id.empty()) {
        context.reason = core::tr(L"Windows did not provide the machine identity.");
        return;
    }
    if (machine_id.front() == L'{') {
        machine_id.erase(0, 1);
    }
    if (!machine_id.empty() && machine_id.back() == L'}') {
        machine_id.pop_back();
    }
    context.machine_id = machine_id;
    context.machine_class = machine_class_for(machine_id);
    context.salt = find_salt(context.machine_class);
    if (context.salt.empty()) {
        context.reason = core::tr(L"Windows did not provide the association salt.");
        return;
    }
    context.encode = find_encoder();
    if (context.encode == nullptr) {
        context.reason =
            core::tr(L"Windows did not provide the association encoder on this build.");
        return;
    }
    context.latest_ready = true;
    std::wstring reason;
    if (!verify_existing_hashes(context, reason)) {
        context.latest_ready = false;
        context.reason = reason;
    }
}

const MachineContext& context() {
    static MachineContext instance;
    static std::once_flag once;
    std::call_once(once, [] { initialize_context(instance); });
    return instance;
}

bool write_latest_choice(const MachineContext& context, const std::wstring& extension,
                         const std::wstring& prog_id, std::wstring& error) {
    if (!context.latest_ready) {
        error = core::tr(L"Windows did not provide the association encoder on this build.");
        return false;
    }
    const std::wstring base =
        std::wstring(kFileExtsRoot) + L"\\" + extension + L"\\" + kUserChoiceLatest;
    const std::wstring prog_path = base + L"\\ProgId";

    RegDeleteTreeW(HKEY_CURRENT_USER, prog_path.c_str());
    HKEY prog_key = nullptr;
    if (!create_key(prog_path, prog_key)) {
        error = core::tr(L"Windows did not allow the file association change.");
        return false;
    }
    bool ok = write_string(prog_key, kProgIdValue, prog_id);
    FILETIME write_time{};
    if (ok) {
        ok = query_write_time(prog_path, write_time);
    }
    RegCloseKey(prog_key);
    if (!ok) {
        RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
        error = core::tr(L"Windows did not allow the file association change.");
        return false;
    }

    const std::wstring hash = compute_latest_hash(context, extension, prog_id, write_time);
    if (hash.empty()) {
        RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
        error = core::tr(L"Windows did not provide a valid file association hash.");
        return false;
    }

    HKEY parent = nullptr;
    if (!create_key(base, parent)) {
        RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
        error = core::tr(L"Windows did not allow the file association change.");
        return false;
    }
    ok = write_string(parent, kHashValue, hash) &&
         write_string(parent, kProgIdValue, prog_id);
    RegCloseKey(parent);
    if (!ok) {
        RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
        error = core::tr(L"Windows did not allow the file association change.");
        return false;
    }

    std::wstring stored_hash;
    std::wstring stored_prog_id;
    FILETIME stored_time{};
    if (!read_string(HKEY_CURRENT_USER, base, kHashValue, stored_hash) ||
        !read_string(HKEY_CURRENT_USER, prog_path, kProgIdValue, stored_prog_id) ||
        !query_write_time(prog_path, stored_time) || stored_hash != hash ||
        stored_prog_id != prog_id ||
        compute_latest_hash(context, extension, prog_id, stored_time) != hash) {
        RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
        error = core::tr(L"Windows rejected the file association change.");
        return false;
    }
    return true;
}

bool write_legacy_choice(const MachineContext& context, const std::wstring& extension,
                         const std::wstring& prog_id, std::wstring& error) {
    if (context.sid.empty()) {
        error = core::tr(L"Windows did not provide the current user identity.");
        return false;
    }
    const std::wstring path =
        std::wstring(kFileExtsRoot) + L"\\" + extension + L"\\" + kUserChoice;
    for (int attempt = 0; attempt < 3; ++attempt) {
        FILETIME now{};
        GetSystemTimeAsFileTime(&now);
        const std::uint64_t ticks = filetime_ticks(now);
        const std::uint64_t minute = ticks - ticks % kMinuteTicks;
        const std::wstring hash =
            compute_legacy_hash(context, extension, prog_id, minute);
        if (hash.empty()) {
            error = core::tr(L"Windows did not provide a valid file association hash.");
            return false;
        }

        RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
        HKEY key = nullptr;
        if (!create_key(path, key)) {
            error = core::tr(L"Windows did not allow the file association change.");
            return false;
        }
        const bool ok = write_string(key, kHashValue, hash) &&
                        write_string(key, kProgIdValue, prog_id);
        RegCloseKey(key);
        if (!ok) {
            RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
            error = core::tr(L"Windows did not allow the file association change.");
            return false;
        }

        FILETIME written{};
        if (!query_write_time(path, written)) {
            error = core::tr(L"Windows did not write the file association change.");
            return false;
        }
        const std::uint64_t written_ticks = filetime_ticks(written);
        const std::uint64_t written_minute =
            written_ticks - written_ticks % kMinuteTicks;
        if (written_minute == minute) {
            std::wstring stored;
            if (read_string(HKEY_CURRENT_USER, path, kProgIdValue, stored) &&
                stored == prog_id) {
                return true;
            }
            error = core::tr(L"Windows rejected the file association change.");
            return false;
        }
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, path.c_str());
    error = core::tr(L"Windows rejected the file association change.");
    return false;
}

std::wstring data_directory() {
    PWSTR known = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &known)) ||
        known == nullptr) {
        return {};
    }
    std::wstring path(known);
    CoTaskMemFree(known);
    path += L"\\UnforgettableView";
    std::error_code error;
    std::filesystem::create_directories(path, error);
    return path;
}

std::wstring backup_path() {
    const std::wstring directory = data_directory();
    return directory.empty() ? std::wstring() : directory + L"\\" + kBackupFileName;
}

void read_previous_choice(BackupEntry& entry) {
    const std::wstring latest =
        std::wstring(kFileExtsRoot) + L"\\" + entry.extension + L"\\" + kUserChoiceLatest;
    std::wstring previous;
    if (!read_string(HKEY_CURRENT_USER, latest, kProgIdValue, previous) ||
        previous.empty()) {
        previous.clear();
        read_string(HKEY_CURRENT_USER, latest + L"\\ProgId", kProgIdValue, previous);
    }
    entry.latest = std::move(previous);

    const std::wstring legacy =
        std::wstring(kFileExtsRoot) + L"\\" + entry.extension + L"\\" + kUserChoice;
    std::wstring legacy_prog_id;
    read_string(HKEY_CURRENT_USER, legacy, kProgIdValue, legacy_prog_id);
    entry.legacy = std::move(legacy_prog_id);
}

bool write_backup(const std::vector<BackupEntry>& entries) {
    const std::wstring path = backup_path();
    if (path.empty()) {
        return false;
    }
    DeleteFileW(path.c_str());
    bool ok = WritePrivateProfileStringW(L"meta", L"version", kBackupVersion, path.c_str()) !=
              FALSE;
    for (const BackupEntry& entry : entries) {
        ok = WritePrivateProfileStringW(L"latest", entry.extension.c_str(),
                                        entry.latest.c_str(), path.c_str()) != FALSE &&
             ok;
        ok = WritePrivateProfileStringW(L"legacy", entry.extension.c_str(),
                                        entry.legacy.c_str(), path.c_str()) != FALSE &&
             ok;
    }
    WritePrivateProfileStringW(nullptr, nullptr, nullptr, path.c_str());
    if (!ok) {
        DeleteFileW(path.c_str());
    }
    return ok;
}

std::vector<BackupEntry> read_backup() {
    const std::wstring path = backup_path();
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return {};
    }
    wchar_t version[8] = {};
    if (GetPrivateProfileStringW(L"meta", L"version", L"", version,
                                 static_cast<DWORD>(std::size(version)), path.c_str()) == 0) {
        return {};
    }
    std::vector<BackupEntry> entries;
    for (const std::wstring_view extension : supported_extensions()) {
        BackupEntry entry;
        entry.extension = std::wstring(extension);
        wchar_t buffer[512] = {};
        GetPrivateProfileStringW(L"latest", entry.extension.c_str(), L"", buffer,
                                 static_cast<DWORD>(std::size(buffer)), path.c_str());
        entry.latest = buffer;
        std::fill(std::begin(buffer), std::end(buffer), L'\0');
        GetPrivateProfileStringW(L"legacy", entry.extension.c_str(), L"", buffer,
                                 static_cast<DWORD>(std::size(buffer)), path.c_str());
        entry.legacy = buffer;
        entries.push_back(std::move(entry));
    }
    return entries;
}

bool restore_latest(const MachineContext& context, const BackupEntry& entry,
                    std::wstring& error) {
    const std::wstring base =
        std::wstring(kFileExtsRoot) + L"\\" + entry.extension + L"\\" + kUserChoiceLatest;
    if (entry.latest.empty()) {
        if (!delete_tree(base) || key_exists(base)) {
            error = core::tr(L"Windows did not allow the file association change.");
            return false;
        }
        return true;
    }
    return write_latest_choice(context, entry.extension, entry.latest, error);
}

bool restore_legacy(const MachineContext& context, const BackupEntry& entry,
                    std::wstring& error) {
    const std::wstring path =
        std::wstring(kFileExtsRoot) + L"\\" + entry.extension + L"\\" + kUserChoice;
    if (entry.legacy.empty()) {
        if (!delete_tree(path) || key_exists(path)) {
            error = core::tr(L"Windows did not allow the file association change.");
            return false;
        }
        return true;
    }
    return write_legacy_choice(context, entry.extension, entry.legacy, error);
}

} // namespace

bool defaults_supported(std::wstring& reason) {
    const MachineContext& machine = context();
    reason = machine.reason;
    return reason.empty();
}

bool has_previous_defaults() {
    return !read_backup().empty();
}

DefaultsReport apply_defaults_for_all() {
    DefaultsReport report;
    const auto extensions = supported_extensions();
    report.total = static_cast<int>(extensions.size());

    std::wstring reason;
    if (!defaults_supported(reason)) {
        report.error = std::move(reason);
        return report;
    }
    report.supported = true;
    const MachineContext& machine = context();

    std::vector<BackupEntry> previous;
    previous.reserve(extensions.size());
    bool needs_backup = false;
    for (const std::wstring_view extension : extensions) {
        BackupEntry entry;
        entry.extension = std::wstring(extension);
        read_previous_choice(entry);
        const std::wstring& effective =
            entry.latest.empty() ? entry.legacy : entry.latest;
        if (effective != kFileProgId) {
            needs_backup = true;
        }
        previous.push_back(std::move(entry));
    }
    if (needs_backup && !write_backup(previous)) {
        report.error = core::tr(L"Windows did not allow saving the previous defaults.");
        return report;
    }

    const std::wstring prog_id(kFileProgId);
    for (const std::wstring_view extension : extensions) {
        std::wstring error;
        bool latest_ok = true;
        bool legacy_ok = true;
        if (machine.latest_ready) {
            latest_ok = write_latest_choice(machine, std::wstring(extension), prog_id, error);
        }
        legacy_ok = write_legacy_choice(machine, std::wstring(extension), prog_id, error);
        const bool required =
            machine.scheme_version == 0 ? legacy_ok : latest_ok;
        if (required) {
            ++report.applied;
        } else {
            report.failed_extensions.push_back(std::wstring(extension));
        }
    }
    return report;
}

DefaultsReport restore_previous_defaults() {
    DefaultsReport report;
    const auto extensions = supported_extensions();
    report.total = static_cast<int>(extensions.size());

    std::wstring reason;
    if (!defaults_supported(reason)) {
        report.error = std::move(reason);
        return report;
    }
    report.supported = true;
    const MachineContext& machine = context();

    const std::vector<BackupEntry> backup = read_backup();
    if (backup.empty()) {
        report.error = core::tr(L"No previous defaults were saved.");
        return report;
    }

    for (const BackupEntry& entry : backup) {
        std::wstring error;
        bool latest_ok = true;
        bool legacy_ok = true;
        if (machine.latest_ready) {
            latest_ok = restore_latest(machine, entry, error);
        }
        legacy_ok = restore_legacy(machine, entry, error);
        const bool required =
            machine.scheme_version == 0 ? legacy_ok : latest_ok;
        if (required) {
            ++report.applied;
        } else {
            report.failed_extensions.push_back(entry.extension);
        }
    }

    if (report.failed_extensions.empty()) {
        const std::wstring path = backup_path();
        if (!path.empty()) {
            DeleteFileW(path.c_str());
        }
    }
    return report;
}

} // namespace uf::platform
