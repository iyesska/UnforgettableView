# UnforgettableView

**Every frame, right where you want it.**

A premium, lightweight viewer for Windows: images, video, GIFs and audio. Built to open
instantly, stay out of the way, and let you scrub and step through any video — including
backwards, frame by frame.

## Status

**v0.1.20 - one-step defaults.** The native shell, image viewer, libmpv
playback engine, docked transport bar, chapters, external subtitles, media probing,
folder thumbnails, audio waveform
with click-and-drag seeking, timeline preview, file command menu, Windows shell integration
(Open with, Explorer context menu, default viewer registration), the per-user installer and
the portable build are implemented. Images decode through WIC, with an FFmpeg fallback for
RAW, HEIC, AVIF, JPEG XL, TGA and EXR files. The window publishes a UI Automation tree so
screen readers and automation tools can operate every control, and announces menu, tab and
file changes as they happen. Press F1 for the keyboard shortcut reference, or open About
from the More menu to see the build version. On first launch UnforgettableView can claim
every supported photo, video, GIF and audio type in one step: it records and verifies the
same per-user choices Windows keeps, explains that Windows has no supported bulk switch,
and offers to restore the previous apps later. Images release their pixel buffer after
upload, libmpv only starts for time-based media, and every cache has a hard budget, so
large photos, long videos and huge folders stay light. Folder thumbnails decode on two
background workers, and the playback heartbeat slows down when video is paused. The GitHub Actions pipeline
builds, tests and publishes both artifacts. See the [decision log](docs/decisiones.md) for
the confirmed scope.

## Requirements

- Windows 10 1809 or newer (x64).
- Visual Studio 2022 Build Tools with the MSVC v14.4x C++ workload, CMake 3.25+ and Ninja.
- PowerShell 5.1+ (Windows PowerShell is fine).

## Build

```powershell
# 1. Fetch the runtime binaries that are not committed (libmpv + FFmpeg shared DLLs).
powershell -ExecutionPolicy Bypass -File scripts\fetch-deps.ps1

# 2. Build and run the tests.
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

The executable is written to `build\release\bin\UnforgettableView.exe`. Debug builds go to
`build\debug\bin`. FFmpeg headers are tracked in `third_party/ffmpeg/include`; the DLLs,
import libraries and libmpv are downloaded into `third_party/mpv` and `third_party/ffmpeg`.
When `libmpv-2.dll` is missing the viewer still opens images; video, GIF and audio playback
need the DLL next to the executable.

## Package

```powershell
# Portable folder + ZIP and, when Inno Setup 6 is installed, the per-user installer.
powershell -ExecutionPolicy Bypass -File scripts\package.ps1

# Repackage the current Release build without rebuilding.
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
```

Artifacts are written to `dist`: `UnforgettableView-<version>-portable-x64.zip` and
`UnforgettableView-<version>-setup-x64.exe`. The installer is per-user by default, offers a
desktop shortcut and can register the file associations in the same step. Uninstalling calls
`--unregister` so the Open with entries and Explorer menu are removed too.

## Release

Pushing a tag such as `v0.1.0` (or running the Release workflow manually) fetches the runtime
DLLs, builds Release, runs the tests, packages both artifacts and publishes a GitHub release.
The binaries are never committed because `libmpv-2.dll` and `avcodec-63.dll` exceed GitHub's
100 MB file limit.

## Usage

```text
UnforgettableView.exe [options] [file or folder]

  --screenshot <path>       Save a window screenshot and exit
  --screenshot-delay <ms>   Wait before taking the screenshot (default 700)
  --dark                    Use the dark theme for this launch
  --light                   Use the light theme for this launch
  --english                 Use English for this launch
  --spanish                 Use Spanish for this launch
  --info                    Open the information panel for this launch
  --register                Register Open with and the Explorer context menu
  --unregister              Remove the file handler registration
  --silent                  Do not show a message after --register/--unregister
  --help                    Show the command-line help
  --version                 Print the version and exit
```

Open a file or folder directly, or drop it on the window. Tabs, the folder grid,
next/previous navigation, timeline scrubbing with thumbnail preview, frame stepping,
reverse playback, A-B loop, chapter jumping and track selection are all keyboard
accessible. In the folder grid the arrow keys move between thumbnails, `Home` and
`End` jump to the ends, `PageUp`/`PageDown` move a page and `Enter` opens the
selected file. The transport bar lists chapters with their timecodes when the file has
them; `PageUp`/`PageDown` (or `[` and `]`) jump between chapters.

Sidecar subtitles load from the subtitles menu (**Load subtitle…**) or by dropping
an SRT, ASS, VTT or other subtitle file on the window; `Ctrl+Shift+S` opens the same
dialog. The new track is added to the open video and selected immediately.

The subtitle menu opens with `S` and the audio menu with `T`; arrow keys move
through an open menu, `Enter` activates the highlighted row and `Esc` closes it.
`+`/`-` step the playback speed through the presets. Time-based files remember
where you stopped and resume there the next time they are opened. Theme and
interface language live in the More menu, which `Ctrl+,` opens; `--dark`,
`--light`, `--english` and `--spanish` override them for a single launch. The
slideshow button advances through the folder, and **Slideshow interval** in the
same menu sets the pause between images (3, 5, 10, 15 or 30 seconds).

The installer can register the viewer while it is being set up. **More → Set as default
for all types** claims every supported extension at once and verifies the result; **More →
Restore previous defaults** puts back the apps that were used before. To choose individual
types, open **Settings → Apps → Default apps** (the More menu offers **Open Default apps**),
or use **Open with → Choose another app → Always use this app**. The bulk action uses the
same per-user association entries Windows writes when a user confirms an app, so a major
Windows update may reset them.

## Product principles

- **Native and fast.** No browser runtime. The viewer opens with the file and never makes the user wait for chrome.
- **Real data only.** No placeholder rows, invented counts or controls that do nothing. Loading, empty and error states are real.
- **Precise playback.** Seeking and frame stepping are the core feature, not an afterthought. Every supported container behaves the same way.
- **Keyboard first.** Every action has a keyboard path: the menus show the shortcut, the transport stays usable without a mouse and focus never traps the user.
- **Quiet by default.** No telemetry, no background services, no accounts. Local files only.

## Documentation

- [Decision log](docs/decisiones.md) — confirmed scope, engine and experience decisions.
- [Product brief](PRODUCT.md) — platform, users and brand commitments.
- [Changelog](CHANGELOG.md) — what changed in each release.

## Third-party software

UnforgettableView uses libmpv (the Windows dev builds are GPL-2.0-or-later; the client
headers are LGPL-2.1-or-later), FFmpeg (LGPL/GPL depending on the build), Direct2D,
DirectWrite, Windows Imaging Component and the Manrope typeface. See
`third_party/README.md` for the exact archives and licenses.

## License

License selection is pending; see [LICENSE](LICENSE). Until a license is added, the source is
provided for evaluation and development with iyesska's permission only.
