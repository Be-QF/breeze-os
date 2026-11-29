#Requires -Version 5.1
<#
    Package a standalone "VMware ready" ZIP:

        Breeze-OS/
          breeze.iso        bootable CD image
          Breeze-OS.vmx     VMware virtual machine (BIOS, CD boot)
          QUICKSTART-zh.txt Chinese quick start notes

        powershell -ExecutionPolicy Bypass -File scripts/package.ps1
        powershell ... -SkipBuild -Version 0.2.0
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [string]$Version = '1.0',
    [string]$Output = ''
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$IsoPath = Join-Path $Root 'dist\breeze.iso'
$VmxTemplate = Join-Path $Root 'vmware\Breeze-OS.vmx'
$QuickStart = Join-Path $Root 'docs\vmware-quickstart.txt'

if (-not $Output) {
    $Output = Join-Path $Root "dist\Breeze-OS-$Version-vmware.zip"
}

if (-not $SkipBuild -or -not (Test-Path $IsoPath)) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

foreach ($required in @($VmxTemplate, $QuickStart)) {
    if (-not (Test-Path $required)) {
        throw "missing packaging input: $required"
    }
}

$stageRoot = Join-Path $Root 'build\package'
$stageDir = Join-Path $stageRoot 'Breeze-OS'
if (Test-Path $stageRoot) { Remove-Item -Recurse -Force $stageRoot }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

Copy-Item $IsoPath (Join-Path $stageDir 'breeze.iso') -Force
Copy-Item $QuickStart (Join-Path $stageDir 'QUICKSTART-zh.txt') -Force

# Standalone VMX: the ISO sits next to it.
$vmx = Get-Content $VmxTemplate -Raw
$vmx = $vmx -replace '\.\./dist/breeze\.iso', 'breeze.iso'
Set-Content -Path (Join-Path $stageDir 'Breeze-OS.vmx') -Value $vmx -Encoding ASCII

if (Test-Path $Output) { Remove-Item $Output -Force }
Compress-Archive -Path $stageDir -DestinationPath $Output -CompressionLevel Optimal

$size = (Get-Item $Output).Length
Write-Host ''
Write-Host 'Package ready' -ForegroundColor Green
Write-Host ("  zip      : {0} ({1:N0} bytes)" -f $Output, $size)
Write-Host '  contents : breeze.iso, Breeze-OS.vmx, QUICKSTART-zh.txt'
