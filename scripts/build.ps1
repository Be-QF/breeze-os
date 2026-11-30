#Requires -Version 5.1
<#
    Build the Breeze OS bootable ISO.

    Steps
      1. locate a clang/lld toolchain,
      2. compile the freestanding C++ kernel for i686 ELF,
      3. assemble + link the 16-bit stage 1 boot image,
      4. package everything into dist/breeze.iso (ISO 9660 + El Torito).
#>
[CmdletBinding()]
param(
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root 'build'
$ObjDir = Join-Path $BuildDir 'obj'
$DistDir = Join-Path $Root 'dist'
$KernelDir = Join-Path $Root 'kernel'
$ArchDir = Join-Path $Root 'arch\x86'
$IsoPath = Join-Path $DistDir 'breeze.iso'

function Write-Step([string]$Text) {
    Write-Host "==> $Text" -ForegroundColor Cyan
}

function Invoke-Tool([string]$Exe, [string[]]$Arguments) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = & $Exe @Arguments 2>&1
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $previous
    }
    if ($output) {
        $output | ForEach-Object { Write-Host $_ }
    }
    if ($code -ne 0) {
        throw "command failed with exit code $code`: $Exe $($Arguments -join ' ')"
    }
}

function Find-Toolchain {
    $candidates = New-Object System.Collections.Generic.List[string]
    if ($env:BREEZE_LLVM) { $candidates.Add($env:BREEZE_LLVM) }

    $toolsRoot = Join-Path $Root 'tools'
    if (Test-Path $toolsRoot) {
        Get-ChildItem -Path $toolsRoot -Directory -Filter 'llvm-mingw*' -ErrorAction SilentlyContinue |
            ForEach-Object { $candidates.Add((Join-Path $_.FullName 'bin')) }
    }

    $candidates.Add('C:\Program Files\LLVM\bin')

    $clangOnPath = Get-Command clang++ -ErrorAction SilentlyContinue
    if ($clangOnPath) { $candidates.Add((Split-Path -Parent $clangOnPath.Source)) }

    foreach ($dir in $candidates) {
        if (-not $dir) { continue }
        if (Test-Path $dir -PathType Leaf) { $dir = Split-Path -Parent $dir }
        $cxx = Join-Path $dir 'clang++.exe'
        $cc = Join-Path $dir 'clang.exe'
        $lld = Join-Path $dir 'ld.lld.exe'
        $objcopy = Join-Path $dir 'llvm-objcopy.exe'
        if ((Test-Path $cxx) -and (Test-Path $lld) -and (Test-Path $objcopy)) {
            return [pscustomobject]@{
                Cxx     = $cxx
                Cc      = $cc
                Lld     = $lld
                Objcopy = $objcopy
                Dir     = $dir
            }
        }
    }

    throw @"
No LLVM toolchain found (clang++, ld.lld and llvm-objcopy are required).
Install it with one of:
  winget install LLVM.LLVM
  pwsh -File scripts/get-toolchain.ps1
or set BREEZE_LLVM to the directory that contains clang++.exe.
"@
}

function Find-Python {
    foreach ($name in @('python', 'python3', 'py')) {
        $cmd = Get-Command $name -ErrorAction SilentlyContinue
        if ($cmd) { return $cmd.Source }
    }
    throw 'Python 3 is required to build the ISO image.'
}

if ($Clean) {
    Write-Step 'cleaning build output'
    foreach ($dir in @($BuildDir, $DistDir)) {
        if (Test-Path $dir) { Remove-Item -Recurse -Force $dir }
    }
    return
}

Write-Step 'locating toolchain'
$toolchain = Find-Toolchain
$python = Find-Python
Write-Host "    clang   : $($toolchain.Cxx)"
Write-Host "    lld     : $($toolchain.Lld)"
Write-Host "    python  : $python"

New-Item -ItemType Directory -Force -Path $BuildDir, $ObjDir, $DistDir | Out-Null

$commonFlags = @(
    '--target=i686-unknown-elf',
    '-march=i686',
    '-std=c++20',
    '-O2',
    '-g',
    '-Wall',
    '-Wextra',
    '-Wno-unused-parameter',
    '-Wno-c99-designator',
    '-ffreestanding',
    '-fno-exceptions',
    '-fno-rtti',
    '-fno-threadsafe-statics',
    '-fno-stack-protector',
    '-fno-pic',
    '-fno-pie',
    '-fno-asynchronous-unwind-tables',
    '-mno-sse',
    '-mno-sse2',
    '-mno-mmx',
    '-mno-3dnow',
    '-msoft-float',
    '-nostdlib',
    "-I$KernelDir"
)

