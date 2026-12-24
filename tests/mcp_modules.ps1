# Fetch the modules pinned in mcp/modules.lock.json into work\mcp-modules and return the
# --path arguments that build the MCP server and its tests.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent

$git = (Get-Command git -ErrorAction SilentlyContinue).Source
if (-not $git) {
    $git = (Get-ChildItem "$env:LOCALAPPDATA\GitHubDesktop\app-*\resources\app\git\cmd\git.exe" -ErrorAction SilentlyContinue |
        Select-Object -Last 1).FullName
}
if (-not $git) { throw 'git was not found' }

# The root is for tigruniversal.windows.tu_sandbox_win, shared with the command line tool.
$paths = @('--path', (Join-Path $root 'mcp'), '--path', $root)
foreach ($m in (Get-Content -Raw (Join-Path $root 'mcp\modules.lock.json') | ConvertFrom-Json).modules) {
    if ($m.commit -notmatch '^[0-9a-f]{40}$') { throw "$($m.name): the lock needs a full commit id" }
    $dir = Join-Path $root "work\mcp-modules\$($m.name)"
    if (-not (Test-Path (Join-Path $dir '.git'))) {
        & $git init --quiet $dir
        if ($LASTEXITCODE -ne 0) { throw "$($m.name): git init failed" }
    }
    # Git reports progress on stderr, which Windows PowerShell would turn into an error.
    $ErrorActionPreference = 'Continue'
    $head = & $git -C $dir rev-parse --verify --quiet HEAD
    if ($head -ne $m.commit) {
        & $git -C $dir -c core.autocrlf=false fetch --quiet --depth 1 $m.repo $m.commit
        if ($LASTEXITCODE -ne 0) { throw "$($m.name): could not fetch $($m.commit)" }
        & $git -C $dir -c core.autocrlf=false checkout --quiet --force $m.commit
        if ($LASTEXITCODE -ne 0) { throw "$($m.name): could not check out $($m.commit)" }
    }
    $changed = & $git -C $dir -c core.autocrlf=false status --porcelain --untracked-files=no
    if ($changed) { throw "$($m.name): $dir was modified; delete it to fetch it again" }
    $ErrorActionPreference = 'Stop'
    $paths += @('--path', [IO.Path]::GetFullPath((Join-Path $dir $m.path)))
}
$paths
