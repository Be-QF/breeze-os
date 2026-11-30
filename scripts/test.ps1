#Requires -Version 5.1
<#
    Automated smoke test for Breeze OS.

    Boots dist/breeze.iso headless, captures the serial log, waits for the
    shell prompt, drives the shell through the QEMU monitor (sendkey) and
    checks the results - including a real ACPI power-off at the end.

        powershell -ExecutionPolicy Bypass -File scripts/test.ps1
        powershell ... -SkipBuild      # reuse the existing ISO
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [int]$TimeoutSeconds = 45,
    [int]$SerialPort = 45651,
    [int]$MonitorPort = 45652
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
    throw 'qemu-system-i386 not found. Install QEMU or set BREEZE_QEMU.'
}

function Connect-Tcp([int]$Port, [int]$TimeoutMs = 8000) {
    $deadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    while ([DateTime]::UtcNow -lt $deadline) {
        $client = New-Object System.Net.Sockets.TcpClient
        try {
            $client.Connect('127.0.0.1', $Port)
            return $client
        }
        catch {
            $client.Dispose()
            Start-Sleep -Milliseconds 100
        }
    }
    throw "cannot connect to 127.0.0.1:$Port"
}

function Read-Available([System.Net.Sockets.TcpClient]$Client, $Builder) {
    if (-not $Client) { return }
    try {
        $stream = $Client.GetStream()
        while ($stream.DataAvailable) {
            $buffer = New-Object byte[] 8192
            $count = $stream.Read($buffer, 0, $buffer.Length)
            if ($count -le 0) { break }
            [void]$Builder.Append([System.Text.Encoding]::ASCII.GetString($buffer, 0, $count))
        }
    }
    catch {
        # the socket is closed once QEMU powers off
    }
}

function Send-Monitor([System.Net.Sockets.TcpClient]$Client, [string]$Command) {
    $bytes = [System.Text.Encoding]::ASCII.GetBytes("$Command`n")
    $stream = $Client.GetStream()
    $stream.Write($bytes, 0, $bytes.Length)
    $stream.Flush()
}

function Send-Command([System.Net.Sockets.TcpClient]$Client, [string]$Text) {
    foreach ($character in $Text.ToCharArray()) {
        $name = switch ($character) {
            ' ' { 'spc' }
            '.' { 'dot' }
            ',' { 'comma' }
            '/' { 'slash' }
            '-' { 'minus' }
            ':' { 'shift-semicolon' }
            '=' { 'equal' }
            default { [string]$character }
        }
        Send-Monitor $Client "sendkey $name"
        Start-Sleep -Milliseconds 95
    }
    Send-Monitor $Client 'sendkey ret'
}

function Wait-For([System.Net.Sockets.TcpClient]$SerialClient, $Builder, [string]$Needle,
                  [int]$Seconds = 8) {
    $deadline = [DateTime]::UtcNow.AddSeconds($Seconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        Read-Available $SerialClient $Builder
        if ($Builder.ToString().Contains($Needle)) { return $true }
        Start-Sleep -Milliseconds 80
    }
    return $false
}

