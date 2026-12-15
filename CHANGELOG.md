# Changelog

Notable changes to UnforgettableView. Versions follow semantic versioning.

## Unreleased

- New documentation set: `docs/INSTALL.md`, `docs/FAQ.md`, `ROADMAP.md` and
  `docs/RELEASING.md`. The decision log moved to `docs/DECISIONS.md`.
- Releases now publish `SHA256SUMS.txt`; the workflow checks the tag against `CMakeLists.txt`
  and `CHANGELOG.md` and uses the changelog section as the release notes.
- A Scoop bucket ([iyesska/scoop-bucket](https://github.com/iyesska/scoop-bucket)) carries
  the installer, and the winget manifests live under `packaging/winget/0.1.21`.
- CI checks relative documentation links, and the tests cover every advertised extension
  and case-insensitive routing.
- The installer metadata records the copyright, and the documented version fallback matches
  `CMakeLists.txt`.

## 0.1.21 - 2026-12-14

- **UnforgettableView is now open source** under the GNU General Public License v3.0 or
  later. The application links against libmpv and ships the GPL FFmpeg build, so the whole
  program is GPL. The source, the build scripts and the installer script ship in the
  repository.
- `scripts/fetch-deps.ps1` now follows the SourceForge mirror redirect and extracts the
  libmpv `.7z` with 7-Zip, falling back to the standalone `7zr.exe` it downloads on demand.
  A first build no longer fails on machines without 7-Zip installed.
- Added `CONTRIBUTING.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, issue forms and a pull
  request template.
- The README now documents installation, the keyboard reference, the build and the
  architecture instead of the phase log.

## 0.1.20 - 2026-12-14

- **Set as default for all types** in the More menu now claims every supported
  photo, video, GIF and audio extension in one step. The viewer writes the same
  per-user association choices Windows records when a user confirms an app,
  recomputes and verifies each protected hash, and reports any type Windows kept
  for another app.
- The first-run guide offers the one-step action and explains that Windows has no
  supported bulk switch. It records the previous choices before changing anything.
- **Restore previous defaults** appears in the More menu after a bulk change and
  puts the previous apps back. Open Default apps remains available for individual
  choices and for builds where the association format cannot be verified.
- Confirmation dialogs with a footnote gained 12 DIP of height so the full note
  fits at 100% and 150% scaling.

## 0.1.19 - 2026-12-14

- The first launch now opens a short guide explaining that Windows requires the
  viewer to be confirmed as the default in Default apps. Its primary action
  registers the viewer and opens the Windows Default apps page directly.
- The guide is recorded in settings the moment it is shown, so it appears once;
  the same action stays available from More > Set as default viewer.
- Confirmation dialogs gained an optional secondary label and footnote, used by
  the first-run guide and exposed to UI Automation.

## 0.1.18 - 2026-12-14

- The playback heartbeat runs at display rate only while frames are moving;
  paused and idle videos are polled eight times less often, so a parked video
  stops waking the UI thread every 16 ms.
- Thumbnail decoding uses two background workers instead of one, so a folder
  of photos fills in about half the time while scrolling.
- Thumbnail completions repaint the window only when the grid is on screen;
  while viewing a single image or playing a video they keep warming the cache
  without forcing extra frames.

## 0.1.17 - 2026-12-14

- Still images hand their pixels to the device bitmap and free the CPU copy at
  once. A 40-megapixel photo now peaks near 107 MB of working set instead of
  279 MB, and commits 325 MB instead of 510 MB.
- libmpv starts the first time a video, GIF or audio file is opened, and is
  torn down again when no time-based file is on screen. Image-only sessions
  never load the playback engine.
- Local playback no longer keeps libmpv's read-ahead cache enabled, so a long
  video cannot grow the demuxer cache in the background.
- The thumbnail cache keeps half the pixels and fewer entries (48 MB and 192),
  which trims the footprint of very large folders; a folder of 200 photos now
  uses 102 MB of working set instead of 131 MB.
- If the Direct2D render target is ever recreated, the open image is decoded
  again instead of showing an empty frame.

## 0.1.16 - 2026-12-14

- Press F1, or pick Keyboard shortcuts from the More menu, to open a
  scrollable reference that lists every command with the key that runs it.
  It closes with Escape, Enter or Space and is fully exposed to UI Automation.
- About UnforgettableView joins the More menu and reports the real build
  version, the tagline and what the app is built with.
- Screen readers now announce the highlighted row while moving through menus
  and transport popups, including its shortcut and whether it is the active
  value. Tab and file changes continue to be announced through the status line.
- Menu rows expose their shortcut as UI Automation help text, and key names in
  the reference are localized for Spanish keyboards.

## 0.1.15 - 2026-12-13

- The information panel is exposed to UI Automation as its real text: file
  name, type, metadata rows and, for time-based media, the probed container,
  codecs, dimensions, frame rate, bitrate and audio format.

## 0.1.14 — 2026-12-13

- Error messages for files that cannot be opened are exposed to UI Automation,
  so assistive tools hear the reason instead of only the generic heading.
- The A-B loop button is a toggle to accessibility tools, and its help text
  reports the marked range (for example "A-B loop from 0:02 to 0:03").

## 0.1.13 — 2026-12-13

- Very large still images are decoded within a 40-megapixel budget, so a 16K
  scan or panorama can no longer exhaust memory. The status bar still reports
  the source dimensions, and an image that WIC cannot scale shows a clear error
  instead of a corrupted frame.
- The status bar text, including image dimensions and the file's position in the
  folder, is exposed to UI Automation.

## 0.1.12 — 2026-12-13

- The tab row no longer clips tabs past the window edge. It scrolls horizontally
  with the mouse wheel, keeps the active tab in view when tabs are opened or
  switched, and pins the new-tab button to the right edge. Tabs outside the
  visible row are reported as offscreen to UI Automation.

## 0.1.11 — 2026-12-13

- The folder grid is fully keyboard operable: arrow keys move between thumbnails,
  `Home`/`End` jump to the ends, `PageUp`/`PageDown` move a page and `Enter` opens
  the selected file. The grid scrolls the active file into view when it opens.
- UI Automation selection on a grid thumbnail now selects it instead of opening
  the file; the Invoke pattern still opens it.

## 0.1.10 — 2026-12-13

- Slideshow stops instead of continuing when the file it reaches is not an image,
  and starting it from the grid closes the grid so the images are actually visible.
- Slideshow no longer advances while the window is minimized.
- The interval submenu opens on the saved interval and returns focus to that row
  when closed with `Esc` or `Left`. Its label is exposed as text, not a button.

## 0.1.9 — 2026-12-13

- The More menu gains **Slideshow interval** with 3, 5, 10, 15 and 30 second
  presets. The choice is saved immediately, restarts the current interval and
  applies to the running slideshow. `Esc` or `Left` returns to the parent menu.

## 0.1.8 — 2026-12-13

- The rename and confirmation dialogs now publish their title, message, name
  field and both buttons through UI Automation. The name field supports the
  Value pattern, so assistive tools can read and replace the file name, and the
  Cancel and primary buttons can be invoked directly.

## 0.1.7 — 2026-12-13

- Reopening a video, GIF or audio file from a saved position now says
  **Resumed at m:ss** in the status bar, so playback never starts mid-file
  without explanation.
- `Ctrl+,` opens the More menu in fullscreen too, anchored below the top-right
  corner when the toolbar is hidden.

## 0.1.6 — 2026-12-13

- Destructive confirmations open with **Cancel** focused, and `Enter` activates
  the focused button instead of always confirming. `Tab` reaches the dangerous
  action; `Esc` still cancels.
- The rename and confirmation dialogs expose their title as the window name so
  assistive tools can announce them.

## 0.1.5 — 2026-12-13

- `Ctrl+,` opens the More menu, so theme, language and playback memory are
  reachable without the mouse.
- The More menu gains a checkable **Remember playback position** row. Turning it
  off forgets the saved positions and stops recording new ones.

## 0.1.4 — 2026-12-12

- Theme (Dark, Light, System) and interface language (English, Spanish, System)
  are now chosen from the More menu. Choices apply immediately, are saved at
  once, and the active option carries a check mark.
- The menu is keyboard navigable and its rows are exposed to screen readers.
- `--dark`, `--light`, `--english` and `--spanish` now affect only that launch
  instead of overwriting the saved preference.

## 0.1.3 — 2026-12-12

- Playback positions are remembered per file. Reopening a video, GIF or audio
  file resumes where it stopped, including files restored with the session, as
  long as the position is past the opening seconds and not at the end. Renaming
  or deleting a file moves or clears its saved position. Set
  `remember_position=0` under `[Playback]` in `settings.ini` to turn it off.

## 0.1.2 — 2026-12-12

- Transport menus are keyboard operable: `S` opens the subtitle menu, `T` the
  audio menu, arrows move the highlight, `Enter` activates the row and `Esc`
  closes the menu. `+`/`-` step the playback speed through the presets.

## 0.1.1 — 2026-12-12

- External subtitles: load a sidecar subtitle from the subtitles menu or by
  dropping an SRT, ASS, VTT or other subtitle file on the window; `Ctrl+Shift+S`
  opens the same dialog. The added track is selected immediately.
- The executable carries its version resource, so Explorer and installers report
  the real file and product version.

## 0.1.0 — 2026-12-12

First public build. Viewer only: it never edits the files it opens.

### Viewing

- Native Win32 window with Direct2D/DirectWrite rendering, light, dark and
  high-contrast themes, and English/Spanish UI with system-language detection.
- Images: zoom, pan, rotate, fit, actual size, fullscreen, slideshow,
  transparency checkerboard and an EXIF/metadata panel. WIC decodes the common
  formats natively; an FFmpeg fallback opens RAW, HEIC, AVIF, JPEG XL, TGA and
  EXR files, including alpha.
- Video, GIF and audio: one libmpv engine for every time-based file, embedded in
  the window, with a docked transport bar.
- Frame stepping in both directions, exact seeks, 0.1×–8× speed including
  reverse playback, A-B loop, chapters and audio/subtitle track selection.
- Chapter marks on the timeline and a chapter list with titles and timecodes;
  `PageUp`/`PageDown` and `[`/`]` jump between chapters.
- Timeline scrubbing with hover thumbnails, click-and-drag audio waveform
  seeking, loop and volume/mute controls.
- Folder thumbnails with virtualized rendering, timeline preview popups, media
  probing, and thumbnails and waveforms generated off the UI thread.

### Navigating and file actions

- Tabs, next/previous within the folder, thumbnail grid, drag & drop and command
  line arguments.
- File command menu: rename, delete to the Recycle Bin, show in folder, copy path
  and open with another app.
- Windows shell integration: Open with, Explorer context menu, optional default
  viewer registration and clean unregistration. Registration never overwrites
  another viewer's per-user default without asking.

### Accessibility and automation

- Server-side UI Automation provider with stable keys: Invoke, Toggle,
  RangeValue and SelectionItem patterns for every control.
- Transport popups publish each row as an actionable element, so audio,
  subtitle, speed and chapter choices are reachable without a mouse.
- The thumbnail grid exposes the Scroll pattern with scroll percent, viewport
  size, page increments and direct positioning.
- Keyboard focus tracking and live-region announcements for status changes.

### Packaging

- Per-user Inno Setup installer and portable ZIP, with the runtime DLLs fetched
  at build time because they exceed GitHub's per-file limit.
- GitHub Actions workflows for CI (build, tests, screenshot smoke test, portable
  artifact) and tagged releases (both artifacts attached to a GitHub release).

### Fixed

- Reverse playback no longer stalls. The player reloads with the direction and
  `start` position configured before `loadfile`, forces software decoding for
  reverse loads and uses exact seeks, so backward playback and frame stepping
  stay frame-accurate.
- Transport popups now draw above the native video surface and receive clicks,
  including the speed, audio, subtitle and chapter lists.
- Registering the viewer is resilient when another application owns a per-user
  file association.

### Notes

- Windows 10 1809 or newer, x64.
- HDR playback follows mpv's `gpu-next` defaults; the window does not switch the
  display into HDR mode.
- The source license is still pending; see [LICENSE](LICENSE).
