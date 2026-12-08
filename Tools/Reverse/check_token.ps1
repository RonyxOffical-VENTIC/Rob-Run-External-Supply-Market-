$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
$s = [System.Text.Encoding]::ASCII.GetString($b)
$idx = $s.IndexOf('DummyEOS_Connect_CopyIdToken')
if ($idx -ge 0) {
    Write-Host $s.Substring($idx - 100, 500)
}
