# Decision log

Each decision below is confirmed and recorded with its rationale. Open questions are kept
in the product brief; superseded entries are marked instead of deleted.

| # | Decision | Value | Notes |
| --- | --- | --- | --- |
| 1 | Application stack | Native C++23 + Win32 + Direct2D/DirectWrite/WIC, built with MSVC + CMake + Ninja | No Electron, Chromium or JavaScript runtime. Reuses the Unforgettable renderer, theme and icon language. |
| 2 | Video engine | libmpv embedded through `wid`; one playback path for every time-based file | FFmpeg libraries are used only for probing, thumbnails and waveforms, never as a second player. |
| 3 | Video formats | Everything libmpv/FFmpeg can open: MP4, MKV, WebM, MOV, AVI, TS, MPEG, VOB, WMV, FLV, OGV… | HDR and 4K/8K files play through the same path. |
| 4 | Image formats | WIC decoders first, then an FFmpeg fallback for RAW, HEIC, AVIF, JPEG XL, TGA and EXR | No decoding on the UI thread. Animated GIF/WebP play through mpv. Pixels are converted to premultiplied BGRA and scaled to the requested dimension. |
| 5 | Navigation | Tabs, next/previous within the folder, thumbnail grid, drag & drop and command line | Folder scans run off-thread and feed the grid and the tab history. |
| 6 | Image features in v1 | Zoom, pan, rotate, fit/fill, fullscreen, slideshow, transparency checkerboard, EXIF/metadata panel | No A/B compare. The viewer never edits files. |
| 7 | Video features in v1 | ±1 frame stepping, scrub with thumbnail preview, 0.1×–8× speed including reverse, A-B loop, timeline markers, audio/subtitle track selection, external subtitles, chapters | Transport bar is docked below the picture, never a permanent overlay. |
| 8 | Audio support | mpv playback with an FFmpeg-decoded waveform, click-to-seek and the shared transport bar | One engine for audio and video; the waveform is analysis only. |
| 9 | Windows integration | Open with, default viewer registration, Explorer context menu, delete to Recycle Bin, rename, show in folder, installer and portable build | File actions stay inside the viewer and confirm destructive steps. |
| 10 | UI language and themes | Spanish and English with system-language detection; dark, light and high-contrast themes; Manrope typography | Every user-visible string goes through `core::tr`. High contrast follows the Windows setting and switches off decorative accents. |
| 11 | Distribution | Installer plus portable ZIP, both produced by GitHub Actions releases | Runtime DLLs are fetched at build/CI time because they exceed the repository size limit. |
| 12 | Reuse of the Unforgettable design system | `.opencode/skills/unforgettable-design/SKILL.md` is the authority for color, type, spacing, motion and accessibility | The skill overrides generic design guidance in this repository. |
| 13 | Download verification | Every release includes `SHA256SUMS.txt`; the winget manifest and the Scoop bucket carry the same hash | A package manager verifies the file before running it, and a manual download can be checked with `Get-FileHash`. |
| 14 | Package managers | The installer feeds winget (manifest in review) and the author's Scoop bucket | One installer, one hash, three discovery channels; no separate builds that can drift. |
| 15 | Documentation set | README for the overview, `docs/INSTALL.md` for installation, `docs/FAQ.md` for recurring questions, `ROADMAP.md` for direction, `docs/RELEASING.md` for maintainers | Each question has one home, and the README stays an overview instead of a manual. |