$sources = Get-ChildItem -Path $KernelDir -Filter '*.cpp' | Sort-Object Name
if (-not $sources) { throw "no kernel sources found in $KernelDir" }

$objects = New-Object System.Collections.Generic.List[string]

Write-Step "compiling $($sources.Count) C++ translation units"
foreach ($source in $sources) {
    $object = Join-Path $ObjDir ($source.BaseName + '.o')
    Write-Host "    c++  $($source.Name)"
    Invoke-Tool $toolchain.Cxx ($commonFlags + @('-c', $source.FullName, '-o', $object))
    $objects.Add($object)
}

Write-Step 'assembling arch/x86'
foreach ($asm in @('entry.S', 'isr.S', 'gdt_flush.S', 'compat.S')) {
    $source = Join-Path $ArchDir $asm
    $object = Join-Path $ObjDir ($asm -replace '\.S$', '.o')
    Write-Host "    asm  $asm"
    Invoke-Tool $toolchain.Cc (@('--target=i686-unknown-elf', '-c', $source, '-o', $object))
    $objects.Add($object)
}

$bootObject = Join-Path $BuildDir 'boot.o'
$bootElf = Join-Path $BuildDir 'boot.elf'
$bootBinary = Join-Path $BuildDir 'boot.bin'

Write-Host '    asm  boot.asm'
Invoke-Tool $toolchain.Cc (@('--target=i686-unknown-elf', '-x', 'assembler', '-c', (Join-Path $ArchDir 'boot.asm'), '-o', $bootObject))



# Build the embedded Lua 5.4 interpreter (real third-party program).
Write-Step 'building Lua 5.4 (compatible program)'
$luaDir = Join-Path $BuildDir 'luaport'
New-Item -ItemType Directory -Force -Path $luaDir | Out-Null
$luaInclude = Join-Path $Root 'tools\luaport\include'
$luaSource = Join-Path $Root 'tools\luaport\lua-src'
$luaFlags = @(
    '--target=i686-unknown-elf', '-ffreestanding', '-nostdlib', '-fno-builtin',
    '-fno-stack-protector', '-fno-asynchronous-unwind-tables', '-mno-sse', '-mno-sse2',
    '-mno-mmx', '-mfpmath=387', '-O1', '-I', $luaInclude, '-I', $luaSource
)
$luaSources = @(
    'lapi','lcode','lctype','ldebug','ldo','ldump','lfunc','lgc','llex','lmem',
    'lobject','lopcodes','lparser','lstate','lstring','ltable','ltm','lundump','lvm',
    'lzio','lauxlib','lbaselib','lcorolib','lmathlib','lstrlib','ltablib','lutf8lib'
)
$luaObjects = New-Object System.Collections.Generic.List[string]
foreach ($unit in $luaSources) {
    $object = Join-Path $luaDir ($unit + '.o')
    Invoke-Tool $toolchain.Cc ($luaFlags + @('-c', (Join-Path $luaSource ($unit + '.c')), '-o', $object))
    $luaObjects.Add($object)
}
foreach ($unit in @('lua_main.c', 'libc.c')) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($unit)
    $object = Join-Path $luaDir ($name + '.o')
    Invoke-Tool $toolchain.Cc ($luaFlags + @('-c', (Join-Path $Root ('tools\luaport\' + $unit)), '-o', $object))
    $luaObjects.Add($object)
}
$setjmpObject = Join-Path $luaDir 'setjmp.o'
Invoke-Tool $toolchain.Cc @('--target=i686-unknown-elf', '-c',
    (Join-Path $Root 'tools\luaport\setjmp.S'), '-o', $setjmpObject)
$luaObjects.Add($setjmpObject)

$luaElf = Join-Path $luaDir 'lua.elf'
Invoke-Tool $toolchain.Lld (@(
    '-m', 'elf_i386', '-e', '_start',
    '-T', (Join-Path $Root 'tools\programs\program.ld'),
    '-o', $luaElf
) + $luaObjects.ToArray())
$luaObject = Join-Path $luaDir 'lua_elf.o'
Push-Location $luaDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'lua.elf', 'lua_elf.o')
}
finally {
    Pop-Location
}
$objects.Add($luaObject)

Write-Step 'building compatible programs'
$programDir = Join-Path $BuildDir 'programs'
New-Item -ItemType Directory -Force -Path $programDir | Out-Null
$programSources = @(
    @{ Name = 'hello'; Source = 'hello.c' },
    @{ Name = 'demo'; Source = 'demo.c' },
    @{ Name = 'fileio'; Source = 'fileio.c' }
)
foreach ($program in $programSources) {
    $source = Join-Path $Root ('tools\programs\' + $program.Source)
    $output = Join-Path $programDir ($program.Name + '.elf')
    Write-Host "    prog $($program.Name).elf"
    Invoke-Tool $toolchain.Cc @(
        '--target=i686-unknown-elf', '-ffreestanding', '-nostdlib', '-fno-builtin',
        '-fno-pic', '-O1', '-Wl,-T,' + (Join-Path $Root 'tools\programs\program.ld'),
        '-o', $output, $source
    )
    $object = Join-Path $programDir ($program.Name + '_elf.o')
    Push-Location $programDir
    try {
        Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
            ($program.Name + '.elf'), ($program.Name + '_elf.o'))
    }
    finally {
        Pop-Location
    }
    $objects.Add($object)
}


# Build the Windows PE32 sample program (kernel32 import table).
$peDir = Join-Path $BuildDir 'pe'
New-Item -ItemType Directory -Force -Path $peDir | Out-Null
Write-Host '    prog winhello.exe'
Invoke-Tool $toolchain.Cc @(
    '--target=i686-pc-windows-msvc', '-ffreestanding', '-fno-stack-protector', '-c',
    (Join-Path $Root 'tools\programs\winhello.c'),
    '-o', (Join-Path $peDir 'winhello.obj')
)
$llvmBin = Split-Path -Parent $toolchain.Cc
$dlltool = Join-Path $llvmBin 'llvm-dlltool.exe'
$lldlink = Join-Path $llvmBin 'lld-link.exe'
Invoke-Tool $dlltool @('-m', 'i386', '-d', (Join-Path $Root 'tools\programs\kernel32.def'),
    '-l', (Join-Path $peDir 'kernel32.lib'))
Invoke-Tool $lldlink @('/entry:_start', '/subsystem:console', '/nodefaultlib',
    '/base:0x2000000', ('/out:' + (Join-Path $peDir 'winhello.exe')),
    (Join-Path $peDir 'winhello.obj'), (Join-Path $peDir 'kernel32.lib'))
$peObject = Join-Path $peDir 'winhello_exe.o'
Push-Location $peDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'winhello.exe', 'winhello_exe.o')
}
finally {
    Pop-Location
}
$objects.Add($peObject)


