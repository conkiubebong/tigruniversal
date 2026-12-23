# Run the fixtures of tests\fixtures\manifest.json through tigruniversal.exe and
# write results.json and junit.xml. A missing host or tool is SKIP, never PASS.
# Exit: 0 all executed cases passed and none skipped, 1 any FAIL, 3 SKIP.
param(
    [string]$Exe,
    [ValidateSet('smoke', 'malformed', 'full')][string]$Suite = 'full',
    [string]$OutDir,
    [string]$FixtureRoot,
    [int]$TimeoutSec = 20
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'work\bin\tigruniversal.exe' }
if (-not $OutDir) { $OutDir = Join-Path $root 'work\test-results' }
if (-not $FixtureRoot) { $FixtureRoot = Join-Path $PSScriptRoot 'fixtures' }
# A clean checkout (the release workflow) has no binaries: build the runtime, and under CI run the
# unit tests too. Only Windows hosts are verified.
$onWindows = $env:OS -eq 'Windows_NT'
if (-not $PSBoundParameters.ContainsKey('Exe') -and ($env:CI -or -not (Test-Path -LiteralPath $Exe))) {
    if (-not $onWindows) { 'SKIP: only the Windows host is verified'; exit 0 }
    $daomai = $env:DAOMAI
    if (-not $daomai) {
        $found = Get-Command daomai -ErrorAction SilentlyContinue
        $daomai = if ($found) { $found.Source } else { "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe" }
    }
    Push-Location $root
    New-Item -ItemType Directory -Force work\bin | Out-Null
    $sources = @(@{ src = 'cli\main.tg'; name = 'tigruniversal' })
    if ($env:CI) {
        $sources += @(Get-ChildItem tests\unit\test_*.tg |
            Where-Object { $_.BaseName -notlike 'test_mcp*' -and $_.BaseName -ne 'test_linux_io' } |
            ForEach-Object { @{ src = $_.FullName; name = $_.BaseName } })
    }
    $failed = 0
    # Guest and host diagnostics on stderr are expected output, not script errors.
    $ErrorActionPreference = 'Continue'
    foreach ($s in $sources) {
        $log = & $daomai build $s.src -o "work\bin\$($s.name).exe" --path . --release
        if ($LASTEXITCODE -ne 0) { "FAIL build $($s.name)"; $log; $failed++; continue }
        if ($s.name -eq 'tigruniversal') { continue }
        $out = & ".\work\bin\$($s.name).exe" 2>$null
        $code = $LASTEXITCODE
        $last = "$($out | Select-Object -Last 1)"
        if ($code -ne 0 -or $last -match 'failures [1-9]') {
            # tu_soft_x87 follows Intel, and x87 results differ between vendors (as in matrix.yml).
            if ($s.name -eq 'test_soft_x87' -and "$env:PROCESSOR_IDENTIFIER" -notmatch 'GenuineIntel') {
                "SKIP $($s.name): the CPU is not Intel, so it is no reference for the software x87"
            } else { "FAIL $($s.name) (exit $code) $last"; $failed++ }
            $out | Where-Object { $_ -match 'FAIL' } | Select-Object -First 10
        }
        else { "ok   $($s.name) $last" }
    }
    Pop-Location
    $ErrorActionPreference = 'Stop'
    if ($failed) { exit 1 }
}
$Exe = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Exe)
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
New-Item -ItemType Directory -Force $OutDir | Out-Null

function Get-Sha256Hex([byte[]]$bytes) {
    $sha = [Security.Cryptography.SHA256]::Create()
    -join ($sha.ComputeHash($bytes) | ForEach-Object { $_.ToString('x2') })
}

