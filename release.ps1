<#
.SYNOPSIS
    JPEGView-nt release automation script (JPEGView-nt リリース自動化スクリプト)

.DESCRIPTION
    Automates source version bumps through GitHub release creation.
    GitHub Actions handles building and zip packaging.
    (バージョン文字列を引数として渡すだけで、ソース更新から GitHub リリース作成までを自動化します。)

    Workflow:
    1. Validation (version format, uncommitted changes, required tools)
    2. Source update (resource.h, JPEGView.rc)
    3. git commit
    4. git tag + push + GitHub release creation (zip is uploaded by GHA)

.PARAMETER Version
    Version string (e.g., 1.3.46.0-20260215.1)

.PARAMETER Remote
    Git remote name to push commits and tags to (default: origin)

.PARAMETER Repo
    GitHub repository in owner/repo format (default: TheMRVX/jpegview-nt)

.PARAMETER DryRun
    Show planned changes without modifying files or running git/gh writes

.PARAMETER SkipRelease
    Skip git tag, push, and GitHub release creation (local commit only)

.EXAMPLE
    .\release.ps1 -Version "1.3.46.0-20260215.1"

.EXAMPLE
    .\release.ps1 -Version "1.3.46.0-20260215.1" -DryRun

.EXAMPLE
    .\release.ps1 -Version "1.3.46.0-20260215.1" -SkipRelease
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$Version,

    [Parameter(Mandatory = $false)]
    [string]$Remote = "origin",

    [Parameter(Mandatory = $false)]
    [string]$Repo = "TheMRVX/jpegview-nt",

    [Parameter(Mandatory = $false)]
    [switch]$DryRun,

    [Parameter(Mandatory = $false)]
    [switch]$SkipRelease
)

$ErrorActionPreference = "Stop"

# =============================================================================
# Validation (バリデーション)
# =============================================================================

Write-Host "==> Validating..." -ForegroundColor Cyan

# Validate version string format
if ($Version -notmatch '^\d+\.\d+\.\d+\.\d+-\d{8}\.\d+$') {
    Write-Error "Invalid version format: $Version (expected e.g. 1.3.46.0-20260215.1)"
    exit 1
}

# Check uncommitted files (warning only)
$gitStatus = git status --porcelain
if ($gitStatus) {
    Write-Warning "Uncommitted changes detected:"
    Write-Host $gitStatus -ForegroundColor Yellow
}

# Verify required tools exist
$tools = @('git', 'gh')
foreach ($tool in $tools) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        Write-Error "$tool not found"
        exit 1
    }
}

Write-Host "==> Validation complete" -ForegroundColor Green

# =============================================================================
# Source Update (ソース更新)
# =============================================================================

Write-Host "==> Updating source version strings..." -ForegroundColor Cyan

$resourceH = "src/JPEGView/resource.h"
$jpegviewRc = "src/JPEGView/JPEGView.rc"

# Replace JPEGVIEW_VERSION in resource.h
$resourceHContent = Get-Content $resourceH -Raw -Encoding UTF8
$resourceHOriginal = $resourceHContent
$resourceHContent = $resourceHContent -replace '#define JPEGVIEW_VERSION ".*?"', "#define JPEGVIEW_VERSION `"$Version\0`""

if ($DryRun) {
    Write-Host "[DryRun] Planned changes for resource.h:" -ForegroundColor Magenta
    if ($resourceHOriginal -match '#define JPEGVIEW_VERSION ".*?"') {
        $oldLine = $Matches[0]
        Write-Host "  - $oldLine" -ForegroundColor Red
    }
    if ($resourceHContent -match '#define JPEGVIEW_VERSION ".*?"') {
        $newLine = $Matches[0]
        Write-Host "  + $newLine" -ForegroundColor Green
    }
}
else {
    Set-Content $resourceH -Value $resourceHContent -Encoding UTF8 -NoNewline
    Write-Host "  Updated $resourceH" -ForegroundColor Green
}

# Replace FileVersion / ProductVersion in JPEGView.rc
$rcContent = Get-Content $jpegviewRc -Raw -Encoding UTF8
$rcOriginal = $rcContent
$rcContent = $rcContent -replace 'VALUE "FileVersion", ".*?"', "VALUE `"FileVersion`", `"$Version`""
$rcContent = $rcContent -replace 'VALUE "ProductVersion", ".*?"', "VALUE `"ProductVersion`", `"$Version`""

