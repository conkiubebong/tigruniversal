# Windows x64 guests. Programs are built from source into work\win:
#   pe     hand assembled by gen_pe.tg (no toolchain)
#   tigr   guest_*.tg, built by daomai for windows-x64
#   c      *.c, built by x86_64-w64-mingw32-gcc in WSL (skipped when there is none), or taken
#          from -Prebuilt (the output of tests/ci_oracle.sh)
# Where a case says "native" the program also runs directly on this Windows and stdout (and, where
# noted, stderr) and the exit code must be identical. Exit 0 = passed, 1 = a failure.
param(
    [string]$Exe,
    [ValidateSet('interp', 'dbt')][string]$Engine = 'interp',
    [string]$Distro = 'Debian',
    [string]$Prebuilt
)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Set-Location $root
$daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe"
if (-not (Test-Path $daomai)) { $daomai = 'daomai' }
$out = "$root\work\win"
New-Item -ItemType Directory -Force "$out\pe", "$out\bin", "$out\run" | Out-Null

function Build-Tigr($source, $exe) {
    $log = & $daomai build $source -o $exe --path . --release
    if ($LASTEXITCODE -ne 0) { Write-Host ($log -join "`n"); Write-Host "FAIL build $source"; exit 1 }
}
if (-not $Exe) {
    $Exe = "$out\bin\tigruniversal.exe"
    Build-Tigr cli\main.tg $Exe
}
$Exe = (Resolve-Path $Exe).Path
Build-Tigr tests\win\gen_pe.tg "$out\bin\gen_pe.exe"
& "$out\bin\gen_pe.exe" "$out\pe"
foreach ($n in 'guest_basic', 'guest_fault') { Build-Tigr "tests\win\$n.tg" "$out\bin\$n.exe" }

$haveC = $false
if ($Prebuilt) {
    Copy-Item "$Prebuilt\win\*.exe" "$out\bin"
    $haveC = $true
} elseif (Get-Command wsl.exe -ErrorAction SilentlyContinue) {
    $script = @'
set -e
cc=x86_64-w64-mingw32-gcc
command -v $cc >/dev/null || exit 3
for n in api crash fmt escape; do $cc -O2 tests/win/$n.c -o work/win/bin/$n.exe -lm; done
$cc -O2 tests/win/cruntime.c -o work/win/bin/cruntime.exe -lm
$cc -O2 -D__USE_MINGW_ANSI_STDIO=0 tests/win/fmt.c -o work/win/bin/fmtms.exe -lm
'@
    [IO.File]::WriteAllText("$out\build.sh", $script.Replace("`r", ''))
    & wsl.exe -d $Distro --cd $root -- sh work/win/build.sh
    if ($LASTEXITCODE -eq 0) { $haveC = $true }
    elseif ($LASTEXITCODE -ne 3) { Write-Host 'FAIL build of the C programs'; exit 1 }
}

$script:passed = 0
$script:failed = 0

function Show-Case($name, $problems) {
    if ($problems.Count -eq 0) { $script:passed++; "ok   $name" }
    else { $script:failed++; "FAIL $name : $($problems -join '; ')" }
}

# Run a program with its own fresh working directory; returns exit code, stdout and stderr.
function Invoke-Program($file, $arguments, $directory, $stdin) {
    if (Test-Path $directory) { Remove-Item -Recurse -Force $directory -Confirm:$false }
    New-Item -ItemType Directory -Force $directory, "$directory\work" | Out-Null
    [IO.File]::WriteAllText("$directory.in", [string]$stdin)
    $quoted = ($arguments | ForEach-Object { if ($_ -eq '' -or $_ -match '[ "]') { '"' + $_.Replace('"', '\"') + '"' } else { $_ } }) -join ' '
    $start = @{ FilePath = $file; WorkingDirectory = $directory; RedirectStandardInput = "$directory.in"; RedirectStandardOutput = "$directory.out"; RedirectStandardError = "$directory.err"; NoNewWindow = $true; PassThru = $true }
    if ($quoted) { $start.ArgumentList = $quoted }
    $p = Start-Process @start
    $null = $p.Handle
    if (-not $p.WaitForExit(120000)) { $p.Kill(); $p.WaitForExit() }
    [pscustomobject]@{
        Code = $p.ExitCode
        Out  = [Convert]::ToBase64String([IO.File]::ReadAllBytes("$directory.out"))
        Text = [IO.File]::ReadAllText("$directory.out")
        Err  = [IO.File]::ReadAllText("$directory.err")
    }
}

function Invoke-Guest($program, $arguments, $stdin, $mounts = @('--mount-rw', '/=.'), $directory = "$out\run\tu") {
    $all = @('run', '--engine', $Engine, '--max-insns', '2000000000') + $mounts + @($program) + $arguments
    Invoke-Program $Exe $all $directory $stdin
}

# The program must behave as it does natively.
function Test-Native($name, $program, $arguments = @(), $stdin = '', $stderr = $true) {
    $a = Invoke-Program $program $arguments "$out\run\native" $stdin
    $b = Invoke-Guest $program $arguments $stdin
    $problems = @()
    if ($a.Code -ne $b.Code) { $problems += "exit $($b.Code), native $($a.Code)" }
    if ($a.Out -cne $b.Out) { $problems += 'stdout differs' }
    if ($stderr -and $a.Err -cne $b.Err) { $problems += 'stderr differs' }
    if ($problems.Count -and $b.Err) { $problems += $b.Err.Trim() }
    Show-Case $name $problems
}

