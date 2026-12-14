#include "app/main_window.h"

#include "core/text/localization.h"
#include "core/storage/settings.h"
#include "platform/windows/shell_integration.h"

#include <windows.h>
#include <shellapi.h>
#include <shobjidl.h>

#include <string>

namespace {

constexpr wchar_t kAppUserModelId[] = L"iyesska.UnforgettableView";

void show_message(const std::wstring& title, const std::wstring& text, UINT flags) {
    MessageBoxW(nullptr, text.c_str(), title.c_str(), flags);
}

std::wstring usage_text() {
    return L"UnforgettableView\n\n"
           L"Usage: UnforgettableView.exe [options] [file or folder]\n\n"
           L"  --screenshot <path>       Save a window screenshot and exit\n"
           L"  --screenshot-delay <ms>   Wait before taking the screenshot (default 700)\n"
           L"  --dark                    Use the dark theme for this launch\n"
           L"  --light                   Use the light theme for this launch\n"
           L"  --english                 Use English for this launch\n"
           L"  --spanish                 Use Spanish for this launch\n"
           L"  --info                    Open the information panel for this launch\n"
           L"  --register                Register Open with and the Explorer menu\n"
           L"  --unregister              Remove the file handler registration\n"
           L"  --silent                  Do not show a message after --register/--unregister\n"
           L"  --help                    Show this message\n"
           L"  --version                 Show the version\n";
}

bool starts_with(std::wstring_view value, std::wstring_view prefix) {
    return value.size() >= prefix.size() &&
           value.compare(0, prefix.size(), prefix) == 0;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    SetCurrentProcessExplicitAppUserModelID(kAppUserModelId);

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    uf::app::StartupOptions options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool show_usage = false;
    bool show_version = false;
    bool register_handler = false;
    bool unregister_handler = false;
    bool silent = false;
    std::wstring parse_error;

    for (int index = 1; argv != nullptr && index < argc; ++index) {
        const std::wstring_view argument(argv[index]);
        if (argument == L"--help" || argument == L"-h" || argument == L"/?") {
            show_usage = true;
        } else if (argument == L"--version" || argument == L"-v") {
            show_version = true;
        } else if (argument == L"--dark") {
            options.force_dark = true;
        } else if (argument == L"--light") {
            options.force_light = true;
        } else if (argument == L"--english") {
            options.force_english = true;
        } else if (argument == L"--spanish") {
            options.force_spanish = true;
        } else if (argument == L"--info") {
            options.show_info = true;
        } else if (argument == L"--register") {
            register_handler = true;
        } else if (argument == L"--unregister") {
            unregister_handler = true;
        } else if (argument == L"--silent") {
            silent = true;
        } else if (argument == L"--screenshot") {
            if (index + 1 >= argc) {
                parse_error = L"--screenshot needs a file path.";
            } else {
                options.screenshot_path = argv[++index];
            }
        } else if (argument == L"--screenshot-delay") {
            if (index + 1 >= argc) {
                parse_error = L"--screenshot-delay needs a number of milliseconds.";
            } else {
                options.screenshot_delay_ms = _wtoi(argv[++index]);
                if (options.screenshot_delay_ms < 120) {
                    options.screenshot_delay_ms = 120;
                }
            }
        } else if (!argument.empty() && argument.front() == L'-') {
            parse_error = L"Unknown option: " + std::wstring(argument);
        } else if (options.initial_path.empty()) {
            options.initial_path = argument;
        }
    }

    int exit_code = 0;
    options.launched_without_arguments = argc <= 1;
    if (argv != nullptr) {
        LocalFree(argv);
    }

    if (!parse_error.empty()) {
        show_message(L"UnforgettableView", parse_error + L"\n\n" + usage_text(),
                     MB_OK | MB_ICONWARNING);
        exit_code = 2;
    } else if (show_usage) {
        show_message(L"UnforgettableView", usage_text(), MB_OK | MB_ICONINFORMATION);
    } else if (show_version) {
        show_message(L"UnforgettableView", L"UnforgettableView " UF_VERSION,
                     MB_OK | MB_ICONINFORMATION);
    } else if (register_handler || unregister_handler) {
        uf::core::Settings settings =
            uf::core::load_settings(uf::core::default_settings_path());
        if (options.force_english) {
            settings.language = uf::core::Language::English;
        } else if (options.force_spanish) {
            settings.language = uf::core::Language::Spanish;
        }
        uf::core::set_language(settings.language);
        wchar_t module[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, module, MAX_PATH);
        std::wstring error;
        bool ok = false;
        if (register_handler) {
            ok = uf::platform::register_shell_integration(
                module, uf::core::tr(L"Open with UnforgettableView"),
                uf::core::tr(L"Open folder in UnforgettableView"), error);
            if (!ok && error.empty()) {
                error = uf::core::tr(L"Windows could not record the file handler.");
            }
        } else {
            ok = uf::platform::unregister_shell_integration(error);
            if (!ok && error.empty()) {
                error = uf::core::tr(L"Windows could not remove the file handler.");
            }
        }
        if (!silent) {
            if (ok) {
                show_message(uf::core::tr(L"File associations"),
                             register_handler
                                 ? uf::core::tr(L"UnforgettableView is now available in Open "
                                                L"with and the Explorer context menu.")
                                 : uf::core::tr(L"The file handler was removed."),
                             MB_OK | MB_ICONINFORMATION);
            } else {
                show_message(uf::core::tr(L"File associations"), error,
                             MB_OK | MB_ICONERROR);
            }
        }
        exit_code = ok ? 0 : 1;
    } else {
        uf::app::MainWindow window;
        std::wstring error;
        if (!window.Create(instance, std::move(options), show_command, error)) {
            show_message(uf::core::tr(L"UnforgettableView could not start."), error,
                         MB_OK | MB_ICONERROR);
            exit_code = 1;
        } else {
            exit_code = window.Run();
        }
    }

    if (SUCCEEDED(com_result)) {
        CoUninitialize();
    }
    return exit_code;
}
