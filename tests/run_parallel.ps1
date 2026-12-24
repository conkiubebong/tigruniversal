# Stress tests and speedup of `run --parallel` (tigruniversal\docs\THREADS.md). Each guest in
# tests\guest\par is built with the musl wrapper in WSL, run natively (the oracle) and -Repeat
# times under the runtime with --engine dbt --parallel; stdout and exit status must be equal every
# time. -Bench also times tests\guest\par\compute.c. Exit 0 = pass, 1 = failure, 3 = SKIP.
param(
    [string]$Exe,
    [string]$Distro = 'Debian',
    [string]$Only,
    [int]$Repeat = 3,
    # Host threads (0: the runtime chooses). A small number stresses the scheduler.
    [int]$Workers = 0,
    [int]$CaseTimeoutSec = 300,
    [switch]$Bench,
    [int[]]$BenchThreads = @(1, 2, 4, 8, 16, 32),
    # The output of tests/ci_oracle.sh: its programs and native output, instead of WSL.
    [string]$Prebuilt
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$toolRoot = $root
while ($toolRoot -and -not (Test-Path (Join-Path $toolRoot 'work\musl\musl-gcc'))) { $toolRoot = Split-Path $toolRoot -Parent }
if ($Prebuilt) {
    if ($Bench) { Write-Host 'FAIL: -Bench needs WSL'; exit 1 }
    $Prebuilt = (Resolve-Path $Prebuilt).Path
} else {
    if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) { Write-Host 'SKIP: WSL is not installed'; exit 3 }
    if (-not $toolRoot) { Write-Host 'SKIP: work\musl\musl-gcc is missing (run tests/guest/setup_musl.sh in WSL)'; exit 3 }
}
if (-not $Exe) { $Exe = Join-Path $root 'work\bin\tigruniversal.exe' }
if (-not (Test-Path $Exe)) { Write-Host "FAIL: runtime not built: $Exe"; exit 1 }
$Exe = (Resolve-Path $Exe).Path
$out = Join-Path $root 'work\par'
New-Item -ItemType Directory -Force $out | Out-Null

function ConvertTo-WslPath($path) {
    $full = [IO.Path]::GetFullPath($path)
    '/mnt/' + $full.Substring(0, 1).ToLower() + $full.Substring(2).Replace('\', '/')
}

# Run a process; stdout as text, the tree killed on timeout. Arguments must have no spaces.
function Invoke-Captured($file, [string[]]$arguments, [int]$seconds) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $file
    $info.Arguments = $arguments -join ' '
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $process = [Diagnostics.Process]::Start($info)
    $text = $process.StandardOutput.ReadToEndAsync()
    $errors = $process.StandardError.ReadToEndAsync()
    $process.StandardInput.Close()
    $code = $null
    if (-not $process.WaitForExit($seconds * 1000)) {
        & taskkill.exe /T /F /PID $process.Id | Out-Null
        $code = 'timeout'
        [void]$process.WaitForExit(10000)
    }
    $watch.Stop()
    if ($null -eq $code) { $code = $process.ExitCode }
    @{ code = $code; out = $(if ($text.Wait(10000)) { $text.Result } else { '' })
       err = $(if ($errors.Wait(10000)) { $errors.Result } else { '' }); seconds = $watch.Elapsed.TotalSeconds }
}

function Build-Guest($name, [string[]]$flags = @()) {
    $elf = Join-Path $out "$name.elf"
    $build = Invoke-Captured 'wsl.exe' (@('-d', $Distro, '--', 'sh', (ConvertTo-WslPath "$toolRoot\work\musl\musl-gcc"),
        '-O2', '-Wall', '-Wno-unused-function') + $flags + @((ConvertTo-WslPath "$root\tests\guest\par\$name.c"), '-o', (ConvertTo-WslPath $elf))) 300
    if ($build.code -ne 0) { Write-Host "FAIL $name does not build:`n$($build.err)"; return '' }
    $elf
}

# Through a script, so that a death by signal is reported as 128+signal.
function Invoke-Native($elf, [string[]]$arguments) {
    [IO.File]::WriteAllText("$out\native.sh", "ulimit -c 0`ntimeout -s KILL $CaseTimeoutSec '$(ConvertTo-WslPath $elf)' $($arguments -join ' ')`nexit `$?`n")
    Invoke-Captured 'wsl.exe' @('-d', $Distro, '-e', 'sh', (ConvertTo-WslPath "$out\native.sh")) ($CaseTimeoutSec + 30)
}

$options = @('run', '--engine', 'dbt', '--parallel')
if ($Workers -gt 0) { $options += '--workers', "$Workers" }

