$ErrorActionPreference = 'Stop'
$rng = [System.Security.Cryptography.RandomNumberGenerator]::Create()
function Get-U32 { $b = New-Object byte[] 4; $rng.GetBytes($b); [BitConverter]::ToUInt32($b,0) }
function Get-Hex8 { '{0:X8}' -f (Get-U32) }
function Get-Tag([int]$len=4) {
  $chars = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789'
  $s = ''
  for($i=0;$i -lt $len;$i++){ $s += $chars[(Get-Random -Minimum 0 -Maximum $chars.Length)] }
  $s
}
$guid = [guid]::NewGuid().ToString()
$tag  = Get-Tag 4
$tagD = Get-Tag 5
$tagV = Get-Tag 5
$pool = '0x{0:X8}UL' -f (Get-U32)
$xork = '0x{0:X8}UL' -f (Get-U32)
$salt = '0x{0:X8}UL' -f (Get-U32)
$cmds = 1..7 | ForEach-Object { '0x{0:X8}UL' -f (Get-U32) }
$vnk  = 'WS_' + (Get-Hex8).Substring(0,4)
$vns  = 'WS_' + (Get-Hex8).Substring(0,4)
$vni  = 'WS_' + (Get-Hex8).Substring(0,4)
$devType = '0x{0:X4}UL' -f (Get-Random -Minimum 0x8000 -Maximum 0xEF00)
$fnBase  = '0x{0:X4}UL' -f (Get-Random -Minimum 0x0810 -Maximum 0x0F80)
$sub  = "SYSTEM\CurrentControlSet\Control\WMI\Security\$guid"
$full = "\Registry\Machine\$sub"
$bno  = "\BaseNamedObjects\Global\$tag`_"
$um   = "Global\$tag`_"
$drvP = "\Driver\$tagD`_"
$devP = "\Device\$tagV`_"

$content = @"
#ifndef NA_BUILD_SEED_H
#define NA_BUILD_SEED_H

/* Per-build polymorphism seed. Regenerated for signature diversity. */
#define NA_SEED_POOL_TAG   $pool
#define NA_SEED_XOR_KEY    $xork
#define NA_SEED_SALT       $salt

#define NA_SEED_CMD_READ   $($cmds[0])
#define NA_SEED_CMD_WRITE  $($cmds[1])
#define NA_SEED_CMD_BASE   $($cmds[2])
#define NA_SEED_CMD_PEB    $($cmds[3])
#define NA_SEED_CMD_REGION $($cmds[4])
#define NA_SEED_CMD_BATCH  $($cmds[5])
#define NA_SEED_CMD_ALLOC  $($cmds[6])

/* Per-build randomized IOCTL device type and function base. */
#define NA_SEED_IOCTL_DEVTYPE $devType
#define NA_SEED_IOCTL_FN_BASE $fnBase

/* Volatile registry value names (wide, no backslashes). */
#define NA_SEED_VN_KEY   L"$vnk"
#define NA_SEED_VN_SHM   L"$vns"
#define NA_SEED_VN_IODEV L"$vni"

/* HKLM subkey (client) and full kernel path must match. */
#define NA_SEED_REG_SUBKEY   L"$($sub.Replace('\','\\'))"
#define NA_SEED_REG_FULLPATH L"$($full.Replace('\','\\'))"

/* Randomized driver and device object prefixes (no DOS symlink). */
#define NA_SEED_DRV_PREFIX L"$($drvP.Replace('\','\\'))"
#define NA_SEED_DEV_PREFIX L"$($devP.Replace('\','\\'))"

/* Shared section name prefix inside \BaseNamedObjects\ (ASCII chars only). */
#define NA_SEED_BNO_PREFIX L"$($bno.Replace('\','\\'))"
/* Usermode OpenFileMappingW prefix (maps under \BaseNamedObjects\). */
#define NA_SEED_UM_PREFIX  L"$($um.Replace('\','\\'))"

#endif /* NA_BUILD_SEED_H */
"@

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$targets = @(
  (Join-Path $root 'na_build_seed.h'),
  (Join-Path $root '..\2_src_port\na_build_seed.h')
)
foreach($t in $targets){
  [System.IO.File]::WriteAllText($t, $content, [System.Text.Encoding]::ASCII)
}
Write-Output "seed_ok"