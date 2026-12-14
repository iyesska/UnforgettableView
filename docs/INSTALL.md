# Installing UnforgettableView

UnforgettableView runs on Windows 10 1809 or newer, x64. Video and audio play through
libmpv with Direct3D 11; images decode through WIC, with an FFmpeg fallback for formats
Windows does not ship a decoder for.

Every download is on the [releases page](https://github.com/iyesska/UnforgettableView/releases).
The decoder libraries are bundled, so nothing else has to be installed.

## Which download

| Build     | File                                           | Use it when                                                        |
| --------- | ---------------------------------------------- | ------------------------------------------------------------------ |
| Installer | `UnforgettableView-<version>-setup-x64.exe`     | You want Start menu entries, an uninstaller and optional associations. |
| Portable  | `UnforgettableView-<version>-portable-x64.zip`  | You want to unzip and run without installing anything.             |

Both contain the same program and the same decoders.

## Installer

1. Run the `.exe`. It installs for the current user and does not ask for elevation, so
   Windows shows no UAC prompt.
2. On the **Select Additional Tasks** page you can keep or clear **File associations**. The
   task adds the viewer to **Open with** and the Explorer context menu, and registers it so
   it can offer itself as the default. It does not change your defaults; see
   [File associations](#file-associations).
3. The program lands in `%LOCALAPPDATA%\Programs\UnforgettableView` and appears in
   **Settings → Apps → Installed apps**.

For an unattended install, add the standard Inno Setup flags:

```powershell
.\UnforgettableView-<version>-setup-x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART
```

Add `/TASKS="fileassoc"` to register the shell entries, or omit it to install without them.
The post-install launch is skipped in silent mode.

## Portable

1. Unzip the archive anywhere you can write, for example `D:\Tools\UnforgettableView`.
2. Run `UnforgettableView.exe`.

The ZIP needs no installer or registry entries to start. One caveat: settings and saved
positions are written to `%LOCALAPPDATA%\UnforgettableView\settings.ini`, the same file the
installer uses, so the portable build is shareable but not self-contained. A settings file
next to the executable is on the [roadmap](../ROADMAP.md).

## Package managers

### Scoop

The author's bucket carries the same installer:

```powershell
scoop bucket add iyesska https://github.com/iyesska/scoop-bucket
scoop install unforgettableview
```

`scoop update unforgettableview` picks up new releases after the bucket is updated.

### winget

The manifest is in review at
[microsoft/winget-pkgs#506630](https://github.com/microsoft/winget-pkgs/pull/506630). Once it
is merged, the package installs with:

```powershell
winget install iyesska.UnforgettableView
```

Until then, use the installer, the portable ZIP or Scoop. There is no other winget source
for this package.

## Verify the download

Each release includes `SHA256SUMS.txt`. Compare it with the file you downloaded:

```powershell
$file = '.\UnforgettableView-<version>-setup-x64.exe'
(Get-FileHash $file -Algorithm SHA256).Hash.ToLower()
Select-String -Path .\SHA256SUMS.txt -Pattern ([IO.Path]::GetFileName($file))
```

The two hashes must match. The same values appear in the winget and Scoop manifests, so a
package manager install verifies them for you.

The installer is not code-signed. Windows SmartScreen may show **Windows protected your PC**
for a new release; choose **More info → Run anyway** after checking the hash, or build from
source. A code-signing certificate is a paid subscription, so the published hashes are the
current guarantee that the file is the one this repository built.

## File associations

The optional installer task, or **More → Set as default viewer** in the app, registers
UnforgettableView for the types it supports. Windows still asks you to confirm a default
app the first time; the viewer cannot change that silently.

- **Set as default for all types** claims every type Windows lets the app register in one
  step, records the previous choices, and reports any type another app kept.
- **Restore previous defaults** puts the recorded apps back.
- **Open Default apps** opens the Windows page for individual choices.

If you installed without the associations task, run the installer again or use the in-app
action; both write only under `HKEY_CURRENT_USER`.

## Upgrading

- **Installer:** run the new `.exe` over the old version. Settings, tabs and saved positions
  are kept, and the uninstaller entry is replaced.
- **Portable:** replace the folder. The settings file lives outside it and is kept.
- **Scoop:** `scoop update unforgettableview`.

## Uninstalling

Open **Settings → Apps → Installed apps → UnforgettableView → Uninstall**. The uninstaller
removes the program, the Start menu entries and the shell registration.

The settings folder `%LOCALAPPDATA%\UnforgettableView` is left on purpose so an upgrade or a
reinstall keeps your preferences. Delete it by hand to remove saved positions, window
placement and the record of previous default apps.

For the portable build, delete the folder you unzipped and, if you want a clean slate, the
same settings folder.

## If something goes wrong

- Check the [FAQ](FAQ.md) first; it covers SmartScreen, codecs, defaults and the settings
  file.
- Open an issue with the version from **More → About**, your Windows build (`winver`), the
  file type and the steps. A sample file that reproduces the problem is the fastest path to
  a fix.
- Report vulnerabilities privately through
  [GitHub Security Advisories](https://github.com/iyesska/UnforgettableView/security/advisories/new),
  not in a public issue.
