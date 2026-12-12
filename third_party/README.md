# Third-party runtime dependencies

UnforgettableView builds against the headers in this folder and loads the
binaries at runtime. The binaries are not committed; fetch them with
`scripts/fetch-deps.ps1`.

## mpv

- Source: https://sourceforge.net/projects/mpv-player-windows/files/libmpv/
- Archive: `mpv-dev-x86_64-20261108-git-55d3feb45c.7z` (latest x86_64 dev build)
- Tracked: `mpv/include/mpv/*.h` (LGPL-2.1-or-later, see the headers)
- Runtime: `mpv/libmpv-2.dll`, copied next to `UnforgettableView.exe`
- License: the dev archive does not include a license file, so `mpv/LICENSE.txt`
  carries the GPL-2.0 text that covers the binary. mpv source:
  https://github.com/mpv-player/mpv

## FFmpeg

- Source: https://github.com/BtbN/FFmpeg-Builds/releases
- Archive: `ffmpeg-master-latest-win64-gpl-shared.zip`
- Tracked: `ffmpeg/include/*` and `ffmpeg/LICENSE.txt`
- Runtime: `ffmpeg/bin/avcodec-*.dll`, `avformat-*.dll`, `avutil-*.dll`,
  `swscale-*.dll` and `swresample-*.dll`, copied next to the executable
- Import libraries: `ffmpeg/lib/*.lib` (required by the link step)

FFmpeg provides probing, grid thumbnails, timeline previews and audio waveforms.
Playback always goes through libmpv.

When refreshing the dependencies, keep the committed headers and the downloaded
binaries from the same build; the ABI numbers in the DLL names
(`avcodec-63`, `avformat-63`, `avutil-61`, `swscale-10`, `swresample-7`) must
match the headers.
