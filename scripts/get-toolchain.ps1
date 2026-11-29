#Requires -Version 5.1
<#
    Download a portable LLVM toolchain (llvm-mingw) into tools/ so that the
    project can be built without a system wide compiler.

        powershell -ExecutionPolicy Bypass -File scripts/get-toolchain.ps1
        powershell ... -Force        # redownload
#>
[CmdletBinding()]
param(
    [switch]$Force,
    [string]$Tag = ''
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$ToolsDir = Join-Path $Root 'tools'
$ZipPath = Join-Path $ToolsDir 'llvm-mingw.zip'
$AssetName = 'llvm-mingw-ucrt-x86_64.zip'

if (-not $Tag) { $Tag = 'latest' }

function Get-ReleaseInfo([string]$ReleaseTag) {
    $api = if ($ReleaseTag -eq 'latest') {
        'https://api.github.com/repos/mstorsjo/llvm-mingw/releases/latest'
    } else {
        "https://api.github.com/repos/mstorsjo/llvm-mingw/releases/tags/$ReleaseTag"
    }
    $headers = @{ 'User-Agent' = 'breeze-os-setup' }
    return Invoke-RestMethod -Uri $api -Headers $headers -UseBasicParsing
}

New-Item -ItemType Directory -Force -Path $ToolsDir | Out-Null

$existing = Get-ChildItem -Path $ToolsDir -Directory -Filter 'llvm-mingw*' -ErrorAction SilentlyContinue |
    Where-Object { Test-Path (Join-Path $_.FullName 'bin\clang++.exe') } |
    Select-Object -First 1

if ($existing -and -not $Force) {
    Write-Host "toolchain already present: $($existing.FullName)" -ForegroundColor Green
    exit 0
}

Write-Host "resolving llvm-mingw release ($Tag) ..."
$release = Get-ReleaseInfo $Tag
$asset = $release.assets | Where-Object { $_.name -like "*$AssetName" } | Select-Object -First 1
if (-not $asset) {
    $asset = $release.assets | Where-Object { $_.name -like '*x86_64.zip' } | Select-Object -First 1
}
if (-not $asset) {
    throw "no x86_64 zip asset found in release $($release.tag_name)"
}

Write-Host "downloading $($asset.name) ($([math]::Round($asset.size / 1MB)) MB) ..."
$ProgressPreference = 'SilentlyContinue'
Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $ZipPath -UseBasicParsing

Write-Host 'extracting ...'
Push-Location $ToolsDir
try {
    tar -xf $ZipPath
}
finally {
    Pop-Location
}
Remove-Item $ZipPath -Force

$dir = Get-ChildItem -Path $ToolsDir -Directory -Filter 'llvm-mingw*' |
    Where-Object { Test-Path (Join-Path $_.FullName 'bin\clang++.exe') } |
    Select-Object -First 1

if (-not $dir) {
    throw 'extraction did not produce an llvm-mingw directory with bin\clang++.exe'
}

Write-Host "toolchain ready: $($dir.FullName)" -ForegroundColor Green
Write-Host 'run: powershell -ExecutionPolicy Bypass -File scripts/build.ps1'
