#Requires -Version 5.1
<#
    Checks that every relative link and image reference in the project Markdown points at
    a file that exists. External links and anchors are not fetched: CI must not depend on
    the network. Run from the repository root or through CI:

        powershell -ExecutionPolicy Bypass -File scripts\check-docs.ps1
#>

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$files = @(& git -C $root ls-files '*.md')
if ($LASTEXITCODE -ne 0) {
    throw 'git ls-files failed. Run this script inside the repository.'
}

$checked = 0
$missing = New-Object System.Collections.Generic.List[string]
$patterns = @(
    '!?\[[^\]]*\]\(([^)\s]+)(?:\s+"[^"]*")?\)',
    '<(?:img|a)\s[^>]*?(?:src|href)="([^"]+)"'
)

foreach ($relative in $files) {
    if ($relative -match '^(third_party|\.opencode)/') {
        continue
    }
    $path = Join-Path $root $relative
    if (-not (Test-Path -LiteralPath $path)) {
        continue
    }

    $text = [System.IO.File]::ReadAllText($path)
    # Links inside fenced blocks are examples, not references.
    $text = [regex]::Replace($text, '(?s)```.*?```', '')
    $text = [regex]::Replace($text, '(?s)~~~.*?~~~', '')
    $directory = Split-Path -Parent $path

    foreach ($pattern in $patterns) {
        foreach ($match in [regex]::Matches($text, $pattern)) {
            $target = $match.Groups[1].Value.Trim()
            if ($target -match '^(?:[a-z][a-z0-9+.-]*:|#|//)') {
                continue
            }
            $target = ($target -split '[?#]')[0]
            if (-not $target) {
                continue
            }
            $checked++
            $resolved = [System.IO.Path]::GetFullPath((Join-Path $directory $target))
            if (-not (Test-Path -LiteralPath $resolved)) {
                $missing.Add("$relative -> $target")
            }
        }
    }
}

if ($missing.Count -gt 0) {
    Write-Host "Broken documentation links:" -ForegroundColor Red
    foreach ($entry in $missing) {
        Write-Host "  $entry" -ForegroundColor Red
    }
    exit 1
}

Write-Host "Documentation links look good: $checked relative references in $($files.Count) files." -ForegroundColor Green
