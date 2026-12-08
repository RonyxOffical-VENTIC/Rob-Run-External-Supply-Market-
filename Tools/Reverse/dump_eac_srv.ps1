$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EACServer.exe')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$matches = [System.Text.RegularExpressions.Regex]::Matches($s, '[a-zA-Z0-9_\-\./]{4,}')
foreach ($m in $matches) {
    if ($m.Value -match 'anticheat|eac|epic|token|auth|session|packet|user|login|challenge') {
        Write-Host $m.Value
    }
}
