$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EACServer.exe')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$idx = $s.IndexOf('CopyIdToken')
Write-Host "Index in EACServer: $idx"
if ($idx -ge 0) {
    Write-Host $s.Substring($idx - 100, 300)
}
