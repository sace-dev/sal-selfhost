param([Parameter(Mandatory = $true)][string]$Folder)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "windows_spdx.ps1")

Push-Location "runtime\stdlib_ffi"
try {
    $hostLine = (& rustc -vV | Where-Object { $_ -like "host: *" } | Select-Object -First 1)
    if (-not $hostLine) { throw "rustc -vV missing host line" }
    $triple = $hostLine.Substring(6).Trim()
    $treeLines = & cargo tree --locked --target $triple --edges normal,no-proc-macro --prefix none --format '{p}'
    if ($LASTEXITCODE -ne 0) { throw "cargo tree failed" }
    $linked = [System.Collections.Generic.HashSet[string]]::new()
    foreach ($line in $treeLines) {
        $trimmed = $line.Trim()
        if ($trimmed -eq "") { continue }
        $parts = $trimmed.Split(" ", [System.StringSplitOptions]::RemoveEmptyEntries)
        if ($parts.Length -lt 2 -or $parts[1] -notmatch '^v[0-9]') { throw "Malformed cargo tree line: $trimmed" }
        [void]$linked.Add("$($parts[0]) $($parts[1])")
    }
    if ($linked.Count -eq 0) { throw "cargo tree returned no linked packages" }
    $metaRaw = & cargo metadata --locked --filter-platform $triple --format-version 1
    if ($LASTEXITCODE -ne 0) { throw "cargo metadata failed" }
    $meta = $metaRaw | ConvertFrom-Json
    if (-not $meta -or -not $meta.packages -or $meta.packages.Count -eq 0) { throw "cargo metadata missing packages" }
    $sysroot = (& rustc --print sysroot).Trim()
} finally { Pop-Location }

$byKey = @{}
foreach ($pkg in $meta.packages) {
    if (-not ($pkg.PSObject.Properties.Name -contains "source")) { throw "cargo metadata package missing required source property: $($pkg.name) $($pkg.version)" }
    if ($null -ne $pkg.source -and -not ($pkg.source -is [string])) { throw "cargo metadata package has non-string source: $($pkg.name) $($pkg.version)" }
    if ([string]::IsNullOrWhiteSpace($pkg.name) -or [string]::IsNullOrWhiteSpace($pkg.version) -or [string]::IsNullOrWhiteSpace($pkg.id)) { throw "Malformed package entry in cargo metadata" }
    $key = "$($pkg.name) v$($pkg.version)"
    if ($byKey.ContainsKey($key)) {
        $prev = $byKey[$key]
        if ($prev.id -ne $pkg.id -or $prev.source -ne $pkg.source) { throw "Conflicting duplicate package '$key' ($($prev.id) vs $($pkg.id))" }
    } else {
        $byKey[$key] = $pkg
    }
}

$crates = @()
foreach ($key in ($linked | Sort-Object)) {
    if (-not $byKey.ContainsKey($key)) { throw "cargo metadata does not know linked crate: $key" }
    $pkg = $byKey[$key]
    if ($null -ne $pkg.source) { $crates += $pkg }
}

$groups = [ordered]@{}
$bare = @()
foreach ($crate in $crates) {
    $label = "$($crate.name) $($crate.version)"
    if ([string]::IsNullOrWhiteSpace($crate.license)) { throw "$label has missing or empty license field" }
    if (-not (Test-SpdxAccepted -Expression $crate.license)) { throw "$label has unaccepted license: $($crate.license)" }
    $dir = Split-Path -Parent $crate.manifest_path
    $noticeFiles = @(Get-ChildItem -LiteralPath $dir -File | Where-Object {
        $_.Name -match '^(?i)(licen[cs]e|copying|copyright|notice|unlicense)'
    } | Sort-Object Name | ForEach-Object { $_.FullName })
    if ($crate.license_file) {
        $lf = Join-Path $dir $crate.license_file
        if (-not (Test-Path -LiteralPath $lf)) { throw "$label declared missing license_file: $lf" }
        if ($noticeFiles -notcontains $lf) { $noticeFiles += $lf }
    }
    if ($noticeFiles.Count -eq 0) { $bare += $crate }
    foreach ($nf in $noticeFiles) {
        $body = ([System.IO.File]::ReadAllText($nf, [System.Text.UTF8Encoding]::new($false))).Trim("`r", "`n")
        if (-not $groups.Contains($body)) { $groups[$body] = [System.Collections.Generic.List[string]]::new() }
        if (-not $groups[$body].Contains($label)) { $groups[$body].Add($label) }
    }
}

