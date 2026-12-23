# Resistance: Burning Skies PC port - updater. The game starts it when UPDATE NOW is pressed. It downloads the newest version from the server in
# update.txt, checks its SHA-256, puts the new code in and makes the game again on this PC. Saves and settings are not touched.
# If anything goes wrong, the version that was here is put back. Log: update_log.txt
param([string]$Zip = '', [switch]$NoStart)      # -Zip FILE, -NoStart: for testing
$ErrorActionPreference = 'Stop'; $here = $PSScriptRoot; $log = "$here\update_log.txt"; $run = "$here\recomp\run"; $exe = "$run\resistance.exe"; $work = Join-Path $env:TEMP "ResistanceUpdate_$PID"
if (Test-Path "$here\dist\make_dist.ps1") { exit 1 }      # the folder the port is made in
Set-Content $log "update started $(Get-Date -Format s)" -Encoding utf8; function Log([string]$t) { Add-Content $log $t -Encoding utf8 }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$form = New-Object System.Windows.Forms.Form; $form.Text = 'Resistance: Burning Skies - update'; $form.ClientSize = New-Object System.Drawing.Size(440, 104); $form.StartPosition = 'CenterScreen'; $form.FormBorderStyle = 'FixedDialog'; $form.ControlBox = $false; $form.TopMost = $true
$label = New-Object System.Windows.Forms.Label; $label.SetBounds(16, 16, 408, 24); $label.Font = New-Object System.Drawing.Font('Segoe UI', 10); $form.Controls.Add($label)
$bar = New-Object System.Windows.Forms.ProgressBar; $bar.SetBounds(16, 52, 408, 26); $form.Controls.Add($bar); if (-not $NoStart) { $form.Show() }
function Say([string]$t, [int]$p = -1) { $label.Text = $t; if ($p -ge 0) { $bar.Value = [math]::Min(100, $p) }; [System.Windows.Forms.Application]::DoEvents() }
function Get-File([string]$url, [string]$to, [long]$size) { $rq = [Net.HttpWebRequest]::Create($url); $rq.UserAgent = 'Recomp'; $rq.Timeout = 20000; $rq.ReadWriteTimeout = 30000; $rs = $rq.GetResponse(); $in = $rs.GetResponseStream(); $out = [IO.File]::Create($to)
    try { $b = New-Object byte[] 131072; $t = [long]0; while (($n = $in.Read($b, 0, $b.Length)) -gt 0) { $out.Write($b, 0, $n); $t += $n; if ($size) { Say ('Downloading the update...  {0:N1} of {1:N1} MB' -f ($t / 1MB), ($size / 1MB)) ([int](40 * $t / $size)) } } } finally { $out.Close(); $in.Close(); $rs.Close() } }
$ok = $false; $kept = $false; $back = "$work\before"
try {
    Say 'Closing the game...' 0
    for ($i = 0; $i -lt 40; $i++) { if (-not (Get-Process resistance -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe })) { break }; Start-Sleep -Milliseconds 500 }
    if (Get-Process resistance -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $exe }) { throw 'the game is still running' }
    New-Item -ItemType Directory -Force $work | Out-Null
    if (-not $Zip) { [Net.ServicePointManager]::SecurityProtocol = 'Tls12'; $u = @(Get-Content "$here\update.txt" | Where-Object { $_.Trim() }); $base = "https://$($u[0].Trim())$($u[1].Trim())"
        Get-File "$base/latest.txt" "$work\latest.txt" 0; $l = (Get-Content "$work\latest.txt" -TotalCount 1).Trim() -split '\s+'; if ($l.Count -lt 3 -or $l[1] -notmatch '^[0-9a-fA-F]{64}$') { throw 'the server gave no usable answer' }
        Log "version $($l[0]), $($l[2]) bytes"; $Zip = "$work\new.zip"; Get-File "$base/ResistanceRecomp.zip" $Zip ([long]$l[2])
        if ((Get-FileHash $Zip -Algorithm SHA256).Hash -ne $l[1]) { throw 'the download is damaged (its checksum differs)' }; Log 'downloaded, checksum right' }
    Say 'Unpacking...' 42; Expand-Archive $Zip "$work\new" -Force; if (-not (Test-Path "$work\new\install.ps1") -or -not (Test-Path "$work\new\files\recomp\rt\main.c")) { throw 'the download does not have the expected files' }
    Say 'Keeping a copy of the version you have...' 45; New-Item -ItemType Directory -Force "$back\recomp" | Out-Null
    foreach ($d in 'recomp\rt', 'tools') { Copy-Item "$here\$d" "$back\$d" -Recurse }; New-Item -ItemType Directory -Force "$back\run" | Out-Null
    Get-ChildItem $here -File | Where-Object { $_.Name -notin 'update_log.txt' } | Copy-Item -Destination $back; Get-ChildItem "$here\recomp" -File | Copy-Item -Destination "$back\recomp"
    foreach ($n in 'resistance.exe', 'image.bin', 'shaders.bin') { Copy-Item "$run\$n" "$back\run" }; $kept = $true
    Say 'Making the new version (usually about a minute)...' 50
    $p = Start-Process powershell -ArgumentList "-NoProfile -NonInteractive -ExecutionPolicy Bypass -File `"$work\new\install.ps1`" -Target `"$here`" -Update -NoShortcut" -WindowStyle Hidden -PassThru -RedirectStandardOutput "$work\out.txt"; $null = $p.Handle; $w = 0
    while (-not $p.HasExited) { Start-Sleep -Milliseconds 100; $w++; $bar.Value = [math]::Min(97, 50 + [int]($w / 15)); [System.Windows.Forms.Application]::DoEvents() }
    Log (Get-Content "$work\out.txt" -Raw); if ($p.ExitCode -ne 0) { throw 'the new version could not be made' }
    $ok = $true; Log 'installed'; Say 'Done. Starting the game...' 100; Start-Sleep -Milliseconds 800
} catch { $why = $_.Exception.Message; Log "FAILED: $why"
    if ($kept) { try { foreach ($d in 'recomp\rt', 'tools') { if (Test-Path "$here\$d") { Remove-Item "$here\$d" -Recurse -Force }; Copy-Item "$back\$d" "$here\$d" -Recurse }; Get-ChildItem $back -File | Copy-Item -Destination $here -Force; Get-ChildItem "$back\recomp" -File | Copy-Item -Destination "$here\recomp" -Force; Copy-Item "$back\run\*" $run -Force; Log 'the version before was put back' } catch { Log "putting back: $($_.Exception.Message)" } }
    $form.Hide(); if (-not $NoStart) { [System.Windows.Forms.MessageBox]::Show("The update did not work: $why.`n`nThe version you had is still here and starts now.", 'Resistance: Burning Skies') | Out-Null } }
$form.Close(); try { if ($work -like '*ResistanceUpdate_*' -and (Test-Path $work)) { Remove-Item $work -Recurse -Force } } catch { }
if (-not $NoStart) { Start-Process $exe -WorkingDirectory $run -WindowStyle Minimized }
if (-not $ok) { exit 1 }; exit 0
