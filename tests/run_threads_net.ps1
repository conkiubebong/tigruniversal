# Acceptance tests for guest threads and sockets (tigruniversal\docs\THREADS_NET.md).
# Each guest in tests\guest\{threads,net} is built with the musl wrapper in WSL, run natively (the
# oracle) and under the runtime; stdout bytes and exit status must be equal. A run that exceeds
# -CaseTimeoutSec is a failure. Loopback only. Exit 0 = all pass, 1 = a failure, 3 = SKIP.
# -Native runs only the oracle side (no runtime needed): every case must finish, print no FAIL line
# and give the same output on each of -Repeat runs.
param(
    [string]$Exe,
    [ValidateSet('interp', 'dbt')][string]$Engine = 'interp',
    [string]$Distro = 'Debian',
    [string]$Only,
    [string]$OutDir,
    [int]$CaseTimeoutSec = 120,
    [switch]$Native,
    [int]$Repeat = 1,
    # Every run of the runtime gets --sandbox; what the guests see must not change.
    [switch]$Sandbox,
    # Run guest threads on several host threads (needs -Engine dbt); -Workers limits their number.
    [switch]$Parallel,
    [int]$Workers = 0
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent

# work\musl and work\rootfs live in the main checkout; a worktree below it finds them by walking up.
$toolRoot = $root
while ($toolRoot -and -not (Test-Path (Join-Path $toolRoot 'work\musl\musl-gcc'))) { $toolRoot = Split-Path $toolRoot -Parent }

function Skip-Run($why) { Write-Host "SKIP: $why"; exit 3 }
if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) { Skip-Run 'WSL is not installed' }
if (-not $toolRoot) { Skip-Run 'work\musl\musl-gcc is missing (run tests/guest/setup_musl.sh in WSL)' }
if (-not $Native) {
    if (-not $Exe) { $Exe = Join-Path $root 'work\bin\tigruniversal.exe' }
    if (-not (Test-Path $Exe)) { Write-Host "FAIL: runtime not built: $Exe"; exit 1 }
    $Exe = (Resolve-Path $Exe).Path
}
$out = if ($OutDir) { [IO.Path]::GetFullPath($OutDir) } else { Join-Path $root 'work\threads_net' }

