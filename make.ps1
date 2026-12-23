# Makes resistance.exe on this PC from the owner's own game files (game\updated and elf\*.elf). Only the steps whose inputs changed are run.
#   link.py (place the program), mapcode.py (find the code), arm2c.py (translate it to C), gxps.py + gxp2glsl.py (shaders), recomp\build.ps1 (compile)
param([string]$Python = '', [string]$Only = '', [switch]$NoBuild)
$ErrorActionPreference = 'Stop'; $r = $PSScriptRoot; $e = "$r\elf"; $t = "$r\tools"; $env:PYTHONHASHSEED = '0'
if (-not $Python) { $Python = if (Test-Path "$r\python\python.exe") { "$r\python\python.exe" } else { 'python' } }
function Sum([string[]]$files, [string]$more = '') { $s = $more; foreach ($f in $files) { $i = Get-Item $f; $s += if ($i.Length -gt 200MB) { "$($i.Length) $($i.LastWriteTimeUtc.Ticks);" } else { (Get-FileHash $f -Algorithm SHA256).Hash + ';' } }
    $h = [Security.Cryptography.SHA256]::Create(); [BitConverter]::ToString($h.ComputeHash([Text.Encoding]::UTF8.GetBytes($s))) -replace '-', '' }
function Step([string]$name, [string]$say, [string]$sum, [string[]]$made, [scriptblock]$do) {
    $f = "$e\made_$name.txt"; if ((Test-Path $f) -and (Get-Content $f -TotalCount 1) -eq $sum -and -not ($made | Where-Object { -not (Test-Path $_) })) { return }
    Write-Host "  $say"; $w = Get-Date; if (Test-Path $f) { Remove-Item $f }; & $do; if ($LASTEXITCODE) { throw "$name stopped (code $LASTEXITCODE)" }
    foreach ($m in $made) { if (-not (Test-Path $m)) { throw "$name did not make $m" } }; Set-Content $f $sum -Encoding ascii; Write-Host ("    done in {0:N0} s" -f ((Get-Date) - $w).TotalSeconds) }
function Py { $o = & $Python @args; $c = $LASTEXITCODE; $o | Select-Object -Last 4 | Add-Content "$e\make_log.txt"; $global:LASTEXITCODE = $c }
if ($Only -eq 'shaders') {
    $sh = Sum @("$r\game\updated\build.psa", "$e\image.bin", "$t\gxps.py", "$t\gxp2glsl.py", "$t\usse_bits.py", "$t\usse_const.py")
    Step 'shaders' 'Translating the shaders...' $sh @("$e\shaders.bin") { Py "$t\gxps.py" "$r\game\updated\build.psa" "$e\gxps.pickle" "$e\image.bin"; if (-not $LASTEXITCODE) { Py "$t\gxp2glsl.py" "$e\gxps.pickle" "$e\shaders.bin" } }
    exit 0 }
Set-Content "$e\make_log.txt" "make $(Get-Date -Format s)"
$elf = 'eboot_updated', 'libc', 'libfios2', 'libult' | ForEach-Object { "$e\$_.elf" }
Step 'link' 'Reading the game program...' (Sum ($elf + "$t\link.py" + "$t\nids.txt")) @("$e\linked.pickle", "$e\image.bin") { Py "$t\link.py" $e "$e\linked.pickle" "$e\image.bin" }
$p = Start-Process powershell -ArgumentList "-NoProfile -ExecutionPolicy Bypass -File `"$r\make.ps1`" -Only shaders -Python `"$Python`"" -NoNewWindow -PassThru; $null = $p.Handle      # beside the rest
Step 'map' 'Finding all the game code (the longest step, about 3 minutes)...' (Sum @("$e\linked.pickle", "$t\mapcode.py")) @("$e\map.pickle") { Py "$t\mapcode.py" "$e\linked.pickle" "$e\map.pickle" }
$hooks = ([regex]::Matches([IO.File]::ReadAllText("$r\recomp\rt\hooks.c"), '(?m)^HOOK\((\w+)\)') | ForEach-Object { $_.Groups[1].Value } | Sort-Object) -join ','
New-Item -ItemType Directory -Force "$r\recomp\gen" | Out-Null
Step 'gen' 'Translating the game code...' (Sum @("$t\arm2c.py", "$e\made_map.txt") $hooks) @("$r\recomp\gen\table.c", "$r\recomp\gen\funcs.h") { Py "$t\arm2c.py" "$e\map.pickle" "$r\recomp\gen" 64 }
if (-not $NoBuild) { Write-Host '  Compiling (the first time takes a few minutes)...' }
$p.WaitForExit(); if ($p.ExitCode) { throw "the shaders could not be translated (code $($p.ExitCode))" }
if ($NoBuild) { exit 0 }
$old = "$r\recomp\run\resistance.exe"; $was = if (Test-Path $old) { (Get-Item $old).LastWriteTimeUtc } else { [datetime]0 }
powershell -NoProfile -ExecutionPolicy Bypass -File "$r\recomp\build.ps1" | Tee-Object -Append "$e\make_log.txt" | Select-Object -Last 1 | ForEach-Object { "  $_" }
if ($LASTEXITCODE -or -not (Test-Path $old) -or (Get-Item $old).LastWriteTimeUtc -le $was) { throw "compiling stopped, see $e\make_log.txt" }
exit 0
