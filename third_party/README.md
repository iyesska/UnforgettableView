# Third-party runtime dependencies

UnforgettableView builds against the headers in this folder and loads the
binaries at runtime. The binaries are not committed; fetch them with
`scripts/fetch-deps.ps1`.

## mpv

- Source: https://sourceforge.net/projects/mpv-player-windows/files/libmpv/
- Archive: `mpv-dev-x86_64-20261108-git-55d3feb45c.7z`
- Tracked: `mpv/include/mpv/client.h` (LGPL-2.1-or-later, see the header)
- Runtime: `mpv/libmpv-2.dll`, copied next to `UnforgettableView.exe`
