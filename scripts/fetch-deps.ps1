# Fetches the runtime binaries that are too large to commit:
#   third_party/mpv/libmpv-2.dll          playback engine
#   third_party/ffmpeg/{include,lib,bin}  probe, thumbnails and waveforms
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File scripts/fetch-deps.ps1
#   powershell -ExecutionPolicy Bypass -File scripts/fetch-deps.ps1 -Force
#
# FFmpeg headers are committed under third_party/ffmpeg/include so the build is
# reproducible; the matching DLLs and import libraries are downloaded here.

[CmdletBinding()]
param(
    [switch]$Force,
    [string]$MpvUrl = '',
    [string]$FFmpegUrl = 'https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl-shared.zip'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$thirdParty = Join-Path $root 'third_party'
$mpvDir = Join-Path $thirdParty 'mpv'
$ffmpegDir = Join-Path $thirdParty 'ffmpeg'
$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) 'unforgettable-deps'

function Write-Step([string]$message) {
    Write-Host "==> $message" -ForegroundColor Cyan
}

function Ensure-Directory([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) {
        New-Item -ItemType Directory -Path $path -Force | Out-Null
    }
}

function Clear-Directory([string]$path) {
    if (Test-Path -LiteralPath $path) {
        Remove-Item -LiteralPath $path -Recurse -Force
    }
    Ensure-Directory $path
}

function Invoke-Download([string]$url, [string]$destination) {
    if (Test-Path -LiteralPath $url) {
        Write-Step "Using local archive $url"
        Copy-Item -LiteralPath $url -Destination $destination -Force
        return
    }
    Write-Step "Downloading $url"
    Invoke-WebRequest -Uri $url -OutFile $destination -UseBasicParsing
}

function Expand-ArchiveWithTar([string]$archive, [string]$destination) {
    Ensure-Directory $destination
    & tar -xf $archive -C $destination
    if ($LASTEXITCODE -ne 0) {
        throw "Could not extract $archive. Windows tar (bsdtar) failed with exit code $LASTEXITCODE."
    }
}

function Find-FirstFile([string]$rootPath, [string]$filter) {
    Get-ChildItem -LiteralPath $rootPath -Recurse -File -Filter $filter |
        Select-Object -First 1
}

function Resolve-MpvArchiveUrl {
    Write-Step 'Resolving the latest libmpv development build from SourceForge'
    $rss = Invoke-RestMethod -Uri 'https://sourceforge.net/projects/mpv-player-windows/rss?path=/libmpv' -UseBasicParsing
    $candidate = $rss |
        Where-Object { $_.link -match '/libmpv/(mpv-dev-x86_64-\d{8}-git[^/]+\.7z)/download' } |
        Select-Object -First 1
    if ($null -eq $candidate) {
        throw 'Could not find mpv-dev-x86_64-*.7z in the SourceForge feed. Pass -MpvUrl explicitly.'
    }
    $link = [string]$candidate.link
    if ($link -match '^(https://sourceforge\.net/.+?/download)$') {
        return $Matches[1]
    }
    return $link
}

