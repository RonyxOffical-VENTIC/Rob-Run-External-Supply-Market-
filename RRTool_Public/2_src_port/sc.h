#ifndef SC_H
#define SC_H

/* Shared driver<->usermode protocol. Include OS headers before this file:
 *   kernel: <ntifs.h> or <ntddk.h>
 *   user:   <windows.h> <winternl.h>
 */

#if defined(__has_include)
#  if __has_include("na_build_seed.h")
#    include "na_build_seed.h"
#  endif
#else
#  include "na_build_seed.h"
#endif

#ifndef NA_SEED_POOL_TAG
#define NA_SEED_POOL_TAG   0x70574353UL /* 'pWCS' fallback */
#endif
#ifndef NA_SEED_XOR_KEY
#define NA_SEED_XOR_KEY    0xC3A7F519UL
#endif
#ifndef NA_SEED_SALT
#define NA_SEED_SALT       0x91B4F3E7UL
#endif

#ifndef NA_SEED_CMD_READ
#define NA_SEED_CMD_READ   1UL
#endif
#ifndef NA_SEED_CMD_WRITE
#define NA_SEED_CMD_WRITE  2UL
#endif
#ifndef NA_SEED_CMD_BASE
#define NA_SEED_CMD_BASE   3UL
#endif
#ifndef NA_SEED_CMD_PEB
#define NA_SEED_CMD_PEB    4UL
#endif
#ifndef NA_SEED_CMD_REGION
#define NA_SEED_CMD_REGION 5UL
#endif
#ifndef NA_SEED_CMD_BATCH
#define NA_SEED_CMD_BATCH  6UL
#endif
#ifndef NA_SEED_CMD_ALLOC
#define NA_SEED_CMD_ALLOC  7UL
#endif

#define NA_CMD_READ   NA_SEED_CMD_READ
#define NA_CMD_WRITE  NA_SEED_CMD_WRITE
#define NA_CMD_BASE   NA_SEED_CMD_BASE
#define NA_CMD_PEB    NA_SEED_CMD_PEB
#define NA_CMD_REGION NA_SEED_CMD_REGION
#define NA_CMD_BATCH  NA_SEED_CMD_BATCH
#define NA_CMD_ALLOC  NA_SEED_CMD_ALLOC

#define NA_MAX_XFER  0x10000UL
#define NA_BATCH_MAX 64UL

#ifndef NA_SEED_IOCTL_DEVTYPE
#define NA_SEED_IOCTL_DEVTYPE 0x803BUL
#endif
#ifndef NA_SEED_IOCTL_FN_BASE
#define NA_SEED_IOCTL_FN_BASE 0x0901UL
#endif

/* METHOD_BUFFERED (0), FILE_ANY_ACCESS (0), randomized DeviceType + Function */
#define NA_MKCTL(off) ((ULONG)(((ULONG)(NA_SEED_IOCTL_DEVTYPE) << 16) | (0UL << 14) | (((ULONG)(NA_SEED_IOCTL_FN_BASE) + (ULONG)(off)) << 2) | 0UL))
#define NA_IOCTL_READ    NA_MKCTL(0)
#define NA_IOCTL_WRITE   NA_MKCTL(1)
#define NA_IOCTL_BASE    NA_MKCTL(2)
#define NA_IOCTL_PEB     NA_MKCTL(3)
#define NA_IOCTL_REGION  NA_MKCTL(4)
#define NA_IOCTL_ALLOC   NA_MKCTL(5)
#define NA_IOCTL_BATCH   NA_MKCTL(6)

/* Lightweight data obfuscation for SHM payloads. Not cryptographic; breaks
 * trivial memory-pattern signatures and passive dumps of the shared section. */
static __inline void NaXorBuf(void* buf, unsigned long len, unsigned long key)
{
    unsigned char* p = (unsigned char*)buf;
    unsigned long k = key ^ NA_SEED_SALT;
    unsigned long i;
    if (!p || !len) return;
    for (i = 0; i < len; ++i) {
        k ^= k << 13;
        k ^= k >> 17;
        k ^= k << 5;
        k += 0x9E3779B9UL;
        p[i] ^= (unsigned char)(k ^ (k >> 8) ^ (k >> 16) ^ (k >> 24));
    }
}

#pragma pack(push, 1)

typedef struct _NA_ITEM {
    ULONGLONG address;
    ULONG     offset;
    ULONG     size;
} NA_ITEM, *PNA_ITEM;

typedef struct _NA_REGION {
    ULONGLONG base;
    ULONGLONG size;
    ULONG     state;
    ULONG     protect;
    ULONG     type;
    ULONG     pad;
} NA_REGION, *PNA_REGION;

typedef struct _NA_SHM {
    volatile LONG seq;
    volatile LONG seq_out;
    ULONG         key;
    ULONG         cmd;
    ULONG         pid;
    ULONG         size;
    ULONGLONG     address;
    ULONG         protect;
    ULONG         count;
    ULONG         total;
    NTSTATUS      status;
    ULONG         pad;
    NA_REGION     region;
    NA_ITEM       items[NA_BATCH_MAX];
    UCHAR         data[NA_MAX_XFER];
} NA_SHM, *PNA_SHM;

typedef struct _NA_IOCMD {
    ULONG     key;
    ULONG     pid;
    ULONGLONG address;
    ULONG     size;
    ULONG     protect;
} NA_IOCMD;

typedef struct _NA_IOBATCH {
    ULONG   key;
    ULONG   pid;
    ULONG   count;
    ULONG   total;
    NA_ITEM items[NA_BATCH_MAX];
} NA_IOBATCH;

#pragma pack(pop)

#endif /* SC_H */

