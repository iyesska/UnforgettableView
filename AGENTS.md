# Project rules

UnforgettableView is a native C++23 media viewer for Windows: Win32, Direct2D,
DirectWrite, WIC, libmpv/FFmpeg and CMake/Ninja. No Electron, Chromium or
JavaScript runtime, and no fabricated data or controls that do nothing.

## UI work

Before changing any pixel, load the `unforgettable-design` skill at
`.opencode/skills/unforgettable-design/SKILL.md`. It is the authority for colors,
typography, spacing, components, states, motion, localization and accessibility
in this repository, and it overrides generic design skills.

Colors come from `src/ui/theme`, shared metrics from `src/ui/ui_geometry.h`, icons
from `src/ui/rendering/icons.*`, and user-visible strings from `core::tr`.

## Media work

Video, GIF and audio playback go through the single mpv engine in
`src/media/player.*`. Do not add a second playback path for simple formats:
seeking, frame stepping, speed, reverse playback, tracks and subtitles must behave
identically everywhere. FFmpeg libraries are for probing, thumbnails and
waveforms only, never as a second player.

No decoding, probing, enumeration or thumbnail work on the UI thread. The mpv
handle is owned by the window thread; thumbnail and waveform workers never touch
it.

## Verification

Build with `powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test`.
Use `--screenshot <path>` for visual checks on a real window. Run the media suite
when playback or seeking changes, and keep the working tree clean after
committing.