# Build the Win32 GUI sample (user32 + gdi32 import tables).
Write-Host '    prog winguess.exe'
Invoke-Tool $toolchain.Cc @(
    '--target=i686-pc-windows-msvc', '-ffreestanding', '-fno-stack-protector', '-c',
    (Join-Path $Root 'tools\programs\winguess.c'),
    '-o', (Join-Path $peDir 'winguess.obj')
)
Invoke-Tool $dlltool @('-m', 'i386', '-d', (Join-Path $Root 'tools\programs\user32.def'),
    '-l', (Join-Path $peDir 'user32.lib'))
Invoke-Tool $dlltool @('-m', 'i386', '-d', (Join-Path $Root 'tools\programs\gdi32.def'),
    '-l', (Join-Path $peDir 'gdi32.lib'))
Invoke-Tool $lldlink @('/entry:_start', '/subsystem:windows', '/nodefaultlib',
    '/base:0x2100000', ('/out:' + (Join-Path $peDir 'winguess.exe')),
    (Join-Path $peDir 'winguess.obj'), (Join-Path $peDir 'user32.lib'),
    (Join-Path $peDir 'gdi32.lib'), (Join-Path $peDir 'kernel32.lib'))
$winguessObject = Join-Path $peDir 'winguess_exe.o'
Push-Location $peDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'winguess.exe', 'winguess_exe.o')
}
finally {
    Pop-Location
}
$objects.Add($winguessObject)


