# Releasing

The release workflow builds, tests, packages and publishes from a tag. A release is a
version bump, a changelog section and a tag; everything after that is automated except the
package-manager manifests.

## Before tagging

1. **Bump the version** in `CMakeLists.txt`:

   ```cmake
   project(UnforgettableView VERSION 0.2.0 LANGUAGES CXX)
   ```

2. **Add the changelog section** as the first entry of `CHANGELOG.md`:

   ```markdown
   ## 0.2.0 - 2026-01-15

   - What changed, in the user's terms.
   ```

   The workflow copies this section into the GitHub release notes and fails if the version
   has no section.

3. **Build, test and package locally**, so a broken installer is caught before the tag:

   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Release -Test
   powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
   ```

   `package.ps1` writes `dist\SHA256SUMS.txt` with the hashes of the ZIP and the installer.
   Run the installer on a clean machine or VM when the installer script changed.

4. **Check the documentation** that mentions the version or the download names:
   `README.md`, `docs/INSTALL.md`.

## Tag and publish

```powershell
git add CMakeLists.txt CHANGELOG.md
git commit -m "Release 0.2.0"
git tag v0.2.0
git push origin main --tags
```

The tag starts the `Release` workflow: it fetches libmpv and FFmpeg, builds Release, runs
the tests, installs Inno Setup, packages both artifacts, writes the checksums and publishes
the GitHub release with the changelog section as its body. Watch it finish before announcing
anything.

Verify on the release page:

- `UnforgettableView-<version>-portable-x64.zip`
- `UnforgettableView-<version>-setup-x64.exe`
- `SHA256SUMS.txt`

Download one artifact and check its hash against the file; a truncated upload is rare but
silent.

Never move or rewrite a published tag. If a build is wrong, bump the patch version and
release again; package managers and users cache by version.

## winget

The repository keeps the manifests that were submitted to
[microsoft/winget-pkgs](https://github.com/microsoft/winget-pkgs) under
`packaging/winget/<version>`. To prepare the next update:

```powershell
# Download UnforgettableView-0.2.0-setup-x64.exe from the release page first.
powershell -ExecutionPolicy Bypass -File scripts\winget-manifest.ps1 `
    -Version 0.2.0 -Installer .\UnforgettableView-0.2.0-setup-x64.exe
```

The script hashes the file you give it, builds the release URL and writes the three YAML
files (version, installer, `en-US` locale) with the schema version winget currently validates
against. Always use the published asset: Inno Setup embeds timestamps, so a locally built
installer has a different hash from the one CI published. Then:

1. Copy the folder into a fork of `microsoft/winget-pkgs` at
   `manifests/i/iyesska/UnforgettableView/<version>`.
2. Open a pull request titled `Update: iyesska.UnforgettableView to 0.2.0`.
3. Sign the Microsoft CLA if the bot asks; without it the pull request is not reviewed.
4. Validate locally with `winget validate --manifest <folder>` before pushing.

The first submission (0.1.21) is
[#506630](https://github.com/microsoft/winget-pkgs/pull/506630). Later releases update the
same package.

## Scoop

The bucket lives at [iyesska/scoop-bucket](https://github.com/iyesska/scoop-bucket). Update
`bucket/unforgettableview.json`:

- `version` to the new version,
- `architecture.64bit.url` and `hash` to the new installer and its SHA-256,
- keep `checkver` and `autoupdate` so the next update can be verified.

Or run `scoop checkver -u unforgettableview` in the bucket clone: it reads the latest GitHub
release and rewrites the version, URL and hash from the release's `SHA256SUMS.txt`.

```powershell
git -C ..\scoop-bucket add bucket/unforgettableview.json
git -C ..\scoop-bucket commit -m "Update UnforgettableView to 0.2.0"
git -C ..\scoop-bucket push
```

Test the manifest before pushing when Scoop is available:

```powershell
scoop install .\bucket\unforgettableview.json
scoop uninstall unforgettableview
```

## After the release

- Announce it where the change matters, with the specific fix or feature, not a generic
  "new version" post.
- Close the issues the release fixes, referencing the version.
- If the release changed the supported formats or the settings file, update the roadmap and
  the README's status note.