function ConvertTo-WslPath($path) {
    $full = [IO.Path]::GetFullPath($path)
    '/mnt/' + $full.Substring(0, 1).ToLower() + $full.Substring(2).Replace('\', '/')
}

# Windows command line quoting (CommandLineToArgvW rules) for arguments without embedded quotes.
function Join-Arguments([string[]]$list) {
    ($list | ForEach-Object {
        if ($_ -ne '' -and $_ -notmatch '[\s]') { $_ } else { '"' + ($_ -replace '(\\+)$', '$1$1') + '"' }
    }) -join ' '
}

# Run a process with empty stdin; stdout is captured byte for byte. The tree is killed on timeout.
function Invoke-Captured($file, [string[]]$arguments, [int]$seconds) {
    $info = New-Object Diagnostics.ProcessStartInfo
    $info.FileName = $file
    $info.Arguments = Join-Arguments $arguments
    $info.UseShellExecute = $false
    $info.RedirectStandardInput = $true
    $info.RedirectStandardOutput = $true
    $info.RedirectStandardError = $true
    $process = [Diagnostics.Process]::Start($info)
    $memory = New-Object IO.MemoryStream
    $copy = $process.StandardOutput.BaseStream.CopyToAsync($memory)
    $errors = $process.StandardError.ReadToEndAsync()
    $process.StandardInput.Close()
    $code = $null
    if (-not $process.WaitForExit($seconds * 1000)) {
        & taskkill.exe /T /F /PID $process.Id | Out-Null
        $code = 'timeout'
        [void]$process.WaitForExit(10000)
    }
    [void]$copy.Wait(10000)
    if ($null -eq $code) { $code = $process.ExitCode }
    $errorText = if ($errors.Wait(10000)) { $errors.Result } else { '' }
    @{ code = $code; out = $memory.ToArray(); err = $errorText }
}

$probe = Invoke-Captured 'wsl.exe' @('-d', $Distro, '--', 'gcc', '--version') 120
if ($probe.code -ne 0) { Skip-Run "gcc is not available in WSL distribution $Distro" }
New-Item -ItemType Directory -Force $out | Out-Null

$cases = @()
foreach ($name in 'mutex', 'cond', 'join', 'tls', 'barrier', 'rwlock', 'sem', 'detached', 'blocking', 'signals', 'fork') {
    $cases += @{ id = "threads-$name"; src = "threads\$name" }
}
foreach ($mode in 'return', 'exit', '_exit', 'main-exit', 'abort', 'segv', 'fatal') {
    $cases += @{ id = "threads-shutdown-$mode"; src = 'threads\shutdown'; args = @($mode) }
}
foreach ($name in 'tcp_threads', 'tcp_epoll', 'udp', 'ipv6', 'refused', 'errors', 'fork_net', 'socketpair', 'eventfd', 'wake') {
    $cases += @{ id = "net-$name"; src = "net\$name"; net = $true }
}
foreach ($mode in 'poll', 'ppoll', 'select', 'pselect') {
    $cases += @{ id = "net-tcp-$mode"; src = 'net\tcp_poll'; args = @($mode); net = $true }
}
$cases += @{ id = 'net-allowed'; src = 'net\denied'; net = $true }
# Without --net there is no native equivalent: the runtime is held to this text (THREADS_NET.md).
$denied = ''
foreach ($who in 'main', 'thread') { foreach ($kind in 'tcp4', 'udp4', 'tcp6', 'udp6') { $denied += "$who ${kind}: EACCES`n" } }
$denied += "eventfd and epoll ok`n"
$cases += @{ id = 'net-denied'; src = 'net\denied'; expect = $denied }

# BusyBox nc: natively the host copy, under the runtime /bin/sh of the glibc rootfs (the same file,
# dispatched by argv[0] = "nc").
$box = Join-Path $toolRoot 'work\rootfs\busybox-static'
if ((Test-Path $box) -and (Test-Path (Join-Path $toolRoot 'work\rootfs\glibc\bin\sh'))) {
    $cases += @{ id = 'net-busybox-nc'; src = 'net\nc'; net = $true; args = @('/bin/sh'); nativeArgs = @(ConvertTo-WslPath $box)
        options = @('--mount', "/=$toolRoot\work\rootfs\glibc") }
} else {
    Write-Host 'SKIP: net-busybox-nc (run tests/guest/setup_rootfs.sh in WSL)'
}

$built = @{}
function Build-Guest($src) {
    if (-not $built.ContainsKey($src)) {
        $elf = Join-Path $out ($src.Replace('\', '-') + '.elf')
        $build = Invoke-Captured 'wsl.exe' @('-d', $Distro, '--', 'sh', (ConvertTo-WslPath "$toolRoot\work\musl\musl-gcc"),
            '-O2', '-Wall', '-Wno-unused-function', (ConvertTo-WslPath "$root\tests\guest\$src.c"), '-o', (ConvertTo-WslPath $elf)) 300
        if ($build.err) { Write-Host $build.err }
        $built[$src] = if ($build.code -eq 0) { $elf } else { '' }
    }
    $built[$src]
}

# The native run is bounded inside Linux too, so a hang leaves no process behind.
function Invoke-Native($case, $elf) {
    $arguments = @(); if ($case.nativeArgs) { $arguments = @($case.nativeArgs) } elseif ($case.args) { $arguments = @($case.args) }
    $words = @('env', '-i', 'timeout', '-s', 'KILL', "$CaseTimeoutSec", (ConvertTo-WslPath $elf)) + $arguments
    $quoted = ($words | ForEach-Object { "'" + $_.Replace("'", "'\''") + "'" }) -join ' '
    [IO.File]::WriteAllText("$out\$($case.id).sh", "ulimit -c 0`n$quoted`nexit `$?`n")
    Invoke-Captured 'wsl.exe' @('-d', $Distro, '-e', 'sh', (ConvertTo-WslPath "$out\$($case.id).sh")) ($CaseTimeoutSec + 30)
}

$failed = 0
$run = 0
foreach ($case in $cases) {
    $id = $case.id
    if ($Only -and $id -notlike $Only) { continue }
    $run++
    $elf = Build-Guest $case.src
    if (-not $elf) { Write-Host "FAIL $id (does not build)"; $failed++; continue }
    $oracle = Invoke-Native $case $elf
    $oracleText = [Text.Encoding]::UTF8.GetString($oracle.out)
    # A broken oracle is a test defect, never a pass.
    if ($oracle.code -eq 'timeout' -or $oracle.code -eq 99 -or $oracle.code -eq 137 -or $oracleText -match '(?m)^FAIL ') {
        $failed++
        Write-Host "FAIL $id (native oracle, exit $($oracle.code))"
        Write-Host $oracleText
        continue
    }

    if ($Native) {
        $stable = $true
        for ($i = 1; $i -lt $Repeat; $i++) {
            $again = Invoke-Native $case $elf
            if ($again.code -ne $oracle.code -or [Convert]::ToBase64String($again.out) -cne [Convert]::ToBase64String($oracle.out)) {
                $stable = $false
                Write-Host "  run $($i + 1): exit $($again.code)"
                Write-Host ([Text.Encoding]::UTF8.GetString($again.out))
            }
        }
        [IO.File]::WriteAllBytes("$out\$id.native.out", $oracle.out)
        if (-not $stable) { $failed++; Write-Host "FAIL $id (native output is not stable)" }
        else { Write-Host "NATIVE OK $id (exit $($oracle.code), $($oracle.out.Length) bytes, x$Repeat)" }
        continue
    }

    $want = if ($case.expect) { [Text.Encoding]::UTF8.GetBytes($case.expect) } else { $oracle.out }
    $wantCode = if ($case.expect) { 0 } else { $oracle.code }
    $options = @('run', '--engine', $Engine)
    if ($Sandbox) { $options += '--sandbox' }
    if ($Parallel) { $options += '--parallel' }
    if ($Workers -gt 0) { $options += '--workers', "$Workers" }
    if ($case.net) { $options += '--net' }
    if ($case.options) { $options += $case.options }
    $arguments = @(); if ($case.args) { $arguments = @($case.args) }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $ours = Invoke-Captured $Exe ($options + @($elf) + $arguments) $CaseTimeoutSec
    $watch.Stop()

    if ([Convert]::ToBase64String($want) -ceq [Convert]::ToBase64String($ours.out) -and $wantCode -eq $ours.code) {
        Write-Host ("PASS {0} (exit {1}, {2} bytes, {3:n1} s)" -f $id, $ours.code, $ours.out.Length, $watch.Elapsed.TotalSeconds)
    } else {
        $failed++
        Write-Host ("FAIL {0}: exit expected {1} / tigru {2}; stdout {3} / {4} bytes; {5:n1} s" -f $id, $wantCode, $ours.code, $want.Length, $ours.out.Length, $watch.Elapsed.TotalSeconds)
        [IO.File]::WriteAllBytes("$out\$id.expected.out", $want)
        [IO.File]::WriteAllBytes("$out\$id.tigru.out", $ours.out)
        $ours.err -split "`n" | Where-Object { $_ -like 'tu:*' } | Select-Object -First 5 | ForEach-Object { Write-Host "  $_" }
    }
}

$label = if ($Native) { 'native oracle' } else { "threads/net ($Engine)" }
Write-Host "${label}: $($run - $failed) of $run passed"
if ($failed) { exit 1 }
exit 0
