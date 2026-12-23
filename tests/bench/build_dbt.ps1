# Build the CLI with --engine dbt as the default, for runners that only take an executable
# (tests\run_guests.ps1, tests\fp\run.ps1). The source is cli\main.tg with one line inserted.
param([string]$Out = 'work\agents\speed\dbt.exe')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
Set-Location $root
$text = [IO.File]::ReadAllText("$root\cli\main.tg").Replace("`r`n", "`n")
$anchor = "        code = tu_run_guest(p, max_insns)`n"
if (-not $text.Contains($anchor)) { throw 'cli\main.tg changed: anchor not found' }
$text = $text.Replace($anchor, "        p.cpu.engine = 1`n" + $anchor)
$dir = Split-Path $Out -Parent
New-Item -ItemType Directory -Force $dir | Out-Null
[IO.File]::WriteAllText((Join-Path $root "$dir\dbt_main.tg"), $text)
& "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe" build "$dir\dbt_main.tg" -o $Out --path . --release
exit $LASTEXITCODE
