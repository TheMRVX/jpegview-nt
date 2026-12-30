<#
.SYNOPSIS
    Packages a local Release|x64 build into a distributable ZIP and SHA-256 file.

.PARAMETER Version
    Optional version string. When omitted, reads JPEGVIEW_VERSION from
    src/JPEGView/resource.h.

.EXAMPLE
    .\create-release-zip.ps1

.EXAMPLE
    .\create-release-zip.ps1 -Version "1.4.0"
#>

[CmdletBinding()]
param(
    [Parameter(Mandatory = $false)]
    [string]$Version
)

$ErrorActionPreference = "Stop"

if (-not $Version) {
    $resourceH = "src/JPEGView/resource.h"
    if (-not (Test-Path $resourceH -PathType Leaf)) {
        Write-Error "Missing $resourceH and no -Version supplied."
        exit 1
    }
    $content = Get-Content $resourceH -Raw -Encoding UTF8
    if ($content -match '#define\s+JPEGVIEW_VERSION\s+"([^"\\]+)') {
        $Version = $Matches[1]
    }
    else {
        Write-Error "Could not parse JPEGVIEW_VERSION from $resourceH."
        exit 1
    }
}
elseif ($Version.StartsWith("v")) {
    $Version = $Version.Substring(1)
}

$srcDir = "src/JPEGView/bin/x64/Release"
$requiredFiles = @(
    "JPEGView.exe",
    "WICLoader.dll",
    "JPEGView.ini",
    "JPEGView.ini.tpl",
    "KeyMap.txt.default",
    "NavPanel.png",
    "symbols.km",
    "lcms2.dll",
    "avif.dll",
    "dav1d.dll",
    "heif.dll",
    "libde265.dll",
    "jxl.dll",
    "jxl_cms.dll",
    "jxl_threads.dll",
    "brotlicommon.dll",
    "brotlidec.dll",
    "brotlienc.dll",
    "libraw.dll",
    "msvcp140.dll",
    "vcruntime140.dll",
    "vcruntime140_1.dll"
)

foreach ($f in $requiredFiles) {
    if (-not (Test-Path "$srcDir/$f" -PathType Leaf)) {
        Write-Error "Missing expected build output: $srcDir/$f"
        exit 1
    }
}

foreach ($d in @("language", "doc")) {
    if (-not (Test-Path "$srcDir/$d" -PathType Container)) {
        Write-Error "Missing expected output directory: $srcDir/$d"
        exit 1
    }
}

$tempDir = "out/JPEGView-nt-${Version}_x64"
if (Test-Path $tempDir) { Remove-Item $tempDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $tempDir | Out-Null

$items = @(
    "*.exe",
    "*.dll",
    "*.ini",
    "*.ini.tpl",
    "KeyMap.txt.default",
    "NavPanel.png",
    "symbols.km"
)

foreach ($item in $items) {
    Copy-Item "$srcDir/$item" $tempDir -ErrorAction Stop
}

Copy-Item "$srcDir/language" $tempDir -Recurse
Copy-Item "$srcDir/doc" $tempDir -Recurse

# License texts (GPL, third-party notices) live in the repo root, not the build output.
foreach ($item in @("LICENSE", "NOTICE", "COPYING.txt", "THIRD-PARTY-NOTICES.md")) {
    Copy-Item $item $tempDir
}
Copy-Item "licenses" $tempDir -Recurse

$zipName = "JPEGView-nt-${Version}_x64.zip"
$zipPath = "out/$zipName"
if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
Compress-Archive -Path "$tempDir/*" -DestinationPath $zipPath -CompressionLevel Optimal -Force

$hash = (Get-FileHash -Path $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$shaPath = "$zipPath.sha256"
Set-Content -Path $shaPath -Value "$hash *$zipName`n" -Encoding UTF8 -NoNewline

$fileCount = (Get-ChildItem $tempDir -Recurse | Measure-Object).Count
$zipSize = [Math]::Round((Get-Item $zipPath).Length / 1MB, 2)
Write-Host "Staged files: $fileCount"
Write-Host "Zip created: $zipPath ($zipSize MB)"
Write-Host "SHA-256: $shaPath ($hash)"
