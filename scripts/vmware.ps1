#Requires -Version 5.1
<#
    Run the Breeze ISO in VMware Workstation (or Player).

        powershell -ExecutionPolicy Bypass -File scripts/vmware.ps1
        powershell ... -Headless      # no VM window, serial log only
        powershell ... -Stop          # power off the Breeze VM
        powershell ... -NoBuild       # reuse the existing ISO

    The VM is defined by vmware/Breeze-OS.vmx: BIOS firmware, 128 MB RAM,
    boot from the El Torito CD, COM1 captured in vmware/vmware-serial.log.
#>
[CmdletBinding()]
param(
    [switch]$Headless,
    [switch]$Stop,
    [switch]$NoBuild
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$IsoPath = Join-Path $Root 'dist\breeze.iso'
$VmxPath = Join-Path $Root 'vmware\Breeze-OS.vmx'
$SerialLog = Join-Path $Root 'vmware\vmware-serial.log'

function Find-Vmrun {
    if ($env:BREEZE_VMRUN) {
        if (Test-Path $env:BREEZE_VMRUN) { return $env:BREEZE_VMRUN }
        throw "BREEZE_VMRUN points to a missing file: $($env:BREEZE_VMRUN)"
    }

    $cmd = Get-Command vmrun.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $candidates = New-Object System.Collections.Generic.List[string]
    foreach ($key in @(
        'HKLM:\SOFTWARE\VMware, Inc.\VMware Workstation',
        'HKLM:\SOFTWARE\WOW6432Node\VMware, Inc.\VMware Workstation',
        'HKLM:\SOFTWARE\VMware, Inc.\VMware Player',
        'HKLM:\SOFTWARE\WOW6432Node\VMware, Inc.\VMware Player'
    )) {
        if (Test-Path $key) {
            $install = (Get-ItemProperty $key -ErrorAction SilentlyContinue).InstallPath
            if ($install) { $candidates.Add((Join-Path $install 'vmrun.exe')) }
        }
    }
    foreach ($drive in @('C:', 'D:', 'E:')) {
        foreach ($vendor in @('VMware\VMware Workstation', 'VMware\VMware Player',
                              'VMware Player')) {
            $candidates.Add((Join-Path "$drive\Program Files" "$vendor\vmrun.exe"))
            $candidates.Add((Join-Path "$drive\Program Files (x86)" "$vendor\vmrun.exe"))
        }
    }

    foreach ($candidate in $candidates) {
        if ($candidate -and (Test-Path $candidate)) { return $candidate }
    }

    throw @'
vmrun.exe was not found. Install VMware Workstation/Player, or set BREEZE_VMRUN
to the full path of vmrun.exe.
'@
}

$vmrun = Find-Vmrun
$product = if ($vmrun -match 'VMware Player') { 'player' } else { 'ws' }

if (-not (Test-Path $VmxPath)) {
    throw "VM definition is missing: $VmxPath"
}

if ($Stop) {
    $output = & $vmrun -T $product stop $VmxPath hard 2>&1
    $code = $LASTEXITCODE
    if ($code -eq 0) {
        Write-Host 'Breeze VM powered off.' -ForegroundColor Green
    } elseif (($output -join ' ') -match 'not powered on|not running|not found') {
        Write-Host 'Breeze VM is not running.' -ForegroundColor Yellow
    } else {
        $output | ForEach-Object { Write-Host $_ }
        Write-Host "vmrun stop failed (exit code $code)." -ForegroundColor Red
    }
    exit 0
}

if (-not (Test-Path $IsoPath)) {
    if ($NoBuild) {
        throw "ISO not found: $IsoPath (run scripts/build.ps1 first)"
    }
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

# Make sure the ISO is not held by a running VM before VMware opens it.
try {
    $stream = [System.IO.File]::Open($IsoPath, 'Open', 'Read', 'ReadWrite')
    $stream.Close()
}
catch {
    throw "dist\breeze.iso is locked by another process. Run 'scripts\vmware.ps1 -Stop' first."
}

Remove-Item $SerialLog -ErrorAction SilentlyContinue

$arguments = @('-T', $product, 'start', $VmxPath)
if ($Headless) {
    $arguments += 'nogui'
}

Write-Host "vmrun : $vmrun" -ForegroundColor DarkGray
Write-Host "vmx   : $VmxPath" -ForegroundColor DarkGray
Write-Host "iso   : $IsoPath" -ForegroundColor DarkGray

& $vmrun @arguments
if ($LASTEXITCODE -ne 0) {
    throw "vmrun failed with exit code $LASTEXITCODE"
}

Write-Host ''
Write-Host 'Breeze VM started (BIOS firmware, boot from CD).' -ForegroundColor Green
if ($Headless) {
    Write-Host "serial log: $SerialLog"
    Write-Host 'stop it   : powershell -File scripts\vmware.ps1 -Stop'
} else {
    Write-Host 'Inside the VM: press Ctrl+G to grab the keyboard, Ctrl+Alt to release it.'
    Write-Host "serial log   : $SerialLog"
    Write-Host 'power off    : type poweroff inside Breeze, or scripts\vmware.ps1 -Stop'
}
