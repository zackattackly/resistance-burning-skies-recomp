# Compiles the translated game code (gen\*.c) to obj\*.o, several files at a time. Only changed files are rebuilt.
param([int]$Jobs = 12, [string]$Opt = '-O1', [string]$Obj = 'obj', [string]$More = '')
$here = $PSScriptRoot; $clang = 'C:\Program Files\LLVM\bin\clang.exe'
New-Item -ItemType Directory -Force "$here\$Obj" | Out-Null
$flags = @('--target=x86_64-pc-windows-msvc', $Opt, '-march=x86-64-v3', '-ffp-contract=off', '-fno-fast-math', '-fwrapv', '-fno-strict-aliasing', '-ffreestanding', '-fno-stack-protector',
  '-mno-stack-arg-probe', '-w', '-ferror-limit=5', "-I`"$here`"", '-c'); if ($More) { $flags += $More }
$hdr = (Get-Item "$here\guest.h").LastWriteTime
$todo = @(Get-ChildItem "$here\gen\*.c" | Where-Object { $o = "$here\$Obj\$($_.BaseName).o"; -not (Test-Path $o) -or (Get-Item $o).LastWriteTime -lt $_.LastWriteTime -or (Get-Item $o).LastWriteTime -lt $hdr } | Sort-Object Length -Descending)
$t = Get-Date; $run = @(); $fail = 0; $i = 0
while ($i -lt $todo.Count -or $run.Count) {
  while ($run.Count -lt $Jobs -and $i -lt $todo.Count) {
    $f = $todo[$i++]; $b = $f.BaseName
    $p = Start-Process $clang -ArgumentList ($flags + @("`"$($f.FullName)`"", '-o', "`"$here\$Obj\$b.o`"")) -NoNewWindow -PassThru -RedirectStandardError "$here\$Obj\$b.err"
    $null = $p.Handle; $run += [pscustomobject]@{ P = $p; B = $b }
  }
  Start-Sleep -Milliseconds 200
  foreach ($r in @($run | Where-Object { $_.P.HasExited })) {
    if ($r.P.ExitCode) { $fail++; "FAILED $($r.B)"; if ($fail -le 3) { Get-Content "$here\$Obj\$($r.B).err" -TotalCount 12 } }
    $run = @($run | Where-Object { $_ -ne $r })
  }
}
"{0} files compiled, {1} failed, {2:N0} s, objects {3:N0} MB" -f $todo.Count, $fail, ((Get-Date) - $t).TotalSeconds, ((Get-ChildItem "$here\$Obj\*.o" | Measure-Object Length -Sum).Sum / 1MB)
if ($fail) { exit 1 }
