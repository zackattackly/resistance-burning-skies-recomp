# Builds the port: the translated code (if it changed), the runtime in rt\, and links run\resistance.exe.
param([switch]$Trace, [switch]$Watch)      # -Watch: store watch (guest.h GWATCH), builds run\resistance_watch.exe
#      # -Trace: counts calls (see rt\calls.c), builds run\resistance_trace.exe
$ErrorActionPreference = 'Continue'; $here = $PSScriptRoot; $L = 'C:\Program Files\LLVM\bin'; $obj = "$here\obj"; $run = "$here\run"
powershell -NoProfile -ExecutionPolicy Bypass -File "$here\build_gen.ps1" $(if ($Trace) { '-Obj'; 'objt'; '-More'; '-finstrument-functions' } elseif ($Watch) { '-Obj'; 'objw'; '-More'; '-DGWATCH' }); if ($LASTEXITCODE) { exit 1 }
# stand-ins for every imported function that rt\*.c does not define
$have = @{}; Get-ChildItem "$here\rt\*.c" | ForEach-Object { [regex]::Matches([IO.File]::ReadAllText($_.FullName), '\b(?:I|DEL|SET1|NO)\((\w+)') | ForEach-Object { $have[$_.Groups[1].Value] = 1 } }
$miss = @(Get-Content "$here\gen\imports.txt" | ForEach-Object { ($_ -split ' ')[1] } | Where-Object { -not $have[$_] } | Sort-Object -Unique)
$gobj = "$here\$(if ($Trace) { 'objt' } elseif ($Watch) { 'objw' } else { 'obj' })"; $exe = if ($Trace) { 'resistance_trace' } elseif ($Watch) { 'resistance_watch' } else { 'resistance' }
$s = @('#include "rt\rt.h"') + ($miss | ForEach-Object { "static u32 n_$_; I($_) { miss(c, `"$_`", &n_$_); }" })
$s += 'const struct { const char *n; u32 *count; } g_missing[] = {'; $s += ($miss | ForEach-Object { "{`"$_`", &n_$_}," }); $s += "}; const u32 g_nmissing = $($miss.Count);"
# start functions: libc, libfios2, libult, then the program
$s += 'const u32 g_starts[] = {0x830005E5, 0x83203B61, 0x83100001, 0x810BF8CD}; const u32 g_nstarts = 4;'
$s | Set-Content "$here\missing.c" -Encoding ascii
$flags = @('--target=x86_64-pc-windows-msvc', '-O1', '-march=x86-64-v3', '-ffp-contract=off', '-fwrapv', '-fno-strict-aliasing', '-ffreestanding', '-fno-builtin', '-fno-stack-protector', '-mno-stack-arg-probe', '-Wall', '-Wno-unused', '-Wno-empty-body', '-Wno-parentheses', '-Wno-ignored-attributes', '-Wno-missing-braces', '-Wno-pointer-sign', '-Wno-incompatible-library-redeclaration', "-I$here", '-c')
$o = @(); foreach ($f in @(Get-Item "$here\missing.c") + @(Get-ChildItem "$here\rt\*.c" | Sort-Object { if ($_.BaseName -eq '_first') { '0' } else { $_.BaseName } })) { & "$L\clang.exe" @flags $f.FullName -o "$obj\rt_$($f.BaseName).obj"; if ($LASTEXITCODE) { exit 1 }; $o += "$obj\rt_$($f.BaseName).obj" }
$k = [regex]::Matches([IO.File]::ReadAllText("$here\rt\rt.h"), 'W\([^)]*\) (\w+)\(') | ForEach-Object { $_.Groups[1].Value }
@('LIBRARY kernel32.dll', 'EXPORTS') + $k | Set-Content "$obj\k32.def" -Encoding ascii; & "$L\llvm-dlltool.exe" -m i386:x86-64 -d "$obj\k32.def" -l "$obj\k32.lib"
foreach ($d in @(@('user32', 'WU'), @('gdi32', 'WG'), @('opengl32', 'WO'))) { $k = [regex]::Matches([IO.File]::ReadAllText("$here\rt\render.c"), '\b' + $d[1] + '\([^)]*\) (\w+)\(') | ForEach-Object { $_.Groups[1].Value }; @("LIBRARY $($d[0]).dll", 'EXPORTS') + $k | Set-Content "$obj\$($d[0]).def" -Encoding ascii; & "$L\llvm-dlltool.exe" -m i386:x86-64 -d "$obj\$($d[0]).def" -l "$obj\$($d[0]).lib" }
New-Item -ItemType Directory -Force $run | Out-Null
# Windows details, manifest (no administrator rights) and icon: programs without them are what Defender's guesswork flags (as in our Brute Force port)
$v = '0.0.0'; if (Test-Path "$here\..\version.txt") { $v = (Get-Content "$here\..\version.txt" -TotalCount 1).Trim() }; $v4 = (@($v -split '\.') + 0, 0, 0, 0)[0..3] -join ','
$ico = @("$here\..\resistance_cover.ico", "$here\..\assets\resistance_cover.ico") | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($ico) { Copy-Item $ico "$obj\app.ico" -Force }
Set-Content "$obj\app.manifest" -Encoding ascii "<?xml version=`"1.0`" encoding=`"UTF-8`" standalone=`"yes`"?><assembly xmlns=`"urn:schemas-microsoft-com:asm.v1`" manifestVersion=`"1.0`"><assemblyIdentity type=`"win32`" name=`"ResistanceRecomp.Game`" version=`"$($v4 -replace ',', '.')`" processorArchitecture=`"amd64`"/><description>Resistance: Burning Skies PC port</description><trustInfo xmlns=`"urn:schemas-microsoft-com:asm.v3`"><security><requestedPrivileges><requestedExecutionLevel level=`"asInvoker`" uiAccess=`"false`"/></requestedPrivileges></security></trustInfo></assembly>"
$val = [ordered]@{ CompanyName = 'Resistance PC port project'; FileDescription = 'Resistance: Burning Skies (PC port)'; FileVersion = $v; InternalName = "$exe.exe"; OriginalFilename = "$exe.exe"; ProductName = 'Resistance: Burning Skies PC port'; ProductVersion = $v; Comments = "Made on this PC from the player's own copy of the game" }
@($(if ($ico) { '1 ICON "app.ico"' }), '1 24 "app.manifest"', "1 VERSIONINFO`r`nFILEVERSION $v4`r`nPRODUCTVERSION $v4`r`nFILEFLAGSMASK 0x3F`r`nFILEFLAGS 0`r`nFILEOS 0x40004`r`nFILETYPE 1`r`nFILESUBTYPE 0`r`nBEGIN`r`n BLOCK `"StringFileInfo`"`r`n BEGIN`r`n  BLOCK `"040904B0`"`r`n  BEGIN") + ($val.Keys | ForEach-Object { "   VALUE `"$_`", `"$($val[$_])`"" }) + "  END`r`n END`r`n BLOCK `"VarFileInfo`"`r`n BEGIN`r`n  VALUE `"Translation`", 0x409, 1200`r`n END`r`nEND" | Set-Content "$obj\app.rc" -Encoding ascii
Push-Location $obj; & "$L\llvm-rc.exe" /no-preprocess /fo app.res app.rc; $rc = $LASTEXITCODE; Pop-Location; if ($rc) { exit 1 }
& "$L\lld-link.exe" /subsystem:windows /entry:start /opt:noicf /nodefaultlib /base:0x300000000 /fixed /dynamicbase:no /highentropyva:no /stack:0x100000,0x100000 "/map:$run\$exe.map" "/out:$run\${exe}_new.exe" (Get-ChildItem "$gobj\*.o").FullName $o "$obj\k32.lib" "$obj\user32.lib" "$obj\gdi32.lib" "$obj\opengl32.lib" "$obj\app.res"
if ($LASTEXITCODE) { exit 1 }
# an antivirus may hold the new file (or the old one) for a moment while it checks it: try for up to 20 s
for ($i = 0; ; $i++) { try { Move-Item "$run\${exe}_new.exe" "$run\$exe.exe" -Force -ErrorAction Stop; break } catch { if ($i -ge 40) { "could not replace $exe.exe: $($_.Exception.Message)"; exit 1 }; Start-Sleep -Milliseconds 500 } }
Copy-Item "$here\..\elf\image.bin" "$run\image.bin" -Force; Copy-Item "$here\..\elf\shaders.bin" "$run\shaders.bin" -Force
if (-not (Test-Path "$run\game")) { cmd /c mklink /J "$run\game" "$here\..\game\updated" | Out-Null }
New-Item -ItemType Directory -Force "$run\save" | Out-Null
"built run\resistance.exe, $([math]::Round((Get-Item "$run\resistance.exe").Length/1MB)) MB; $($miss.Count) Sony functions are stand-ins"
