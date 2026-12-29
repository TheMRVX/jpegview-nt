<#
.SYNOPSIS
    JPEGView-nt SemVer release tag helper.

.DESCRIPTION
    Validates a strict SemVer version (e.g. 1.4.0 or 1.4.0-rc.1), optionally
    updates local Win32 version metadata via extras/scripts/release_version.py,
    creates an annotated git tag v<Version>, and pushes the tag so GitHub
    Actions (.github/workflows/release.yml) builds, verifies, packages, and
    publishes the release automatically (plus opens a version sync PR against
    protected master).

.PARAMETER Version
    Strict SemVer version string with optional leading 'v'
    (e.g. 1.4.0, v1.4.0, 1.4.0-rc.1).

.PARAMETER Remote
    Git remote name to push the tag to (default: origin).

.PARAMETER UpdateFiles
    Run extras/scripts/release_version.py apply locally to update resource.h
    and JPEGView.rc without pushing directly to master.

.PARAMETER DryRun
    Validate inputs and preview planned changes without writing files,
    creating tags, or pushing.

.PARAMETER NoPush
    Create the local annotated tag without pushing it to the remote.

.EXAMPLE
    .\release.ps1 -Version "1.4.0" -DryRun

.EXAMPLE
    .\release.ps1 -Version "1.4.0"

.EXAMPLE
    .\release.ps1 -Version "1.4.0-rc.1" -NoPush
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Version,

    [Parameter(Mandatory = $false)]
    [string]$Remote = "origin",

    [Parameter(Mandatory = $false)]
    [switch]$UpdateFiles,

    [Parameter(Mandatory = $false)]
    [switch]$DryRun,

    [Parameter(Mandatory = $false)]
    [switch]$NoPush
)

$ErrorActionPreference = "Stop"

function Resolve-Python {
    foreach ($candidate in @("python", "python3")) {
        if (Get-Command $candidate -ErrorAction SilentlyContinue) {
            return $candidate
        }
    }
    throw "Neither 'python' nor 'python3' was found on PATH."
}

Write-Host "==> Validating environment and SemVer version..." -ForegroundColor Cyan

if (-not (Get-Command "git" -ErrorAction SilentlyContinue)) {
    Write-Error "git not found on PATH."
    exit 1
}

$python = Resolve-Python
$helper = "extras/scripts/release_version.py"
if (-not (Test-Path $helper -PathType Leaf)) {
    Write-Error "Missing helper script: $helper"
    exit 1
}

$cleanVersion = if ($Version.StartsWith("v")) { $Version.Substring(1) } else { $Version }
$tag = "v$cleanVersion"

$parsedOutput = & $python $helper parse $tag
if ($LASTEXITCODE -ne 0) {
    Write-Error "SemVer validation failed for '$tag'."
    exit 1
}

$parsed = @{}
foreach ($line in $parsedOutput) {
    $idx = $line.IndexOf("=")
    if ($idx -gt 0) {
        $parsed[$line.Substring(0, $idx)] = $line.Substring($idx + 1)
    }
}
$tag = $parsed["tag"]
$cleanVersion = $parsed["version"]
Write-Host "  Validated tag: $tag (Win32: $($parsed['win32_dotted']), prerelease: $($parsed['is_prerelease']))" -ForegroundColor Green

# Check local/remote tag collisions
& git rev-parse -q --verify "refs/tags/$tag" | Out-Null
if ($LASTEXITCODE -eq 0) {
    Write-Error "Tag '$tag' already exists locally."
    exit 1
}

$remoteTag = & git ls-remote --tags $Remote "refs/tags/$tag"
if ($LASTEXITCODE -ne 0) {
    Write-Error "Failed to query remote '$Remote'."
    exit 1
}
if ($remoteTag) {
    Write-Error "Tag '$tag' already exists on remote '$Remote'."
    exit 1
}

# Working tree check
$gitStatus = & git status --porcelain
if ($gitStatus) {
    if ($DryRun) {
        Write-Warning "Working tree has uncommitted changes:"
        $gitStatus | ForEach-Object { Write-Host "  $_" -ForegroundColor Yellow }
    }
    else {
        Write-Error "Working tree is not clean. Commit or stash changes before tagging '$tag'."
        exit 1
    }
}

if ($UpdateFiles) {
    Write-Host "==> Updating local version metadata..." -ForegroundColor Cyan
    if ($DryRun) {
        & $python $helper apply $tag --dry-run
    }
    else {
        & $python $helper apply $tag
        if ($LASTEXITCODE -ne 0) {
            Write-Error "Failed to apply version metadata for '$tag'."
            exit 1
        }
        Write-Host "  Local version files updated. Open a PR to merge them to master, or omit -UpdateFiles to let Release CI open the sync PR automatically." -ForegroundColor Yellow
        exit 0
    }
}

if ($DryRun) {
    Write-Host "[DryRun] Planned actions:" -ForegroundColor Magenta
    if (-not $UpdateFiles) {
        & $python $helper apply $tag --dry-run
    }
    Write-Host "  git tag -a $tag -m `"Release $tag`"" -ForegroundColor Magenta
    if (-not $NoPush) {
        Write-Host "  git push $Remote $tag" -ForegroundColor Magenta
    }
    Write-Host "[DryRun] No files, tags, or remote refs were modified." -ForegroundColor Magenta
    exit 0
}

Write-Host "==> Creating annotated tag $tag..." -ForegroundColor Cyan
& git tag -a $tag -m "Release $tag"
if ($LASTEXITCODE -ne 0) {
    Write-Error "git tag failed (exit code: $LASTEXITCODE)."
    exit 1
}
Write-Host "  Created tag: $tag" -ForegroundColor Green

if ($NoPush) {
    Write-Host "==> Skipping push (-NoPush). Push later with: git push $Remote $tag" -ForegroundColor Yellow
    exit 0
}

Write-Host "==> Pushing $tag to $Remote..." -ForegroundColor Cyan
& git push $Remote $tag
if ($LASTEXITCODE -ne 0) {
    Write-Error "git push failed (exit code: $LASTEXITCODE)."
    exit 1
}
Write-Host "  Pushed $Remote/$tag" -ForegroundColor Green

$remoteUrl = (& git remote get-url $Remote).Trim()
if ($remoteUrl -match 'github\.com[:/]([^/]+)/([^/.]+?)(?:\.git)?$') {
    $actionsUrl = "https://github.com/$($Matches[1])/$($Matches[2])/actions/workflows/release.yml"
    Write-Host "==> GitHub Actions Release workflow triggered: $actionsUrl" -ForegroundColor Cyan
}
else {
    Write-Host "==> Tag pushed. GitHub Actions Release workflow will build and publish $tag." -ForegroundColor Cyan
}