$cases = @(
    @{ id = 'atomics'; src = 'atomics' }, @{ id = 'order'; src = 'order' }, @{ id = 'maps'; src = 'maps' },
    @{ id = 'process'; src = 'process' }, @{ id = 'sync'; src = 'sync' }, @{ id = 'compute'; src = 'compute'; args = @('8', '16') })
# x86-64-v3 needs a host CPU with AVX2, FMA and BMI2 for the native oracle (else the case is skipped).
$v3 = [bool]$Prebuilt -or (Invoke-Captured 'wsl.exe' @('-d', $Distro, '--', 'grep', '-qw', 'avx2', '/proc/cpuinfo') 60).code -eq 0
if ($v3) { $cases += @{ id = 'avx'; src = 'avx'; flags = @('-march=x86-64-v3') } } else { Write-Host 'SKIP avx: no AVX2 oracle' }
foreach ($how in 'exit', 'abort', 'segv', 'exec') { $cases += @{ id = "ending-$how"; src = 'ending'; args = @($how) } }

$built = @{}
$failed = 0
$run = 0
foreach ($case in $cases) {
    if ($Only -and $case.id -notlike $Only) { continue }
    $run++
    if (-not $built.ContainsKey($case.src)) {
        $built[$case.src] = if ($Prebuilt) { "$Prebuilt\par\$($case.src).elf" } else { Build-Guest $case.src @($case.flags | Where-Object { $_ }) }
    }
    $elf = $built[$case.src]
    if (-not $elf) { $failed++; continue }
    $arguments = @(); if ($case.args) { $arguments = @($case.args) }
    if ($Prebuilt) {
        $record = "$Prebuilt\par\$($case.id)"
        if (-not (Test-Path "$record.exit")) { $failed++; Write-Host "FAIL $($case.id) (tests/ci_oracle.sh did not record it)"; continue }
        $oracle = @{ code = [int](Get-Content "$record.exit"); out = [IO.File]::ReadAllText("$record.out") }
    } else {
        $oracle = Invoke-Native $elf $arguments
    }
    if ($oracle.code -eq 'timeout' -or $oracle.code -eq 99 -or $oracle.code -eq 137 -or $oracle.out -match '(?m)^FAIL ') {
        $failed++; Write-Host "FAIL $($case.id) (native oracle, exit $($oracle.code))`n$($oracle.out)"; continue
    }
    $good = 0
    $times = @()
    for ($i = 0; $i -lt $Repeat; $i++) {
        $ours = Invoke-Captured $Exe ($options + @($elf) + $arguments) $CaseTimeoutSec
        $times += $ours.seconds
        if ($ours.code -eq $oracle.code -and $ours.out -ceq $oracle.out) { $good++ }
        else {
            Write-Host "  $($case.id) run $($i + 1): exit $($ours.code), expected $($oracle.code)`n$($ours.out)"
            $ours.err -split "`n" | Where-Object { $_ -like 'tu:*' -or $_ -like '*fatal*' -or $_ -like '*trap*' } | Select-Object -First 5 | ForEach-Object { Write-Host "  $_" }
        }
    }
    $label = if ($good -eq $Repeat) { 'PASS' } else { $failed++; 'FAIL' }
    Write-Host ("{0} {1} {2}/{3} runs, {4:n1}-{5:n1} s" -f $label, $case.id, $good, $Repeat,
        ($times | Measure-Object -Minimum).Minimum, ($times | Measure-Object -Maximum).Maximum)
}
Write-Host "parallel stress: $($run - $failed) of $run passed"

if ($Bench) {
    $elf = Build-Guest 'compute'
    if (-not $elf) { exit 1 }
    Write-Host 'compute, 64 parts (seconds; speedup over the same mode with 1 guest thread)'
    $base = @{}
    foreach ($threads in $BenchThreads) {
        $line = "threads $threads"
        $want = (Invoke-Native $elf @("$threads")).out
        foreach ($mode in 'cooperative', 'parallel') {
            $opts = @('run', '--engine', 'dbt')
            if ($mode -eq 'parallel') { $opts = $options }
            $r = Invoke-Captured $Exe ($opts + @($elf, "$threads")) $CaseTimeoutSec
            if ($r.out -cne $want -or $r.code -ne 0) { $failed++; Write-Host "FAIL bench $mode $threads (exit $($r.code)) $($r.out)" }
            if (-not $base.ContainsKey($mode)) { $base[$mode] = $r.seconds }
            $line += "  {0} {1:n2} s x{2:n2}" -f $mode, $r.seconds, ($base[$mode] / $r.seconds)
        }
        Write-Host $line
    }
}
if ($failed) { exit 1 }
exit 0
