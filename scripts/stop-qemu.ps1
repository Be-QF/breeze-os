#Requires -Version 5.1
<#
    Stop QEMU instances started for this project (matched by breeze.iso).
    Use -All to stop every QEMU process.
#>
[CmdletBinding()]
param(
    [switch]$Quiet,
    [switch]$All
)

$stopped = 0
$processes = Get-CimInstance Win32_Process -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -eq 'qemu-system-i386.exe' -or $_.Name -eq 'qemu-system-x86_64.exe' }

foreach ($process in $processes) {
    $commandLine = [string]$process.CommandLine
    if ($All -or $commandLine -like '*breeze.iso*') {
        if (-not $Quiet) {
            Write-Host "stopping $($process.Name) (pid $($process.ProcessId))"
        }
        try {
            Stop-Process -Id $process.ProcessId -Force -ErrorAction Stop
            $stopped++
        }
        catch {
        }
    }
}

if (-not $Quiet) {
    if ($stopped -eq 0) {
        Write-Host 'no Breeze QEMU process found'
    } else {
        Write-Host "stopped $stopped process(es)"
    }
}
