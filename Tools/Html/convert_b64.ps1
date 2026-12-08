$path = "C:\Users\TaySt\Downloads\RRTool\RRTool_Public\2_src_port\prestige_xmas_logo.png"
$bytes = [System.IO.File]::ReadAllBytes($path)
$b64 = [System.Convert]::ToBase64String($bytes)
[System.IO.File]::WriteAllText("C:\Users\TaySt\Downloads\RRTool\RRTool_Public\2_src_port\logo_b64.txt", $b64)
Write-Host "Success: Length is $($b64.Length)"
