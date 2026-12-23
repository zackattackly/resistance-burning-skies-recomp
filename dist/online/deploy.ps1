# Puts the online play server on Cloudflare (run after cloudflare_login.ps1). The first time it makes the key (secret.json) and online.txt, which the installer carries.
Push-Location $PSScriptRoot; try {
    if (-not (Test-Path secret.json)) { $b = New-Object byte[] 16; [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($b); $k = -join ($b | ForEach-Object { $_.ToString('x2') }); Set-Content secret.json "{`"KEY`":`"$k`"}" -Encoding ascii
        $h = (Get-Content ..\update.txt -TotalCount 1).Trim() -replace '^resistance-recomp-updates', 'resistance-recomp-online'; Set-Content ..\online.txt $h, "/$k" -Encoding ascii; Copy-Item ..\online.txt ..\..\online.txt }
    npx --yes wrangler@4 deploy --secrets-file secret.json; "ONLINE DEPLOY RESULT: exit $LASTEXITCODE"
} finally { Pop-Location }