function Install-Mpv {
    $dll = Join-Path $mpvDir 'libmpv-2.dll'
    $clientHeader = Join-Path $mpvDir 'include\mpv\client.h'
    if (-not $Force -and (Test-Path -LiteralPath $dll) -and (Test-Path -LiteralPath $clientHeader)) {
        Write-Step 'mpv already present; skipping (use -Force to refresh)'
        return
    }

    $url = if ($MpvUrl) { $MpvUrl } else { Resolve-MpvArchiveUrl }
    $work = Join-Path $tempRoot 'mpv'
    $extract = Join-Path $work 'extract'
    Clear-Directory $work
    $archive = Join-Path $work 'mpv-dev.7z'
    Invoke-Download $url $archive
    Expand-ArchiveWithTar $archive $extract

    $library = Find-FirstFile $extract 'libmpv-2.dll'
    if ($null -eq $library) {
        throw 'libmpv-2.dll was not found in the downloaded archive.'
    }
    Ensure-Directory $mpvDir
    Copy-Item -LiteralPath $library.FullName -Destination $dll -Force

    $client = Find-FirstFile $extract 'client.h'
    if ($null -eq $client) {
        throw 'The mpv headers were not found in the downloaded archive.'
    }
    $headers = Split-Path -Parent (Split-Path -Parent $client.FullName)
    if ((Split-Path -Leaf $headers) -ne 'include') {
        throw "Unexpected mpv header layout: $($client.FullName)"
    }
    $targetHeaders = Join-Path $mpvDir 'include'
    Clear-Directory $targetHeaders
    Copy-Item -Path (Join-Path $headers '*') -Destination $targetHeaders -Recurse -Force

    $license = Find-FirstFile $extract 'LICENSE*'
    if ($null -ne $license) {
        Copy-Item -LiteralPath $license.FullName -Destination (Join-Path $mpvDir 'LICENSE.txt') -Force
    }
    Write-Step "Installed mpv into $mpvDir"
}

function Install-FFmpeg {
    $lib = Join-Path $ffmpegDir 'lib\avformat.lib'
    if (-not $Force -and (Test-Path -LiteralPath $lib)) {
        $dll = Get-ChildItem -LiteralPath (Join-Path $ffmpegDir 'bin') -Filter 'avcodec-*.dll' -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($null -ne $dll) {
            Write-Step 'FFmpeg already present; skipping (use -Force to refresh)'
            return
        }
    }

    $work = Join-Path $tempRoot 'ffmpeg'
    $extract = Join-Path $work 'extract'
    Clear-Directory $work
    $archive = Join-Path $work 'ffmpeg-shared.zip'
    Invoke-Download $FFmpegUrl $archive
    Expand-ArchiveWithTar $archive $extract

    $header = Find-FirstFile $extract 'avformat.h'
    if ($null -eq $header) {
        throw 'FFmpeg headers were not found in the downloaded archive.'
    }
    $includeDir = Split-Path -Parent (Split-Path -Parent $header.FullName)
    if ((Split-Path -Leaf $includeDir) -ne 'include') {
        throw "Unexpected FFmpeg layout: $($header.FullName)"
    }
    $package = Split-Path -Parent $includeDir
    Ensure-Directory $ffmpegDir

    $sourceInclude = Join-Path $package 'include'
    if (Test-Path -LiteralPath $sourceInclude) {
        # Headers are tracked in git so the build does not depend on the download.
        Write-Step 'Keeping the committed FFmpeg headers'
    }

    $sourceLib = Join-Path $package 'lib'
    if (-not (Test-Path -LiteralPath $sourceLib)) {
        throw 'The FFmpeg archive does not contain a lib directory.'
    }
    $targetLib = Join-Path $ffmpegDir 'lib'
    Clear-Directory $targetLib
    Copy-Item -Path (Join-Path $sourceLib '*') -Destination $targetLib -Recurse -Force

    $sourceBin = Join-Path $package 'bin'
    $targetBin = Join-Path $ffmpegDir 'bin'
    Clear-Directory $targetBin
    Get-ChildItem -LiteralPath $sourceBin -File -Filter '*.dll' |
        Where-Object { $_.Name -match '^(avcodec|avformat|avutil|swscale|swresample)-' } |
        ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $targetBin -Force }

    $license = Join-Path $package 'LICENSE.txt'
    if (Test-Path -LiteralPath $license) {
        Copy-Item -LiteralPath $license -Destination (Join-Path $ffmpegDir 'LICENSE.txt') -Force
    }
    Write-Step "Installed FFmpeg into $ffmpegDir"
}

Ensure-Directory $thirdParty
Ensure-Directory $tempRoot
Install-Mpv
Install-FFmpeg
Write-Step 'Dependencies are ready. Re-run CMake so the new binaries are copied next to the executable.'
