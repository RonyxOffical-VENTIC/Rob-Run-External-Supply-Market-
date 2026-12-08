$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EACServer.exe')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$idx = $s.IndexOf('IdToken')
Write-Host "Index in EACServer: $idx"
$idx2 = $s.IndexOf('id_token')
Write-Host "Index in EACServer (id_token): $idx2"
$idx3 = $s.IndexOf('token')
Write-Host "Index in EACServer (token): $idx3"
$m = [System.Text.RegularExpressions.Regex]::Matches($s, '[a-zA-Z0-9_]{3,30}token[a-zA-Z0-9_]{0,30}', [System.Text.RegularExpressions.RegexOptions]::IgnoreCase)
$m | ForEach-Object { $_.Value } | Sort-Object -Unique
