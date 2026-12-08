$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$i = 0
while (($i = $s.IndexOf('local_identity', $i)) -ge 0) {
    Write-Host "=== MATCH AT $i ==="
    $start = [Math]::Max(0, $i - 150)
    $len = [Math]::Min($s.Length - $start, 500)
    Write-Host $s.Substring($start, $len)
    $i += 15
}
