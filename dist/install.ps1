# Resistance: Burning Skies PC port - installer. This download holds only our own code: resistance.exe is made on this PC from YOUR game files.
param([string]$Target = '', [string]$GameFiles = '', [string]$SavesFrom = '', [switch]$Update, [switch]$NoShortcut, [switch]$Quiet)      # -Update: from update.ps1, no questions
$ErrorActionPreference = 'Stop'; $src = Join-Path $PSScriptRoot 'files'; $name = 'Resistance Burning Skies'; if ($Update) { $Quiet = $true }
function Stop-Here([string]$t) { Write-Host "  $t" -ForegroundColor Yellow; if (-not $Quiet) { Read-Host '  Press Enter to close' | Out-Null }; exit 1 }
function Test-Files([string]$p) { $p -and (Test-Path "$p\game\build.psa") -and (Test-Path "$p\game\eboot.bin") -and (Test-Path "$p\elf\eboot_updated.elf") -and (Test-Path "$p\elf\libc.elf") }
Write-Host "`n  Resistance: Burning Skies - PC port installer`n  ---------------------------------------------`n" -ForegroundColor Cyan
if (-not $Target) { $Target = 'C:\Games\ResistanceRecomp'
    if (-not $Quiet) { $a = (Read-Host "  Install folder: $Target`n  Press Enter to use it, or type another folder").Trim().Trim('"'); if ($a) { $Target = $a } } }
