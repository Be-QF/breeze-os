#Requires -Version 5.1
<#
    Publish the Breeze OS release to GitHub.

    Needs an authenticated GitHub CLI:
        winget install GitHub.cli
        gh auth login

    Then:
        powershell -ExecutionPolicy Bypass -File scripts/publish.ps1
        powershell ... -Repo your-name/breeze-os -Version 1.0

    What it does:
      1. verifies gh authentication,
      2. initialises the git repository (if needed) and commits,
      3. creates the GitHub repository when it does not exist,
      4. pushes the branch and the v<version> tag,
      5. builds release/ artifacts and creates the GitHub release with assets.
#>
[CmdletBinding()]
param(
    [string]$Repo = '',
    [string]$Version = '1.0',
    [switch]$Private,
    [switch]$SkipCommit
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$ReleaseDir = Join-Path $Root 'release'

function Find-Gh {
    if ($env:BREEZE_GH) { return $env:BREEZE_GH }
    $cmd = Get-Command gh.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($path in @(
        'C:\Program Files\GitHub CLI\gh.exe',
        'C:\Program Files (x86)\GitHub CLI\gh.exe',
        (Join-Path $env:LOCALAPPDATA 'GitHubCLI\gh.exe')
    )) {
        if (Test-Path $path) { return $path }
    }
    throw @'
GitHub CLI (gh) was not found. Install it with:
    winget install GitHub.cli
then authenticate:
    gh auth login
'@
}

$gh = Find-Gh
Push-Location $Root
try {
    & $gh auth status 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw @'
Not logged in to GitHub. Run this in a terminal (your browser opens):

    gh auth login --hostname github.com --git-protocol https --web

then run scripts\publish.ps1 again.
'@
    }

    $login = (& $gh api user --jq .login).Trim()
    if (-not $Repo) { $Repo = "$login/breeze-os" }

    Write-Host "publishing as : $login" -ForegroundColor Cyan
    Write-Host "repository    : $Repo" -ForegroundColor Cyan

    if (-not (Test-Path (Join-Path $Root '.git'))) {
        git init | Out-Null
    }

    $currentBranch = (git rev-parse --abbrev-ref HEAD).Trim()
    if (-not $SkipCommit) {
        git add -A
        git -c user.name="$login" -c user.email="$login@users.noreply.github.com" `
            commit -m "Breeze OS $Version" 2>$null | Out-Null
    }

    $hasRemote = $true
    git remote get-url origin 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) { $hasRemote = $false }

    if (-not $hasRemote) {
        $visibility = if ($Private) { '--private' } else { '--public' }
        & $gh repo create $Repo $visibility --source . --remote origin --push
        if ($LASTEXITCODE -ne 0) { throw 'gh repo create failed' }
    } else {
        git push -u origin $currentBranch
        if ($LASTEXITCODE -ne 0) { throw 'git push failed' }
    }

    $tag = "v$Version"
    git rev-parse $tag 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) {
        git tag $tag
        git push origin $tag
        if ($LASTEXITCODE -ne 0) { throw 'git push tag failed' }
    }

    if (-not (Test-Path (Join-Path $ReleaseDir "Breeze-OS-$Version.iso"))) {
        & (Join-Path $PSScriptRoot 'release.ps1') -SkipBuild -Version $Version
        if ($LASTEXITCODE -ne 0) { throw 'release.ps1 failed' }
    }

    $assets = @(
        (Join-Path $ReleaseDir "Breeze-OS-$Version.iso"),
        (Join-Path $ReleaseDir "Breeze-OS-$Version-vmware.zip"),
        (Join-Path $ReleaseDir 'SHA256SUMS.txt'),
        (Join-Path $ReleaseDir 'RELEASE-NOTES.md')
    )
    foreach ($asset in $assets) {
        if (-not (Test-Path $asset)) { throw "missing release asset: $asset" }
    }

    & $gh release view $tag 2>$null | Out-Null
    if ($LASTEXITCODE -eq 0) {
        Write-Host "release $tag exists, uploading assets ..." -ForegroundColor Yellow
        & $gh release upload $tag @assets --clobber
        if ($LASTEXITCODE -ne 0) { throw 'gh release upload failed' }
    } else {
        & $gh release create $tag @assets --title "Breeze OS $Version" `
            --notes-file (Join-Path $ReleaseDir 'RELEASE-NOTES.md')
        if ($LASTEXITCODE -ne 0) { throw 'gh release create failed' }
    }

    Write-Host ''
    Write-Host "Published: https://github.com/$Repo/releases/tag/$tag" -ForegroundColor Green
}
finally {
    Pop-Location
}
