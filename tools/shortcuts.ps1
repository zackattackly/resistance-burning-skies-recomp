# Points the desktop and Start menu shortcuts at the installed game. Use: shortcuts.ps1 [-Target C:\Games\ResistanceRecomp]
param([string]$Target = 'C:\Games\ResistanceRecomp'); $ErrorActionPreference = 'Stop'
$run = "$Target\recomp\run"; if (-not (Test-Path "$run\resistance.exe")) { throw "no game in $Target" }; $ws = New-Object -ComObject WScript.Shell
foreach ($d in [Environment]::GetFolderPath('Desktop'), [Environment]::GetFolderPath('Programs')) {
    $f = "$d\Resistance Burning Skies.lnk"; $l = $ws.CreateShortcut($f); $was = $l.TargetPath; $l.TargetPath = "$run\resistance.exe"; $l.WorkingDirectory = $run; $l.WindowStyle = 7; $l.Arguments = ''
    $l.IconLocation = "$run\resistance.exe,0"; $l.Save(); "$f : was '$was', now '$($ws.CreateShortcut($f).TargetPath)'" }
