#ifndef NA_BUILD_SEED_H
#define NA_BUILD_SEED_H

/* Per-build polymorphism seed. Regenerated for signature diversity. */
#define NA_SEED_POOL_TAG   0xE46E9026UL
#define NA_SEED_XOR_KEY    0x9D921F69UL
#define NA_SEED_SALT       0x19F0FF39UL

#define NA_SEED_CMD_READ   0x223E9E54UL
#define NA_SEED_CMD_WRITE  0x4D10763DUL
#define NA_SEED_CMD_BASE   0xA4445ADDUL
#define NA_SEED_CMD_PEB    0x0A6C69D3UL
#define NA_SEED_CMD_REGION 0x14B087ABUL
#define NA_SEED_CMD_BATCH  0x61448305UL
#define NA_SEED_CMD_ALLOC  0x3DA27591UL

/* Per-build randomized IOCTL device type and function base. */
#define NA_SEED_IOCTL_DEVTYPE 0xD081UL
#define NA_SEED_IOCTL_FN_BASE 0x0DB2UL

/* Volatile registry value names (wide, no backslashes). */
#define NA_SEED_VN_KEY   L"WS_25DE"
#define NA_SEED_VN_SHM   L"WS_9C97"
#define NA_SEED_VN_IODEV L"WS_81E6"

/* HKLM subkey (client) and full kernel path must match. */
#define NA_SEED_REG_SUBKEY   L"SYSTEM\\CurrentControlSet\\Control\\WMI\\Security\\61e76d2b-d0ad-4b0e-9ffd-0434d3cd27fd"
#define NA_SEED_REG_FULLPATH L"\\Registry\\Machine\\SYSTEM\\CurrentControlSet\\Control\\WMI\\Security\\61e76d2b-d0ad-4b0e-9ffd-0434d3cd27fd"

/* Randomized driver and device object prefixes (no DOS symlink). */
#define NA_SEED_DRV_PREFIX L"\\Driver\\T99ZC_"
#define NA_SEED_DEV_PREFIX L"\\Device\\V73FZ_"

/* Shared section name prefix inside \BaseNamedObjects\ (ASCII chars only). */
#define NA_SEED_BNO_PREFIX L"\\BaseNamedObjects\\Global\\BXSM_"
/* Usermode OpenFileMappingW prefix (maps under \BaseNamedObjects\). */
#define NA_SEED_UM_PREFIX  L"Global\\BXSM_"

#endif /* NA_BUILD_SEED_H */