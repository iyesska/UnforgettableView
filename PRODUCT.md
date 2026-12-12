# Product

<!-- unforgettable:product-schema 1 -->

## Platform

windows

## Stack

C++23, Win32, Direct2D, DirectWrite, Windows Imaging Component, libmpv, FFmpeg,
CMake, Ninja. A native Win32 application; no Electron, Chromium or JavaScript
runtime.

## Users

Windows 10 and Windows 11 users who review local media every day: photographers
checking image folders, people watching downloaded video in any container,
designers opening transparent assets, and anyone who wants frame-accurate review
without a heavyweight editor. They value keyboard control, low resource use and a
visually calm workspace. The first release targets x64 Windows; ARM64 follows the
same source when the toolchain is available.

## Product Purpose

UnforgettableView is a premium, lightweight native media viewer. It opens images,
video, GIFs and audio immediately and lets the user move through them precisely:
next and previous in the folder, zoom and pan, frame stepping in both directions,
honest scrubbing and variable speed. Success means the file opens before the user
finishes the double-click, every container seeks the same way, and the app never
invents a frame, duration or thumbnail.

## Positioning

The precision of a professional monitor wrapped in a quiet Windows-native shell:
instant open, a single Manrope-based visual system, no browser runtime, no
mandatory library import, no indexing and no telemetry. Where the Windows Photos
and Media Player apps stop at casual playback, UnforgettableView keeps every frame
reachable in either direction.

## Operating Context

Daily local review on Windows drives: double-clicking or dragging a file in,
walking a folder with the arrow keys, switching between images, GIFs and video in
tabs, stepping backwards through a clip to find the exact frame, slowing down or
reversing playback, looping a section, comparing image detail at 100%, checking
EXIF, playing an audio file with its waveform, and deleting or renaming a file
without leaving the viewer. Files are opened from Explorer, the command line, the
app's own open dialog, drag and drop, the Explorer context menu and the system
"Open with" list. Media stays local; nothing is uploaded or indexed.

## Capabilities and Constraints

First release scope: native borderless window with custom chrome, tabs, folder
walker with next/previous, thumbnail grid, image viewer with fit, 100%, free zoom,
pan, rotation, checkerboard transparency, slideshow and fullscreen, EXIF and media
metadata panel, GIF and animated image playback with pause and seek, video and
audio playback through libmpv, timeline with hover previews, exact seeking,
forward and backward frame stepping, variable speed from 0.1x to 8x including
reverse, A-B loop and markers, audio and subtitle track selection, chapters,
volume and mute, waveform for audio, drag and drop, command line, file actions
(delete to Recycle Bin, rename, show in Explorer, open with), English and Spanish
interface with system-language detection, dark, light and high-contrast themes,
persisted settings and session tabs, installer and portable build.

Format policy: every image WIC can decode natively, plus WebP, AVIF, HEIC and RAW
through the bundled FFmpeg decode path where available; SVG through Windows shell
support when installed. Every container, video codec, audio codec and subtitle
format the bundled FFmpeg/libmpv build supports, including MP4, MOV, MKV, WebM,
AVI, WMV, FLV, TS and M2TS.

Engineering constraints: no fabricated media data, no unimplemented visible
actions, no UI-thread decoding or filesystem work, no telemetry, no privilege
elevation, safe path handling. The player must not depend on codecs being
installed system-wide. License selection is intentionally pending before public
release.

## Brand Commitments

Product name: UnforgettableView. Developer: iyesska. Family slogan:
"Everything in its place. Nothing in your way." Official typeface: Manrope
(embedded with its OFL license). Minimalist premium direction; restrained colour,
precise spacing, consistent iconography. The wordmark is `UNFORGETTABLE VIEW`,
tracked; the mark is the Unforgettable mark.

## Evidence on Hand

The product specification provided by iyesska. Real Windows media files. Manrope
font files under `assets/fonts/` with the SIL Open Font License. Application icon
under `assets/icons/`. No testimonials, benchmarks or screenshots may be invented.

## Product Principles

1. Trust is the feature: never alter, move or delete user media silently.
2. Speed is felt: the file opens before the chrome finishes drawing.
3. Every frame is reachable: seeking and stepping work backwards as well as forwards.
4. Restraint over decoration: the picture is the interface.
5. Native to Windows, not a web page in a frame.
6. Honest engineering: measured claims, explicit limitations, no mockups.

## Accessibility & Inclusion

Keyboard operation is required for every core action: opening, next/previous,
zoom, pan, rotation, playback, seeking, frame stepping, speed, volume, tracks,
fullscreen, tabs and file actions. High-DPI, system theme and Windows
high-contrast support are required. A window-hosted UI Automation provider
exposes the title-bar buttons, tabs, toolbar, media surface, transport controls,
timeline as a range, grid items, info panel and status line, with Invoke, Toggle,
RangeValue, SelectionItem and Scroll patterns, live-region announcements, and
stable element identities so a stale element cannot act on a different file.
