# Frequently asked questions

## What is UnforgettableView?

A native Windows viewer for local media: images, video, animated GIF/WebP and audio in one
window. It is built for looking at frames closely, not for managing a library or editing
files.

## How is it different from the Photos app, VLC or mpv?

Windows Photos does not step video frames and treats every format differently. VLC and mpv
are players first; their image support and folder browsing are secondary. UnforgettableView
puts one file on screen with tabs, a folder grid, EXIF, a waveform and frame stepping in
both directions, and uses libmpv for playback so every container behaves the same way.

## Is it a fork of mpv?

No. It embeds libmpv (`libmpv-2.dll`) and talks to it through mpv's client API. mpv remains
the playback engine; the window, renderer, image pipeline and shell integration are this
project's code.

## Why is it GPL-3.0-or-later?

Because it links against libmpv and ships the GPL FFmpeg build. Distributing those libraries
inside a closed-source binary would not be compatible with their licenses, so the whole
application is GPL. You can use it, study it, share it and improve it; if you distribute a
modified build, you must publish its source under the same terms.

## Why does Windows warn about the installer?

The installer is not code-signed. A certificate for signing Windows executables is a paid
subscription, and this project does not have one. SmartScreen therefore treats a new release
as unknown. Check the SHA-256 against `SHA256SUMS.txt` in the release, then choose **More
info → Run anyway**; or build from source.

## Does it send anything over the network?

No. The application makes no network requests, has no telemetry, no analytics, no accounts
and no update checker. It opens local files and writes its own settings. The installer and
the package managers download the release, but the viewer itself does not.

## Do I need to install codecs?

No. The portable ZIP and the installer both bundle libmpv and the FFmpeg DLLs, which is why
they are around 80–110 MB. Windows' own decoders are used first for common images.

## Which formats are supported?

The open dialog lists every extension. In practice: JPEG, PNG, BMP, TIFF, ICO, WebP, AVIF,
HEIC/HEIF, JPEG XL, TGA, EXR, HDR, SVG and the common camera RAW formats; GIF and WebP
animation; MP4, MKV, WebM, MOV, AVI, WMV, FLV, MPEG, TS, M2TS and more; MP3, WAV, FLAC, M4A,
AAC, OGG, Opus, WMA and AIFF. A real probe decides whether a specific file opens; the
extension only routes it to the right pipeline.

## Why is the version still 0.1.x?

The viewer is usable every day, but the settings format and the supported-format list can
still change between releases. 1.0 means those have settled, upgrades keep settings, and the
installers have been tested on clean Windows machines. The [roadmap](../ROADMAP.md) lists
what is left.

## Can I use it at work or include it in a package?

The GPL allows commercial use. If you redistribute the program, or a modified version, you
have to follow the GPL: publish the corresponding source and keep the license notices. Using
it internally does not trigger that obligation.

## How do I make it the default for images or video?

Use **More → Set as default for all types** (or the first-run guide), then confirm in the
Windows Default apps page if Windows asks. Windows does not allow an app to take a default
silently. **Restore previous defaults** undoes a bulk change.

## Is the portable build really portable?

It needs no installation, but it stores settings in `%LOCALAPPDATA%\UnforgettableView`, the
same place the installer uses. That keeps preferences when you upgrade or switch builds. A
mode that keeps the settings next to the executable is planned; until then, copy that folder
if you want to carry your settings to another machine.

## Is there an ARM64 build?

Not yet. The release is x64 and runs on ARM64 Windows through emulation. A native ARM64
build needs the same dependencies compiled for the target and a separate CI job; it is not
promised for a specific version.

## Why does the app not appear in the Microsoft Store?

Store distribution has its own packaging, certification and signing requirements. The
project ships an installer, a portable ZIP and package-manager manifests instead.

## How can I help?

- Report a bug with the version, Windows build, file type and steps.
- Send a sample file that opens incorrectly; say whether it can be shared.
- Pick a [`good first issue`](https://github.com/iyesska/UnforgettableView/labels/good%20first%20issue).
- Test a build on a Windows version, GPU or display setup you have.

See [CONTRIBUTING.md](../CONTRIBUTING.md) for the build, the tests and the two rules that
matter: no fabricated data and never block the UI thread.
