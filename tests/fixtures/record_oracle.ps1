# Build the generator, regenerate the fixtures, run each one natively in WSL2
# (oracle only) and write manifest.json. Fails if a valid/fault fixture does not
# behave as designed. Without WSL nothing is recorded (exit 3 = SKIP).
param(
    [string]$Distro = 'Debian',
    [string]$Daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe"
)
$ErrorActionPreference = 'Stop'
$fx = $PSScriptRoot
$root = Split-Path (Split-Path $fx)
$gen = Join-Path $root 'work\bin\gen_fixtures.exe'
New-Item -ItemType Directory -Force (Split-Path $gen) | Out-Null

& $Daomai build (Join-Path $fx 'gen_fixtures.tg') -o $gen --path E:\github\tigr_win32 --path E:\github\tigr_json
if ($LASTEXITCODE -ne 0) { throw 'generator build failed' }
& $gen $fx
if ($LASTEXITCODE -ne 0) { throw 'generator failed' }

function Convert-ToWslPath([string]$p) {
    $full = [IO.Path]::GetFullPath($p)
    '/mnt/' + $full.Substring(0, 1).ToLower() + $full.Substring(2).Replace('\', '/')
}

$kernel = $null
if (Get-Command wsl.exe -ErrorAction SilentlyContinue) {
    $kernel = & wsl.exe -d $Distro -- uname -srm
    if ($LASTEXITCODE -ne 0) { $kernel = $null }
}
if (-not $kernel) { Write-Host "SKIP: WSL distro $Distro not available; manifest.json not updated"; exit 3 }

$specs = Get-Content (Join-Path $fx 'specs.json') -Raw -Encoding UTF8 | ConvertFrom-Json
$emptySha = 'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855'
$sha = [Security.Cryptography.SHA256]::Create()
$mismatch = @()
$entries = foreach ($s in $specs) {
    $file = Join-Path $fx $s.file
    $line = & wsl.exe -d $Distro -- sh (Convert-ToWslPath (Join-Path $fx 'oracle.sh')) (Convert-ToWslPath $file) @($s.args)
    $parts = "$line".Trim().Split(' ')
    if ($parts.Count -lt 3) { throw "oracle failed for $($s.id): $line" }
    $nativeExit = [int]$parts[0]
    $nativeLen = [int]$parts[1]
    $nativeSha = $parts[2]
    $nativeText = ''
    if ($parts.Count -gt 3) { $nativeText = [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($parts[3])) }

    $designed = [Text.Encoding]::UTF8.GetBytes([string]$s.designed_stdout)
    $designedSha = -join ($sha.ComputeHash($designed) | ForEach-Object { $_.ToString('x2') })

    if ($s.category -eq 'valid' -or $s.category -eq 'fault' -or $s.category -eq 'limit') {
        # "spin" is killed by timeout(1) natively (124), matching the budget exit code.
        if ($nativeExit -ne $s.designed_exit -or $nativeSha -ne $designedSha) {
            $mismatch += "$($s.id): native exit $nativeExit len $nativeLen, designed exit $($s.designed_exit) len $($designed.Length)"
        }
        $expExit = $nativeExit; $expLen = $nativeLen; $expSha = $nativeSha; $expText = $nativeText
        $source = 'native-linux'
    } else {
        # malformed: the runtime contract (exit 125); policy: deliberate difference from Linux.
        $expExit = [int]$s.designed_exit; $expLen = $designed.Length; $expSha = $designedSha; $expText = [string]$s.designed_stdout
        $source = if ($s.category -eq 'malformed') { 'contract:tigruniversal/docs/INTERFACES.md' } else { 'policy:mcp/SPEC.md' }
    }
    if ($expLen -gt 4096) { $expText = $null }

    [ordered]@{
        id = $s.id
        file = $s.file
        category = $s.category
        sha256 = (Get-FileHash $file -Algorithm SHA256).Hash.ToLower()
        args = @($s.args)
        runtime_args = @($s.runtime_args)
        expected_exit = $expExit
        expected_stdout = $expText
        expected_stdout_len = $expLen
        expected_stdout_sha256 = $expSha
        expectation_source = $source
        native = [ordered]@{ exit = $nativeExit; stdout_len = $nativeLen; stdout_sha256 = $nativeSha }
        note = $s.note
    }
}
if ($mismatch.Count) { $mismatch | ForEach-Object { Write-Host "MISMATCH $_" }; throw 'native behaviour differs from design; manifest.json not written' }

$manifest = [ordered]@{
    schema = 1
    oracle = [ordered]@{ host = "WSL2 $Distro"; kernel = "$kernel"; recorded = (Get-Date -Format 'yyyy-MM-dd') }
    fixtures = @($entries)
}
$json = $manifest | ConvertTo-Json -Depth 8
[IO.File]::WriteAllText((Join-Path $fx 'manifest.json'), $json + "`n", (New-Object Text.UTF8Encoding $false))
Write-Host "manifest.json: $(@($entries).Count) fixtures verified against $kernel"
