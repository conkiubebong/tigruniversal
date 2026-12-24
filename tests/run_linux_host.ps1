# Cross-build the runtime and its unit tests for linux-x64 and run them natively in WSL2:
# unit tests, fixtures (tests\fixtures\manifest.json), the guest programs and the FP/SIMD programs
# (each compared with a native run). Everything is written under work\agents\linux.
# Exit 0 = everything passed, 1 = a failure, 3 = SKIP (no WSL or no work\musl).
param(
    [string]$Distro = 'Debian',
    [ValidateSet('unit', 'fixtures', 'guests', 'fp')][string[]]$Suites = @('unit', 'fixtures', 'guests', 'fp'),
    # Every run of the runtime gets --sandbox. It then works from a copy under /tmp: Landlock
    # cannot allow files of the 9p /mnt drives.
    [switch]$Sandbox
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Set-Location $root
$daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe"
$dir = 'work/agents/linux'

function Skip-Run($why) { Write-Host "SKIP: $why"; exit 3 }
if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) { Skip-Run 'WSL is not installed' }
if (($Suites -contains 'guests' -or $Suites -contains 'fp') -and -not (Test-Path work\musl\musl-gcc)) {
    Skip-Run 'work\musl\musl-gcc is missing (run tests/guest/setup_musl.sh in WSL)'
}
New-Item -ItemType Directory -Force "$dir\unit", "$dir\guest", "$dir\fp" | Out-Null

function Build-Linux($source, $output) {
    $log = & $daomai build $source -o $output --path . --debug --target linux-x64 --features linux-host
    if ($LASTEXITCODE -ne 0) { Write-Host ($log -join "`n"); Write-Host "FAIL build $source"; exit 1 }
}

function ConvertTo-ShWord([string]$s) { "'" + $s.Replace("'", "'\''") + "'" }

