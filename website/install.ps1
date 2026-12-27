# Installs the SAL compiler on Windows (x86_64): irm https://sal-lang.org/install.ps1 | iex
[CmdletBinding()]
param(
    [string]$Version = "",
    [string]$Archive = "",
    [string]$InstallDir = $(if ($env:SAL_HOME) { $env:SAL_HOME } else { Join-Path $env:LOCALAPPDATA "sal" }),
    [switch]$Force
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if ($Version -and $Archive) { throw "sal: specify either -Version or -Archive, not both." }
$arch = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString()
if ($arch -ne "X64") { throw "sal: Windows releases target x86_64 (detected: $arch)." }

$baseUrl = if ($env:SAL_RELEASE_BASE_URL) { $env:SAL_RELEASE_BASE_URL.TrimEnd("/") } else { "https://github.com/sace-dev/sal-selfhost/releases" }
$workDir = Join-Path ([System.IO.Path]::GetTempPath()) ("sal-install-" + [System.Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $workDir -Force | Out-Null

try {
    if ($Archive) {
        if (-not (Test-Path -LiteralPath $Archive)) { throw "sal: archive not found: $Archive" }
        $zipPath = (Resolve-Path -LiteralPath $Archive).Path
        $shaPath = "$zipPath.sha256"
        if (-not (Test-Path -LiteralPath $shaPath)) { throw "sal: checksum missing beside archive: $shaPath" }
    } else {
        if (-not $Version) {
            $versionFile = Join-Path $workDir "VERSION"
            Invoke-WebRequest -UseBasicParsing -Uri "$baseUrl/latest/download/VERSION" -OutFile $versionFile
            $Version = (Get-Content -LiteralPath $versionFile -TotalCount 1).Trim()
        }
        $Version = $Version.TrimStart("v")
        if ($Version -notmatch '^[0-9A-Za-z.-]+$') { throw "sal: invalid version string: $Version" }
        $fileName = "sal-$Version-windows-x86_64.zip"
        $zipPath = Join-Path $workDir $fileName
        $shaPath = Join-Path $workDir "$fileName.sha256"
        Write-Host "sal: downloading $fileName"
        Invoke-WebRequest -UseBasicParsing -Uri "$baseUrl/download/v$Version/$fileName" -OutFile $zipPath
        Invoke-WebRequest -UseBasicParsing -Uri "$baseUrl/download/v$Version/$fileName.sha256" -OutFile $shaPath
    }

    $expectedHash = (((Get-Content -LiteralPath $shaPath -TotalCount 1).Trim()) -split '\s+')[0].ToLowerInvariant()
    $actualHash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actualHash -ne $expectedHash) { throw "sal: checksum mismatch: got $actualHash, expected $expectedHash" }
    Write-Host "sal: checksum verified"

    $extractDir = Join-Path $workDir "extract"
    Expand-Archive -LiteralPath $zipPath -DestinationPath $extractDir -Force
    $roots = @(Get-ChildItem -LiteralPath $extractDir -Directory -Filter "sal-*")
    if ($roots.Count -ne 1) { throw "sal: unexpected archive structure in $zipPath" }
    $releaseRoot = $roots[0].FullName
    if (-not (Test-Path -LiteralPath (Join-Path $releaseRoot "bin\sal.exe"))) {
        throw "sal: archive does not contain bin\sal.exe"
    }

    if ((Test-Path -LiteralPath $InstallDir) -and (-not $Force)) {
        $existing = @(Get-ChildItem -LiteralPath $InstallDir -Force)
        if ($existing.Count -gt 0 -and -not (Test-Path -LiteralPath (Join-Path $InstallDir "bin\sal.exe"))) {
            throw "sal: InstallDir '$InstallDir' holds other files; pass -Force or choose another directory."
        }
    }

    New-Item -ItemType Directory -Path $InstallDir -Force | Out-Null
    Get-ChildItem -LiteralPath $releaseRoot -Force | ForEach-Object {
        $dest = Join-Path $InstallDir $_.Name
        if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
        Move-Item -LiteralPath $_.FullName -Destination $dest
    }

    $binDir = Join-Path $InstallDir "bin"
    $sal3Exe = Join-Path $binDir "sal3.exe"
    if (-not (Test-Path -LiteralPath $sal3Exe)) {
        Copy-Item -LiteralPath (Join-Path $binDir "sal.exe") -Destination $sal3Exe -Force
    }

    $userPath = [Environment]::GetEnvironmentVariable("Path", "User")
    $entries = if ($userPath) { @($userPath -split ";" | Where-Object { $_ -ne "" }) } else { @() }
    if (-not ($entries | Where-Object { $_.TrimEnd("\") -ieq $binDir.TrimEnd("\") })) {
        [Environment]::SetEnvironmentVariable("Path", (($entries + $binDir) -join ";"), "User")
        Write-Host "sal: added $binDir to User PATH (restart your terminal to pick it up)"
    }

    $installedVersion = if (Test-Path -LiteralPath (Join-Path $InstallDir "VERSION")) {
        (Get-Content -LiteralPath (Join-Path $InstallDir "VERSION") -TotalCount 1).Trim()
    } else { $Version }
    Write-Host "sal: installed SAL $installedVersion in $InstallDir"
    Write-Host "sal: try: sal --help"
} finally {
    if (Test-Path -LiteralPath $workDir) { Remove-Item -LiteralPath $workDir -Recurse -Force -ErrorAction SilentlyContinue }
}
