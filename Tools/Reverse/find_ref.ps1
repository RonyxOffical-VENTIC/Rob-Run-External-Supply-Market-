$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
# Let's find where 'local_identity' string address is used in .text section
$strOff = [System.Text.Encoding]::ASCII.GetString($b).IndexOf('local_identity')
Write-Host "String offset: 0x$($strOff.ToString('X'))"
# String RVA: in .rdata, offset - 0x7A000 + 0x7B000
$strRva = $strOff - 0x7A000 + 0x7B000
Write-Host "String RVA: 0x$($strRva.ToString('X'))"

# Search for references in .text (Raw: 0x400 to 0x7A000)
# lea reg, [rip + disp32] -> disp32 = strRva - (instrRva + 7)
for ($i = 0x400; $i -lt 0x7A000 - 4; $i++) {
    $disp = [BitConverter]::ToInt32($b, $i)
    $curRva = $i - 0x400 + 0x1000
    if ($curRva + 4 + $disp -eq $strRva) {
        Write-Host "Found RIP-relative ref at file offset 0x$($i.ToString('X')) RVA 0x$($curRva.ToString('X'))"
        # Print surrounding 32 bytes
        $h = [BitConverter]::ToString($b, $i - 4, 40)
        Write-Host "Context: $h"
    }
}
