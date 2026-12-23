# FFI differential test: guest.c run natively in WSL (oracle) and under tigruniversal with the
# Win64 fixture DLL. Exit 0 = PASS, 1 = FAIL, 3 = SKIP (no WSL or musl wrapper).
param([string]$Distro = 'Debian')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$out = Join-Path $root 'work\agents\ffi'
$daomai = Join-Path $env:LOCALAPPDATA 'Programs\Tigr\SelfHost\daomai.exe'
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location $root

$want = Get-Content tests\ffi\manifest.ffi | Where-Object { $_ -match '^fn ' } |
    ForEach-Object { $w = $_ -split ' '; 'F("{0}", {1}, "{2}")' -f $w[1], $w[2], $w[3] }
$have = Get-Content tests\ffi\imports.h | Where-Object { $_ -match '^F\(' }
if (($want -join "`n") -cne ($have -join "`n")) { Write-Host 'FAIL: imports.h differs from manifest.ffi'; exit 1 }

& $daomai build --manifest-path tests\ffi\tigr.toml --lib --release -o "$out\fx.dll"
if ($LASTEXITCODE -ne 0) { Write-Host 'FAIL: fixture DLL'; exit 1 }
& $daomai build tests\ffi\ffi_harness.tg -o "$out\ffi_harness.exe" --path . --release
if ($LASTEXITCODE -ne 0) { Write-Host 'FAIL: harness'; exit 1 }
Copy-Item tests\ffi\manifest.ffi "$out\manifest.ffi" -Force

if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue) -or -not (Test-Path work\musl\musl-gcc)) {
    Write-Host 'SKIP: WSL or work\musl\musl-gcc is missing'; exit 3
}
function ConvertTo-WslPath($p) { $f = [IO.Path]::GetFullPath($p); '/mnt/' + $f.Substring(0, 1).ToLower() + $f.Substring(2).Replace('\', '/') }
$r = ConvertTo-WslPath $root
$o = ConvertTo-WslPath $out
$flags = '-std=gnu11 -O1 -static -fno-pie -no-pie -fno-builtin'
$build = "cd '$r' && work/musl/musl-gcc $flags tests/ffi/guest.c tests/ffi/hostlib.c -o '$o/native' -lm && " +
    "work/musl/musl-gcc $flags -DTU_GUEST tests/ffi/guest.c -o '$o/guest.elf' && '$o/native' > '$o/native.out'"
wsl.exe -d $Distro -- bash -c $build
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL: WSL build or native run ($LASTEXITCODE)"; exit 1 }

$run = Start-Process "$out\ffi_harness.exe" -ArgumentList "`"$out\manifest.ffi`"", "`"$out\guest.elf`"" -NoNewWindow -PassThru `
    -RedirectStandardOutput "$out\guest.out" -RedirectStandardError "$out\guest.err"
$null = $run.Handle
if (-not $run.WaitForExit(120000)) { $run.Kill(); Write-Host 'FAIL: timeout'; exit 1 }
$same = (Get-FileHash "$out\native.out").Hash -eq (Get-FileHash "$out\guest.out").Hash
if ($run.ExitCode -ne 0 -or -not $same) {
    Write-Host "FAIL: exit $($run.ExitCode)"
    Compare-Object (Get-Content "$out\native.out") (Get-Content "$out\guest.out") | Out-String | Write-Host
    Get-Content "$out\guest.err" | Write-Host
    exit 1
}
Write-Host "PASS differential: $((Get-Content "$out\native.out").Count) lines identical to native Linux"

$ErrorActionPreference = 'Continue'
$jit = & "$out\ffi_harness.exe" --dbt "$out\manifest.ffi" "$out\guest.elf" 2>$null
$ErrorActionPreference = 'Continue'
if ($LASTEXITCODE -ne 0 -or ($jit -join "`n") -cne ((Get-Content "$out\native.out") -join "`n")) { Write-Host 'FAIL: JIT engine'; exit 1 }
Write-Host 'PASS differential (JIT engine)'
$deny = & "$out\ffi_harness.exe" "$out\manifest.ffi" "$out\guest.elf" deny 2>$null
$tail = @($deny | Select-Object -Last 6)
$expected = 'deny -1 1', 'mismatch -1 22', 'unbound 0', 'badptr 0 14', 'badlen 0 7', 'stale handle 0 9'
# An unbound id fails with rax 0 (status ENOSYS in rcx, which libc syscall() discards).
if (($tail -join '|') -ne ($expected -join '|')) { Write-Host "FAIL deny: $($tail -join ' | ')"; exit 1 }
Write-Host 'PASS refusals'
exit 0



