# Build the benchmark guests (musl static, in WSL) and time them under one or more runtimes.
#   tests\bench\bench.ps1 -Out work\bench -Run 'work\bin\tigruniversal.exe','x.exe --engine dbt'
# Each -Run entry is an executable, optionally followed by options of the `run` command.
param([string[]]$Run = @('work\bin\tigruniversal.exe'), [string]$Out = 'work\agents\speed\bench',
      [string]$Distro = 'Debian', [int]$Repeat = 1, [string]$Only, [switch]$Build)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Set-Location $root
New-Item -ItemType Directory -Force $Out | Out-Null
function ConvertTo-WslPath($p) {
    $f = [IO.Path]::GetFullPath((Join-Path $root $p))
    '/mnt/' + $f.Substring(0, 1).ToLower() + $f.Substring(2).Replace('\', '/')
}
foreach ($name in 'alu', 'memory', 'calls', 'libc') {
    if ($Only -and $name -notlike $Only) { continue }
    $elf = "$Out\$name.elf"
    if ($Build -or -not (Test-Path $elf)) {
        wsl.exe -d $Distro -- sh (ConvertTo-WslPath 'work\musl\musl-gcc') -O2 -Wall (ConvertTo-WslPath "tests\bench\$name.c") -o (ConvertTo-WslPath $elf)
        if ($LASTEXITCODE) { throw "build of $name failed" }
    }
    # The native output is kept, so that later runs do not need WSL.
    $ref = "$Out\$name.native"
    if (-not (Test-Path $ref)) {
        $text = (wsl.exe -d $Distro -e (ConvertTo-WslPath $elf)) -join "`n"
        if ($LASTEXITCODE) { throw "native run of $name failed" }
        [IO.File]::WriteAllText((Join-Path $root $ref), $text)
    }
    $native = [IO.File]::ReadAllText((Join-Path $root $ref))
    foreach ($entry in $Run) {
        $parts = $entry -split ' '
        $options = @(); if ($parts.Count -gt 1) { $options = $parts[1..($parts.Count - 1)] }
        $best = [double]::MaxValue
        for ($i = 0; $i -lt $Repeat; $i++) {
            $watch = [Diagnostics.Stopwatch]::StartNew()
            $got = (& $parts[0] run @options $elf) -join "`n"
            $code = $LASTEXITCODE
            $best = [Math]::Min($best, $watch.Elapsed.TotalSeconds)
        }
        $ok = if ($got -ceq $native -and $code -eq 0) { 'ok' } else { "WRONG (exit $code)" }
        '{0,-7} {1,8:n2} s  {2}  {3}' -f $name, $best, $ok, $entry
    }
}
