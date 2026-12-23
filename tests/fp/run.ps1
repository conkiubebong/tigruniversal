param([string]$Name, [string[]]$Opt = @('-O2'), [string]$Exe = 'work\bin\tu_fp_dev.exe', [string]$Engine = 'interp')
# Build tests\fp\<name>.c in WSL (oracle), run it natively and under TigrUniversal, compare exactly.
wsl -d Debian --cd (Get-Location).Path -- sh tests/fp/build.sh $Name @Opt
foreach ($o in $Opt) {
    $base = "work\fp\$Name$o"
    $sec = (Measure-Command { cmd /c "$Exe run --engine $Engine $base > $base.tu 2> $base.err" }).TotalSeconds
    $code = $LASTEXITCODE
    $same = (Get-FileHash "$base.native").Hash -eq (Get-FileHash "$base.tu").Hash
    $lines = (Get-Content "$base.native").Count
    "{0} {1}: {2} ({3} lines, exit {4}, {5:N1} s)" -f $Name, $o, $(if ($same) { 'MATCH' } else { 'DIFF' }), $lines, $code, $sec
    if (-not $same) {
        Get-Content "$base.err" -TotalCount 5
        Compare-Object (Get-Content "$base.native") (Get-Content "$base.tu") | Select-Object -First 30 | Out-String
    }
}