$sh = New-Object Collections.Generic.List[string]
$sh.Add(@'
ulimit -c 0
pass=0; fail=0
ok() { pass=$((pass+1)); echo "PASS $1"; }
bad() { fail=$((fail+1)); echo "FAIL $1"; }
# same <name> <exit-expected> <exit> <file-expected> <file>
same() {
  if [ "$2" = "$3" ] && cmp -s "$4" "$5"; then ok "$1 (exit $3)"; else bad "$1: exit $3, expected $2; stdout $(wc -c <"$5") / $(wc -c <"$4") bytes"; fi
}
'@)
$sh.Add("d=$dir")
if ($Sandbox) {
    $sh.Add('src=$PWD; box=$(mktemp -d); trap "rm -rf $box" EXIT; mkdir -p $box/work/agents; cp -r tests $box/; cp -r $d $box/work/agents/; ln -s $src/work/musl $box/work/musl; cd $box')
}

Build-Linux cli\main.tg "$dir/tigruniversal"
$sh.Add('rt=$d/tigruniversal; chmod +x $rt')

if ($Suites -contains 'unit') {
    # test_linux_io needs piped binary stdin and is covered by the guests; test_mcp* is Windows only.
    foreach ($t in Get-ChildItem tests\unit\test_*.tg | Where-Object { $_.BaseName -notlike 'test_mcp*' -and $_.BaseName -ne 'test_linux_io' -and $_.BaseName -ne 'test_ffi' -and $_.BaseName -ne 'test_sock_win' }) {
        $n = $t.BaseName
        # The JIT calls its code through an indirect extern (tigruniversal/docs/PORTING.md, defect 2).
        if ($n -like 'test_jit*') { $sh.Add("echo 'SKIP ${n}: the JIT needs indirect calls, not available on Linux'"); continue }
        Build-Linux "tests\unit\$n.tg" "$dir/unit/$n"
        $sh.Add("chmod +x `$d/unit/$n; timeout 600 `$d/unit/$n >`$d/unit/$n.out 2>`$d/unit/$n.err; code=`$?; last=`$(tail -n 1 `$d/unit/$n.out)")
        $sh.Add("if [ `$code = 0 ] && ! echo `"`$last`" | grep -Eq 'failures [1-9]'; then ok `"$n`: `$last`"; else bad `"$n (exit `$code): `$last `$(head -n 3 `$d/unit/$n.err)`"; fi")
    }
}

if ($Suites -contains 'fixtures') {
    $manifest = Get-Content tests\fixtures\manifest.json -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($c in $manifest.fixtures) {
        $words = @('run', '--engine', 'interp') + @($c.runtime_args | Where-Object { $_ }) + @("tests/fixtures/$($c.file)") + @($c.args | Where-Object { $_ })
        $line = ($words | ForEach-Object { ConvertTo-ShWord $_ }) -join ' '
        $sh.Add("out=`$(mktemp); timeout 60 `$rt $line >`$out 2>/dev/null; code=`$?; sum=`$(sha256sum <`$out | cut -c1-64); rm `$out")
        $sh.Add("if [ `$code = $($c.expected_exit) ] && [ `$sum = $($c.expected_stdout_sha256) ]; then ok 'fixture $($c.id)'; else bad `"fixture $($c.id): exit `$code, expected $($c.expected_exit)`"; fi")
    }
    # The host must report a closed pipe (guest SIGPIPE), not die of it: same status as natively.
    $sh.Add('chmod +x tests/fixtures/spam.elf; tests/fixtures/spam.elf 2>/dev/null | head -c 1 >/dev/null; want=${PIPESTATUS[0]}')
    $sh.Add('$rt run tests/fixtures/spam.elf 2>/dev/null | head -c 1 >/dev/null; got=${PIPESTATUS[0]}')
    $sh.Add('if [ $want = $got ]; then ok "closed pipe (exit $got)"; else bad "closed pipe: exit $got, native $want"; fi')
}

if ($Suites -contains 'guests') {
    # The cases of tests\run_guests.ps1.
    $cases = @(
        @{ name = 'fmt' }, @{ name = 'sort' }, @{ name = 'alloc' }, @{ name = 'strings' }
        @{ name = 'args'; args = @('a', 'b c', '', '--env', 'x=y'); env = @('FOO=bar baz', 'EMPTY=') }
        @{ name = 'args'; id = 'args-noenv'; args = @('only') }
        @{ name = 'filter'; stdin = 'filter.in' }, @{ name = 'filter'; id = 'filter-empty' }
        @{ name = 'jump' }, @{ name = 'signals' }, @{ name = 'system' }, @{ name = 'pipes' }
    )
    foreach ($mode in 'return', 'exit', '_exit', 'abort', 'handled-abort', 'assert', 'raise', 'kill', 'segv', 'fpe') {
        $cases += @{ name = 'finish'; id = "finish-$mode"; args = @($mode) }
    }
    $text = "first line`nsecond`nthird one`n10 20 -3`n400`nstop " + (-join (1..2000 | ForEach-Object { "payload $_ abcdefghij`n" }))
    [IO.File]::WriteAllText("$root\$dir\guest\filter.in", $text)
    foreach ($name in $cases | ForEach-Object { $_.name } | Select-Object -Unique) {
        $sh.Add("sh work/musl/musl-gcc -O2 -Wall tests/guest/$name.c -o `$d/guest/$name.elf || bad '$name does not build'")
    }
    foreach ($c in $cases) {
        $id = if ($c.id) { $c.id } else { $c.name }
        $in = if ($c.stdin) { "`$d/guest/$($c.stdin)" } else { '/dev/null' }
        $argv = (@($c.args) | Where-Object { $null -ne $_ } | ForEach-Object { ConvertTo-ShWord $_ }) -join ' '
        $environment = (@($c.env) | Where-Object { $_ } | ForEach-Object { ConvertTo-ShWord $_ }) -join ' '
        $options = (@($c.env) | Where-Object { $_ } | ForEach-Object { '--env ' + (ConvertTo-ShWord $_) }) -join ' '
        $elf = "`$d/guest/$($c.name).elf"
        # Piped stdin and stdout, as under the Windows runner. The subshell turns death by signal into 128+n.
        $sh.Add("cat $in | env -i $environment $elf $argv 2>/dev/null | cat >`$d/guest/$id.native; want=`${PIPESTATUS[1]}")
        $sh.Add("cat $in | timeout 300 `$rt run $options $elf $argv 2>`$d/guest/$id.err | cat >`$d/guest/$id.tigru; got=`${PIPESTATUS[1]}")
        $sh.Add("same 'guest $id' `$want `$got `$d/guest/$id.native `$d/guest/$id.tigru")
    }
    # File system: the vfs and escape cases of tests\run_guests.ps1, on the native Linux file system
    # (symbolic links where that runner uses junctions).
    $sh.Add(@'
rtp=$PWD/$rt; g=$PWD/$d/guest
for n in vfs escape; do sh work/musl/musl-gcc -O2 tests/guest/$n.c -o $d/guest/$n.elf || bad "$n does not build"; done
tree() { (cd "$1" && { find . -mindepth 1 -type d -printf '%P/\n'; find . -type f -exec md5sum {} +; } | LC_ALL=C sort); }
box=$(mktemp -d); at=/tmp/tigruniversal_vfs; mkdir $box/rw
rm -rf $at; mkdir $at; (cd $at && umask 022 && $g/vfs.elf $at >$g/vfs.native); want=$?
tree $at >$g/vfs.tree.native; rm -rf $at
(umask 022; timeout 300 $rtp run --mount-rw "$at=$box/rw" $g/vfs.elf $at >$g/vfs.tigru 2>$g/vfs.err); got=$?
same 'guest vfs' $want $got $g/vfs.native $g/vfs.tigru
tree $box/rw >$g/vfs.tree.tigru; same 'guest vfs-tree' 0 0 $g/vfs.tree.native $g/vfs.tree.tigru
b=$box/esc; mkdir -p $b/m/sub $b/ro $b/outside/subdir
echo SECRET-parent >$b/secret.txt; echo SECRET-outside >$b/outside/secret.txt; echo keep >$b/ro/keep
echo inside >$b/m/inside; echo long >$b/m/LongFileName.txt
ln -s $b/outside $b/m/out; ln -s $b/outside $b/m/sub/back
before=$(tree $b/outside; tree $b/ro; cat $b/secret.txt $b/m/inside)
timeout 300 $rtp run --mount-rw /m=$b/m --mount /ro=$b/ro $g/escape.elf >$g/escape.out 2>$g/escape.err; code=$?
after=$(tree $b/outside; tree $b/ro; cat $b/secret.txt $b/m/inside)
if [ $code = 0 ] && [ "$before" = "$after" ] && grep -q 'breaches 0' $g/escape.out && ! grep -q 'BREACH ' $g/escape.out &&
   grep -q 'open link -1 13' $g/escape.out && grep -q 'ro write -1 30' $g/escape.out && grep -q 'root entries 4' $g/escape.out
then ok 'guest escape'; else bad "guest escape (exit $code)"; fi
rm -rf $box
'@)
}

if ($Suites -contains 'fp') {
    foreach ($name in 'sse', 'vec', 'libc', 'misc', 'x87') {
        foreach ($o in '-O0', '-O2', '-O3') {
            $base = "`$d/fp/$name$o"
            $sh.Add("sh work/musl/musl-gcc $o -Wall tests/fp/$name.c -o $base || bad 'fp $name$o does not build'")
            $sh.Add("$base >$base.native; want=`$?; timeout 600 `$rt run $base >$base.tu 2>$base.err; got=`$?")
            $sh.Add("same 'fp $name$o' `$want `$got $base.native $base.tu")
        }
    }
}

$sh.Add('echo "linux host: $pass passed, $fail failed"')
$sh.Add('[ $fail = 0 ]')
if ($Sandbox) { for ($i = 0; $i -lt $sh.Count; $i++) { $sh[$i] = $sh[$i] -replace '(\$rtp?) run ', '$1 run --sandbox ' } }
[IO.File]::WriteAllText("$root\$dir\run.sh", (($sh -join "`n") -replace "`r", '') + "`n")
# Compiler warnings arrive on stderr; with a redirected stderr, 'Stop' would end the script.
$ErrorActionPreference = 'Continue'
wsl.exe -d $Distro --cd $root -e bash "$dir/run.sh"
exit $LASTEXITCODE
