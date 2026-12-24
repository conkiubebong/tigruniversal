# Clean build of the runtime, the MCP server and every test, then run all suites.
# Exit 0 = everything passed. WSL Debian + work\musl are needed for the differential suites.
$ErrorActionPreference = 'Continue'
Set-Location (Split-Path $PSScriptRoot -Parent)
$daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe"
$script:bad = 0

function Show-Result($name, $ok, $detail) {
    if (-not $ok) { $script:bad++ }
    "{0} {1} {2}" -f $(if ($ok) { 'ok  ' } else { 'FAIL' }), $name, $detail
}

function Build-Tigr($source, $exe, $paths) {
    $log = & $daomai build $source -o "work\bin\$exe" @paths --release
    if ($LASTEXITCODE -ne 0) { Show-Result "build $exe" $false ($log -join "`n") }
}

if (Test-Path work\bin) { Remove-Item -Recurse -Force work\bin -Confirm:$false }
New-Item -ItemType Directory -Force work\bin | Out-Null

$src = '--path', '.'
Build-Tigr cli\main.tg tigruniversal.exe $src
Copy-Item work\bin\tigruniversal.exe work\bin\tu_fp_dev.exe
$units = Get-ChildItem tests\unit\test_*.tg | Where-Object { $_.BaseName -notlike 'test_mcp*' }
foreach ($t in $units) { Build-Tigr $t.FullName "$($t.BaseName).exe" $src }
$mcp = & tests\mcp_modules.ps1
Build-Tigr mcp\universal_mcp.tg tigruniversal-mcp.exe $mcp
Build-Tigr tests\unit\test_mcp_stubworker.tg test_mcp_stubworker.exe $mcp
Build-Tigr tests\unit\test_mcp.tg test_mcp.exe $mcp

foreach ($t in $units) {
    if ($t.BaseName -eq 'test_linux_io') { continue }  # needs piped binary stdin, covered by run_guests.ps1
    $out = & ".\work\bin\$($t.BaseName).exe" 2>$null
    $last = "$($out | Select-Object -Last 1)"
    Show-Result $t.BaseName ($LASTEXITCODE -eq 0 -and $last -notmatch 'failures [1-9]') $last
}
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_tests.ps1 -Suite full
Show-Result 'fixtures' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
wsl.exe -d Debian --cd (Get-Location).Path -- sh tests/guest/setup_rootfs.sh *> work\setup_rootfs.log
if ($LASTEXITCODE -ne 0) { Show-Result 'guest rootfs' $false 'see work\setup_rootfs.log' }
foreach ($engine in 'interp', 'dbt') {
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_guests.ps1 -Engine $engine
    Show-Result "guests $engine" ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
    if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL|DIFF' } | Select-Object -First 15 }
}
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_macho.ps1
Show-Result 'macho guest' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL' } | Select-Object -First 15 }
# The same guests confined (tigruniversal/docs/SANDBOX.md); the escape attempts are test_sandbox.
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_guests.ps1 -Engine dbt -Sandbox
Show-Result 'guests sandboxed' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL|DIFF' } | Select-Object -First 15 }
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_threads_net.ps1 -Exe work\bin\tigruniversal.exe -Engine interp -Sandbox
Show-Result 'threads-net sandboxed' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL|DIFF|TIMEOUT' } | Select-Object -First 15 }
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\ffi\run_ffi.ps1
Show-Result 'ffi' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
foreach ($engine in 'interp', 'dbt') {
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_threads_net.ps1 -Exe work\bin\tigruniversal.exe -Engine $engine
    Show-Result "threads-net $engine" ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
    if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL|DIFF|TIMEOUT' } | Select-Object -First 15 }
}
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_threads_net.ps1 -Exe work\bin\tigruniversal.exe -Engine dbt -Parallel
Show-Result 'threads-net parallel' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\run_parallel.ps1 -Exe work\bin\tigruniversal.exe
Show-Result 'parallel stress' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match 'FAIL' } | Select-Object -First 15 }
$out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\unit\run_threads.ps1
Show-Result 'guest threads (musl, glibc)' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
foreach ($name in 'sse', 'vec', 'libc', 'misc', 'x87') {
    $levels = if ($name -eq 'x87') { '-O0', '-O2', '-O3' } else { '-O0', '-O2', '-O3' }
    foreach ($engine in 'interp', 'dbt') {
        $out = @(& .\tests\fp\run.ps1 $name -Opt $levels -Engine $engine 2>$null)
        $match = @($out | Where-Object { $_ -match ': MATCH ' }).Count
        Show-Result "fp $name $engine" ($match -eq $levels.Count) "$match/$($levels.Count) MATCH"
    }}
foreach ($engine in 'interp', 'dbt') {     # x86-64-v2/v3; needs an AVX2 oracle (exit 3 = SKIP)
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\simd\run.ps1 -Engine $engine 2>$null
    Show-Result "simd $engine" ($LASTEXITCODE -eq 0 -or $LASTEXITCODE -eq 3) ($out | Select-Object -Last 1)
    if ($LASTEXITCODE -eq 1) { $out | Where-Object { $_ -match 'FAIL' } | Select-Object -First 15 }
}
$out = & .\work\bin\test_mcp.exe work\bin\tigruniversal-mcp.exe work\bin\test_mcp_stubworker.exe
Show-Result 'mcp' ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
foreach ($engine in 'interp', 'dbt') {
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\win\run_win.ps1 -Exe work\bin\tigruniversal.exe -Engine $engine
    Show-Result "windows guests $engine" ($LASTEXITCODE -eq 0) ($out | Select-Object -Last 1)
    if ($LASTEXITCODE -ne 0) { $out | Where-Object { $_ -match '^FAIL' } | Select-Object -First 15 }
}

"failed: $script:bad"
exit $(if ($script:bad) { 1 } else { 0 })
