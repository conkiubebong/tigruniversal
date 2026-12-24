# End-to-end macOS guest tests: build tests\macho\*.tg for macos-x64 and run them in the runtime.
# Where the program also runs on Windows, stdout and the exit status of a native build are the
# expectation. -Linux also runs every case with a linux-x64 build of the runtime in WSL.
# Exit 0 = everything passed.
param(
    [string]$Exe,
    [string]$Daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe",
    [switch]$Linux,
    [string]$Distro = 'Debian'
)
$ErrorActionPreference = 'Continue'
# A redirected stdin writer would otherwise start with a byte order mark under code page 65001.
try { [Console]::InputEncoding = New-Object Text.UTF8Encoding $false } catch {}
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
if (-not (Test-Path $Daomai)) { $Daomai = 'daomai' }
if (-not $Exe) { $Exe = "$root\work\bin\tigruniversal.exe" }
$dir = "$root\work\macho"
if (Test-Path $dir) { Remove-Item -Recurse -Force $dir -Confirm:$false }
New-Item -ItemType Directory -Force $dir, "$dir\native", "$dir\guest" | Out-Null
$script:passed = 0
$script:failed = 0

function Test-Case($name, $ok, $detail) {
    if ($ok) { $script:passed++; "ok   $name" } else { $script:failed++; "FAIL $name $detail" }
}

