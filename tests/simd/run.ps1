param(
    [string]$Exe = 'work\bin\tigruniversal.exe',
    [string]$Engine = 'interp',
    [string]$Only = '*',
    [switch]$SoftFp,         # -Exe is a --features softfp build: skip the RCP/RSQRT approximations
    [string]$Prebuilt        # the output of tests/ci_oracle.sh, instead of building in WSL
)
# Build the x86-64-v2/v3 guests in WSL (the hardware oracle, needs an AVX2/FMA/BMI2 CPU), run each
# natively and under TigrUniversal and compare the output exactly. Exit 0 = all equal, 3 = SKIP.
$ErrorActionPreference = 'Continue'
Set-Location (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent)
if (-not $Prebuilt) {
    if (-not (Test-Path work\musl\musl-gcc)) { 'SKIP: work\musl\musl-gcc is missing'; exit 3 }
    wsl -d Debian -- sh -c 'grep -qw avx2 /proc/cpuinfo && grep -qw bmi2 /proc/cpuinfo && grep -qw fma /proc/cpuinfo'
    if ($LASTEXITCODE -ne 0) { 'SKIP: no WSL oracle with AVX2, FMA and BMI2'; exit 3 }
}
New-Item -ItemType Directory -Force work\simd | Out-Null

$cases = @(
    @{ id = 'sse4-legacy'; src = 'sse4'; flags = '-O2 -msse4.2 -mpopcnt' }
    @{ id = 'sse4-vex'; src = 'sse4'; flags = '-O2 -mavx2' }
    @{ id = 'avx'; src = 'avx'; flags = '-O2 -mavx2' }
    @{ id = 'fma'; src = 'fma'; flags = '-O2 -mavx2 -mfma -mf16c' }
    @{ id = 'bmi'; src = 'bmi'; flags = '-O2 -march=x86-64-v3' }
    @{ id = 'state'; src = 'state'; flags = '-O2 -march=x86-64-v3' }
    @{ id = 'vexmap'; src = 'vexmap'; flags = '-O1 -mavx2' }
    @{ id = 'libc'; src = 'libc'; flags = '-O3 -march=x86-64-v3'; glibc = $true }
)
# x86 CPUs do not all give the same results, and the runtime follows Intel (translated code follows
# the host). With another vendor on either side of a -Prebuilt comparison these are not compared:
# DPPS, the RCP/RSQRT approximations, a gather that faults half way, and which encodings exist
# (vexmap, skipped). CI runners are often AMD.
$intel = $true
if ($Prebuilt) {
    $intel = (Test-Path "$Prebuilt\vendor") -and (Get-Content "$Prebuilt\vendor") -eq 'GenuineIntel' -and $env:PROCESSOR_IDENTIFIER -match 'GenuineIntel'
    if (-not $intel) { "note: oracle CPU $(Get-Content "$Prebuilt\vendor" -ErrorAction SilentlyContinue), this CPU $env:PROCESSOR_IDENTIFIER" }
}
$failed = 0
$run = 0
foreach ($c in $cases) {
    if ($c.id -notlike $Only) { continue }
    if (-not $intel -and $c.id -eq 'vexmap') { "SKIP vexmap: which encodings exist depends on the CPU vendor"; continue }
    $run++
    $base = "work\simd\$($c.id)"
    $posix = $base.Replace('\', '/')
    $cc = if ($c.glibc) { 'gcc -static' } else { 'sh work/musl/musl-gcc' }
    if ($Prebuilt) {
        $from = "$Prebuilt\simd\$($c.id)"
        if (-not (Test-Path "$from.native")) { "FAIL $($c.id) (tests/ci_oracle.sh did not record it)"; $failed++; continue }
        Copy-Item $from $base -Force
        Copy-Item "$from.native" "$base.native" -Force
    } else {
        wsl -d Debian --cd (Get-Location).Path -- sh -c "$cc $($c.flags) -Wall -Wno-unused-value tests/simd/$($c.src).c -o $posix -lpthread -lm && ./$posix > $posix.native"
        if ($LASTEXITCODE -ne 0) { "FAIL $($c.id) (native build or run)"; $failed++; continue }
    }
    $sec = (Measure-Command { cmd /c "$Exe run --engine $Engine $base > $base.tu 2> $base.err" }).TotalSeconds
    $code = $LASTEXITCODE
    $same = (Get-FileHash "$base.native").Hash -eq (Get-FileHash "$base.tu").Hash
    if ($SoftFp -and -not $same) {
        # tu_soft_float returns correctly rounded values where the CPU returns a table approximation
        $approx = 'rcp|rsqrt|^1 5[23] '
        $want = @(Get-Content "$base.native") -notmatch $approx
        $got = @(Get-Content "$base.tu") -notmatch $approx
        $same = ($want -join '|') -ceq ($got -join '|')
    }
    if (-not $intel -and -not $same) {
        $vendor = '^dpps |rcp|rsqrt|^gather faults and resumes'
        $want = @(Get-Content "$base.native") -notmatch $vendor
        $got = @(Get-Content "$base.tu") -notmatch $vendor
        $same = ($want -join '|') -ceq ($got -join '|')
        if ($same) { "note: $($c.id) matches except for lines that depend on the CPU vendor" }
    }
    $lines = (Get-Content "$base.native").Count
    if ($same -and $code -eq 0) {
        "PASS {0} ({1} lines, {2:N1} s)" -f $c.id, $lines, $sec
    } else {
        $failed++
        "FAIL {0} (exit {1}, {2:N1} s)" -f $c.id, $code, $sec
        Get-Content "$base.err" -TotalCount 5
        Compare-Object (Get-Content "$base.native") (Get-Content "$base.tu") | Select-Object -First 30 | Out-String
    }
}
"simd: $($run - $failed) of $run passed"
if ($failed) { exit 1 }
exit 0
