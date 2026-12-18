#include "core/filesystem/media_types.h"
#include "core/storage/settings.h"
#include "core/text/format.h"
#include "core/text/localization.h"
#include "core/text/utf8.h"
#include "media/image.h"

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

    const auto eight_k = media::compute_decode_size(7680, 4320, 16384);
    CHECK(eight_k.width == 7680 && eight_k.height == 4320);
    const auto panorama = media::compute_decode_size(16384, 2000, 16384);
    CHECK(panorama.width == 16384 && panorama.height == 2000);
    const auto side_cap = media::compute_decode_size(20000, 10000, 16384, 0);
    CHECK(side_cap.width == 16384 && side_cap.height == 8192);
    const auto giant = media::compute_decode_size(16384, 16384, 16384);
    CHECK(static_cast<std::uint64_t>(giant.width) * giant.height <=
          media::kMaxDecodedPixels + 100000);
    CHECK(giant.width == giant.height);
    const auto small = media::compute_decode_size(300, 200, 16384);
    CHECK(small.width == 300 && small.height == 200);
    const auto very_wide = media::compute_decode_size(40000, 1, 16384);
    CHECK(very_wide.width == 16384 && very_wide.height == 1);
    const auto empty = media::compute_decode_size(0, 0, 16384);
    CHECK(empty.width == 0 && empty.height == 0);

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
    CHECK(core::shorten_path(L"C:\\media\\clip.mp4", 32) == L"C:\\media\\clip.mp4");
    CHECK(core::shorten_path(L"C:\\media\\clip.mp4", 17) == L"C:\\media\\clip.mp4");
    CHECK(shortened.find(L"…") < shortened.find(L"clip.mp4"));
    const std::wstring tighter =
        core::shorten_path(L"C:\\media\\a-very-long-folder-name\\clip.mp4", 16);
    CHECK(tighter.size() <= 16);
    CHECK(tighter.find(L"…") < tighter.find(L"clip.mp4"));
    CHECK(tighter.size() >= 9 && tighter.substr(tighter.size() - 9) == L"\\clip.mp4");
    CHECK(core::shorten_path(L"clip.mp4", 20) == L"clip.mp4");
    const std::wstring bare_long =
        core::shorten_path(L"very-long-file-name-without-folder.mp4", 16);
    CHECK(bare_long.size() <= 16);
    CHECK(bare_long.front() == L'…');
    CHECK(core::shorten_path(L"very-long-file-name.mp4", 1).size() <= 1);

    const std::wstring ascii_path = L"C:\\media\\clip.mp4";
    const std::string ascii_utf8 = core::wide_to_utf8(ascii_path);
    CHECK(ascii_utf8 == "C:\\media\\clip.mp4");
    CHECK(core::utf8_to_wide(ascii_utf8) == ascii_path);
    const std::wstring accented = L"español_á_ü.mp4";
    const std::string accented_utf8 = core::wide_to_utf8(accented);
    CHECK(!accented_utf8.empty());
    CHECK(core::utf8_to_wide(accented_utf8) == accented);
    const std::wstring cjk = L"C:\\媒体\\日本語テスト\\영상.mkv";
    const std::string cjk_utf8 = core::wide_to_utf8(cjk);
    CHECK(!cjk_utf8.empty());
    CHECK(core::utf8_to_wide(cjk_utf8) == cjk);
    const std::wstring emoji_path = L"C:\\media\\🎬_trailer\\clip.mp4";
    const std::string emoji_utf8 = core::wide_to_utf8(emoji_path);
    CHECK(!emoji_utf8.empty());
    CHECK(core::utf8_to_wide(emoji_utf8) == emoji_path);
    CHECK(core::natural_less(L"clip2.mp4", L"clip10.mp4"));
    CHECK(!core::natural_less(L"clip10.mp4", L"clip2.mp4"));
    CHECK(core::natural_less(L"Clip2.mp4", L"clip10.mp4"));
    const auto& extensions = core::supported_extensions();
    CHECK(std::find(extensions.begin(), extensions.end(), L"mp4") != extensions.end());
    CHECK(std::find(extensions.begin(), extensions.end(), L"wav") != extensions.end());
    CHECK(!extensions.empty());
    std::vector<std::wstring> sorted_extensions = extensions;
    std::sort(sorted_extensions.begin(), sorted_extensions.end());
    CHECK(std::adjacent_find(sorted_extensions.begin(), sorted_extensions.end()) ==
          sorted_extensions.end());
    for (const std::wstring& extension : extensions) {
        CHECK(!extension.empty());
        CHECK(extension.front() != L'.');
        CHECK(core::is_supported_media(L"sample." + extension));
    }
    CHECK(core::is_supported_media(L"sample.MP4"));
    CHECK(core::open_dialog_filter().find(L"*.mp4") != std::wstring::npos);
    CHECK(core::open_dialog_filter().find(L"*.*") != std::wstring::npos);

    core::set_language(core::Language::English);
    CHECK(core::tr(L"Open file") == L"Open file");
    core::set_language(core::Language::Spanish);
    CHECK(core::tr(L"Open file") == L"Abrir archivo");
    CHECK(core::tr(L"Untranslated text") == L"Untranslated text");
    CHECK(core::tr(L"Opened {}", { L"clip.mp4" }) == L"Abierto clip.mp4");
    CHECK(core::tr(L"Set as default for all types") ==
          L"Establecer como predeterminado para todos los tipos");
    CHECK(core::tr(L"Restore previous defaults") == L"Restaurar predeterminados anteriores");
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