try { $Target = [IO.Path]::GetFullPath($Target).TrimEnd('\'); New-Item -ItemType Directory -Force $Target | Out-Null; Set-Content "$Target\write_test.tmp" x; Remove-Item "$Target\write_test.tmp" } catch { Stop-Here "Can't write to $Target. Pick a folder you own." }
if ((Test-Path "$Target\original dump") -or (Test-Path "$Target\dist\make_dist.ps1")) { Stop-Here 'That is the folder the port is made in. Pick another one.' }
$exe = "$Target\recomp\run\resistance.exe"
if (Get-Process resistance -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) { Stop-Here 'The game is running. Close it first, then try again.' }
$free = (Get-PSDrive ([IO.Path]::GetPathRoot($Target).Substring(0, 1))).Free; if (-not $Update -and $free -lt 5GB) { Stop-Here 'This drive needs 5 GB of free space.' }

# 1. a private copy of Python for the translator, from python.org
$py = "$Target\python\python.exe"
if (-not (Test-Path $py)) {
    Write-Host '  Downloading Python 3.15.2 (13 MB) from python.org...'; [Net.ServicePointManager]::SecurityProtocol = 'Tls12'; $ProgressPreference = 'SilentlyContinue'; $z = "$Target\python.zip"
    try { Invoke-WebRequest -UseBasicParsing 'https://www.python.org/ftp/python/3.15.2/python-3.15.2-embed-amd64.zip' -OutFile $z } catch { Stop-Here "Python could not be downloaded: $($_.Exception.Message)" }
    if ((Get-FileHash $z).Hash -ne 'D012F3AA29CF07436DAE8AEA1FEC0FD195C2612A0B059B1F915AE0AFB9AD1F62') { Remove-Item $z; Stop-Here 'The Python download is damaged (its checksum differs).' }
    Expand-Archive $z "$Target\python" -Force; Remove-Item $z
}
Get-ChildItem "$Target\python\python*._pth" | ForEach-Object { if (-not (Select-String -Path $_.FullName -SimpleMatch '..\tools' -Quiet)) { Add-Content $_.FullName "..\tools`r`n..\tools\lib" -Encoding ascii } }
# 2. the game files: the "Resistance game files" folder (made once from the owner's own copy: game\, elf\, hd\, ng_template\), or the player's own VPK / unpacked
#    folder of the game with its update, which tools\gamefiles.py checks and unpacks (one file or folder, or the game and the update separately)
$parts = @()
function Test-Parts([string[]]$p) { & $py -I "$src\tools\gamefiles.py" check @p | Out-Host; $script:partsCode = $LASTEXITCODE }
function Pick-Source([string]$what) {      # a VPK / ZIP file or a folder; '' = cancelled
    Add-Type -AssemblyName System.Windows.Forms
    if ((Read-Host "  Is $what a VPK / ZIP file or a folder? Type V for a file, F for a folder") -match '^[Ff]') { $d = New-Object System.Windows.Forms.FolderBrowserDialog; $d.Description = "Pick the folder of $what"; if ($d.ShowDialog() -eq 'OK') { return $d.SelectedPath } }
    else { $d = New-Object System.Windows.Forms.OpenFileDialog; $d.Title = "Pick the VPK of $what"; $d.Filter = 'VPK or ZIP files|*.vpk;*.zip|All files|*.*'; if ($d.ShowDialog() -eq 'OK') { return $d.FileName } }
    return '' }
if (-not $Update) {
    if ($GameFiles -and -not (Test-Files $GameFiles)) { $parts = @($GameFiles -split '\|' | Where-Object { $_ }); $GameFiles = ''; Test-Parts $parts; if ($partsCode -eq 1 -or ($partsCode -and $Quiet)) { Stop-Here 'Nothing was installed.' } }      # -GameFiles "game.vpk|update.vpk"
    elseif (-not $GameFiles) {
        $look = @("$PSScriptRoot\Resistance game files", "$(Split-Path $PSScriptRoot)\Resistance game files", "$env:USERPROFILE\Desktop\Resistance game files", "$([Environment]::GetFolderPath('Desktop'))\Resistance game files", "$env:USERPROFILE\Downloads\Resistance game files", 'C:\Resistance game files')
        $lnk = "$([Environment]::GetFolderPath('Desktop'))\Resistance game files.lnk"; if (Test-Path $lnk) { $look = @((New-Object -ComObject WScript.Shell).CreateShortcut($lnk).TargetPath) + $look }
        foreach ($p in $look) { if (Test-Files $p) { $GameFiles = $p; break } }
        while (-not $GameFiles -and -not $parts.Count -and -not $Quiet) {
            Write-Host '  Pick your own copy of the game: the VPK, the folder it was unpacked to, or a "Resistance game files" folder.'; $a = Pick-Source 'the game'; if (-not $a) { break }
            if (Test-Files $a) { $GameFiles = $a } else { Write-Host '  Looking at it...'; Test-Parts @($a); if ($partsCode -ne 1) { $parts = @($a) } } } }
    while ($parts.Count -and $partsCode -eq 2) { if ($parts.Count -gt 1) { $parts = @($parts[0]) }; $a = Pick-Source 'update 1.02'; if (-not $a) { $parts = @(); break }; $parts += $a; Test-Parts $parts; if ($partsCode -eq 1) { $partsCode = 2 } }
    if (-not $GameFiles -and -not $parts.Count) { Stop-Here 'The game files were not found, nothing was installed.' }
    if ($GameFiles) {
        Write-Host "  Game files: $GameFiles"
        $want = @{ eboot_updated = 'DB59FE44159ACCD4821E27AC30DE2669DA297BB9E010C57EF6B55747C2F82D8E'; libc = 'E2A7B3B5E8F2E156E19B9E6918F7D6544FC15B3851DF4E1EC4A774BD1BA865FB'; libfios2 = 'B46F16729270B843405743EFF0CE059EBE0500B56BBD7AD58667AF0CEEFF3B30'; libult = '27AD27351FC005C67E8C19EFFA6B0D730ED9BAB86D18E4ED96799EE425EBBEBF' }
        foreach ($k in $want.Keys) { if (-not (Test-Path "$GameFiles\elf\$k.elf") -or (Get-FileHash "$GameFiles\elf\$k.elf").Hash -ne $want[$k]) { Stop-Here "elf\$k.elf is not from the game version this port is made for (PCSA00008 with its update)." } }
    }
}
# 3. the compiler
$cl = 'C:\Program Files\LLVM\bin\clang.exe'
if (-not (Test-Path $cl)) {
    if ($Quiet) { Stop-Here 'The LLVM compiler is missing (C:\Program Files\LLVM).' }
    if ((Read-Host '  The free LLVM compiler is needed (about 400 MB, from its makers through winget; Windows asks for permission). Install it now? (Y/N)') -notmatch '^[Yy]') { Stop-Here 'Stopped: the compiler is needed.' }
    winget install --id LLVM.LLVM -e --source winget; if (-not (Test-Path $cl)) { Stop-Here 'LLVM was not installed. Install it from llvm.org in its usual folder, then run this again.' }
}
# 4. our files. The code folders are replaced whole, so that nothing of an older version is compiled
foreach ($d in 'recomp\rt', 'tools') { if (Test-Path "$Target\$d") { Remove-Item "$Target\$d" -Recurse -Force } }
Copy-Item "$src\*" $Target -Recurse -Force; Write-Host "  Installed to $Target"
if (-not $Update) {
    Write-Host '  Placing the game files...'
    $pairs = @(@('game', 'game\updated'), @('elf', 'elf'), @('hd', 'recomp\run\hd'), @('ng_template', 'recomp\run\ng_template'))
    if ($parts.Count) { $pairs = @(); & $py -I "$Target\tools\gamefiles.py" place $Target @parts | Out-Host; if ($LASTEXITCODE) { Stop-Here 'The game files could not be placed.' }
        try { Add-Type -AssemblyName System.Drawing; $im = [Drawing.Image]::FromFile("$Target\game\updated\sce_sys\icon0.png"); $bm = New-Object Drawing.Bitmap $im, 128, 128; $ms = New-Object IO.MemoryStream; $bm.Save($ms, [Drawing.Imaging.ImageFormat]::Png); $im.Dispose(); $png = $ms.ToArray()      # the shortcut's icon, from the game's own
            [byte[]]$h = 0, 0, 1, 0, 1, 0, 128, 128, 0, 0, 1, 0, 32, 0; [IO.File]::WriteAllBytes("$Target\resistance_cover.ico", $h + [BitConverter]::GetBytes([int]$png.Length) + [BitConverter]::GetBytes([int]22) + $png) } catch { } }
    foreach ($q in $pairs) { $from = "$GameFiles\$($q[0])"; if (-not (Test-Path $from)) { continue }
        foreach ($f in Get-ChildItem $from -Recurse -File) { $to = "$Target\$($q[1])" + $f.FullName.Substring((Get-Item $from).FullName.Length); $dir = Split-Path $to; if (-not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
            if (Test-Path -LiteralPath $to) { if ((Get-Item -LiteralPath $to).Length -eq $f.Length) { continue }; Remove-Item -LiteralPath $to -Force }
            if ($q[0] -eq 'game') { try { New-Item -ItemType HardLink -Path $to -Value $f.FullName -ErrorAction Stop | Out-Null; continue } catch { } }
            Copy-Item -LiteralPath $f.FullName $to } }
    if ($GameFiles -and (Test-Path "$GameFiles\resistance_cover.ico")) { Copy-Item "$GameFiles\resistance_cover.ico" "$Target\" -Force }
    $run = "$Target\recomp\run"
    if (-not (Test-Path "$run\graphics.txt")) { Set-Content "$run\fps60.txt" '' -Encoding ascii; Set-Content "$run\fullscreen.txt" '' -Encoding ascii }
    if ($SavesFrom -and (Test-Path $SavesFrom)) { foreach ($n in 'save', 'save_ngplus', 'keybinds.txt', 'graphics.txt', 'gamertag.txt') { if ((Test-Path "$SavesFrom\$n") -and -not (Test-Path "$run\$n")) { Copy-Item "$SavesFrom\$n" "$run\$n" -Recurse } }; Write-Host "  Your saves and settings were copied from $SavesFrom" }
}
# 5. make the game
Write-Host '  Making the game for this PC...'
powershell -NoProfile -ExecutionPolicy Bypass -File "$Target\make.ps1" -Python $py
if ($LASTEXITCODE) { Stop-Here "The game could not be made. The log is $Target\elf\make_log.txt" }
# 6. shortcuts
if (-not $NoShortcut) { $ws = New-Object -ComObject WScript.Shell
    foreach ($d in [Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs')) { $l = $ws.CreateShortcut("$d\$name.lnk"); $l.TargetPath = $exe; $l.WorkingDirectory = "$Target\recomp\run"; $l.WindowStyle = 7; if (Test-Path "$Target\resistance_cover.ico") { $l.IconLocation = "$Target\resistance_cover.ico,0" }; $l.Description = 'Resistance: Burning Skies (PC port)'; $l.Save() }
    Write-Host "  Shortcut '$name' is on the desktop and in the Windows Start menu." }
Write-Host "`n  Done: version $((Get-Content "$Target\version.txt" -TotalCount 1)).`n" -ForegroundColor Green
if (-not $Quiet -and (Read-Host '  Start the game now? (Y/N)') -match '^[Yy]') { Start-Process $exe -WorkingDirectory "$Target\recomp\run" -WindowStyle Minimized }
exit 0