# Build the Win32 message-loop demo (winguess2.exe).
Write-Host '    prog winguess2.exe'
Invoke-Tool $toolchain.Cc @(
    '--target=i686-pc-windows-msvc', '-ffreestanding', '-fno-stack-protector', '-c',
    (Join-Path $Root 'tools\programs\winguess2.c'),
    '-o', (Join-Path $peDir 'winguess2.obj')
)
Invoke-Tool $lldlink @('/entry:_start', '/subsystem:windows', '/nodefaultlib',
    '/base:0x2200000', ('/out:' + (Join-Path $peDir 'winguess2.exe')),
    (Join-Path $peDir 'winguess2.obj'), (Join-Path $peDir 'user32.lib'),
    (Join-Path $peDir 'gdi32.lib'), (Join-Path $peDir 'kernel32.lib'))
$winguess2Object = Join-Path $peDir 'winguess2_exe.o'
Push-Location $peDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'winguess2.exe', 'winguess2_exe.o')
}
finally {
    Pop-Location
}
$objects.Add($winguess2Object)

Write-Step 'embedding assets'
$logoAsset = Join-Path $Root 'assets\breeze.bmp'
if (-not (Test-Path $logoAsset)) {
    throw "missing asset: $logoAsset (regenerate with: python tools\make_assets.py)"
}
$logoObject = Join-Path $BuildDir 'logo.o'
Copy-Item $logoAsset (Join-Path $BuildDir 'breeze.bmp') -Force
Push-Location $BuildDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'breeze.bmp', 'logo.o')
}
finally {
    Pop-Location
}
$objects.Add($logoObject)

# The Breeze cloud emblem (black hollow cloud on a magenta colour key).
$cloudAsset = Join-Path $Root 'assets\cloud.bmp'
if (-not (Test-Path $cloudAsset)) {
    throw "missing asset: $cloudAsset (regenerate with: python tools\make_assets.py --cloud)"
}
$cloudObject = Join-Path $BuildDir 'cloud.o'
Copy-Item $cloudAsset (Join-Path $BuildDir 'cloud.bmp') -Force
Push-Location $BuildDir
try {
    Invoke-Tool $toolchain.Objcopy @('-I', 'binary', '-O', 'elf32-i386', '-B', 'i386',
        'cloud.bmp', 'cloud.o')
}
finally {
    Pop-Location
}
$objects.Add($cloudObject)

Write-Step 'linking the kernel'
$kernelElf = Join-Path $BuildDir 'breeze.elf'
$kernelBinary = Join-Path $BuildDir 'kernel.bin'
Invoke-Tool $toolchain.Lld (@(
    '-m', 'elf_i386',
    '--image-base=0',
    '-T', (Join-Path $KernelDir 'linker.ld'),
    '-o', $kernelElf
) + $objects)
Invoke-Tool $toolchain.Objcopy @('-O', 'binary', $kernelElf, $kernelBinary)

Write-Step 'building the boot image'
Invoke-Tool $toolchain.Lld @(
    '-m', 'elf_i386',
    '--image-base=0',
    '-Ttext=0x7C00',
    '-o', $bootElf,
    $bootObject
)
Invoke-Tool $toolchain.Objcopy @('-O', 'binary', $bootElf, $bootBinary)

$bootSize = (Get-Item $bootBinary).Length
if ($bootSize -ne 2048) {
    throw "boot image must be 2048 bytes, got $bootSize (check the .org directives in boot.asm)"
}

Write-Step 'packaging the ISO'
if (Test-Path $IsoPath) {
    try {
        $probe = [System.IO.File]::Open($IsoPath, 'Open', 'ReadWrite', 'None')
        $probe.Close()
    }
    catch {
        throw @"
dist\breeze.iso is in use (VMware VM, QEMU, or a mounted image).
Stop the VM first:
  powershell -File scripts\vmware.ps1 -Stop
  powershell -File scripts\stop-qemu.ps1
"@
    }
}
Invoke-Tool $python @(
    (Join-Path $Root 'tools\mkiso.py'),
    '--boot', $bootBinary,
    '--kernel', $kernelBinary,
    '--out', $IsoPath
)

$kernelSize = (Get-Item $kernelBinary).Length
$isoSize = (Get-Item $IsoPath).Length
Write-Host ''
Write-Host 'Build complete' -ForegroundColor Green
Write-Host ("  kernel.elf : {0}" -f $kernelElf)
Write-Host ("  kernel.bin : {0} bytes" -f $kernelSize)
Write-Host ("  boot.bin   : {0} bytes" -f $bootSize)
Write-Host ("  ISO        : {0} ({1:N0} bytes)" -f $IsoPath, $isoSize)
Write-Host '  run it     : powershell -ExecutionPolicy Bypass -File scripts/run.ps1'

