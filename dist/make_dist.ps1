# Packs the download (dist\out\ResistanceRecomp.zip) and the update server's files (dist\updates\public). Use: make_dist.ps1 [-Version 0.2.0]
# Only files named here go in: our own code, capstone (BSD) and FFmpeg's libraries (LGPL 2.1). Never anything made from the game.
param([string]$Version = ''); $ErrorActionPreference = 'Stop'; $r = Split-Path $PSScriptRoot; $o = "$PSScriptRoot\out"; $p = "$o\pack"; $f = "$p\files"
if ($Version) { Set-Content "$r\version.txt" $Version -Encoding ascii }; $v = (Get-Content "$r\version.txt" -TotalCount 1).Trim(); if ($v -notmatch '^\d+(\.\d+){1,3}$') { throw 'version.txt?' }
if (-not (Test-Path "$PSScriptRoot\update.txt")) { throw 'dist\update.txt is missing (server and path)' }; if (-not (Test-Path "$PSScriptRoot\online.txt")) { throw 'dist\online.txt is missing (dist\online\deploy.ps1 makes it)' }
if (Test-Path $p) { Remove-Item $p -Recurse -Force }; foreach ($d in 'recomp\rt', 'recomp\run\ffmpeg', 'tools\lib\capstone\lib') { New-Item -ItemType Directory -Force "$f\$d" | Out-Null }
Copy-Item "$PSScriptRoot\Install.bat", "$PSScriptRoot\install.ps1", "$r\HOWTO.md", "$r\ResistanceBurningSkies.asl" $p; Copy-Item "$r\HOWTO.md", "$r\ResistanceBurningSkies.asl", "$r\make.ps1", "$r\update.ps1", "$r\update.bat", "$r\version.txt", "$PSScriptRoot\update.txt", "$PSScriptRoot\online.txt" $f
Copy-Item "$r\recomp\rt\*.c", "$r\recomp\rt\*.h" "$f\recomp\rt"; Copy-Item "$r\recomp\guest.h", "$r\recomp\build.ps1", "$r\recomp\build_gen.ps1" "$f\recomp"
foreach ($n in 'link.py', 'nids.txt', 'mapcode.py', 'arm2c.py', 'gxps.py', 'gxp2glsl.py', 'usse_bits.py', 'usse_const.py', 'gamefiles.py') { Copy-Item "$r\tools\$n" "$f\tools" }
$c = (python -c "import capstone,os;print(os.path.dirname(capstone.__file__))"); Copy-Item "$c\*.py" "$f\tools\lib\capstone"; Copy-Item "$c\lib\capstone.dll" "$f\tools\lib\capstone\lib"; Copy-Item (Get-ChildItem "$(Split-Path $c)\capstone-*.dist-info\LICENSE.TXT").FullName "$f\tools\lib\capstone"
foreach ($n in 'avcodec-61.dll', 'avutil-59.dll', 'swresample-5.dll') { Copy-Item "$r\recomp\run\ffmpeg\$n" "$f\recomp\run\ffmpeg" }
Set-Content "$f\recomp\run\ffmpeg\LICENSE.txt" "These three libraries are FFmpeg (https://ffmpeg.org), version 7.1, under the LGPL 2.1 or later. Source: https://github.com/FFmpeg/FFmpeg`r`nThey are used unchanged and can be replaced with other builds of the same version." -Encoding ascii
$bad = Get-ChildItem $p -Recurse -File | Where-Object { $_.Extension -in '.elf', '.bin', '.psa', '.gfx', '.raw', '.dat', '.pickle', '.rif', '.exe', '.bmp', '.ico' -or $_.Name -like 'code*.c' }; if ($bad) { throw "must not go out: $($bad.Name)" }
$z = "$o\ResistanceRecomp.zip"; if (Test-Path $z) { Remove-Item $z }; Compress-Archive "$p\*" $z; $h = (Get-FileHash $z).Hash.ToLower(); $n = (Get-Item $z).Length
if ($n -gt 25MB) { throw 'over 25 MB: Cloudflare does not take it' }; New-Item -ItemType Directory -Force "$PSScriptRoot\updates\public" | Out-Null
Copy-Item $z "$PSScriptRoot\updates\public\"; [IO.File]::WriteAllText("$PSScriptRoot\updates\public\latest.txt", "$v $h $n`n"); "version $v, $([math]::Round($n / 1MB, 1)) MB, $h"
