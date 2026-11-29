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

# Run a native command without letting its stderr terminate the script; the
# caller inspects the returned exit code.
function Invoke-Command2([string]$Exe, [string[]]$Arguments) {
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $output = & $Exe @Arguments 2>&1
        $code = $LASTEXITCODE
    }
    finally {
        $ErrorActionPreference = $previous
    }
    return [pscustomobject]@{ Output = @($output); Code = $code }
}

$gh = Find-Gh
Push-Location $Root
try {
    $auth = Invoke-Command2 $gh @('auth', 'status')
    if ($auth.Code -ne 0) {
        throw @'
Not logged in to GitHub. Run this in a terminal (your browser opens):

    gh auth login --hostname github.com --git-protocol https --web

then run scripts\publish.ps1 again.
'@
    }

    $who = Invoke-Command2 $gh @('api', 'user', '--jq', '.login')
    if ($who.Code -ne 0) {
        throw 'cannot query the GitHub user; check gh auth status'
    }
    $login = ($who.Output | Select-Object -First 1).ToString().Trim()
    if (-not $login) { throw 'empty GitHub login' }
    if (-not $Repo) { $Repo = "$login/breeze-os" }

    Write-Host "publishing as : $login" -ForegroundColor Cyan
    Write-Host "repository    : $Repo" -ForegroundColor Cyan

    if (-not (Test-Path (Join-Path $Root '.git'))) {
        Invoke-Command2 git @('init') | Out-Null
    }

    if (-not $SkipCommit) {
        Invoke-Command2 git @('add', '-A') | Out-Null
        Invoke-Command2 git @(
            '-c', "user.name=$login",
            '-c', "user.email=$login@users.noreply.github.com",
            'commit', '-m', "Breeze OS $Version"
        ) | Out-Null
    }

    $branchResult = Invoke-Command2 git @('rev-parse', '--abbrev-ref', 'HEAD')
    $branch = ($branchResult.Output | Select-Object -First 1).ToString().Trim()
    if (-not $branch -or $branch -eq 'HEAD') { $branch = 'master' }

    $remote = Invoke-Command2 git @('remote', 'get-url', 'origin')
    if ($remote.Code -ne 0) {
        $visibility = if ($Private) { '--private' } else { '--public' }
        $created = Invoke-Command2 $gh @(
            'repo', 'create', $Repo, $visibility,
            '--source', '.', '--remote', 'origin', '--push'
        )
        $created.Output | ForEach-Object { Write-Host $_ }
        if ($created.Code -ne 0) { throw 'gh repo create failed' }
    }
    else {
        $push = Invoke-Command2 git @('push', '-u', 'origin', $branch)
        $push.Output | ForEach-Object { Write-Host $_ }
        if ($push.Code -ne 0) { throw 'git push failed' }
    }

    $tag = "v$Version"
    $tagExists = Invoke-Command2 git @('rev-parse', $tag)
    if ($tagExists.Code -ne 0) {
        Invoke-Command2 git @('tag', $tag) | Out-Null
        $tagPush = Invoke-Command2 git @('push', 'origin', $tag)
        $tagPush.Output | ForEach-Object { Write-Host $_ }
        if ($tagPush.Code -ne 0) { throw 'git push tag failed' }
    }

    if (-not (Test-Path (Join-Path $ReleaseDir "Breeze-OS-$Version.iso"))) {
        & (Join-Path $PSScriptRoot 'release.ps1') -SkipBuild -Version $Version
        if (-not (Test-Path (Join-Path $ReleaseDir "Breeze-OS-$Version.iso"))) {
            throw 'release.ps1 did not produce the ISO'
        }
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

    $view = Invoke-Command2 $gh @('release', 'view', $tag)
    if ($view.Code -eq 0) {
        Write-Host "release $tag exists, uploading assets ..." -ForegroundColor Yellow
        $upload = Invoke-Command2 $gh (@('release', 'upload', $tag) + $assets + @('--clobber'))
        $upload.Output | ForEach-Object { Write-Host $_ }
        if ($upload.Code -ne 0) { throw 'gh release upload failed' }
    }
    else {
        $create = Invoke-Command2 $gh (@(
            'release', 'create', $tag
        ) + $assets + @(
            '--title', "Breeze OS $Version",
            '--notes-file', (Join-Path $ReleaseDir 'RELEASE-NOTES.md')
        ))
        $create.Output | ForEach-Object { Write-Host $_ }
        if ($create.Code -ne 0) { throw 'gh release create failed' }
    }

    Write-Host ''
    Write-Host "Published: https://github.com/$Repo/releases/tag/$tag" -ForegroundColor Green
}
finally {
    Pop-Location
}