if (-not $SkipBuild) {
    & (Join-Path $PSScriptRoot 'build.ps1')
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
if (-not (Test-Path $IsoPath)) {
    throw "ISO not found: $IsoPath (run scripts/build.ps1 first)"
}

& (Join-Path $PSScriptRoot 'stop-qemu.ps1') -Quiet

# Serve a local file over HTTP so the guest can fetch it through 10.0.2.2:8000.
$webDir = Join-Path $Root 'build\web'
New-Item -ItemType Directory -Force -Path $webDir | Out-Null
Set-Content -Path (Join-Path $webDir 'hello.txt') -Value 'BREEZE_HTTP_OK' -NoNewline
$python = Get-Command python.exe -ErrorAction SilentlyContinue
if (-not $python) {
    $fallback = 'C:\Users\83141\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
    if (Test-Path $fallback) { $python = [pscustomobject]@{ Source = $fallback } }
}
$webServer = $null
if ($python) {
    $webServer = Start-Process -FilePath $python.Source -ArgumentList @(
        '-m','http.server','8000','--bind','127.0.0.1','--directory',$webDir
    ) -PassThru -WindowStyle Hidden
    Start-Sleep -Milliseconds 900
    Write-Host 'host web server: http://127.0.0.1:8000 (guest: 10.0.2.2:8000)' -ForegroundColor DarkGray
}

$qemu = Find-Qemu
$arguments = @(
    '-m', '128',
    '-cdrom', $IsoPath,
    '-boot', 'd',
    '-display', 'none',
    '-no-reboot',
    '-netdev', 'user,id=n0', '-device', 'e1000,netdev=n0',
    '-rtc', 'base=utc',
    '-serial', "tcp:127.0.0.1:$SerialPort,server",
    '-monitor', "tcp:127.0.0.1:$MonitorPort,server"
)

Write-Host "starting QEMU (serial :$SerialPort, monitor :$MonitorPort)" -ForegroundColor Cyan
$process = Start-Process -FilePath $qemu -ArgumentList $arguments -PassThru -WindowStyle Hidden

$serialText = New-Object System.Text.StringBuilder
$monitor = $null
$serial = $null
$failures = New-Object System.Collections.Generic.List[string]

try {
    $monitor = Connect-Tcp $MonitorPort
    $serial = Connect-Tcp $SerialPort
    Start-Sleep -Milliseconds 300

    # The XP desktop starts by default.  Open an app with F1, then press Esc to
    # get back to the command line for the shell tests below.
    if (-not (Wait-For $serial $serialText '[gui] start' $TimeoutSeconds)) {
        throw 'the desktop never started'
    }
    Start-Sleep -Milliseconds 400
    # Theme hotkeys: F9 = Windows 10, F11 = Windows 11.
    Send-Monitor $monitor 'sendkey f9'
    Wait-For $serial $serialText '[gui] theme win10' 8 | Out-Null
    Send-Monitor $monitor 'sendkey f11'
    Wait-For $serial $serialText '[gui] theme win11' 8 | Out-Null
    # F10 opens the start menu, Esc closes it.
    Send-Monitor $monitor 'sendkey f10'
    Wait-For $serial $serialText '[gui] menu open' 8 | Out-Null
    Send-Monitor $monitor 'sendkey esc'
    Wait-For $serial $serialText '[gui] menu close' 8 | Out-Null
    Send-Monitor $monitor 'sendkey f1'
    Wait-For $serial $serialText '[gui] open' 8 | Out-Null
    # File Explorer opens with F12 (seeded RAMFS files are listed).
    Send-Monitor $monitor 'sendkey f12'
    Wait-For $serial $serialText '[gui] open File Explorer' 8 | Out-Null
    Wait-For $serial $serialText '[files] init' 8 | Out-Null
    # Breeze Browser opens with F7.
    Send-Monitor $monitor 'sendkey f7'
    Wait-For $serial $serialText '[gui] open Breeze Browser' 8 | Out-Null
    Start-Sleep -Milliseconds 400
    # Type a page name in the address bar and press Enter.
    Send-Monitor $monitor 'sendkey g'
    Send-Monitor $monitor 'sendkey a'
    Send-Monitor $monitor 'sendkey l'
    Send-Monitor $monitor 'sendkey l'
    Send-Monitor $monitor 'sendkey e'
    Send-Monitor $monitor 'sendkey r'
    Send-Monitor $monitor 'sendkey y'
    Send-Monitor $monitor 'sendkey ret'
    Wait-For $serial $serialText '[browser] nav breeze://gallery' 8 | Out-Null
    Wait-For $serial $serialText '[browser] image cloud' 8 | Out-Null
    # Fetch a real page from the host web server.
    Send-Command $monitor 'http://10.0.2.2:8000/hello.txt'
    Wait-For $serial $serialText '[browser] http http://10.0.2.2:8000/hello.txt' 15 | Out-Null
    Send-Monitor $monitor 'sendkey esc'
    Wait-For $serial $serialText '[gui] exit' 8 | Out-Null
    if (-not (Wait-For $serial $serialText 'breeze>' $TimeoutSeconds)) {
        throw 'the shell prompt never appeared after leaving the desktop'
    }
    Start-Sleep -Milliseconds 300

    Send-Command $monitor 'help'
    Wait-For $serial $serialText 'Available commands:' 6 | Out-Null

    Send-Command $monitor 'write note hello breeze'
    Wait-For $serial $serialText 'byte(s) written' 6 | Out-Null

    Send-Command $monitor 'cat note'
    Wait-For $serial $serialText 'hello breeze' 6 | Out-Null

    Send-Command $monitor 'ls'
    Wait-For $serial $serialText 'file(s),' 6 | Out-Null

    Send-Command $monitor 'sysinfo'
    Wait-For $serial $serialText 'paging : on' 6 | Out-Null

    Send-Command $monitor 'mode'
    Wait-For $serial $serialText 'framebuffer' 6 | Out-Null

    Send-Command $monitor 'net'
    Wait-For $serial $serialText 'Intel e1000' 6 | Out-Null

    Send-Command $monitor 'ping 10.0.2.2'
    Wait-For $serial $serialText 'reply from 10.0.2.2' 10 | Out-Null

    Send-Command $monitor 'http 10.0.2.2:8000 /hello.txt'
    Wait-For $serial $serialText 'HTTP/1.0 200 OK' 15 | Out-Null
    Wait-For $serial $serialText 'BREEZE_HTTP_OK' 8 | Out-Null

    Send-Command $monitor 'progs'
    Wait-For $serial $serialText 'bundled ELF32 programs' 6 | Out-Null

    Send-Command $monitor 'run hello'
    Wait-For $serial $serialText '[hello] Hello from an ELF program' 8 | Out-Null
    Wait-For $serial $serialText 'exited with code 0' 8 | Out-Null

    Send-Command $monitor 'run fileio'
    Wait-For $serial $serialText '[fileio] reading it back' 8 | Out-Null
    Wait-For $serial $serialText 'exited with code 0' 8 | Out-Null

    Send-Command $monitor 'run lua'
    Wait-For $serial $serialText 'Hello from Lua 5.4 on Breeze OS!' 10 | Out-Null
    Wait-For $serial $serialText 'Breeze + Lua = ready' 10 | Out-Null
    Wait-For $serial $serialText 'exited with code 0' 8 | Out-Null

    Send-Command $monitor 'run winhello'
    Wait-For $serial $serialText '[pe] import dll kernel32.dll' 8 | Out-Null
    Wait-For $serial $serialText '[win32] Hello from a PE32 program' 8 | Out-Null
    Wait-For $serial $serialText 'exited with code 0' 8 | Out-Null

    Send-Command $monitor 'run winguess'
    Wait-For $serial $serialText '[pe] import dll user32.dll' 8 | Out-Null
    Wait-For $serial $serialText '[win32gui] window shown' 10 | Out-Null
    Send-Monitor $monitor 'sendkey esc'
    Wait-For $serial $serialText '[win32gui] window closed' 8 | Out-Null
    Start-Sleep -Milliseconds 2000

    Send-Command $monitor 'run winguess2'
    Wait-For $serial $serialText '[win32gui] window shown' 10 | Out-Null
    Send-Monitor $monitor 'sendkey a'
    Wait-For $serial $serialText '[win32gui] key' 8 | Out-Null
    Send-Monitor $monitor 'sendkey b'
    Send-Monitor $monitor 'sendkey c'
    Start-Sleep -Milliseconds 400
    Send-Monitor $monitor 'sendkey esc'
    Wait-For $serial $serialText '[win32gui] window closed' 8 | Out-Null

    Send-Command $monitor 'poweroff'
    Wait-For $serial $serialText 'Powering off' 6 | Out-Null

    $shutdownDeadline = [DateTime]::UtcNow.AddSeconds(12)
    while ([DateTime]::UtcNow -lt $shutdownDeadline -and -not $process.HasExited) {
        Read-Available $serial $serialText
        Start-Sleep -Milliseconds 150
    }
    # Drain whatever QEMU wrote before it closed the sockets.
    $drainDeadline = [DateTime]::UtcNow.AddSeconds(2)
    while ([DateTime]::UtcNow -lt $drainDeadline) {
        Read-Available $serial $serialText
        Start-Sleep -Milliseconds 60
    }

    $log = $serialText.ToString()

    $checks = [ordered]@{
        'stage1 serial banner'  = 'Breeze: booting from CD'
        'stage1 kernel jump'    = 'Breeze: kernel loaded, entering protected mode'
        'kernel banner'         = 'Breeze OS 12.0'
        'gdt initialized'       = '[ ok ] GDT'
        'idt/pic initialized'   = '[ ok ] IDT + PIC'
        'pit initialized'       = '[ ok ] PIT'
        'keyboard initialized'  = '[ ok ] PS/2 keyboard'
        'video framebuffer'     = '[ ok ] video:'
        'mouse initialized'     = '[ ok ] PS/2 mouse:'
        'e820 memory map'       = '[ ok ] memory:'
        'paging enabled'        = '[ ok ] paging:'
        'heap ready'            = '[ ok ] heap:'
        'ramfs ready'           = '[ ok ] ramfs:'
        'acpi parsed'           = '[ ok ] acpi:'
        'cpu detection'         = 'CPU vendor'
        'shell prompt'          = 'breeze>'
        'help command'          = 'Available commands:'
        'write command'         = 'note: 12 byte(s) written'
        'cat command'           = 'hello breeze'
        'ramfs listing'         = 'note'
        'sysinfo command'       = 'paging : on'
        'mode command'          = 'framebuffer'
        'desktop started'       = '[gui] start'
        'theme win10'            = '[gui] theme win10'
        'theme win11'            = '[gui] theme win11'
        'start menu opened'     = '[gui] menu open'
        'start menu closed'     = '[gui] menu close'
        'desktop opened app'    = '[gui] open'
        'file explorer opened'  = '[gui] open File Explorer'
        'file explorer listing' = '[files] init'
        'desktop exited'        = '[gui] exit'
        'browser launched'       = '[gui] open Breeze Browser'
        'browser typed address'  = '[browser] nav breeze://gallery'
        'browser rendered image' = '[browser] image cloud'
        'network driver'         = 'Intel e1000'
        'network ping reply'     = 'reply from 10.0.2.2'
        'browser http page'      = '[browser] http http://10.0.2.2:8000/hello.txt'
        'network http status'    = 'HTTP/1.0 200 OK'
        'network http body'      = 'BREEZE_HTTP_OK'
        'compat program list'    = 'bundled ELF32 programs'
        'compat program ran'     = '[hello] Hello from an ELF program'
        'compat file io'          = '[fileio] reading it back'
        'Lua interpreter runs'    = 'Hello from Lua 5.4 on Breeze OS!'
        'Lua completed'           = 'Breeze + Lua = ready'
        'PE32 import table'       = '[pe] import dll kernel32.dll'
        'PE32 program ran'        = '[win32] Hello from a PE32 program'
        'Win32 GUI imports'       = '[pe] import dll user32.dll'
        'Win32 GUI window'        = '[win32gui] window shown'
        'Win32 message loop'      = '[win32gui] key'
        'poweroff message'      = 'Powering off...'
    }

    Write-Host ''
    Write-Host '----- serial log -----' -ForegroundColor DarkGray
    Write-Host $log
    Write-Host '----------------------' -ForegroundColor DarkGray

    foreach ($entry in $checks.GetEnumerator()) {
        if ($log.Contains($entry.Value)) {
            Write-Host ("  PASS  {0}" -f $entry.Key) -ForegroundColor Green
        } else {
            Write-Host ("  FAIL  {0}  (missing: {1})" -f $entry.Key, $entry.Value) -ForegroundColor Red
            $failures.Add($entry.Key)
        }
    }

    if ($process.HasExited) {
        Write-Host '  PASS  acpi poweroff (QEMU exited)' -ForegroundColor Green
    } else {
        Write-Host '  FAIL  acpi poweroff (QEMU still running)' -ForegroundColor Red
        $failures.Add('acpi poweroff')
    }
}
finally {
    if ($webServer -and -not $webServer.HasExited) {
        Stop-Process -Id $webServer.Id -ErrorAction SilentlyContinue
    }
    if ($monitor) {
        try {
            Send-Monitor $monitor 'quit'
            Start-Sleep -Milliseconds 300
        }
        catch {
        }
        $monitor.Dispose()
    }
    if ($serial) { $serial.Dispose() }
    if (-not $process.HasExited) {
        Start-Sleep -Milliseconds 400
        if (-not $process.HasExited) { $process.Kill() }
    }
}

Write-Host ''
if ($failures.Count -eq 0) {
    Write-Host 'Breeze smoke test: PASS' -ForegroundColor Green
    exit 0
}
Write-Host ("Breeze smoke test: FAIL ({0} check(s))" -f $failures.Count) -ForegroundColor Red
exit 1
