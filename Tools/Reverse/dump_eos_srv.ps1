$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EACServer.exe')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$matches = [System.Text.RegularExpressions.Regex]::Matches($s, 'EOS_[A-Za-z0-9_]+')
$matches | ForEach-Object { $_.Value } | Sort-Object -Unique