if ($DryRun) {
    Write-Host "[DryRun] Planned changes for JPEGView.rc:" -ForegroundColor Magenta

    # Show FileVersion change
    if ($rcOriginal -match 'VALUE "FileVersion", ".*?"') {
        $oldFileVersion = $Matches[0]
        Write-Host "  - $oldFileVersion" -ForegroundColor Red
    }
    if ($rcContent -match 'VALUE "FileVersion", ".*?"') {
        $newFileVersion = $Matches[0]
        Write-Host "  + $newFileVersion" -ForegroundColor Green
    }

    # Show ProductVersion change
    if ($rcOriginal -match 'VALUE "ProductVersion", ".*?"') {
        $oldProductVersion = $Matches[0]
        Write-Host "  - $oldProductVersion" -ForegroundColor Red
    }
    if ($rcContent -match 'VALUE "ProductVersion", ".*?"') {
        $newProductVersion = $Matches[0]
        Write-Host "  + $newProductVersion" -ForegroundColor Green
    }
}
else {
    Set-Content $jpegviewRc -Value $rcContent -Encoding UTF8 -NoNewline
    Write-Host "  Updated $jpegviewRc" -ForegroundColor Green
}

Write-Host "==> Source update complete" -ForegroundColor Green

if ($DryRun) {
    Write-Host "[DryRun] Skipping remaining steps" -ForegroundColor Magenta
    exit 0
}

# =============================================================================
# git commit
# =============================================================================

Write-Host "==> Creating git commit..." -ForegroundColor Cyan

git add $resourceH $jpegviewRc
git commit -m "Bump version: v$Version"
if ($LASTEXITCODE -ne 0) {
    Write-Error "git commit failed (exit code: $LASTEXITCODE)"
    exit 1
}

Write-Host "==> git commit complete" -ForegroundColor Green

# =============================================================================
# Release (リリース)
# =============================================================================

if ($SkipRelease) {
    Write-Host "==> Skipping GitHub release creation (-SkipRelease)" -ForegroundColor Yellow
}
else {
    Write-Host "==> Creating GitHub release..." -ForegroundColor Cyan

    # Verify release-notes.txt exists
    if (-not (Test-Path "release-notes.txt")) {
        Write-Error "release-notes.txt not found (prepare release notes before releasing)"
        exit 1
    }

    # git tag
    git tag "v$Version"
    if ($LASTEXITCODE -ne 0) {
        Write-Error "git tag failed (exit code: $LASTEXITCODE)"
        exit 1
    }
    Write-Host "  Created git tag: v$Version" -ForegroundColor Green

    # git push
    git push $Remote master
    if ($LASTEXITCODE -ne 0) {
        Write-Error "git push ($Remote master) failed (exit code: $LASTEXITCODE)"
        exit 1
    }
    Write-Host "  Pushed: $Remote/master" -ForegroundColor Green

    git push $Remote "v$Version"
    if ($LASTEXITCODE -ne 0) {
        Write-Error "git push ($Remote v$Version) failed (exit code: $LASTEXITCODE)"
        exit 1
    }
    Write-Host "  Pushed: $Remote/v$Version" -ForegroundColor Green

    # gh release create (build artifacts are attached by GitHub Actions)
    gh release create "v$Version" `
        --repo $Repo `
        --title "v$Version" `
        --notes-file release-notes.txt
    if ($LASTEXITCODE -ne 0) {
        Write-Error "gh release create failed (exit code: $LASTEXITCODE)"
        exit 1
    }

    Write-Host "  Created GitHub release: v$Version ($Repo)" -ForegroundColor Green

    # Open release page
    $releaseUrl = "https://github.com/$Repo/releases/tag/v$Version"
    Start-Process $releaseUrl
    Write-Host "  Opened release page: $releaseUrl" -ForegroundColor Green
}

Write-Host ""
Write-Host "==> All steps complete!" -ForegroundColor Cyan
