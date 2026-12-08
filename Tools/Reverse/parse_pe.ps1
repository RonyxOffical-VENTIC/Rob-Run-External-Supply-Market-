$b = [System.IO.File]::ReadAllBytes('C:\Users\TaySt\Documents\Rob Run Stuff\robruneacemulator\eac-emulator\EOSSDK-Win64-Shipping.dll')
# In PE header, find .text section
# RVA 0000D800 -> file offset is 0x0000CC00 or similar
# Let's search for DummyEOS_Connect_CopyIdToken or disassemble around RVA 0xD800
# File offset for section with VirtualAddress 0x1000 and PointerToRawData 0x400:
# Offset = 0xD800 - VirtualAddress + PointerToRawData
# Let's verify PE section headers:
$e_lfanew = [BitConverter]::ToInt32($b, 0x3C)
$numSections = [BitConverter]::ToInt16($b, $e_lfanew + 6)
$optHeaderSize = [BitConverter]::ToInt16($b, $e_lfanew + 20)
$secStart = $e_lfanew + 24 + $optHeaderSize

for ($i = 0; $i -lt $numSections; $i++) {
    $sec = $secStart + $i * 40
    $name = [System.Text.Encoding]::ASCII.GetString($b, $sec, 8).TrimEnd("`0")
    $vsz = [BitConverter]::ToInt32($b, $sec + 8)
    $va = [BitConverter]::ToInt32($b, $sec + 12)
    $rsz = [BitConverter]::ToInt32($b, $sec + 16)
    $raw = [BitConverter]::ToInt32($b, $sec + 20)
    Write-Host "$name VA=0x$($va.ToString('X')) Raw=0x$($raw.ToString('X')) Vsz=0x$($vsz.ToString('X'))"
    if (0xD800 -ge $va -and 0xD800 -lt ($va + $vsz)) {
        $fileOff = 0xD800 - $va + $raw
        Write-Host "Found RVA 0xD800 at file offset 0x$($fileOff.ToString('X'))"
        # Print next 64 bytes in hex
        $hex = [BitConverter]::ToString($b, $fileOff, 64)
        Write-Host "Bytes: $hex"
    }
}
