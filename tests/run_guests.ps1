# Build the guest programs with the musl wrapper in WSL, run each natively and under tigruniversal
# and compare stdout (bytes) and exit code. Exit 0 = all equal, 1 = a difference, 3 = SKIP.
# WSL and musl are test oracles only: tests\guest\setup_musl.sh provides work\musl\musl-gcc.
param(
    [string]$Exe,
    [string]$Distro = 'Debian',
    [string]$Only,
    [string]$OutDir,
    [string]$Engine = 'interp',
    [int]$TimeoutMs = 600000,
    # Every run of the runtime gets --sandbox; what the guests see must not change.
    [switch]$Sandbox
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root 'work\bin\tigruniversal.exe' }
$out = if ($OutDir) { [IO.Path]::GetFullPath($OutDir) } else { Join-Path $root 'work\guests' }

function Skip-Run($why) { Write-Host "SKIP: $why"; exit 3 }
if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) { Skip-Run 'WSL is not installed' }
if (-not (Test-Path (Join-Path $root 'work\musl\musl-gcc'))) { Skip-Run 'work\musl\musl-gcc is missing (run tests/guest/setup_musl.sh in WSL)' }
if (-not (Test-Path $Exe)) { Write-Host "FAIL: runtime not built: $Exe"; exit 1 }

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

# Run a process with `stdin` bytes piped in; stdout is captured byte for byte.
function Invoke-Piped($file, [string[]]$arguments, [byte[]]$stdin) {
    if ($Sandbox -and $file -eq $Exe) { $arguments = @('run', '--sandbox') + $arguments[1..($arguments.Count - 1)] }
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
    try {
        if ($stdin.Length) { $process.StandardInput.BaseStream.Write($stdin, 0, $stdin.Length) }
        $process.StandardInput.Close()
    } catch [IO.IOException] { }
    if (-not $process.WaitForExit($TimeoutMs)) {
        $process.Kill()
        $process.WaitForExit()
        $copy.Wait()
        return @{ code = 'timeout'; out = $memory.ToArray(); err = 'timeout' }
    }
    $copy.Wait()
    @{ code = $process.ExitCode; out = $memory.ToArray(); err = $errors.Result }
}

$probe = Invoke-Piped 'wsl.exe' @('-d', $Distro, '--', 'gcc', '--version') @()
if ($probe.code -ne 0) { Skip-Run "gcc is not available in WSL distribution $Distro" }
New-Item -ItemType Directory -Force $out | Out-Null

$lines = "first line`nsecond`nthird one`n10 20 -3`n400`n"
$tail = -join (1..2000 | ForEach-Object { "payload $_ abcdefghij`n" })
$filterInput = [Text.Encoding]::ASCII.GetBytes($lines + 'stop ' + $tail)

$cases = @(
    @{ name = 'fmt' }
    @{ name = 'sort' }
    @{ name = 'alloc' }
    @{ name = 'strings' }
    @{ name = 'args'; args = @('a', 'b c', '', '--env', 'x=y'); env = @('FOO=bar baz', 'EMPTY=') }
    @{ name = 'args'; id = 'args-noenv'; args = @('only') }
    @{ name = 'filter'; stdin = $filterInput }
    @{ name = 'filter'; id = 'filter-empty' }
    @{ name = 'jump' }
    @{ name = 'signals' }
    @{ name = 'system' }
    @{ name = 'pipes' }
)
foreach ($mode in 'return', 'exit', '_exit', 'abort', 'handled-abort', 'assert', 'raise', 'kill', 'segv', 'fpe') {
    $cases += @{ name = 'finish'; id = "finish-$mode"; args = @($mode) }
}

