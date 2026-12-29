$script:AcceptedLicenses = [System.Collections.Generic.HashSet[string]]::new([string[]]@(
    "0BSD", "Apache-2.0", "Apache-2.0 WITH LLVM-exception", "BSD-2-Clause",
    "BSD-3-Clause", "CC0-1.0", "ISC", "MIT", "MIT-0", "Unicode-3.0",
    "Unlicense", "Zlib"
))
$script:ApacheOnlyLicenses = [System.Collections.Generic.HashSet[string]]::new([string[]]@("Apache-2.0"))

function Test-SpdxAccepted {
    param(
        [Parameter(Mandatory = $true)][AllowEmptyString()][string]$Expression,
        [System.Collections.Generic.HashSet[string]]$AllowSet = $script:AcceptedLicenses
    )
    if ([string]::IsNullOrWhiteSpace($Expression)) { throw "Empty SPDX expression" }
    $tokens = [System.Collections.Generic.List[string]]::new()
    $index = 0
    while ($index -lt $Expression.Length) {
        $ch = $Expression[$index]
        if ([char]::IsWhiteSpace($ch)) { $index++; continue }
        if ($ch -eq '(' -or $ch -eq ')') { $tokens.Add([string]$ch); $index++; continue }
        if ($ch -eq '/') { $tokens.Add("OR"); $index++; continue }
        $start = $index
        while ($index -lt $Expression.Length -and -not [char]::IsWhiteSpace($Expression[$index]) -and $Expression[$index] -notin @('(', ')', '/')) {
            if ($Expression[$index] -notmatch '^[A-Za-z0-9.+\-]$') { throw "Invalid character '$($Expression[$index])' in SPDX expression: $Expression" }
            $index++
        }
        $tokens.Add($Expression.Substring($start, $index - $start))
    }
    if ($tokens.Count -eq 0) { throw "Empty SPDX expression" }
    $reserved = @('(', ')', 'OR', 'AND', 'WITH')
    $cursor = [ref]0
    function Parse-Atom([ref]$p) {
        if ($p.Value -ge $tokens.Count) { throw "Unexpected end of SPDX expression: $Expression" }
        $tok = $tokens[$p.Value]; $p.Value++
        if ($tok -eq '(') {
            $inside = Parse-Or $p
            if ($p.Value -ge $tokens.Count -or $tokens[$p.Value] -ne ')') { throw "Unclosed '(' in SPDX expression: $Expression" }
            $p.Value++; return $inside
        }
        if ($tok -in $reserved) { throw "Unexpected SPDX token '$tok' in: $Expression" }
        if ($p.Value -lt $tokens.Count -and $tokens[$p.Value] -eq 'WITH') {
            $p.Value++
            if ($p.Value -ge $tokens.Count) { throw "Missing exception identifier after WITH in: $Expression" }
            $exception = $tokens[$p.Value]; $p.Value++
            if ($exception -in $reserved) { throw "Invalid exception identifier '$exception' after WITH in: $Expression" }
            return $AllowSet.Contains("$tok WITH $exception")
        }
        return $AllowSet.Contains($tok)
    }
    function Parse-And([ref]$p) {
        $met = Parse-Atom $p
        while ($p.Value -lt $tokens.Count -and $tokens[$p.Value] -eq 'AND') { $p.Value++; $right = Parse-Atom $p; $met = $met -and $right }
        return $met
    }
    function Parse-Or([ref]$p) {
        $met = Parse-And $p
        while ($p.Value -lt $tokens.Count -and $tokens[$p.Value] -eq 'OR') { $p.Value++; $right = Parse-And $p; $met = $met -or $right }
        return $met
    }
    $result = Parse-Or $cursor
    if ($cursor.Value -ne $tokens.Count) { throw "Unexpected trailing SPDX token '$($tokens[$cursor.Value])' in: $Expression" }
    return $result
}
