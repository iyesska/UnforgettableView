#pragma once

#include <string>
#include <vector>

namespace uf::platform {

/// Result of a bulk default-app operation. `supported` reports whether this
/// Windows build exposes the per-user association keys the viewer writes;
/// `failed_extensions` lists only the types that could not be claimed.
struct DefaultsReport {
    bool supported = false;
    int total = 0;
    int applied = 0;
    std::vector<std::wstring> failed_extensions;
    std::wstring error;
};

/// Checks, without changing anything, whether the viewer can claim the per-user
/// defaults on this machine. On Windows 11 this verifies the association hash
/// against an existing Windows-written choice before trusting the writer.
[[nodiscard]] bool defaults_supported(std::wstring& reason);

/// Claims every extension returned by supported_extensions() for the viewer.
/// Before the first change it records the previous choices so the user can undo
/// the operation from the More menu.
[[nodiscard]] DefaultsReport apply_defaults_for_all();

/// True when apply_defaults_for_all() saved the choices it replaced.
[[nodiscard]] bool has_previous_defaults();

/// Restores the choices recorded by the last apply_defaults_for_all().
[[nodiscard]] DefaultsReport restore_previous_defaults();

} // namespace uf::platform
