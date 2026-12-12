# UnforgettableView

**Every frame, right where you want it.**

A premium, lightweight viewer for Windows: images, video, GIFs and audio. Built to open
instantly, stay out of the way, and let you scrub and step through any video — including
backwards, frame by frame.

## Status

**v0.1.0 — playback foundation.** The native shell, image viewer, libmpv playback engine,
docked transport bar, media probing, folder thumbnails, audio waveform and timeline preview
are implemented. Installer, file associations and the remaining Windows integration are in
progress. See the [decision log](docs/decisiones.md) for the confirmed scope.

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

The viewer still opens images when libmpv is missing; video, GIF and audio playback need
`libmpv-2.dll` next to the executable.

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
  --help                    Show the command-line help
  --version                 Print the version and exit
```

Open a file or folder directly, or drop it on the window. Tabs, the folder grid,
next/previous navigation, timeline scrubbing with thumbnail preview, frame stepping,
reverse playback, A-B loop and track selection are all keyboard accessible.

## Product principles

- **Native and fast.** No browser runtime. The viewer opens with the file and never makes the user wait for chrome.
- **Real data only.** No placeholder rows, invented counts or controls that do nothing. Loading, empty and error states are real.
- **Precise playback.** Seeking and frame stepping are the core feature, not an afterthought. Every supported container behaves the same way.
- **Keyboard first.** Every mouse action has a keyboard path, and every control is reachable and named through UI Automation.
- **Quiet by default.** No telemetry, no background services, no accounts. Local files only.

## Documentation

- [Decision log](docs/decisiones.md) — confirmed scope, engine and experience decisions.
- [Product brief](PRODUCT.md) — platform, users and brand commitments.

## Third-party software

UnforgettableView uses libmpv (LGPL-2.1-or-later), FFmpeg (LGPL/GPL depending on the build),
Direct2D, DirectWrite, Windows Imaging Component and the Manrope typeface. See
`third_party/README.md` for the exact archives and licenses.

## License

TBD.