function Format-Argument([string]$a) {
    if ($a -ne '' -and $a -notmatch '[\s"]') { return $a }
    '"' + (($a -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"'
}

function Invoke-Program([string]$program, [string[]]$arguments, [string]$stdin, [string]$cwd) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $program
    $psi.Arguments = ($arguments | ForEach-Object { Format-Argument $_ }) -join ' '
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.WorkingDirectory = $cwd
    $p = [Diagnostics.Process]::Start($psi)
    $out = New-Object IO.MemoryStream
    $t1 = $p.StandardOutput.BaseStream.CopyToAsync($out)
    $t2 = $p.StandardError.ReadToEndAsync()
    $bytes = [Text.Encoding]::ASCII.GetBytes($stdin)
    $p.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    $p.StandardInput.Close()
    if (-not $p.WaitForExit(120000)) { $p.Kill(); $p.WaitForExit() }
    $t1.Wait(); $t2.Wait()
    @{ exit = $p.ExitCode; stdout = [Text.Encoding]::UTF8.GetString($out.ToArray()); stderr = $t2.Result }
}

foreach ($source in Get-ChildItem tests\macho\*.tg) {
    $n = $source.BaseName
    $log = & $Daomai build $source.FullName -o "$dir\$n" --release --target macos-x64
    if ($LASTEXITCODE -ne 0) { Test-Case "build $n (macos-x64)" $false ($log -join "`n") }
    if ($n -ne 'libc' -and $n -ne 'refused') {
        $log = & $Daomai build $source.FullName -o "$dir\$n.exe" --release
        if ($LASTEXITCODE -ne 0) { Test-Case "build $n (native)" $false ($log -join "`n") }
    }
}

$stdin = "line one`nline two`n" + ('x' * 10000) + "`n"
$cases = @(
    @{ name = 'basic'; args = @('one', 'two words', '') }
    @{ name = 'basic'; id = 'basic-noargs'; args = @() }
    @{ name = 'heap'; args = @() }
    @{ name = 'files'; args = @(); files = $true }
    @{ name = 'trap'; args = @() }
    @{ name = 'libc'; args = @(); stdin = $stdin; expected = "${stdin}copied $($stdin.Length)`nTrue 0`n0`nTrue`n-1 9`n"; exit = 0 }
    @{ name = 'refused'; args = @(); expected = ''; exit = 125; stderr = 'does not provide \(2\): _usleep, _socket|does not provide \(2\): _socket, _usleep' }
)

foreach ($c in $cases) {
    $id = if ($c.id) { $c.id } else { $c.name }
    $box = "$dir\guest\$id"
    $own = "$dir\native\$id"
    New-Item -ItemType Directory -Force $box, $own | Out-Null
    if ($c.files) {
        [IO.File]::WriteAllText("$box\input.txt", $stdin)
        [IO.File]::WriteAllText("$own\input.txt", $stdin)
    }
    if ($c.ContainsKey('expected')) {
        $c.native = @{ exit = $c.exit; stdout = $c.expected }
    } else {
        $c.native = Invoke-Program "$dir\$($c.name).exe" $c.args "$($c.stdin)" $own
    }
    foreach ($engine in 'interp', 'dbt') {
        Remove-Item "$box\out.bin" -ErrorAction SilentlyContinue
        $words = @('run', '--engine', $engine)
        if ($c.files) { $words += @('--mount-rw', "/=$box") }
        $words += @("$dir\$($c.name)") + $c.args
        $r = Invoke-Program $Exe $words "$($c.stdin)" $box
        $ok = $r.exit -eq $c.native.exit -and $r.stdout -ceq $c.native.stdout -and (-not $c.stderr -or $r.stderr -match $c.stderr)
        Test-Case "$id $engine (exit $($r.exit))" $ok "expected exit $($c.native.exit), stdout $($r.stdout.Length) / $($c.native.stdout.Length) chars; $($r.stderr)"
    }
    if ($c.files) {
        $same = (Get-FileHash "$box\out.bin").Hash -eq (Get-FileHash "$own\out.bin").Hash
        Test-Case "$id written file" $same ''
    }
}

$r = Invoke-Program $Exe @('check', "$dir\basic") '' $dir
Test-Case 'check' ($r.exit -eq 0 -and $r.stdout -eq '') $r.stderr
$r = Invoke-Program $Exe @('run', '--max-insns', '1000', "$dir\heap") '' $dir
Test-Case 'instruction limit' ($r.exit -eq 124) "exit $($r.exit)"
$r = Invoke-Program $Exe @('run', "$dir\files") '' $dir
Test-Case 'no mount, no file' ($r.exit -eq 70 -and -not (Test-Path "$dir\out.bin")) "exit $($r.exit)"

if ($Linux) {
    $rel = 'work/macho'
    $log = & $Daomai build cli\main.tg -o "$rel/tigruniversal.linux" --path . --debug --target linux-x64 --features linux-host
    if ($LASTEXITCODE -ne 0) { Test-Case 'build runtime (linux-x64)' $false ($log -join "`n") }
    else {
        foreach ($c in $cases) {
            $id = if ($c.id) { $c.id } else { $c.name }
            $lbox = "$dir\linux\$id"
            New-Item -ItemType Directory -Force $lbox | Out-Null
            if ($c.files) { [IO.File]::WriteAllText("$lbox\input.txt", $stdin) }
            [IO.File]::WriteAllText("$lbox\stdin", "$($c.stdin)")
            $mount = if ($c.files) { '--mount-rw /=.' } else { '' }
            $words = ($c.args | ForEach-Object { "'$_'" }) -join ' '
            [IO.File]::WriteAllText("$lbox\run.sh", "chmod +x ../../tigruniversal.linux`n../../tigruniversal.linux run $mount ../../$($c.name) $words <stdin >stdout 2>stderr`necho `$? >status`n")
            wsl.exe -d $Distro --cd $lbox -e sh run.sh
            $code = [int](Get-Content "$lbox\status")
            $out = [IO.File]::ReadAllText("$lbox\stdout")
            Test-Case "$id linux host (exit $code)" ($code -eq $c.native.exit -and $out -ceq $c.native.stdout) "expected exit $($c.native.exit); $(Get-Content "$lbox\stderr" -Raw)"
        }
    }
}

"macho: $script:passed passed, $script:failed failed"
exit $(if ($script:failed) { 1 } else { 0 })