function Format-Argument([string]$a) {
    if ($a -ne '' -and $a -notmatch '[\s"]') { return $a }
    '"' + (($a -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
}

function Invoke-Runtime([string[]]$arguments) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe
    $psi.Arguments = ($arguments | ForEach-Object { Format-Argument $_ }) -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $sw = [Diagnostics.Stopwatch]::StartNew()
    $p = [Diagnostics.Process]::Start($psi)
    $out = New-Object IO.MemoryStream
    $err = New-Object IO.MemoryStream
    $t1 = $p.StandardOutput.BaseStream.CopyToAsync($out)
    $t2 = $p.StandardError.BaseStream.CopyToAsync($err)
    $timedOut = -not $p.WaitForExit($TimeoutSec * 1000)
    if ($timedOut) { $p.Kill(); $p.WaitForExit() }
    $t1.Wait(); $t2.Wait()
    $sw.Stop()
    @{ exit = $p.ExitCode; stdout = $out.ToArray(); stderr = [Text.Encoding]::UTF8.GetString($err.ToArray()); timedOut = $timedOut; ms = [int]$sw.ElapsedMilliseconds }
}

$manifest = Get-Content (Join-Path $FixtureRoot 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$cases = @($manifest.fixtures | Where-Object {
    $Suite -eq 'full' -or ($Suite -eq 'malformed' -and $_.category -eq 'malformed') -or
    ($Suite -eq 'smoke' -and ($_.category -eq 'valid' -or $_.category -eq 'fault'))
})
$haveExe = Test-Path -LiteralPath $Exe -PathType Leaf

$results = foreach ($c in $cases) {
    $r = [ordered]@{ id = $c.id; category = $c.category; status = 'SKIP'; reason = ''; exit = $null; expected_exit = $c.expected_exit; stdout_len = $null; ms = 0; stderr = ''; fixture_sha256 = $c.sha256 }
    $file = Join-Path $FixtureRoot $c.file
    if (-not $haveExe) {
        $r.reason = "runtime not built: $Exe"
    } elseif (-not (Test-Path -LiteralPath $file)) {
        $r.status = 'FAIL'; $r.reason = 'fixture file missing'
    } elseif ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLower() -ne $c.sha256) {
        $r.status = 'FAIL'; $r.reason = 'fixture SHA-256 mismatch'
    } else {
        $argv = @('run', '--engine', 'interp') + @($c.runtime_args | Where-Object { $_ }) + @($file) + @($c.args | Where-Object { $_ })
        $p = Invoke-Runtime $argv
        $r.exit = $p.exit; $r.stdout_len = $p.stdout.Length; $r.ms = $p.ms
        $r.stderr = $p.stderr.Substring(0, [Math]::Min(1000, $p.stderr.Length))
        $problems = @()
        if ($p.timedOut) { $problems += "timeout after ${TimeoutSec}s" }
        elseif ($p.exit -ne $c.expected_exit) { $problems += "exit $($p.exit), expected $($c.expected_exit)" }
        if ((Get-Sha256Hex $p.stdout) -ne $c.expected_stdout_sha256) { $problems += "stdout differs (len $($p.stdout.Length), expected $($c.expected_stdout_len))" }
        if ($problems.Count) { $r.status = 'FAIL'; $r.reason = $problems -join '; ' } else { $r.status = 'PASS' }
    }
    $r
}
$results = @($results)

$pass = @($results | Where-Object { $_.status -eq 'PASS' }).Count
$fail = @($results | Where-Object { $_.status -eq 'FAIL' }).Count
$skip = @($results | Where-Object { $_.status -eq 'SKIP' }).Count
$status = if ($fail) { 'FAIL' } elseif ($skip -or -not $pass) { 'SKIP' } else { 'PASS' }
$report = [ordered]@{
    suite = $Suite
    status = $status
    pass = $pass; fail = $fail; skip = $skip
    host = [ordered]@{ os = [Environment]::OSVersion.VersionString; arch = $env:PROCESSOR_ARCHITECTURE; cpu = $env:PROCESSOR_IDENTIFIER }
    runtime = $Exe
    runtime_sha256 = if ($haveExe) { (Get-FileHash -LiteralPath $Exe -Algorithm SHA256).Hash.ToLower() } else { $null }
    oracle = $manifest.oracle
    cases = $results
}
$utf8 = New-Object Text.UTF8Encoding $false
[IO.File]::WriteAllText((Join-Path $OutDir 'results.json'), ($report | ConvertTo-Json -Depth 6) + "`n", $utf8)

# XML 1.0 forbids most control characters.
function ConvertTo-XmlText([string]$s) { [Security.SecurityElement]::Escape(($s -replace '[^\x09\x0A\x0D\x20-\uD7FF\uE000-\uFFFD]', '?')) }
$xml = New-Object Text.StringBuilder
[void]$xml.AppendLine('<?xml version="1.0" encoding="UTF-8"?>')
[void]$xml.AppendLine("<testsuite name=`"tigruniversal-$Suite`" tests=`"$($results.Count)`" failures=`"$fail`" skipped=`"$skip`">")
foreach ($r in $results) {
    [void]$xml.Append("  <testcase classname=`"fixtures.$($r.category)`" name=`"$($r.id)`" time=`"$(($r.ms / 1000).ToString([Globalization.CultureInfo]::InvariantCulture))`">")
    if ($r.status -eq 'FAIL') { [void]$xml.Append("<failure message=`"$(ConvertTo-XmlText $r.reason)`">$(ConvertTo-XmlText $r.stderr)</failure>") }
    if ($r.status -eq 'SKIP') { [void]$xml.Append("<skipped message=`"$(ConvertTo-XmlText $r.reason)`"/>") }
    [void]$xml.AppendLine('</testcase>')
}
[void]$xml.AppendLine('</testsuite>')
[IO.File]::WriteAllText((Join-Path $OutDir 'junit.xml'), $xml.ToString(), $utf8)

$results | Where-Object { $_.status -ne 'PASS' } | ForEach-Object { Write-Host "$($_.status) $($_.id): $($_.reason)" }
Write-Host "$status suite=$Suite pass=$pass fail=$fail skip=$skip -> $OutDir"
if ($fail) { exit 1 } elseif ($status -eq 'SKIP') { exit 3 } else { exit 0 }
