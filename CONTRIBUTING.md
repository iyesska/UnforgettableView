# Contributing to UnforgettableView

Thanks for taking the time to help. This document covers the setup, the rules that matter
and the fastest way to get a change merged.

By participating you agree to the [Code of Conduct](CODE_OF_CONDUCT.md).

## Ways to help

- **Report a bug** with the exact version, Windows build, file format and steps. A sample
  file that reproduces the problem is worth more than a paragraph.
- **Send a format sample** if a file opens incorrectly. Say whether it can be shared
  publicly; otherwise describe the container, codecs and how it was produced.
- **Fix a bug** from the issue tracker, especially anything labelled `good first issue`.
- **Improve the docs**, translations or keyboard reference.
- **Test a build** on a Windows version or GPU you have and report what you see.

## Development setup

Requirements:

- Windows 10 1809 or newer (x64).
- Visual Studio 2022 Build Tools with **Desktop development with C++** (MSVC v14.4x).
- CMake 3.25+ and Ninja (the Visual Studio CMake component ships both).
- PowerShell 5.1+.

```powershell
git clone https://github.com/iyesska/UnforgettableView.git
cd UnforgettableView
powershell -ExecutionPolicy Bypass -File scripts\fetch-deps.ps1
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

The build writes `build\release\bin\UnforgettableView.exe`. Debug builds go to
`build\debug\bin`. `scripts\package.ps1` produces the portable ZIP and, when Inno Setup 6 is
installed, the per-user installer.

The first `fetch-deps.ps1` run downloads libmpv and FFmpeg (a few hundred megabytes). It is
cached under `third_party` and skipped on later runs unless you pass `-Force`.

## The two rules that are not negotiable

1. **No fabricated data.** Do not invent a frame, a duration, a thumbnail, a file count or a
   control that does nothing. Loading, empty and error states must reflect reality. This is a
   product principle, not a style preference: a viewer that lies about a file is worse than
   no viewer.
2. **Never block the UI thread.** Decoding, probing, enumeration, thumbnails and waveforms
   run on workers. If your change does filesystem or codec work on the message loop, it will
   be sent back.

Additional constraints:

- Playback goes through the single mpv engine in `src/media/player.cpp`. Do not add a second
  playback path for a "simple" format: seeking, stepping, speed, tracks and subtitles must
  behave identically everywhere.
- FFmpeg is for probing, thumbnails and waveforms only, never as a second player.
- The mpv handle is owned by the window thread; worker threads never touch it.
- No telemetry, no network calls, no elevation. The app opens local files and writes its own
  settings.

## Code style

- C++23, four-space indent, 100-column soft limit, `snake_case` for functions and variables,
  `PascalCase` for types, members with a trailing underscore where the file already does it.
- Match the surrounding file. The codebase favors small free functions in anonymous
  namespaces, explicit ownership and no exceptions across module boundaries.
- User-visible strings go through `core::tr` with the English text as the key, so a missing
  translation falls back to English instead of hiding text. Spanish lives in
  `src/core/text/localization.cpp`.
- Colors come from `src/ui/theme`, shared metrics from `src/ui/ui_geometry.h`, icons from
  `src/ui/rendering/icons.cpp`. Do not hardcode a color or a pixel metric in a component.
- Comments explain why, not what. Delete commented-out code.

## Tests

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
```

Add a unit test for logic in `src/core` or the association code. For UI and playback changes,
include a screenshot or a short screen recording in the pull request. `--screenshot <path>`
renders the current window to a PNG and exits, which is also how CI smoke-tests the app:

```powershell
.\build\release\bin\UnforgettableView.exe --dark --screenshot shot.png path\to\file
```

## Pull requests

1. Open an issue first for anything larger than a bug fix or a small improvement, so we can
   agree on the approach before you spend time on it.
2. Keep the change focused. One concern per pull request; unrelated refactors go separately.
3. Write a clear description: what problem it solves, how you tested it, and what you could
   not test.
4. Update `CHANGELOG.md` under an `Unreleased` heading for user-visible changes.
5. Make sure `scripts\build.ps1 -Configuration Release -Test` passes and the CI job is green.

Commit messages: short imperative subject line, then a body that explains the why. Example:

```
Keep thumbnails alive when the grid is hidden

The loader cancelled pending work whenever the grid scrolled off screen,
so reopening it re-decoded the same folder. Keep the worker running and
drop only stale request ids.
```

## Reporting security issues

Do not open a public issue for a vulnerability. Follow [SECURITY.md](SECURITY.md).

## License of contributions

By submitting a pull request you agree that your contribution is licensed under the
GPL-3.0-or-later, the same license as the project.
