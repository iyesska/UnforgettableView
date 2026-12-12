#Requires -Version 5.1
<#
    Builds UnforgettableView with the Visual Studio C++ toolchain and Ninja.
    Examples:
        powershell -ExecutionPolicy Bypass -File scripts\build.ps1
        powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Configuration Debug -Test
        powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Clean
#>
param(
    [ValidateSet('Debug', 'Release', 'RelWithDebInfo')]
    [string]$Configuration = 'Release',
    [switch]$Test,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root ('build\' + $Configuration.ToLowerInvariant())

function Find-VcVars {
    $candidates = @()
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path $vswhere) {
        $install = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -property installationPath 2>$null | Select-Object -First 1
        if ($install) {
            $candidates += Join-Path $install 'VC\Auxiliary\Build\vcvars64.bat'
        }
    }
    $candidates += @(
        'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat',
        'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\VC\Auxiliary\Build\vcvars64.bat'
    )
    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) {
            return $candidate
        }
    }
    return $null
}

$vcvars = Find-VcVars
if (-not $vcvars) {
    Write-Error 'Visual Studio 2022 with the C++ toolchain was not found. Install "Desktop development with C++".'
}

function Find-Ninja {
    $command = Get-Command ninja.exe -ErrorAction SilentlyContinue
    if ($command) {
        return $command.Source
    }
    $candidates = @(
        'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }
    return $null
}

$ninja = Find-Ninja
if (-not $ninja) {
    Write-Error 'Ninja was not found. Install the CMake tools component in Visual Studio.'
}

if ($Clean -and (Test-Path $build)) {
    Write-Host "Removing $build"
    Remove-Item -LiteralPath $build -Recurse -Force
}

New-Item -ItemType Directory -Force -Path $build | Out-Null

$configure = 'cmake -S "{0}" -B "{1}" -G Ninja -DCMAKE_BUILD_TYPE={2} -DCMAKE_MAKE_PROGRAM="{3}"' -f $root, $build, $Configuration, $ninja
$compile = 'cmake --build "{0}" --config {1}' -f $build, $Configuration

Write-Host "Configuring ($Configuration)..."
$command = 'call "{0}" >nul && {1} && {2}' -f $vcvars, $configure, $compile
& cmd.exe /d /s /c $command
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

if ($Test) {
    Write-Host 'Running tests...'
    $testCommand = 'call "{0}" >nul && ctest --test-dir "{1}" -C {2} --output-on-failure --no-tests=error' -f $vcvars, $build, $Configuration
    & cmd.exe /d /s /c $testCommand
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

$exe = Join-Path $build 'bin\UnforgettableView.exe'
if (Test-Path $exe) {
    Write-Host "Built $exe"
} else {
    Write-Error "The build finished but $exe was not found."
}