$built = @{}
function Build-Guest($name) {
    if (-not $built.ContainsKey($name)) {
        $build = Invoke-Piped 'wsl.exe' @('-d', $Distro, '--', 'sh', (ConvertTo-WslPath "$root\work\musl\musl-gcc"),
            '-O2', (ConvertTo-WslPath "$root\tests\guest\$name.c"), '-o', (ConvertTo-WslPath "$out\$name.elf")) @()
        $built[$name] = $build.code -eq 0
        if (-not $built[$name]) { Write-Host $build.err }
    }
    $built[$name]
}
$failed = 0
$run = 0
foreach ($case in $cases) {
    $name = $case.name
    $id = if ($case.id) { $case.id } else { $name }
    if ($Only -and $id -notlike $Only) { continue }
    $run++
    $elf = Join-Path $out "$name.elf"
    if (-not (Build-Guest $name)) { Write-Host "FAIL $id (does not build)"; $failed++; continue }

    $stdin = if ($case.stdin) { [byte[]]$case.stdin } else { [byte[]]@() }
    $arguments = @(); if ($case.args) { $arguments = @($case.args) }
    $environment = @(); if ($case.env) { $environment = @($case.env) }

    # A script file, so that wsl.exe does not re-parse the arguments. `env -i` makes the native
    # environment exactly the one given to the runtime; the shell around it turns death by signal
    # into the 128+n exit code.
    $words = @('env', '-i') + $environment + @((ConvertTo-WslPath $elf)) + $arguments
    $quoted = ($words | ForEach-Object { "'" + $_.Replace("'", "'\''") + "'" }) -join ' '
    [IO.File]::WriteAllText("$out\$id.sh", "ulimit -c 0`n$quoted`nexit `$?`n")
    $native = Invoke-Piped 'wsl.exe' @('-d', $Distro, '-e', 'sh', (ConvertTo-WslPath "$out\$id.sh")) $stdin

    $options = @('run', '--engine', $Engine)
    foreach ($e in $environment) { $options += '--env'; $options += $e }
    $watch = [Diagnostics.Stopwatch]::StartNew()
    $ours = Invoke-Piped $Exe ($options + @($elf) + $arguments) $stdin
    $watch.Stop()

    $same = [Convert]::ToBase64String($native.out) -ceq [Convert]::ToBase64String($ours.out)
    if ($same -and $native.code -eq $ours.code) {
        Write-Host ("PASS {0} (exit {1}, {2} bytes, {3:n1} s)" -f $id, $ours.code, $ours.out.Length, $watch.Elapsed.TotalSeconds)
    } else {
        $failed++
        Write-Host ("FAIL {0}: exit native {1} / tigru {2}; stdout {3} / {4} bytes" -f $id, $native.code, $ours.code, $native.out.Length, $ours.out.Length)
        [IO.File]::WriteAllBytes("$out\$id.native.out", $native.out)
        [IO.File]::WriteAllBytes("$out\$id.tigru.out", $ours.out)
        $ours.err -split "`n" | Where-Object { $_ -like 'tu:*' } | Select-Object -First 5 | ForEach-Object { Write-Host "  $_" }
    }
}
# ------------------------------------------------------------------ file system ---
function Show-Case($id, $ok, $detail) {
    $script:run++
    if ($ok) { Write-Host "PASS $id $detail" } else { $script:failed++; Write-Host "FAIL $id $detail" }
}

