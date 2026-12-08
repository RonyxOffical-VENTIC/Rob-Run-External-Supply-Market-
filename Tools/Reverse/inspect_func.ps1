$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
# Let's inspect bytes at 0xCC00 to 0xD200
# And look for strings referenced in that function
$strings = [System.Text.Encoding]::ASCII.GetString($b)
# In 0xCC00 to 0xD200, find any relative references to strings in .rdata (0x7A000+)
Write-Host "File size: $($b.Length)"
