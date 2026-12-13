#include "core/filesystem/media_types.h"
#include "core/storage/settings.h"
#include "core/text/format.h"
#include "core/text/localization.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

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
    using namespace uf;

    CHECK(core::media_kind_for_path(L"photo.JPG") == core::MediaKind::Image);
    CHECK(core::media_kind_for_path(L"clip.mkv") == core::MediaKind::Video);
    CHECK(core::media_kind_for_path(L"loop.gif") == core::MediaKind::Animation);
    CHECK(core::media_kind_for_path(L"track.flac") == core::MediaKind::Audio);
    CHECK(core::media_kind_for_path(L"notes.txt") == core::MediaKind::None);
    CHECK(core::is_image_kind(core::MediaKind::Animation));
    CHECK(core::is_time_based(core::MediaKind::Audio));
    CHECK(core::is_subtitle_path(L"C:\\media\\film.en.SRT"));
    CHECK(core::is_subtitle_path(L"C:\\media\\film.ass"));
    CHECK(core::is_subtitle_path(L"C:\\media\\film.vtt"));
    CHECK(!core::is_subtitle_path(L"C:\\media\\film.mkv"));
    CHECK(!core::is_subtitle_path(L"C:\\media\\film"));
    CHECK(!core::subtitle_dialog_filter().empty());

    CHECK(core::file_name(L"C:\\media\\holiday.png") == L"holiday.png");
    CHECK(core::parent_path(L"C:\\media\\holiday.png") == L"C:\\media");
    CHECK(core::parent_path(L"C:\\holiday.png") == L"C:\\");
    CHECK(core::strip_extension(L"C:\\media\\holiday.png") == L"C:\\media\\holiday");

    CHECK(core::format_duration(0.0) == L"0:00");
    CHECK(core::format_duration(65.4) == L"1:05");
    CHECK(core::format_duration(3661.0) == L"1:01:01");
    CHECK(core::format_timecode(65.4) == L"1:05");
    CHECK(core::format_timecode(-3.0) == L"0:00");
    CHECK(core::format_file_size(0) == L"0 B");
    CHECK(core::format_file_size(1536) == L"1.50 KB");
    CHECK(core::format_decimal(2.5, 1) == L"2.5");
    const std::wstring shortened =
        core::shorten_path(L"C:\\media\\a-very-long-folder-name\\clip.mp4", 24);
    CHECK(shortened.size() <= 24);
    CHECK(shortened.find(L"…") != std::wstring::npos);
    CHECK(shortened.size() >= 9 && shortened.substr(shortened.size() - 9) == L"\\clip.mp4");
    CHECK(core::natural_less(L"clip2.mp4", L"clip10.mp4"));
    CHECK(!core::natural_less(L"clip10.mp4", L"clip2.mp4"));
    CHECK(core::natural_less(L"Clip2.mp4", L"clip10.mp4"));
    const auto& extensions = core::supported_extensions();
    CHECK(std::find(extensions.begin(), extensions.end(), L"mp4") != extensions.end());
    CHECK(std::find(extensions.begin(), extensions.end(), L"wav") != extensions.end());

    core::set_language(core::Language::English);
    CHECK(core::tr(L"Open file") == L"Open file");
    core::set_language(core::Language::Spanish);
    CHECK(core::tr(L"Open file") == L"Abrir archivo");
    CHECK(core::tr(L"Untranslated text") == L"Untranslated text");
    CHECK(core::tr(L"Opened {}", { L"clip.mp4" }) == L"Abierto clip.mp4");
    CHECK(core::tr(L"Set as default viewer") == L"Establecer como visor predeterminado");
    CHECK(core::tr(L"Move to Recycle Bin") == L"Mover a la Papelera de reciclaje");
    CHECK(core::tr(L"Selected") == L"Seleccionado");
    CHECK(core::tr(L"On") == L"Activado");
    CHECK(core::friendly_type_name(L"movie.mp4") == L"Vídeo MP4");
    CHECK(core::friendly_type_name(L"photo.jpg") == L"Imagen JPEG");
    core::set_language(core::Language::English);
    CHECK(core::friendly_type_name(L"movie.mp4") == L"MP4 video");

    wchar_t temp_directory[MAX_PATH]{};
    GetTempPathW(static_cast<DWORD>(std::size(temp_directory)), temp_directory);
    const std::wstring settings_path =
        std::wstring(temp_directory) + L"unforgettableview-test-settings.ini";
    DeleteFileW(settings_path.c_str());

    core::Settings saved;
    saved.language = core::Language::Spanish;
    saved.theme = core::ThemeMode::Dark;
    saved.info_visible = true;
    saved.grid_visible = true;
    saved.slideshow_seconds = 12;
    saved.volume = 64.0;
    saved.speed = 2.0;
    saved.has_window_position = true;
    saved.window_x = 40;
    saved.window_y = 60;
    saved.window_width = 1440;
    saved.window_height = 900;
    saved.last_folder = L"C:\\media";
    saved.tabs = { L"C:\\media\\a.png", L"C:\\media\\b.mp4" };
    saved.active_tab = 1;
    saved.positions = { { L"C:\\media\\a.png", 42.5 },
                        { L"C:\\media\\b.mp4", 3671.25 } };
    core::save_settings(settings_path, saved);

    const core::Settings loaded = core::load_settings(settings_path);
    CHECK(loaded.language == core::Language::Spanish);
    CHECK(loaded.theme == core::ThemeMode::Dark);
    CHECK(loaded.info_visible);
    CHECK(loaded.grid_visible);
    CHECK(loaded.slideshow_seconds == 12);
    CHECK(loaded.volume == 64.0);
    CHECK(loaded.speed == 2.0);
    CHECK(loaded.has_window_position);
    CHECK(loaded.window_x == 40);
    CHECK(loaded.window_y == 60);
    CHECK(loaded.window_width == 1440);
    CHECK(loaded.window_height == 900);
    CHECK(loaded.last_folder == L"C:\\media");
    CHECK(loaded.tabs.size() == 2);
    CHECK(loaded.active_tab == 1);
    CHECK(loaded.positions.size() == 2);
    CHECK(loaded.positions[0].path == L"C:\\media\\a.png");
    CHECK(std::abs(loaded.positions[0].seconds - 42.5) < 0.01);
    CHECK(loaded.positions[1].path == L"C:\\media\\b.mp4");
    CHECK(std::abs(loaded.positions[1].seconds - 3671.25) < 0.01);

    DeleteFileW(settings_path.c_str());

    if (g_failures == 0) {
        std::printf("All core tests passed.\n");
        return 0;
    }
    std::printf("%d check(s) failed.\n", g_failures);
    return 1;
}
