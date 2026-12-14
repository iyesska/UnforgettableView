#Requires -Version 5.1
<#
    Builds the portable folder, its zip and (when Inno Setup is installed) the
    per-user installer. Writes SHA256SUMS.txt with the hashes of both artifacts.

    Examples:
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
        powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -Version 0.2.0 -NoZip

    The runtime DLLs are copied from build\release\bin. Run
    scripts\fetch-deps.ps1 before packaging when they are missing.
#>
param(
    [string]$Version = '',
    [switch]$SkipBuild,
    [switch]$NoZip,
    [switch]$NoInstaller
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$releaseBin = Join-Path $root 'build\release\bin'
$dist = Join-Path $root 'dist'

function Write-Step([string]$message) {
    Write-Host "==> $message" -ForegroundColor Cyan
}

function Get-ProjectVersion {
    $cmake = Join-Path $root 'CMakeLists.txt'
    $content = Get-Content -LiteralPath $cmake -Raw
    if ($content -notmatch 'project\(\s*UnforgettableView\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
        throw 'Could not read the version from CMakeLists.txt.'
    }
    return $Matches[1]
}

function Find-Iscc {
    $command = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($command) {
        return $command.Source
    }
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe'),
        (Join-Path $env:ProgramFiles 'Inno Setup 6\ISCC.exe')
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) {
            return $candidate
        }
    }
    return $null
}

if (-not $Version) {
    $Version = Get-ProjectVersion
}
if ($Version -notmatch '^[0-9]+\.[0-9]+\.[0-9]+([-.][0-9A-Za-z.-]+)?$') {
    throw "Unsupported version '$Version'."
}

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1') -Configuration Release -Test
    if ($LASTEXITCODE -ne 0) {
        throw "The Release build failed with exit code $LASTEXITCODE."
    }
}

$exe = Join-Path $releaseBin 'UnforgettableView.exe'
if (-not (Test-Path -LiteralPath $exe)) {
    throw "UnforgettableView.exe was not found in $releaseBin. Build Release first."
}

$dlls = Get-ChildItem -LiteralPath $releaseBin -File -Filter '*.dll'
if ($null -eq $dlls -or $dlls.Count -eq 0) {
    throw "No runtime DLLs were found in $releaseBin. Run scripts\fetch-deps.ps1 and rebuild."
}
if (-not ($dlls.Name -contains 'libmpv-2.dll')) {
    Write-Warning 'libmpv-2.dll is missing from the release output; video and audio will not play.'
}

New-Item -ItemType Directory -Path $dist -Force | Out-Null
$stageName = "UnforgettableView-$Version-portable-x64"
$stage = Join-Path $dist $stageName
if (Test-Path -LiteralPath $stage) {
    Write-Step "Removing the previous stage $stage"
    Remove-Item -LiteralPath $stage -Recurse -Force
}
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Write-Step "Staging the portable build in $stage"
Copy-Item -LiteralPath $exe -Destination $stage -Force
foreach ($dll in $dlls) {
    Copy-Item -LiteralPath $dll.FullName -Destination $stage -Force
}

$documents = @(
    @{ Source = (Join-Path $root 'README.md'); Target = 'README.md' },
    @{ Source = (Join-Path $root 'CHANGELOG.md'); Target = 'CHANGELOG.md' },
    @{ Source = (Join-Path $root 'LICENSE'); Target = 'LICENSE' }
)
foreach ($document in $documents) {
    if (Test-Path -LiteralPath $document.Source) {
        Copy-Item -LiteralPath $document.Source -Destination (Join-Path $stage $document.Target) -Force
    }
}

$licenses = Join-Path $stage 'licenses'
New-Item -ItemType Directory -Path $licenses -Force | Out-Null
$thirdPartyLicenses = @(
    @{ Source = (Join-Path $root 'third_party\mpv\LICENSE.txt'); Target = 'libmpv-LICENSE.txt' },
    @{ Source = (Join-Path $root 'third_party\ffmpeg\LICENSE.txt'); Target = 'FFmpeg-LICENSE.txt' },
    @{ Source = (Join-Path $root 'assets\fonts\OFL.txt'); Target = 'Manrope-OFL.txt' }
)
foreach ($license in $thirdPartyLicenses) {
    if (Test-Path -LiteralPath $license.Source) {
        Copy-Item -LiteralPath $license.Source -Destination (Join-Path $licenses $license.Target) -Force
    }
}

Write-Host ("    {0} files, {1:N1} MB" -f (Get-ChildItem -LiteralPath $stage -Recurse -File).Count,
    ((Get-ChildItem -LiteralPath $stage -Recurse -File | Measure-Object Length -Sum).Sum / 1MB))

$zip = Join-Path $dist "$stageName.zip"
if (-not $NoZip) {
    if (Test-Path -LiteralPath $zip) {
        Remove-Item -LiteralPath $zip -Force
    }
    Write-Step "Compressing $zip"
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal
    Write-Host ("    {0:N1} MB" -f ((Get-Item -LiteralPath $zip).Length / 1MB))
}

if (-not $NoInstaller) {
    $iscc = Find-Iscc
    if (-not $iscc) {
        Write-Warning 'Inno Setup 6 was not found; skipping the installer. Install it with: winget install JRSoftware.InnoSetup'
    } else {
        Write-Step "Compiling the installer with $iscc"
        & $iscc "/DAppVersion=$Version" "/DStageDir=$stage" "/DOutputDir=$dist" `
            (Join-Path $root 'installer\UnforgettableView.iss')
        if ($LASTEXITCODE -ne 0) {
            throw "Inno Setup failed with exit code $LASTEXITCODE."
        }
        $setup = Join-Path $dist "UnforgettableView-$Version-setup-x64.exe"
        if (Test-Path -LiteralPath $setup) {
            Write-Host ("    {0:N1} MB" -f ((Get-Item -LiteralPath $setup).Length / 1MB))
        }
    }
}

$checksum = Join-Path $dist 'SHA256SUMS.txt'
$artifacts = @($zip, (Join-Path $dist "UnforgettableView-$Version-setup-x64.exe"))
$hashes = @()
foreach ($artifact in $artifacts) {
    if (Test-Path -LiteralPath $artifact) {
        $artifactHash = (Get-FileHash -LiteralPath $artifact -Algorithm SHA256).Hash.ToLowerInvariant()
        $hashes += "$artifactHash  $(Split-Path -Leaf $artifact)"
    }
}
if ($hashes.Count -gt 0) {
    Write-Step "Writing $checksum"
    [System.IO.File]::WriteAllLines($checksum, $hashes, (New-Object System.Text.UTF8Encoding($false)))
    foreach ($line in $hashes) {
        Write-Host "    $line"
    }
} elseif (Test-Path -LiteralPath $checksum) {
    Remove-Item -LiteralPath $checksum -Force
}

Write-Step 'Artifacts'
Get-ChildItem -LiteralPath $dist -File | Sort-Object Name |
    ForEach-Object { Write-Host ("    {0}  ({1:N1} MB)" -f $_.Name, ($_.Length / 1MB)) }