$apacheKey = ($groups.Keys | Where-Object { $_ -like "*END OF TERMS AND CONDITIONS*" -and $_ -like "*APPENDIX*" } | Sort-Object { $groups[$_].Count } -Descending | Select-Object -First 1)
foreach ($crate in $bare) {
    $label = "$($crate.name) $($crate.version)"
    if (-not $apacheKey -or -not (Test-SpdxAccepted -Expression $crate.license -AllowSet $script:ApacheOnlyLicenses)) {
        throw "$label comes without the text of its license: $($crate.license)"
    }
    if (-not $groups[$apacheKey].Contains($label)) { $groups[$apacheKey].Add($label) }
}

$sqlitePkg = $crates | Where-Object { $_.name -eq "libsqlite3-sys" } | Select-Object -First 1
if (-not $sqlitePkg) { throw "libsqlite3-sys package not found" }
$sqliteVer = ""; $dedication = [System.Collections.Generic.List[string]]::new(); $inDed = $false
foreach ($hl in (Get-Content -LiteralPath (Join-Path (Split-Path -Parent $sqlitePkg.manifest_path) "sqlite3\sqlite3.h") -Encoding UTF8)) {
    if (-not $sqliteVer -and $hl -match '^#define SQLITE_VERSION\s+"([^"]+)"') { $sqliteVer = $Matches[1] }
    if (-not $inDed -and $dedication.Count -eq 0 -and $hl.StartsWith("** The author disclaims copyright")) { $inDed = $true }
    if ($inDed) { if ($hl.StartsWith("********************")) { $inDed = $false } else { $dedication.Add(($hl -replace '^\*\* ?', '')) } }
}
if (-not $sqliteVer -or $dedication.Count -eq 0) { throw "sqlite3.h missing version or dedication" }
$sqliteHeading = "SQLite $sqliteVer, public domain (https://www.sqlite.org/copyright.html)"

$rule = "=" * 80; $out = [System.Collections.Generic.List[string]]::new()
$out.Add("libsal_stdlib_ffi.a, the Rust library behind the hosted standard library of SAL, contains:"); $out.Add("")
foreach ($c in $crates) { $s = if ($c.repository) { " $($c.repository)" } else { "" }; $out.Add("  $($c.name) $($c.version): $($c.license)$s") }
$out.Add("  $sqliteHeading"); $out.Add("  the Rust standard library: see rust-standard-library.html"); $out.Add("")
foreach ($b in $groups.Keys) { $out.Add($rule); $out.Add("For $(($groups[$b] | Sort-Object) -join ', '):"); $out.Add(""); $out.Add($b); $out.Add("") }
$out.Add($rule); $out.Add("For ${sqliteHeading}:"); $out.Add(""); $out.Add(($dedication -join "`n").Trim("`r", "`n")); $out.Add("")
New-Item -ItemType Directory -Path $Folder -Force | Out-Null
[System.IO.File]::WriteAllText((Join-Path $Folder "crates.txt"), ($out -join "`n"), [System.Text.UTF8Encoding]::new($false))
$rustDoc = Join-Path $sysroot "share\doc\rust\COPYRIGHT-library.html"
if (-not (Test-Path -LiteralPath $rustDoc)) { throw "Missing $rustDoc" }
Copy-Item -LiteralPath $rustDoc -Destination (Join-Path $Folder "rust-standard-library.html") -Force
Write-Host "windows_notices: $($crates.Count) crates, $($groups.Count) texts"
