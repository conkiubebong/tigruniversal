param([string[]]$Only, [string[]]$Flags = @('--release'))
$daomai = "$env:LOCALAPPDATA\Programs\Tigr\SelfHost\daomai.exe"
$root = Split-Path (Split-Path $PSScriptRoot)
$out = Join-Path $root 'work\probes'
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $PSScriptRoot -Filter *.tg | Sort-Object Name | ForEach-Object {
    $name = $_.BaseName
    if ($Only -and -not ($Only | Where-Object { $name -like "$_*" })) { return }
    "=== $name : build"
    $log = cmd /c "`"$daomai`" build `"$($_.FullName)`" -o `"$out\$name.exe`" --path E:\github\tigr_win32 $($Flags -join ' ') 2>&1"
    $log
    "build_exit=$LASTEXITCODE"
}
