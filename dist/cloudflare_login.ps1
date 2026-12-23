# Opens Cloudflare's approval page (again when it runs out, at most 4 times), then puts the packed version on the update server.
Set-Location "$PSScriptRoot\updates"; $ok = $false
for ($i = 1; $i -le 4 -and -not $ok; $i++) { "LOGIN TRY $i"; npx --yes wrangler@4 login; $ok = $LASTEXITCODE -eq 0 }
if (-not $ok) { 'LOGIN RESULT: not approved'; exit 1 }
'LOGIN RESULT: approved'; npx --yes wrangler@4 deploy --secrets-file secret.json; "DEPLOY RESULT: exit $LASTEXITCODE"
