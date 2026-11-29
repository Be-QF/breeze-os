#Requires -Version 5.1
<#
    Start QEMU paused with a gdb stub on tcp::1234 and return immediately.
    Used by the "Breeze OS (QEMU + lldb)" launch configuration.
#>
[CmdletBinding()]
param(
    [int]$GdbPort = 1234,
    [int]$Memory = 128
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$IsoPath = Join-Path $Root 'dist\breeze.iso'

if (-not (Test-Path $IsoPath)) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$qemu = $null
if ($env:BREEZE_QEMU) { $qemu = $env:BREEZE_QEMU }
if (-not $qemu) {
    $cmd = Get-Command qemu-system-i386 -ErrorAction SilentlyContinue
    if ($cmd) { $qemu = $cmd.Source }
}
if (-not $qemu) {
    foreach ($path in @(
        'C:\Program Files\qemu\qemu-system-i386.exe',
        'C:\Program Files (x86)\qemu\qemu-system-i386.exe'
    )) {
        if (Test-Path $path) { $qemu = $path; break }
    }
}
if (-not $qemu) { throw 'qemu-system-i386 not found. Set BREEZE_QEMU.' }

& (Join-Path $PSScriptRoot 'stop-qemu.ps1') -Quiet

Start-Process -FilePath $qemu -ArgumentList @(
    '-m', "$Memory",
    '-cdrom', $IsoPath,
    '-boot', 'd',
    '-no-reboot',
    '-rtc', 'base=utc',
    '-S',
    '-gdb', "tcp::$GdbPort",
    '-serial', 'none',
    '-monitor', 'none'
) -WindowStyle Hidden

Start-Sleep -Milliseconds 700
Write-Host "QEMU is paused, gdb stub listening on 127.0.0.1:$GdbPort" -ForegroundColor Green
