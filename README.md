<div align="center">

<img src="assets/icons/unforgettable-mark-dark.png" width="72" alt="UnforgettableView mark">

# UnforgettableView

**Every frame, right where you want it.**

A fast, native media viewer for Windows: images, video, GIFs and audio.

[![CI](https://github.com/iyesska/UnforgettableView/actions/workflows/ci.yml/badge.svg)](https://github.com/iyesska/UnforgettableView/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/iyesska/UnforgettableView?style=flat-square)](https://github.com/iyesska/UnforgettableView/releases/latest)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue?style=flat-square)](LICENSE)
[![Platform: Windows 10+](https://img.shields.io/badge/platform-Windows%2010%2B%20x64-0078D4?style=flat-square)](https://github.com/iyesska/UnforgettableView/releases/latest)

[Download](https://github.com/iyesska/UnforgettableView/releases/latest) ·
[Install guide](docs/INSTALL.md) ·
[FAQ](docs/FAQ.md) ·
[Roadmap](ROADMAP.md) ·
[Report a bug](https://github.com/iyesska/UnforgettableView/issues/new?template=bug_report.yml) ·
[Request a feature](https://github.com/iyesska/UnforgettableView/issues/new?template=feature_request.yml)

<img src="docs/screenshots/viewer-light.png" alt="UnforgettableView showing a photo in the light theme" width="900">

<img src="docs/screenshots/demo.gif" alt="Pausing a video, stepping backwards and forwards frame by frame, and seeking" width="860">

<sub>Pause, step back, step forward, seek. Sample clip: Big Buck Bunny, © Blender Foundation, CC BY 3.0.</sub>

</div>

## Why UnforgettableView

Windows ships with a photo app and a media player, but neither is built for looking at
frames closely. Seeking is approximate, stepping backwards is an afterthought, and every
format opens in a different place.

UnforgettableView is one window for local media, written in C++23 against Win32, Direct2D
and libmpv. It opens with the file, seeks the same way in every container, and steps frame
by frame in both directions. No browser runtime, no accounts, no telemetry, no library to
import.

## Features

**Video and audio**

- Frame stepping forward and backwards, speed from 0.1× to 8×, reverse playback.
- Seeking with thumbnail previews on the timeline, A–B loop, chapters.
- Audio and subtitle track selection; sidecar subtitles by drag and drop or `Ctrl+Shift+S`.
- Audio files show a waveform you can click and drag to seek.
- Remembers where you stopped and resumes there next time.

**Images**

- Native WIC decoding for everything Windows supports, plus an FFmpeg fallback for RAW,
  HEIC, AVIF, JPEG XL, TGA and EXR.
- Fit, 100%, free zoom, pan, rotation, checkerboard transparency, slideshow, EXIF panel.
- Animated GIF and WebP with pause and seek.

**The shell**

- Tabs, a folder grid with keyboard navigation, and next/previous through the folder.
- Rename, delete to the Recycle Bin, show in Explorer and copy path without leaving the viewer.
- Open with, Explorer context menu and default-app registration. Claim all 37 supported
  types in one step, and restore the previous apps later.
- English and Spanish following the Windows display language; dark, light and
  high-contrast themes.

**Accessibility**

- Every action has a keyboard path; `F1` lists the shortcuts.
- A UI Automation tree exposes the title bar, tabs, toolbar, transport, timeline, grid and
  info panel, with live announcements for file, tab and menu changes.

## Install

Windows 10 1809 or newer, x64. Every download is on
[Releases](https://github.com/iyesska/UnforgettableView/releases/latest); the decoder DLLs
are bundled, so nothing else needs to be installed.

| Build     | File                                          | Notes                                                              |
| --------- | --------------------------------------------- | ------------------------------------------------------------------ |
| Installer | `UnforgettableView-<version>-setup-x64.exe`    | Per-user, no elevation. Optional file associations, clean uninstall. |
| Portable  | `UnforgettableView-<version>-portable-x64.zip` | Unzip anywhere and run `UnforgettableView.exe`.                    |

Or install it with Scoop, from the author's bucket:

```powershell
scoop bucket add iyesska https://github.com/iyesska/scoop-bucket
scoop install unforgettableview
```

The winget manifest is in review
([microsoft/winget-pkgs#506630](https://github.com/microsoft/winget-pkgs/pull/506630));
until it is merged, use the installer, the portable ZIP or Scoop. Each release ships a
`SHA256SUMS.txt` file, and the [install guide](docs/INSTALL.md) covers verification, file
associations, upgrades, uninstall and where settings live.

> **Status:** 0.1.x. The viewer is usable every day, but settings and file formats can
> still change between releases. [What comes next](ROADMAP.md).

## Keyboard shortcuts

| Action                      | Keys                    |
| --------------------------- | ----------------------- |
| Play or pause               | `Space`                 |
| Seek back / forward 5 s     | `←` / `→`               |
| Step back / forward a frame | `,` / `.`               |
| Volume / mute               | `↑` `↓` / `M`           |
| Speed                       | `−` / `+`               |
| Loop / loop A–B             | `L` / `A`, `B`          |
| Chapters                    | `PgUp` / `PgDn`         |
| Audio track / subtitles     | `T` / `S`               |
| Zoom / fit / actual size    | `+` `−` / `0` / `1`     |
| Rotate                      | `R`                     |
| Grid / info / fullscreen    | `G` / `I` / `F11`       |
| Open / new tab / close tab  | `Ctrl+O` / `Ctrl+T` / `Ctrl+W` |
| Rename / Recycle Bin        | `F2` / `Del`            |
| Show in Explorer / copy path | `Ctrl+E` / `Ctrl+Shift+C` |
| More menu                   | `Ctrl+,`                |
| All shortcuts               | `F1`                    |

## Build from source

Requirements:

- Windows 10 1809 or newer (x64).
- Visual Studio 2022 Build Tools with the **Desktop development with C++** workload
  (MSVC v14.4x), CMake 3.25+ and Ninja.
- PowerShell 5.1+.

```powershell
# 1. Fetch the runtime binaries that are not committed (libmpv + FFmpeg shared DLLs).
powershell -ExecutionPolicy Bypass -File scripts\fetch-deps.ps1

# 2. Build Release and run the tests.
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

The executable is written to `build\release\bin\UnforgettableView.exe`; Debug builds go to
`build\debug\bin`. FFmpeg headers are tracked in `third_party/ffmpeg/include`; the DLLs,
import libraries and libmpv are downloaded into `third_party/mpv` and `third_party/ffmpeg`.
When `libmpv-2.dll` is missing the viewer still opens images; video, GIF and audio playback
need the DLL next to the executable.

To package the portable ZIP and the per-user installer:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package.ps1
```

Artifacts are written to `dist`. Pushing a version tag runs the release workflow, which
checks that the tag, `CMakeLists.txt` and `CHANGELOG.md` agree, then fetches the DLLs,
builds, tests, packages both artifacts and publishes a GitHub release with the changelog
section as its notes and `SHA256SUMS.txt` next to the binaries. Binaries are never
committed; `libmpv-2.dll` and the FFmpeg DLLs exceed GitHub's file size limit.

## Project layout

| Path              | What lives there                                                        |
| ----------------- | ----------------------------------------------------------------------- |
| `src/app`         | Entry point, window, menus, dialogs, commands.                          |
| `src/ui`          | Direct2D rendering, theme, components, UI Automation.                   |
| `src/media`       | Image loading, libmpv playback, probing, thumbnails, waveforms.         |
| `src/platform`    | Win32 shell integration, default-app registration, system theme.        |
| `src/core`        | Folder scanning, media types, settings, localization, text.             |
| `tests`           | CTest suites for core and file associations.                            |
| `installer`       | Inno Setup script for the per-user installer.                           |
| `docs`            | Architecture, install guide, FAQ, decision log and release process.     |

More detail in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Contributing

Bug reports, format samples and pull requests are welcome. Start with
[CONTRIBUTING.md](CONTRIBUTING.md), and check the
[good first issues](https://github.com/iyesska/UnforgettableView/labels/good%20first%20issue).
Before opening an issue, check the [FAQ](docs/FAQ.md); the [roadmap](ROADMAP.md) explains
what is planned and why.
This project follows the [Contributor Covenant](CODE_OF_CONDUCT.md).

Two rules matter more than any other:

1. **No fabricated data.** Never invent a frame, duration, thumbnail or file count. Empty,
   loading and error states must be real.
2. **Never block the UI thread.** Decoding, probing, enumeration and thumbnails run on
   workers.

## Security

UnforgettableView opens untrusted media and writes file associations. Please report
vulnerabilities privately; see [SECURITY.md](SECURITY.md).

## License

UnforgettableView is free software under the **GNU General Public License v3.0 or later**
([GPL-3.0-or-later](LICENSE)). Copyright (C) 2026 iyesska.

The GPL is not an afterthought: the viewer links against libmpv, and the bundled FFmpeg
build is GPL too. Distributing those libraries inside a closed-source binary would not be
compatible with their licenses, so the whole application is GPL. You can use it, study it,
share it and improve it; if you distribute a modified build, you must share its source
under the same terms.

Third-party components keep their own licenses: libmpv (GPL-2.0-or-later), FFmpeg
(GPL-2.0-or-later in the bundled build), Manrope (SIL OFL 1.1). See
[third_party/README.md](third_party/README.md) for the exact archives and licenses.

## Acknowledgments

- [mpv](https://mpv.io/) and [FFmpeg](https://ffmpeg.org/) for playback and decoding.
- [Manrope](https://github.com/sharanda/manrope) for the typeface.
- Everyone who reports a bug with a sample file and the steps to reproduce it.
