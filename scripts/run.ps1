#Requires -Version 5.1
<#
    Run the Breeze ISO in QEMU.
        pwsh -File scripts/run.ps1              normal window
        pwsh -File scripts/run.ps1 -Debug       start paused with a gdb stub on :1234
        pwsh -File scripts/run.ps1 -Headless    no window, serial output on stdout
#>
[CmdletBinding()]
param(
    [switch]$Debug,
    [switch]$Headless,
    [int]$Memory = 128,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$IsoPath = Join-Path $Root 'dist\breeze.iso'

function Find-Qemu {
    if ($env:BREEZE_QEMU) { return $env:BREEZE_QEMU }
    $cmd = Get-Command qemu-system-i386 -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($path in @(
        'C:\Program Files\qemu\qemu-system-i386.exe',
        'C:\Program Files (x86)\qemu\qemu-system-i386.exe'
    )) {
        if (Test-Path $path) { return $path }
    }
    throw 'qemu-system-i386 not found. Install QEMU (winget install SoftwareFreedomConservancy.QEMU) or set BREEZE_QEMU.'
}

if (-not $SkipBuild -or -not (Test-Path $IsoPath)) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$qemu = Find-Qemu
$arguments = @(
    '-m', "$Memory",
    '-cdrom', $IsoPath,
    '-boot', 'd',
    '-no-reboot',
    '-rtc', 'base=utc'
)

if ($Debug) {
    $arguments += @('-s', '-S', '-serial', 'mon:stdio')
} elseif ($Headless) {
    $arguments += @('-display', 'none', '-serial', 'mon:stdio')
} else {
    $arguments += @('-serial', 'mon:stdio')
}

Write-Host "launching: $qemu $($arguments -join ' ')" -ForegroundColor Cyan
& $qemu @arguments
exit $LASTEXITCODE
