$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
$s = [System.Text.Encoding]::ASCII.GetString($b)
Write-Host $s.Substring(658000, 3000)
