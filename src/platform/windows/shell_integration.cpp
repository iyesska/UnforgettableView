#include "platform/windows/shell_integration.h"

#include "core/text/localization.h"

#include <windows.h>
#include <shellapi.h>

#include <array>
#include <string_view>

namespace uf::platform {
namespace {

constexpr wchar_t kApplicationKey[] = L"Software\\iyesska\\UnforgettableView";
constexpr wchar_t kCapabilitiesKey[] =
    L"Software\\iyesska\\UnforgettableView\\Capabilities";
constexpr wchar_t kRegisteredApplications[] = L"Software\\RegisteredApplications";
constexpr wchar_t kApplicationName[] = L"UnforgettableView";

constexpr std::array<std::wstring_view, 37> kExtensions{
    L".jpg",  L".jpeg", L".png",  L".gif",  L".webp", L".bmp",  L".tif",
    L".tiff", L".ico",  L".avif", L".heic", L".jxl",  L".mp4",  L".m4v",
    L".mkv",  L".webm", L".mov",  L".avi",  L".wmv",  L".flv",  L".mpg",
    L".mpeg", L".ts",   L".m2ts", L".ogv",  L".mp3",  L".wav",  L".flac",
    L".ogg",  L".oga",  L".m4a",  L".aac",  L".opus", L".wma",  L".mp2",
    L".mts",  L".3gp",
};

bool set_value(HKEY key, const wchar_t* name, const std::wstring& value,
               DWORD type = REG_SZ) {
    const DWORD bytes =
        value.empty() ? 0 : static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    return RegSetValueExW(key, name, 0, type,
                          value.empty() ? nullptr
                                        : reinterpret_cast<const BYTE*>(value.c_str()),
                          bytes) == ERROR_SUCCESS;
}

bool create_key(HKEY root, const std::wstring& path, HKEY& key) {
    return RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_READ | KEY_WRITE, nullptr,
                           &key, nullptr) == ERROR_SUCCESS;
}

std::wstring quote(const std::wstring& value) {
    return L"\"" + value + L"\"";
}

bool write_shell_command(const std::wstring& key_path, const std::wstring& verb,
                         const std::wstring& label, const std::wstring& executable) {
    const std::wstring base = L"Software\\Classes\\" + key_path + L"\\shell\\" + verb;
    HKEY key = nullptr;
    if (!create_key(HKEY_CURRENT_USER, base, key)) {
        return false;
    }
    bool ok = set_value(key, L"MUIVerb", label) && set_value(key, L"Icon", quote(executable));
    RegCloseKey(key);

    HKEY command = nullptr;
    if (!create_key(HKEY_CURRENT_USER, base + L"\\command", command)) {
        return false;
    }
    ok = set_value(command, nullptr, quote(executable) + L" \"%1\"") && ok;
    RegCloseKey(command);
    return ok;
}

void remove_value(HKEY root, const std::wstring& path, const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_SET_VALUE, &key) == ERROR_SUCCESS) {
        RegDeleteValueW(key, name);
        RegCloseKey(key);
    }
}

void remove_tree(HKEY root, const std::wstring& path) {
    RegDeleteTreeW(root, path.c_str());
}

bool extension_default_matches(const std::wstring& extension) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      (L"Software\\Classes\\" + extension).c_str(), 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    wchar_t buffer[128] = {};
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    const bool matches =
        RegQueryValueExW(key, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(buffer),
                         &size) == ERROR_SUCCESS &&
        type == REG_SZ && _wcsicmp(buffer, kFileProgId.data()) == 0;
    RegCloseKey(key);
    return matches;
}

void claim_extension_default(HKEY extension_key) {
    wchar_t existing[512] = {};
    DWORD size = sizeof(existing);
    DWORD type = 0;
    const LSTATUS status =
        RegQueryValueExW(extension_key, nullptr, nullptr, &type,
                         reinterpret_cast<BYTE*>(existing), &size);
    const bool have_value =
        (status == ERROR_SUCCESS || status == ERROR_MORE_DATA) && existing[0] != L'\0';
    // Never overwrite another application's per-user default; adding the ProgID
    // to OpenWithProgids is enough to appear in the Open with list.
    if (!have_value || _wcsicmp(existing, kFileProgId.data()) == 0) {
        set_value(extension_key, nullptr, std::wstring(kFileProgId));
    }
}

} // namespace

std::span<const std::wstring_view> supported_extensions() {
    return kExtensions;
}

