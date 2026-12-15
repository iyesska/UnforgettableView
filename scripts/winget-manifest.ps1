#Requires -Version 5.1
<#
    Writes the three winget manifests for a release into packaging\winget\<version>.

    Run it after the release is published, with -Installer pointing at the setup executable
    downloaded from the release page: Inno Setup embeds timestamps, so a local build is not
    byte-identical to the CI build and its hash would not match the asset. When -Installer
    is omitted the script reads dist\UnforgettableView-<version>-setup-x64.exe.

    Examples:
        powershell -ExecutionPolicy Bypass -File scripts\winget-manifest.ps1 -Version 0.2.0 -Installer .\UnforgettableView-0.2.0-setup-x64.exe
        powershell -ExecutionPolicy Bypass -File scripts\winget-manifest.ps1 -Version 0.2.0
#>

param(
    [string]$Version = '',
    [string]$Installer = '',
    [string]$OutputRoot = ''
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

if (-not $Version) {
    $cmake = Get-Content -LiteralPath (Join-Path $root 'CMakeLists.txt') -Raw
    if ($cmake -notmatch 'project\(\s*UnforgettableView\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        throw 'Could not read the version from CMakeLists.txt.'
    }
    $Version = $Matches[1]
}
if ($Version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+$') {
    throw "Unsupported version '$Version'."
}

if (-not $Installer) {
    $Installer = Join-Path $root "dist\UnforgettableView-$Version-setup-x64.exe"
}
if (-not (Test-Path -LiteralPath $Installer)) {
    throw "Installer not found: $Installer. Run scripts\package.ps1 first."
}
$asset = Split-Path -Leaf $Installer
if ($asset -notlike "*$Version*") {
    Write-Warning "The installer name '$asset' does not contain the version '$Version'."
}

if (-not $OutputRoot) {
    $OutputRoot = Join-Path $root 'packaging\winget'
}
$output = Join-Path $OutputRoot $Version
New-Item -ItemType Directory -Path $output -Force | Out-Null

$hash = (Get-FileHash -LiteralPath $Installer -Algorithm SHA256).Hash.ToUpperInvariant()
$url = "https://github.com/iyesska/UnforgettableView/releases/download/v$Version/$asset"

# Must match platform::supported_extensions() in src/platform/windows/shell_integration.cpp.
$extensions = @(
    'jpg', 'jpeg', 'png', 'gif', 'webp', 'bmp', 'tif', 'tiff', 'ico', 'avif', 'heic', 'jxl',
    'mp4', 'm4v', 'mkv', 'webm', 'mov', 'avi', 'wmv', 'flv', 'mpg', 'mpeg', 'ts', 'm2ts',
    'ogv', 'mp3', 'wav', 'flac', 'ogg', 'oga', 'm4a', 'aac', 'opus', 'wma', 'mp2', 'mts',
    '3gp'
)
$extensionLines = (($extensions | ForEach-Object { "  - $_" }) -join "`n")

$versionManifest = @'
# yaml-language-server: $schema=https://aka.ms/winget-manifest.version.1.28.0.schema.json

PackageIdentifier: iyesska.UnforgettableView
PackageVersion: __VERSION__
DefaultLocale: en-US
ManifestType: version
ManifestVersion: 1.28.0
'@

$installerManifest = @'
# yaml-language-server: $schema=https://aka.ms/winget-manifest.installer.1.28.0.schema.json

PackageIdentifier: iyesska.UnforgettableView
PackageVersion: __VERSION__
Platform:
  - Windows.Desktop
MinimumOSVersion: 10.0.17763.0
InstallerType: inno
Scope: user
InstallModes:
  - interactive
  - silent
  - silentWithProgress
UpgradeBehavior: install
FileExtensions:
__EXTENSIONS__
Installers:
  - Architecture: x64
    InstallerUrl: __URL__
    InstallerSha256: __HASH__
ManifestType: installer
ManifestVersion: 1.28.0
'@

$localeManifest = @'
# yaml-language-server: $schema=https://aka.ms/winget-manifest.defaultLocale.1.28.0.schema.json

PackageIdentifier: iyesska.UnforgettableView
PackageVersion: __VERSION__
PackageLocale: en-US
Publisher: iyesska
PublisherUrl: https://github.com/iyesska
PublisherSupportUrl: https://github.com/iyesska/UnforgettableView/issues
Author: iyesska
PackageName: UnforgettableView
PackageUrl: https://github.com/iyesska/UnforgettableView
License: GPL-3.0-or-later
LicenseUrl: https://github.com/iyesska/UnforgettableView/blob/main/LICENSE
Copyright: Copyright (C) 2026 iyesska
ShortDescription: "A fast, native media viewer for Windows: images, video, GIFs and audio."
Description: >-
  UnforgettableView opens images, video, animated GIFs and audio in one native Win32
  window, with no browser runtime and no telemetry. It plays video through libmpv and
  steps frame by frame in both directions, with reverse playback, speed control and A-B
  loop. Images are decoded through WIC, with an FFmpeg fallback for HEIC, AVIF, JPEG XL,
  TGA and EXR, and the folder grid, tabs, EXIF panel and audio waveforms keep the file
  on screen instead of in another window. Written in C++23 with Direct2D and DirectWrite.
Tags:
  - media-player
  - image-viewer
  - video-player
  - gif
  - audio
  - ffmpeg
  - libmpv
  - win32
  - cpp
ReleaseNotesUrl: https://github.com/iyesska/UnforgettableView/releases/tag/v__VERSION__
ManifestType: defaultLocale
ManifestVersion: 1.28.0
'@

$files = @{
    'iyesska.UnforgettableView.yaml' = $versionManifest
    'iyesska.UnforgettableView.installer.yaml' = $installerManifest
    'iyesska.UnforgettableView.locale.en-US.yaml' = $localeManifest
}

$encoding = New-Object System.Text.UTF8Encoding($false)
foreach ($name in $files.Keys) {
    $content = $files[$name].
        Replace('__VERSION__', $Version).
        Replace('__EXTENSIONS__', $extensionLines).
        Replace('__URL__', $url).
        Replace('__HASH__', $hash)
    [System.IO.File]::WriteAllText((Join-Path $output $name), $content, $encoding)
}

Write-Host "Wrote $output" -ForegroundColor Green
Write-Host "  SHA256 $hash"
Write-Host 'Copy the folder into a winget-pkgs fork at manifests\i\iyesska\UnforgettableView\<version>.'
Write-Host 'Validate with: winget validate --manifest <folder>'
