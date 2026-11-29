#Requires -Version 5.1
<#
    Build the Breeze OS release artifacts into release/:

        release/
          Breeze-OS-1.0.iso            bootable CD image
          Breeze-OS-1.0-vmware.zip     VMware package (iso + vmx + notes)
          RELEASE-NOTES.md             release notes
          README.md                    project documentation
          SHA256SUMS.txt               checksums

        powershell -ExecutionPolicy Bypass -File scripts/release.ps1
        powershell ... -SkipBuild -Version 1.0
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [string]$Version = '1.0'
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$ReleaseDir = Join-Path $Root 'release'
$IsoPath = Join-Path $Root 'dist\breeze.iso'
$NotesPath = Join-Path $Root "docs\release-notes-$Version.md"
$VmwareZip = Join-Path $ReleaseDir "Breeze-OS-$Version-vmware.zip"
$ReleaseIso = Join-Path $ReleaseDir "Breeze-OS-$Version.iso"

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
if (-not (Test-Path $IsoPath)) {
    throw "ISO not found: $IsoPath"
}

New-Item -ItemType Directory -Force -Path $ReleaseDir | Out-Null
Copy-Item $IsoPath $ReleaseIso -Force

& (Join-Path $PSScriptRoot 'package.ps1') -SkipBuild -Version $Version -Output $VmwareZip

if (-not (Test-Path $NotesPath)) {
    throw "release notes not found: $NotesPath"
}
Copy-Item $NotesPath (Join-Path $ReleaseDir 'RELEASE-NOTES.md') -Force
Copy-Item (Join-Path $Root 'README.md') (Join-Path $ReleaseDir 'README.md') -Force

# README.md is copied for convenience but is not part of the published assets,
# so it is not listed in SHA256SUMS.txt either.
$artifacts = @(
    "Breeze-OS-$Version.iso",
    "Breeze-OS-$Version-vmware.zip",
    'RELEASE-NOTES.md'
)

$lines = foreach ($name in $artifacts) {
    $path = Join-Path $ReleaseDir $name
    $hash = (Get-FileHash $path -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $name"
}
$lines | Set-Content -Path (Join-Path $ReleaseDir 'SHA256SUMS.txt') -Encoding ASCII

Write-Host ''
Write-Host "Breeze OS $Version release ready" -ForegroundColor Green
Get-ChildItem $ReleaseDir -File | Sort-Object Name | ForEach-Object {
    Write-Host ("  {0,-32} {1,10:N0} B" -f $_.Name, $_.Length)
}
