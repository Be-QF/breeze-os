#Requires -Version 5.1
<#
    Boot Breeze headless, run a couple of shell commands and save a screenshot
    of the VGA/VBE screen (PNG converted from QEMU's PPM dump).

        powershell -ExecutionPolicy Bypass -File scripts/screenshot.ps1
        powershell ... -SkipBuild -OutFile docs/help.png -Command "help"
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [string]$OutFile = '',
    [string]$Command = 'about',
    [int]$SerialPort = 45681,
    [int]$MonitorPort = 45682
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$IsoPath = Join-Path $Root 'dist\breeze.iso'
if (-not $OutFile) { $OutFile = Join-Path $Root 'docs\screenshot.png' }

if (-not $SkipBuild) {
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

New-Item -ItemType Directory -Force -Path (Split-Path -Parent $OutFile) | Out-Null
$ppmFile = [System.IO.Path]::ChangeExtension($OutFile, '.ppm')
Remove-Item $ppmFile -ErrorAction SilentlyContinue

function Convert-PpmToPng([string]$PpmPath, [string]$PngPath) {
    Add-Type -AssemblyName System.Drawing
    $bytes = [System.IO.File]::ReadAllBytes($PpmPath)
    $header = [System.Text.Encoding]::ASCII.GetString($bytes, 0, [Math]::Min(64, $bytes.Length))
    $match = [regex]::Match($header, 'P6\s+(\d+)\s+(\d+)\s+255\s')
    if (-not $match.Success) { throw 'unsupported PPM header from QEMU' }
    $width = [int]$match.Groups[1].Value
    $height = [int]$match.Groups[2].Value
    $offset = $match.Length
    $rowBytes = $width * 3

    $bitmap = New-Object System.Drawing.Bitmap($width, $height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $rect = New-Object System.Drawing.Rectangle(0, 0, $width, $height)
    $data = $bitmap.LockBits($rect, [System.Drawing.Imaging.ImageLockMode]::WriteOnly, $bitmap.PixelFormat)
    try {
        $stride = $data.Stride
        $pixels = New-Object byte[] ($stride * $height)
        for ($y = 0; $y -lt $height; ++$y) {
            [Array]::Copy($bytes, $offset + ($y * $rowBytes), $pixels, $y * $stride, $rowBytes)
        }
        [System.Runtime.InteropServices.Marshal]::Copy($pixels, 0, $data.Scan0, $pixels.Length)
    }
    finally {
        $bitmap.UnlockBits($data)
    }
    $bitmap.Save($PngPath, [System.Drawing.Imaging.ImageFormat]::Png)
    $bitmap.Dispose()
}


$process = Start-Process -FilePath $qemu -ArgumentList @(
    '-m', '128',
    '-cdrom', $IsoPath,
    '-boot', 'd',
    '-display', 'none',
    '-no-reboot',
    '-rtc', 'base=utc',
    '-serial', "tcp:127.0.0.1:$SerialPort,server",
    '-monitor', "tcp:127.0.0.1:$MonitorPort,server"
) -PassThru -WindowStyle Hidden

Start-Sleep -Milliseconds 700
$monitor = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $MonitorPort)
$serial = New-Object System.Net.Sockets.TcpClient('127.0.0.1', $SerialPort)
$monitorStream = $monitor.GetStream()
$serialStream = $serial.GetStream()

$screenText = New-Object System.Text.StringBuilder
$buffer = New-Object byte[] 8192

function Pump-Serial {
    while ($serialStream.DataAvailable) {
        $count = $serialStream.Read($buffer, 0, $buffer.Length)
        if ($count -le 0) { break }
        [void]$screenText.Append([System.Text.Encoding]::ASCII.GetString($buffer, 0, $count))
    }
}

function Send-Monitor([string]$Text) {
    $bytes = [System.Text.Encoding]::ASCII.GetBytes("$Text`n")
    $monitorStream.Write($bytes, 0, $bytes.Length)
    $monitorStream.Flush()
    Start-Sleep -Milliseconds 130
}

function Send-Text([string]$Text) {
    foreach ($character in $Text.ToCharArray()) {
        $name = if ($character -eq ' ') { 'spc' } else { [string]$character }
        Send-Monitor "sendkey $name"
        Start-Sleep -Milliseconds 200
    }
    Send-Monitor 'sendkey ret'
}

try {
    $deadline = [DateTime]::UtcNow.AddSeconds(25)
    while ([DateTime]::UtcNow -lt $deadline) {
        Pump-Serial
        if ($screenText.ToString().Contains('breeze>')) { break }
        Start-Sleep -Milliseconds 100
    }
    Start-Sleep -Milliseconds 400

    Send-Text 'clear'
    Send-Text $Command
    Start-Sleep -Milliseconds 800
    Pump-Serial

    Send-Monitor "screendump $ppmFile"
    Start-Sleep -Milliseconds 800
}
finally {
    try {
        Send-Monitor 'quit'
        Start-Sleep -Milliseconds 300
    }
    catch {
    }
    $monitor.Dispose()
    $serial.Dispose()
    if (-not $process.HasExited) {
        Start-Sleep -Milliseconds 400
        if (-not $process.HasExited) { $process.Kill() }
    }
}

if (-not (Test-Path $ppmFile)) { throw "screenshot was not written: $ppmFile" }
Convert-PpmToPng $ppmFile $OutFile
Remove-Item $ppmFile -Force
Get-Item $OutFile | Select-Object FullName, Length
