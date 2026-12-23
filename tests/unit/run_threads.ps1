# Build guest_threads.c for musl and glibc (static and dynamic), run each mode natively in WSL and
# under tu with both engines, and compare stdout and exit code. Needs work\musl and, for the
# dynamic and glibc builds, work\rootfs (tests\guest\setup_rootfs.sh).
#   -Exe <tu.exe> -Repo <directory holding work\musl and work\rootfs>
param(
    [string]$Exe,
    [string]$Repo,
    [string]$Distro = 'Debian',
    [string[]]$Libcs = @('musl', 'musl-dyn', 'glibc', 'glibc-static'),
    [string[]]$Engines = @('interp', 'dbt'),
    [string[]]$Modes = @('all', 'exit', 'exec', 'mainexit', 'segv', 'deadlock'),
    [int]$TimeoutSec = 600
)
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = "$root\work\bin\tigruniversal.exe" }
if (-not $Repo) { $Repo = $root }
$out = "$root\work\threads"
New-Item -ItemType Directory -Force $out | Out-Null

function ConvertTo-WslPath($path) {
    $full = [IO.Path]::GetFullPath($path)
    '/mnt/' + $full.Substring(0, 1).ToLower() + $full.Substring(2).Replace('\', '/')
}

$src = ConvertTo-WslPath "$PSScriptRoot\guest_threads.c"
$musl = ConvertTo-WslPath "$Repo\work\musl"
$rootfs = "$Repo\work\rootfs"
$bad = 0
# glibc loads libgcc_s for pthread_exit and pthread_cancel: a copy of the glibc root that has it.
$groot = "$out\glibcroot"
if ($Libcs -contains 'glibc') {
    if (-not (Test-Path $groot)) { Copy-Item -Recurse "$rootfs\glibc" $groot }
    wsl.exe -d $Distro -- cp -L /lib/x86_64-linux-gnu/libgcc_s.so.1 (ConvertTo-WslPath "$groot\lib\x86_64-linux-gnu\libgcc_s.so.1")
}
foreach ($libc in $Libcs) {
    $elf = "$out\threads-$libc"
    $w = ConvertTo-WslPath $elf
    switch ($libc) {
        'musl' { wsl.exe -d $Distro -- sh "$musl/musl-gcc" -O2 -pthread $src -o $w }
        'musl-dyn' { wsl.exe -d $Distro -- sh "$(ConvertTo-WslPath $rootfs)/musl-gcc-dyn" -O2 -pthread $src -o $w }
        'glibc' { wsl.exe -d $Distro -- gcc -O2 -pthread $src -o $w }
        'glibc-static' { wsl.exe -d $Distro -- gcc -O2 -static -pthread $src -o $w }
    }
    if ($LASTEXITCODE -ne 0) { "FAIL build $libc"; $bad++; continue }
    $mounts = @()
    if ($libc -eq 'glibc') { $mounts = @('--mount', "/=$groot") }
    if ($libc -eq 'musl-dyn') {
        $mounts = @('--mount', "/=$rootfs\musl", '--mount', "$musl/root/usr/lib/x86_64-linux-musl=$rootfs\musl\lib")
    }
    foreach ($mode in $Modes) {
        # The musl-dyn interpreter path only exists inside the mounts; natively run the static build.
        $nativeElf = if ($libc -eq 'musl-dyn') { ConvertTo-WslPath "$out\threads-musl" } else { $w }
        if ($mode -eq 'deadlock') { $native = @(); $code = 124 }
        else {
            $native = @(wsl.exe -d $Distro -e sh -c "ulimit -c 0; '$nativeElf' $mode; exit `$?" 2>$null)
            $code = $LASTEXITCODE
        }
        foreach ($engine in $Engines) {
            $log = "$out\$libc-$mode-$engine"
            $arguments = @('run', '--engine', $engine) + $mounts + @("`"$elf`"", $mode)
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $p = Start-Process $Exe -ArgumentList $arguments -NoNewWindow -PassThru -RedirectStandardOutput "$log.out" -RedirectStandardError "$log.err"
            $null = $p.Handle
            if (-not $p.WaitForExit($TimeoutSec * 1000)) { $p.Kill(); $p.WaitForExit() }
            $got = @(Get-Content "$log.out")
            $ok = $p.ExitCode -eq $code -and ($got -join "`n") -eq ($native -join "`n")
            if ($ok) { "ok   $libc $mode $engine $([int]$watch.Elapsed.TotalSeconds)s" }
            else {
                $bad++
                "FAIL $libc $mode $engine exit $($p.ExitCode) want $code $([int]$watch.Elapsed.TotalSeconds)s"
                "--- native"; $native; "--- tu"; $got; "--- stderr"; Get-Content "$log.err" | Select-Object -First 8
            }
        }
    }
}
"threads failures $bad"
exit $(if ($bad) { 1 } else { 0 })
