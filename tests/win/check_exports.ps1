# The name lists GetProcAddress and `check` use must equal what the dispatchers implement.
# Exit 0 = equal.
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$top = Get-Content -Raw "$root\tigruniversal\tu_win.tg"

function Get-Names($text) {
    [regex]::Matches($text, 'name == "([^"#]+)"') | ForEach-Object { $_.Groups[1].Value }
}

function Test-Library($library, $file, $function, $constant, $topPattern) {
    $text = Get-Content -Raw "$root\tigruniversal\$file"
    $listed = [regex]::Match($text, "$constant`: str = `" ([^`"]*) `"").Groups[1].Value -split ' ' | Where-Object { $_ }
    $body = [regex]::Match($text, "(?ms)^def $function\(.*?(?=^def |\z)").Value
    $special = [regex]::Match($top, $topPattern).Value
    $code = @(Get-Names $body) + @(Get-Names $special) | Sort-Object -Unique -CaseSensitive
    $listed = $listed | Sort-Object -CaseSensitive
    $bad = 0
    foreach ($d in $listed | Group-Object -CaseSensitive | Where-Object Count -gt 1) { "$library`: listed twice: $($d.Name)"; $bad++ }
    foreach ($n in $code) { if ($listed -cnotcontains $n -and $n -ne 'GetProcAddress') { "$library`: not listed: $n"; $bad++ } }
    foreach ($n in $listed) { if ($code -cnotcontains $n) { "$library`: listed but not implemented: $n"; $bad++ } }
    "$library`: $($listed.Count) functions"
    $script:failures += $bad
}

$script:failures = 0
Test-Library 'kernel32' 'tu_win_k32.tg' 'tw_kernel32' 'TW_KERNEL32_NAMES' '(?s)if library == "kernel32":\s+if tw_kernel32.*?elif library == "msvcrt":'
Test-Library 'msvcrt' 'tu_win_crt.tg' 'tw_msvcrt' 'TW_MSVCRT_NAMES' '(?s)elif library == "msvcrt":\s+if tw_msvcrt.*?back: int'
"export list failures $script:failures"
exit $(if ($script:failures) { 1 } else { 0 })