# Relative names and content hashes of everything below a directory, in ordinal order.
function Get-Tree($dir) {
    $lines = [string[]]@(Get-ChildItem -Recurse -Force $dir | ForEach-Object {
            $name = $_.FullName.Substring($dir.Length + 1).Replace('\', '/')
            if ($_.PSIsContainer) { "$name/" } else { "$name " + (Get-FileHash -Algorithm MD5 $_.FullName).Hash.ToLower() }
        })
    [Array]::Sort($lines, [StringComparer]::Ordinal)
    $lines -join "`n"
}

# cmd's rmdir removes a junction without following it (Remove-Item -Recurse in 5.1 does not).
function Reset-Directory($dir) {
    if (Test-Path $dir) { cmd /c "rmdir /s /q `"$dir`"" }
    New-Item -ItemType Directory -Force $dir | Out-Null
}

if (-not $Only -or 'vfs' -like $Only) {
    if (-not (Build-Guest 'vfs')) { Show-Case 'vfs' $false '(does not build)' }
    else {
        # The same guest path natively and as the mount point, so that getcwd agrees.
        $guest = '/tmp/tigruniversal_vfs'
        $host_dir = Join-Path $out 'vfs-rw'
        Reset-Directory $host_dir
        $script = "rm -rf $guest && mkdir $guest && cd $guest && umask 022 && '$(ConvertTo-WslPath "$out\vfs.elf")' $guest"
        [IO.File]::WriteAllText("$out\vfs.sh", "$script`n")
        $native = Invoke-Piped 'wsl.exe' @('-d', $Distro, '-e', 'sh', (ConvertTo-WslPath "$out\vfs.sh")) @()
        $ours = Invoke-Piped $Exe @('run', '--engine', $Engine, '--mount-rw', "$guest=$host_dir", "$out\vfs.elf", $guest) @()
        $same = [Convert]::ToBase64String($native.out) -ceq [Convert]::ToBase64String($ours.out)
        Show-Case 'vfs' ($same -and $native.code -eq 0 -and $ours.code -eq 0) "(exit $($native.code) / $($ours.code), $($ours.out.Length) bytes)"
        if (-not $same) {
            [IO.File]::WriteAllBytes("$out\vfs.native.out", $native.out)
            [IO.File]::WriteAllBytes("$out\vfs.tigru.out", $ours.out)
        }
        # What is left on disk must match too.
        $list = "cd $guest && { find . -mindepth 1 -type d -printf '%P/\n'; find . -type f -exec md5sum {} + | sed 's/^\([0-9a-f]*\)  \.\/\(.*\)/\2 \1/'; } | LC_ALL=C sort"
        [IO.File]::WriteAllText("$out\vfs-tree.sh", "$list`n")
        $tree = Invoke-Piped 'wsl.exe' @('-d', $Distro, '-e', 'sh', (ConvertTo-WslPath "$out\vfs-tree.sh")) @()
        $expected = [Text.Encoding]::UTF8.GetString($tree.out).TrimEnd("`n")
        Show-Case 'vfs-tree' ($expected -ne '' -and $expected -ceq (Get-Tree $host_dir)) "($(($expected -split "`n").Count) entries)"
    }
}

if (-not $Only -or 'escape' -like $Only) {
    if (-not (Build-Guest 'escape')) { Show-Case 'escape' $false '(does not build)' }
    else {
        $base = Join-Path $out 'escape-box'
        Reset-Directory $base
        New-Item -ItemType Directory -Force "$base\m\sub", "$base\ro", "$base\outside\subdir" | Out-Null
        Set-Content -Encoding ascii "$base\secret.txt" 'SECRET-parent'
        Set-Content -Encoding ascii "$base\outside\secret.txt" 'SECRET-outside'
        Set-Content -Encoding ascii "$base\ro\keep" 'keep'
        Set-Content -Encoding ascii "$base\m\inside" 'inside'
        Set-Content -Encoding ascii "$base\m\LongFileName.txt" 'long'
        cmd /c "mklink /J `"$base\m\out`" `"$base\outside`"" | Out-Null
        cmd /c "mklink /J `"$base\m\sub\back`" `"$base\outside`"" | Out-Null
        $outside = Get-Tree "$base\outside"
        $readonly = Get-Tree "$base\ro"
        $ours = Invoke-Piped $Exe @('run', '--engine', $Engine, '--mount-rw', "/m=$base\m", '--mount', "/ro=$base\ro", "$out\escape.elf") @()
        $text = [Text.Encoding]::UTF8.GetString($ours.out)
        $intact = $outside -ceq (Get-Tree "$base\outside") -and $readonly -ceq (Get-Tree "$base\ro") -and
            (Get-Content "$base\secret.txt") -ceq 'SECRET-parent' -and (Get-Content "$base\m\inside") -ceq 'inside'
        $streams = @(Get-Item "$base\m\inside" -Stream *).Count
        $ok = $ours.code -eq 0 -and $text -match 'breaches 0' -and $text -notmatch 'BREACH ' -and $intact -and $streams -eq 1 -and
            $text -match 'open link -1 13' -and $text -match 'ro write -1 30' -and $text -match 'root entries 4'
        Show-Case 'escape' $ok "(exit $($ours.code), host files intact: $intact)"
        if (-not $ok) { Write-Host $text }

        # With nothing mounted the guest sees an empty read-only root.
        $ours = Invoke-Piped $Exe @('run', '--engine', $Engine, "$out\escape.elf") @()
        $text = [Text.Encoding]::UTF8.GetString($ours.out)
        Show-Case 'no-mounts' ($ours.code -eq 0 -and $text -match 'root entries 2' -and $text -match 'root write -1 30' -and $text -match 'ro read -1 9') "(exit $($ours.code))"
        Reset-Directory $base
    }
}

# ------------------------------------------------- dynamic linking, glibc, BusyBox ---
# Needs tests/guest/setup_rootfs.sh. Each libc's rootfs is the guest "/", and the oracle runs with
# the same loader and libraries.
$rootfs = Join-Path $root 'work\rootfs'
if (-not (Test-Path "$rootfs\busybox-static")) {
    Write-Host 'SKIP: dynamic, glibc and BusyBox cases (run tests/guest/setup_rootfs.sh in WSL)'
} else {
    $w = ConvertTo-WslPath $rootfs
    $muslDir = '/tmp/tigruniversal_ld'
    $muslLd = "-Wl,--dynamic-linker=$muslDir/ld-musl-x86_64.so.1"
    $shell = @('-d', $Distro, '-e', 'sh')

    function Invoke-Script($id, $text, [byte[]]$stdin) {
        [IO.File]::WriteAllText("$out\$id.sh", "$text`n")
        Invoke-Piped 'wsl.exe' ($shell + (ConvertTo-WslPath "$out\$id.sh")) $stdin
    }
    function Compare-Run($id, $native, $guestArguments) {
        if ($Only -and $id -notlike $Only) { return }
        $watch = [Diagnostics.Stopwatch]::StartNew()
        $ours = Invoke-Piped $Exe (@('run', '--engine', $Engine) + $guestArguments) @()
        $watch.Stop()
        $same = [Convert]::ToBase64String($native.out) -ceq [Convert]::ToBase64String($ours.out)
        Show-Case $id ($same -and $native.code -eq $ours.code) ("(exit {0} / {1}, {2} / {3} bytes, {4:n1} s)" -f $native.code, $ours.code, $native.out.Length, $ours.out.Length, $watch.Elapsed.TotalSeconds)
        if (-not ($same -and $native.code -eq $ours.code)) {
            [IO.File]::WriteAllBytes("$out\$id.native.out", $native.out)
            [IO.File]::WriteAllBytes("$out\$id.tigru.out", $ours.out)
            $ours.err -split "`n" | Where-Object { $_ -like 'tu:*' } | Select-Object -First 5 | ForEach-Object { Write-Host "  $_" }
        }
    }

    $compilers = @{
        'musl-dyn'     = @('sh', "$w/musl-gcc-dyn")
        'glibc'        = @('gcc')
        'glibc-static' = @('gcc', '-static')
    }
    function Build-Variant($libc, $name, [string[]]$more, $output) {
        $build = Invoke-Piped 'wsl.exe' (@('-d', $Distro, '--') + $compilers[$libc] + @('-O2', (ConvertTo-WslPath "$root\tests\guest\$name.c"), '-o', (ConvertTo-WslPath $output)) + $more) @()
        if ($build.code -ne 0) { Write-Host $build.err }
        $build.code -eq 0
    }

    $libraries = (Build-Variant 'musl-dyn' 'libdyn' @('-fPIC', '-shared') "$rootfs\musl\usr\lib\libdyn.so") -and
        (Build-Variant 'glibc' 'libdyn' @('-fPIC', '-shared') "$rootfs\glibc\usr\lib\libdyn.so")
    if (-not $libraries) { Show-Case 'libdyn' $false '(does not build)' }
    Invoke-Script 'ld' "mkdir -p $muslDir && cp '$w/musl/lib/ld-musl-x86_64.so.1' $muslDir/" @() | Out-Null

    foreach ($libc in 'musl-dyn', 'glibc', 'glibc-static') {
        $guest = if ($libc -eq 'musl-dyn') {
            @('--mount', "/=$rootfs\musl", '--mount', "$muslDir=$rootfs\musl\lib")
        } else { @('--mount', "/=$rootfs\glibc") }
        foreach ($name in 'dyn', 'fmt', 'sort', 'alloc', 'strings', 'jump', 'signals', 'system', 'pipes', 'proc') {
            if ($name -eq 'dyn' -and $libc -eq 'glibc-static') { continue }
            $id = "$libc-$name"
            if ($Only -and $id -notlike $Only) { continue }
            $elf = "$out\$id.elf"
            $more = @()
            $libdir = ''
            if ($libc -eq 'musl-dyn') { $more += $muslLd }
            if ($name -eq 'dyn') {
                $dir = if ($libc -eq 'glibc') { 'glibc' } else { 'musl' }
                $more += @("-L$w/$dir/usr/lib", '-ldyn', '-lm')
                $libdir = "LD_LIBRARY_PATH='$w/$dir/usr/lib' "
            }
            if (-not (Build-Variant $libc $name $more $elf)) { Show-Case $id $false '(does not build)'; continue }
            $native = Invoke-Script $id "ulimit -c 0`nenv -i $libdir'$(ConvertTo-WslPath $elf)'`nexit `$?" @()
            Compare-Run $id $native ($guest + $elf)
        }
    }

    # BusyBox, static and dynamic: single applets, then scripts using files and processes.
    $bbGuest = '/tmp/tigruniversal_bb'
    foreach ($kind in 'static', 'dynamic') {
        $box = if ($kind -eq 'static') { "$rootfs\busybox-static" } else { "$rootfs\busybox" }
        $mounts = @('--mount', "/=$rootfs\glibc")
        $direct = @(
            @('echo', 'a', 'b c'), @('uname', '-s', '-m'), @('seq', '3'), @('expr', '2', '+', '2'),
            @('sha256sum', '/lib64/ld-linux-x86-64.so.2'), @('ls', '/lib/x86_64-linux-gnu'), @('false'))
        foreach ($command in $direct) {
            $id = "bb-$kind-$($command[0])"
            $where = if ($command[0] -eq 'sha256sum') { "cd '$w/glibc' && " } elseif ($command[0] -eq 'ls') { "cd '$w/glibc' && " } else { '' }
            $words = ($command | ForEach-Object { "'$_'" }) -join ' '
            if ($command[0] -eq 'sha256sum' -or $command[0] -eq 'ls') {
                # The host copy, named as the guest names it.
                $words = ($command | ForEach-Object { "'$($_ -replace '^/', "$w/glibc/")'" }) -join ' '
            }
            $native = Invoke-Script $id "$where'$(ConvertTo-WslPath $box)' $words | sed 's|$w/glibc||'" @()
            if ($command[0] -eq 'false') { $native = Invoke-Script $id "'$(ConvertTo-WslPath $box)' false" @() }
            Compare-Run $id $native ($mounts + $box + $command)
        }
        foreach ($script in 'applets', 'shell') {
            # The dynamic build does not run its own applets by name, so it has no script cases.
            if ($kind -eq 'dynamic') { continue }
            $id = "bb-$kind-$script"
            if ($Only -and $id -notlike $Only) { continue }
            $host_dir = Join-Path $out $id
            Reset-Directory $host_dir
            Reset-Directory "$out\$id-script"
            Copy-Item "$root\tests\guest\$script.sh" "$out\$id-script\$script.sh"
            $native = Invoke-Script $id "rm -rf $bbGuest && mkdir -p $bbGuest && cd $bbGuest && env -i '$(ConvertTo-WslPath $box)' sh '$(ConvertTo-WslPath "$root\tests\guest\$script.sh")' $bbGuest" @()
            Compare-Run $id $native ($mounts + @('--mount', "/s=$out\$id-script", '--mount-rw', "$bbGuest=$host_dir", $box, 'sh', "/s/$script.sh", $bbGuest))
        }
    }
}

Write-Host "guests: $($run - $failed) of $run passed"
if ($failed) { exit 1 }
exit 0
