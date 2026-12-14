# Architecture

UnforgettableView is a single native Win32 executable. There is no runtime, no web view
and no scripting layer: the window, the renderer and the media engine all live in one
process.

## Layers

```
src/app        WinMain, window, menus, dialogs, commands
src/ui         Direct2D rendering, theme, components, UI Automation
src/media      Images, playback, probing, thumbnails, waveforms
src/platform   Shell integration, default apps, system theme, Win32 errors
src/core       Folder scanning, media types, settings, localization, text
```

`app` owns everything else. `ui` and `media` never talk to each other; the window moves data
between them. `core` is platform-light and is what the unit tests cover.

## Threading model

- **UI thread** owns the window, the Direct2D device context and the mpv handle. It never
  decodes, probes, enumerates or touches the filesystem beyond cheap path checks.
- **Image loader**: one background worker per window, newest request wins. Stale results
  carry their request id and are discarded when they arrive.
- **Thumbnail loader**: two background workers with their own COM apartments, feeding the
  grid and the timeline previews.
- **Waveform loader**: one worker that decodes audio into peak buckets.
- **mpv**: playback runs on mpv's own threads. The handle is created and commanded only
  from the window thread.

If a change needs decoded pixels, a file listing or a duration, it posts work and repaints
when the result arrives.

## Rendering

- Direct2D for shapes, images and text; DirectWrite for type; WIC for image decode.
- Custom borderless chrome: the title bar, tabs, toolbar and transport bar are drawn by the
  application, with per-monitor DPI scaling and high-contrast support.
- Colors live in `src/ui/theme`, shared metrics in `src/ui/ui_geometry.h`, icon geometry in
  `src/ui/rendering/icons.cpp`.
- The window is composed from layers: media surface, chrome, overlays (menus, dialogs).
  Panels that need their own surface (menus, tooltips) are separate popup windows.

## Media pipeline

| Concern            | Path                                                        |
| ------------------ | ----------------------------------------------------------- |
| Image decode       | WIC, with an FFmpeg fallback for RAW/HEIC/AVIF/JXL/TGA/EXR   |
| Video, GIF, audio  | libmpv, loaded dynamically with `LoadLibrary`                |
| Probing, metadata  | FFmpeg libraries                                            |
| Thumbnails         | FFmpeg, on the thumbnail workers                            |
| Waveform           | FFmpeg, on the waveform worker                              |
| EXIF               | WIC metadata readers                                        |

libmpv and the FFmpeg DLLs are resolved at runtime, so a build without them still opens
images. Playback reports a clear error instead of pretending to work.

## Settings

Settings are stored per user under `%LOCALAPPDATA%\UnforgettableView`, as a small text file
written atomically. Tabs, window placement, theme, language, volume, speed and the last
playback position of recent files are persisted. Nothing leaves the machine.

## Accessibility

`src/ui/accessibility/uia_provider.cpp` exposes a UI Automation fragment for the window:
title bar buttons, tabs, toolbar, media surface, transport controls, the timeline as a
range, grid items, the info panel and the status line. It implements `Invoke`, `Toggle`,
`RangeValue`, `SelectionItem` and `Scroll`, and raises live-region announcements when the
file, tab or menu changes. Focus never traps the user, and every action has a keyboard path.

## Tests

Two CTest targets:

- `uf_core_tests` — media types, folder scanning, settings, localization, formatting.
- `uf_association_tests` — default-app registration and verification logic.

The build also runs a window smoke test in CI: the app launches with `--screenshot`, renders
a frame and exits with code 0.

## Build

CMake 3.25+ with Ninja and MSVC (C++23). `scripts/fetch-deps.ps1` downloads the runtime
binaries that are too large to commit; `scripts/build.ps1` configures, builds and optionally
runs the tests; `scripts/package.ps1` produces the portable ZIP and the Inno Setup installer.