bool register_shell_integration(const std::wstring& executable,
                                const std::wstring& open_label,
                                const std::wstring& folder_label, std::wstring& error) {
    if (executable.empty()) {
        error = core::tr(L"The application path is unavailable.");
        return false;
    }
    const std::wstring quoted_executable = quote(executable);

    HKEY prog_id = nullptr;
    if (!create_key(HKEY_CURRENT_USER,
                    std::wstring(L"Software\\Classes\\") + std::wstring(kFileProgId),
                    prog_id)) {
        error = core::tr(L"Windows could not record the file handler.");
        return false;
    }
    bool ok = set_value(prog_id, nullptr, L"Media file") &&
              set_value(prog_id, L"FriendlyTypeName", L"UnforgettableView media file") &&
              set_value(prog_id, L"AppUserModelID", L"iyesska.UnforgettableView");
    RegCloseKey(prog_id);

    HKEY icon = nullptr;
    if (create_key(HKEY_CURRENT_USER,
                   std::wstring(L"Software\\Classes\\") + std::wstring(kFileProgId) +
                       L"\\DefaultIcon",
                   icon)) {
        ok = set_value(icon, nullptr, quoted_executable + L",0") && ok;
        RegCloseKey(icon);
    }

    HKEY command = nullptr;
    if (create_key(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") +
                                          std::wstring(kFileProgId) +
                                          L"\\shell\\open\\command",
                   command)) {
        ok = set_value(command, nullptr, quoted_executable + L" \"%1\"") && ok;
        RegCloseKey(command);
    }

    HKEY registered = nullptr;
    if (create_key(HKEY_CURRENT_USER, kRegisteredApplications, registered)) {
        ok = set_value(registered, kApplicationName, kCapabilitiesKey) && ok;
        RegCloseKey(registered);
    }

    HKEY capabilities = nullptr;
    if (create_key(HKEY_CURRENT_USER, kCapabilitiesKey, capabilities)) {
        ok = set_value(capabilities, L"ApplicationName", kApplicationName) &&
             set_value(capabilities, L"ApplicationDescription",
                       core::tr(L"View images, video, GIF and audio with frame-accurate playback.")) &&
             ok;
        RegCloseKey(capabilities);
    }

    for (const std::wstring_view extension : kExtensions) {
        const std::wstring classes = L"Software\\Classes\\" + std::wstring(extension);
        HKEY extension_key = nullptr;
        if (create_key(HKEY_CURRENT_USER, classes, extension_key)) {
            claim_extension_default(extension_key);
            RegCloseKey(extension_key);
        }
        HKEY open_with = nullptr;
        if (create_key(HKEY_CURRENT_USER, classes + L"\\OpenWithProgids", open_with)) {
            ok = set_value(open_with, kFileProgId.data(), L"", REG_NONE) && ok;
            RegCloseKey(open_with);
        }
        HKEY association = nullptr;
        if (create_key(HKEY_CURRENT_USER,
                       std::wstring(kCapabilitiesKey) + L"\\FileAssociations", association)) {
            ok = set_value(association, std::wstring(extension).c_str(),
                           std::wstring(kFileProgId)) &&
                 ok;
            RegCloseKey(association);
        }
    }

    ok = write_shell_command(L"*", L"UnforgettableView", open_label, executable) && ok;
    ok = write_shell_command(L"Directory", L"UnforgettableView", folder_label, executable) && ok;

    if (!ok && error.empty()) {
        error = core::tr(L"Windows could not record the file handler.");
    }
    return ok;
}

bool unregister_shell_integration(std::wstring& error) {
    bool ok = true;
    remove_tree(HKEY_CURRENT_USER,
                std::wstring(L"Software\\Classes\\") + std::wstring(kFileProgId));
    remove_value(HKEY_CURRENT_USER, kRegisteredApplications, kApplicationName);
    remove_tree(HKEY_CURRENT_USER, kApplicationKey);

    for (const std::wstring_view extension : kExtensions) {
        const std::wstring classes = L"Software\\Classes\\" + std::wstring(extension);
        remove_value(HKEY_CURRENT_USER, classes + L"\\OpenWithProgids",
                     kFileProgId.data());
        if (extension_default_matches(std::wstring(extension))) {
            remove_value(HKEY_CURRENT_USER, classes, nullptr);
        }
    }
    remove_tree(HKEY_CURRENT_USER, L"Software\\Classes\\*\\shell\\UnforgettableView");
    remove_tree(HKEY_CURRENT_USER, L"Software\\Classes\\Directory\\shell\\UnforgettableView");
    if (!ok) {
        error = core::tr(L"Windows could not remove the file handler.");
    }
    return ok;
}

void open_default_apps_settings() {
    // Windows 11 accepts the registered app filter and lands on the
    // UnforgettableView page. Older builds ignore the query and open Default
    // apps; ShellExecuteW still succeeds, so keep a generic retry only for a
    // real failure to launch the URI.
    const HINSTANCE result =
        ShellExecuteW(nullptr, L"open",
                      L"ms-settings:defaultapps?registeredAppUser=UnforgettableView",
                      nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32) {
        ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr,
                      SW_SHOWNORMAL);
    }
}

} // namespace uf::platform
