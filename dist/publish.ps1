# Publishes a new version: packs it, puts it on the update server (Cloudflare) and on the private GitHub as a release. Use: publish.ps1 0.2.0 "What is new"
param([Parameter(Mandatory)][string]$Version, [string]$Notes = ''); $ErrorActionPreference = 'Stop'; $r = Split-Path $PSScriptRoot
& "$PSScriptRoot\make_dist.ps1" -Version $Version
Push-Location "$PSScriptRoot\updates"; try { npx --yes wrangler@4 deploy --secrets-file secret.json; if ($LASTEXITCODE) { throw 'Cloudflare did not take it' } } finally { Pop-Location }
Push-Location $r; try { git add -A; git commit -m "v$Version $Notes"; git push; gh release create "v$Version" "$PSScriptRoot\out\ResistanceRecomp.zip" --title "v$Version" --notes "$Notes"; if ($LASTEXITCODE) { throw 'the GitHub release was not made' } } finally { Pop-Location }
