# Starts the port for a timed test and shows the log. runtest.ps1 [seconds]
param([int]$Sec = 15, [int]$Tail = 70, [string]$Exe = "resistance")
$r = "$PSScriptRoot\test"; "$Sec" | Set-Content "$r\timelimit.txt" -Encoding ascii -NoNewline
$p = Start-Process "$r\$Exe.exe" -WorkingDirectory $r -PassThru -WindowStyle Hidden; $null = $p.Handle
if (-not $p.WaitForExit(($Sec + 10) * 1000)) { $p.Kill(); 'killed' }
"exit code 0x{0:X}" -f $p.ExitCode; $l = @(Get-Content "$r\resistance.log"); "$($l.Count) lines"
if ($l.Count -le $Tail + 40) { $l } else { $l[0..39]; '   ...'; $l[-$Tail..-1] }