# The runtime must end the program with this status, saying why.
function Test-Refused($name, $program, $code, $message, $arguments = @(), $mounts = @()) {
    $b = Invoke-Guest $program $arguments '' $mounts
    $problems = @()
    if ($b.Code -ne $code) { $problems += "exit $($b.Code), expected $code" }
    if (-not $b.Err.Contains($message)) { $problems += "stderr lacks '$message': $($b.Err.Trim())" }
    Show-Case $name $problems
}

$pe = "$out\pe"
Test-Native 'pe hello' "$pe\hello.exe"
Test-Native 'pe entry point returns' "$pe\ret.exe"
Test-Native 'pe relocation' "$pe\relocate.exe"
Test-Native 'pe unused import' "$pe\unused_import.exe"
Test-Native 'pe null write' "$pe\null_write.exe" -stderr $false
Test-Refused 'pe unimplemented library' "$pe\unimplemented_dll.exe" 125 'unimplemented Windows function user32!MessageBoxA'
Test-Refused 'pe unimplemented function' "$pe\unimplemented_function.exe" 125 'unimplemented Windows function kernel32!CreateThread'
Test-Refused 'pe unimplemented variable' "$pe\unimplemented_variable.exe" 125 'unimplemented Windows variable msvcrt!_no_such_variable'
Test-Refused 'pe raw system call' "$pe\raw_syscall.exe" 125 'unsupported direct system call'
Test-Refused 'pe unsupported instruction' "$pe\unsupported_instruction.exe" 125 'unsupported instruction 62'
$b = Invoke-Program $Exe @('run', '--engine', $Engine, '--max-insns', '100000', "$pe\spin.exe") "$out\run\tu" ''
Show-Case 'pe instruction limit' @(if ($b.Code -ne 124) { "exit $($b.Code)" })
$b = Invoke-Program $Exe @('run', '--ffi-manifest', 'none.txt', "$pe\hello.exe") "$out\run\tu" ''
Show-Case 'ffi manifest refused' @(if ($b.Code -ne 125 -or $b.Text) { "exit $($b.Code): $($b.Text)" })
$b = Invoke-Program $Exe @('check', "$pe\unimplemented_dll.exe") "$out\run\tu" ''
Show-Case 'check lists missing imports' @(if ($b.Code -ne 0 -or -not $b.Err.Contains('not implemented: USER32.dll!MessageBoxA')) { "exit $($b.Code): $($b.Err)" })

$bin = "$out\bin"
Test-Native 'tigr program' "$bin\guest_basic.exe" @('one', 'two words', 'a"b', 'c\', '')
foreach ($mode in 'index', 'raise', 'null', 'recurse', 'none') { Test-Native "tigr $mode" "$bin\guest_fault.exe" @($mode) }
# Without a mount no file is reachable; a read-only mount cannot be written.
foreach ($mounts in @(@(), @('--mount', '/=.'))) {
    $b = Invoke-Guest "$bin\guest_basic.exe" @() '' $mounts
    $made = Test-Path "$out\run\tu\out.txt"
    Show-Case "tigr write refused ($($mounts[0]))" @(if ($b.Code -ne 70 -or $made) { "exit $($b.Code), file made: $made" })
}

if ($haveC) {
    Test-Native 'c runtime' "$bin\cruntime.exe" @('x', 'y z') "a`r`nb`r`n"
    Test-Native 'c win32 calls' "$bin\api.exe" @('x', 'y z')
    Test-Native 'c printf (mingw)' "$bin\fmt.exe"
    Test-Native 'c printf (msvcrt)' "$bin\fmtms.exe"
    foreach ($mode in 'return', 'exit', '_exit', 'exitprocess', 'terminate', 'null', 'divide', 'abort', 'signal', 'raise', 'vectored', 'raiseexception', 'doublefree') {
        Test-Native "c exit by $mode" "$bin\crash.exe" @($mode) -stderr ($mode -eq 'abort')
    }
    $host_rw = "$out\run\rw"
    $host_ro = "$out\run\ro"
    foreach ($d in $host_rw, $host_ro) {
        if (Test-Path $d) { Remove-Item -Recurse -Force $d -Confirm:$false }
        New-Item -ItemType Directory -Force $d | Out-Null
        Set-Content -Encoding ascii "$d\in.txt" 'inside'
    }
    $b = Invoke-Guest "$bin\escape.exe" @() '' @('--mount-rw', "/rw=$host_rw", '--mount', "C:\ro=$host_ro")
    $problems = @()
    if ($b.Code -ne 0 -or -not $b.Text.Contains('escape failures 0')) { $problems += "exit $($b.Code): $($b.Text) $($b.Err)" }
    if ((Get-ChildItem $host_ro).Count -ne 1 -or (Get-Content "$host_ro\in.txt") -ne 'inside') { $problems += 'the read-only directory changed' }
    Show-Case 'c mounts confine files' $problems
} else {
    'SKIP C programs: no WSL with x86_64-w64-mingw32-gcc'
}

$lists = & powershell -NoProfile -ExecutionPolicy Bypass -File tests\win\check_exports.ps1
Show-Case 'export name lists' @(if ($LASTEXITCODE -ne 0) { $lists -join '; ' })

"windows guests ($Engine): passed $script:passed, failures $script:failed"
exit $(if ($script:failed) { 1 } else { 0 })
