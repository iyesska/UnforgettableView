#pragma once

#include <span>
#include <string>
#include <string_view>

namespace uf::platform {

/// ProgID registered for media files. Kept here so the association writer and
/// the shell registration cannot drift apart.
inline constexpr std::wstring_view kFileProgId = L"UnforgettableView.File";

/// Every extension the viewer registers and can claim, in the order Windows
/// lists them under Default apps.
[[nodiscard]] std::span<const std::wstring_view> supported_extensions();

/// Registers the viewer as a per-user handler: ProgID, Open With entries for
/// every supported extension, RegisteredApplications capabilities and the
/// Explorer context menu. Existing UserChoice defaults are never forced; the
/// legacy Software\Classes defaults are written so the viewer appears in the
/// Open With list.
bool register_shell_integration(const std::wstring& executable,
                                const std::wstring& open_label,
                                const std::wstring& folder_label, std::wstring& error);

/// Removes everything register_shell_integration added.
bool unregister_shell_integration(std::wstring& error);

/// Opens the Windows "Default apps" page so the user can pick the viewer.
void open_default_apps_settings();

} // namespace uf::platform
