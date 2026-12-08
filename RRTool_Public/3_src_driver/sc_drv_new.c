/* sc_drv_new.c - IOCTL kernel transport, contract-compatible with RRTool.
 *
 * Wire contract (must remain identical to the shipped RRTool binaries):
 *   device  \Device\<seed prefix><hex8(key ^ NA_SEED_SALT)>
 *   key/suffix published in the volatile registry value pair from the seed
 *   IOCTLs  NA_IOCTL_READ / WRITE / BASE / PEB / REGION / ALLOC / BATCH
 *   structs NA_IOCMD / NA_IOBATCH / NA_ITEM / NA_REGION (pack 1, in sc.h)
 *
 * Hardening over the shipped image: no plaintext object names or registry
 * paths in the binary. Every wide string is decoded onto the stack at use
 * time and zeroed after use. No DOS symlink is created.
 */
#include <ntifs.h>
#include "sc.h"

#define POOL_TAG ((ULONG)NA_SEED_POOL_TAG)

#ifndef NA_SEED_REG_FULLPATH
#define NA_SEED_REG_FULLPATH L"\\Registry\\Machine\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\ShellCompatibility"
#endif
#ifndef NA_SEED_VN_KEY
#define NA_SEED_VN_KEY L"WS_19F4"
#endif
#ifndef NA_SEED_VN_IODEV
#define NA_SEED_VN_IODEV L"WS_1B9E"
#endif
#ifndef NA_SEED_DRV_PREFIX
#define NA_SEED_DRV_PREFIX L"\\Driver\\NaDrv"
#endif
#ifndef NA_SEED_DEV_PREFIX
#define NA_SEED_DEV_PREFIX L"\\Device\\NaCF"
#endif

NTSYSAPI PVOID NTAPI PsGetProcessPeb(PEPROCESS Process);
NTSYSAPI PVOID NTAPI PsGetProcessSectionBaseAddress(PEPROCESS Process);
NTKERNELAPI NTSTATUS NTAPI MmCopyVirtualMemory(
    PEPROCESS SourceProcess,
    PVOID SourceAddress,
    PEPROCESS TargetProcess,
    PVOID TargetAddress,
    SIZE_T BufferSize,
    KPROCESSOR_MODE PreviousMode,
    PSIZE_T ReturnSize
);
NTKERNELAPI NTSTATUS NTAPI IoCreateDriver(
    PUNICODE_STRING DriverName,
    PDRIVER_INITIALIZE InitializationFunction
);

/* ---- runtime string tables generated from na_build_seed.h ---- */
#define NA_STR_KEY 0x5F3A9C71UL

static const UCHAR g_enc_REG[200] = { 0x4A,0x85,0x50,0xFE,0x8D,0x88,0xF5,0x8C,0x2D,0x43,0xA7,0xD4,0x09,0x43,0xEB,0x53,0xB2,0x0F,0x93,0x49,0xDE,0x12,0xF3,0xEA,0xB5,0xB0,0x29,0x50,0xDB,0x97,0x9E,0xDD,0x22,0xC0,0x17,0x3C,0x9D,0x8B,0x5E,0x86,0x5D,0xD0,0x1B,0xBE,0x2E,0x3D,0x1E,0xC3,0x50,0x12,0x99,0x11,0x55,0xF2,0x17,0x37,0x78,0x12,0xA1,0x89,0x8F,0x02,0x05,0xDB,0xF0,0xDA,0x88,0xFA,0xB2,0xB4,0x21,0xFD,0xF1,0x38,0x16,0x8B,0xA5,0xF2,0xDB,0xFC,0x38,0x4D,0xB5,0x83,0xAD,0xA4,0x9F,0x3C,0x1E,0x03,0x87,0xD1,0x2C,0x84,0x1E,0x0F,0x91,0x17,0x5F,0x2D,0x61,0x69,0x3C,0x96,0x67,0x6B,0xEC,0x2B,0x41,0x95,0x29,0x74,0xF7,0x73,0xEF,0xF1,0xE8,0x91,0x50,0x7F,0x95,0x6E,0x6F,0xE9,0x87,0x56,0x92,0x4A,0x52,0x74,0x60,0x16,0xA9,0x32,0x46,0x54,0xAA,0xA8,0x72,0x40,0xDC,0x11,0x07,0xF1,0x91,0x68,0x0B,0xB5,0x22,0xA8,0xA6,0xD6,0x71,0xF3,0x8D,0x66,0xF2,0xF6,0x52,0x16,0x12,0xF0,0xA0,0x37,0x82,0x60,0xFF,0x24,0x1B,0xF2,0x47,0x2D,0x29,0xC5,0x6E,0xA2,0x3A,0xA0,0x19,0x49,0xA5,0xD4,0x2C,0xB1,0x07,0xC3,0x9C,0xEA,0xE7,0xF6,0x25,0xE0,0x83,0x98,0xD9,0xBD,0xD0,0xB9,0xB8,0xB2 };
static const UCHAR g_enc_VNK[14] = { 0x41,0x85,0x51,0xFE,0xB7,0x88,0xA0,0x8C,0x71,0x43,0x90,0xD4,0x38,0x43 };
static const UCHAR g_enc_VNI[14] = { 0x41,0x85,0x51,0xFE,0xB7,0x88,0xAA,0x8C,0x75,0x43,0x91,0xD4,0x4B,0x43 };
static const UCHAR g_enc_DRV[28] = { 0x4A,0x85,0x46,0xFE,0x9A,0x88,0xFB,0x8C,0x32,0x43,0xB1,0xD4,0x0F,0x43,0xC5,0x53,0x9F,0x0F,0xF6,0x49,0xAA,0x12,0xC8,0xEA,0x95,0xB0,0x1E,0x50 };
static const UCHAR g_enc_DEV[28] = { 0x4A,0x85,0x46,0xFE,0x8D,0x88,0xE4,0x8C,0x2D,0x43,0xB7,0xD4,0x18,0x43,0xC5,0x53,0x9D,0x0F,0xF8,0x49,0xA0,0x12,0xD4,0xEA,0x8C,0xB0,0x1E,0x50 };

static void NaDecodeW(PWCHAR out, ULONG outCch, const UCHAR* enc, ULONG encLen)
{
    ULONG k = (ULONG)(NA_STR_KEY ^ (ULONG)NA_SEED_SALT);
    ULONG i;
    if (!out || !outCch || !enc || !encLen) return;
    if (encLen % 2 || encLen / 2 + 1 > outCch) return;
    for (i = 0; i < encLen; ++i) {
        k ^= k << 13;
        k ^= k >> 17;
        k ^= k << 5;
        k += 0x9E3779B9UL;
        ((PUCHAR)out)[i] = (UCHAR)(enc[i] ^ (UCHAR)(k ^ (k >> 8) ^ (k >> 16) ^ (k >> 24)));
    }
    out[encLen / 2] = 0;
}

static ULONG          g_key        = 0;
static PDEVICE_OBJECT g_device_obj = NULL;

static VOID NaToHex8(ULONG v, WCHAR* out)
{
    static const WCHAR h[] = L"0123456789ABCDEF";
    for (int i = 7; i >= 0; i--, v >>= 4)
        out[i] = h[v & 0xF];
    out[8] = 0;
}

static PVOID NaNtBaseFromAddr(PVOID addr)
{
    ULONGLONG p = (ULONGLONG)(ULONG_PTR)addr & ~0xFFFULL;
    for (ULONG i = 0; i < 0x4000 && p >= 0x100000; ++i, p -= 0x1000) {
        __try {
            if (*(USHORT*)(ULONG_PTR)p == 0x5A4D) return (PVOID)(ULONG_PTR)p;
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
    return NULL;
}

static VOID NaSpoofThreadStart(PVOID realStart)
{
    PUCHAR eth = (PUCHAR)__readgsqword(0x188);
    PVOID ntBase = NaNtBaseFromAddr((PVOID)(ULONG_PTR)MmCopyVirtualMemory);
    if (!eth || !ntBase || !realStart) return;
    PVOID fake = (PVOID)(ULONG_PTR)MmCopyVirtualMemory;
    for (ULONG off = 0x200; off < 0x900; off += sizeof(PVOID)) {
        __try {
            if (*(PVOID*)(eth + off) == realStart)
                *(PVOID*)(eth + off) = fake;
        } __except (EXCEPTION_EXECUTE_HANDLER) { }
    }
}

static BOOLEAN NaValidUserRange(ULONGLONG addr, SIZE_T sz)
{
    if (sz == 0) return FALSE;
    if (addr < 0x10000ULL || addr >= 0x00007FFFFFFF0000ULL) return FALSE;
    if (addr + sz < addr || addr + sz > 0x00007FFFFFFF0000ULL) return FALSE;
    return TRUE;
}

static ULONGLONG NaProcessDirBase(PEPROCESS proc)
{
    return *(volatile ULONGLONG*)((PUCHAR)proc + 0x28);
}

static NTSTATUS NaReadPhysical(ULONGLONG dirBase, ULONGLONG va, ULONG sz, PVOID out)
{
    if (!dirBase || !sz) return STATUS_INVALID_PARAMETER;

    PUCHAR dst = (PUCHAR)out;
    ULONG remaining = sz;
    while (remaining) {
        ULONGLONG v = va;
        ULONGLONG pml4e = 0, pdpte = 0, pde = 0, pte = 0;
        MM_COPY_ADDRESS src;
        SIZE_T copied = 0;
        ULONG pageOff;
        ULONG chunk;
        ULONGLONG phys;

        ULONGLONG pml4i = (v >> 39) & 0x1FF;
        ULONGLONG pdpti = (v >> 30) & 0x1FF;
        ULONGLONG pdi   = (v >> 21) & 0x1FF;
        ULONGLONG pti   = (v >> 12) & 0x1FF;

        src.PhysicalAddress.QuadPart = (dirBase & ~0xFULL) + pml4i * 8ULL;
        if (!NT_SUCCESS(MmCopyMemory(&pml4e, src, sizeof(pml4e), MM_COPY_MEMORY_PHYSICAL, &copied)) || copied != 8 || !(pml4e & 1))
            return STATUS_UNSUCCESSFUL;

        src.PhysicalAddress.QuadPart = (pml4e & 0x000FFFFFFFFFF000ULL) + pdpti * 8ULL;
        if (!NT_SUCCESS(MmCopyMemory(&pdpte, src, sizeof(pdpte), MM_COPY_MEMORY_PHYSICAL, &copied)) || copied != 8 || !(pdpte & 1))
            return STATUS_UNSUCCESSFUL;
        if (pdpte & 0x80) {
            pageOff = (ULONG)(v & 0x3FFFFFFFULL);
            phys = (pdpte & 0x000FFFFFC0000000ULL) + pageOff;
            chunk = 0x40000000UL - pageOff;
            goto do_copy;
        }

        src.PhysicalAddress.QuadPart = (pdpte & 0x000FFFFFFFFFF000ULL) + pdi * 8ULL;
        if (!NT_SUCCESS(MmCopyMemory(&pde, src, sizeof(pde), MM_COPY_MEMORY_PHYSICAL, &copied)) || copied != 8 || !(pde & 1))
            return STATUS_UNSUCCESSFUL;
        if (pde & 0x80) {
            pageOff = (ULONG)(v & 0x1FFFFFULL);
            phys = (pde & 0x000FFFFFFFE00000ULL) + pageOff;
            chunk = 0x200000UL - pageOff;
            goto do_copy;
        }

        src.PhysicalAddress.QuadPart = (pde & 0x000FFFFFFFFFF000ULL) + pti * 8ULL;
        if (!NT_SUCCESS(MmCopyMemory(&pte, src, sizeof(pte), MM_COPY_MEMORY_PHYSICAL, &copied)) || copied != 8 || !(pte & 1))
            return STATUS_UNSUCCESSFUL;

        pageOff = (ULONG)(v & 0xFFFULL);
        phys = (pte & 0x000FFFFFFFFFF000ULL) + pageOff;
        chunk = 0x1000UL - pageOff;

    do_copy:
        if (chunk > remaining) chunk = remaining;
        src.PhysicalAddress.QuadPart = phys;
        copied = 0;
        if (!NT_SUCCESS(MmCopyMemory(dst, src, chunk, MM_COPY_MEMORY_PHYSICAL, &copied)) || copied != chunk)
            return STATUS_UNSUCCESSFUL;
        dst += chunk;
        va += chunk;
        remaining -= chunk;
    }
    return STATUS_SUCCESS;
}

static NTSTATUS NaRead(ULONG pid, ULONGLONG addr, ULONG sz, PVOID out)
{
    if (!pid || !out || !NaValidUserRange(addr, sz) || sz > NA_MAX_XFER)
        return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    ULONGLONG dirBase = NaProcessDirBase(proc);
    st = NaReadPhysical(dirBase, addr, sz, out);
    if (!NT_SUCCESS(st)) {
        SIZE_T copied = 0;
        st = MmCopyVirtualMemory(proc, (PVOID)(ULONG_PTR)addr,
                                 PsGetCurrentProcess(), out,
                                 (SIZE_T)sz, KernelMode, &copied);
        if (NT_SUCCESS(st) && copied != (SIZE_T)sz)
            st = STATUS_PARTIAL_COPY;
    }

    ObDereferenceObject(proc);
    return st;
}

static NTSTATUS NaWrite(ULONG pid, ULONGLONG addr, ULONG sz, PVOID in)
{
    if (!pid || !in || !NaValidUserRange(addr, sz) || sz > NA_MAX_XFER)
        return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    SIZE_T copied = 0;
    st = MmCopyVirtualMemory(PsGetCurrentProcess(), in,
                             proc, (PVOID)(ULONG_PTR)addr,
                             (SIZE_T)sz, KernelMode, &copied);
    ObDereferenceObject(proc);

    if (NT_SUCCESS(st) && copied == (SIZE_T)sz)
        return STATUS_SUCCESS;
    return NT_SUCCESS(st) ? STATUS_PARTIAL_COPY : st;
}

static NTSTATUS NaBase(ULONG pid, PULONGLONG out)
{
    if (!pid) return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    ULONGLONG base = (ULONGLONG)(ULONG_PTR)PsGetProcessSectionBaseAddress(proc);
    ULONGLONG peb  = (ULONGLONG)(ULONG_PTR)PsGetProcessPeb(proc);
    ObDereferenceObject(proc);

    if (!base && peb)
        return NaRead(pid, peb + 0x10, sizeof(ULONGLONG), out);
    if (!base)
        return STATUS_UNSUCCESSFUL;

    *out = base;
    return STATUS_SUCCESS;
}

static NTSTATUS NaPeb(ULONG pid, PULONGLONG out)
{
    if (!pid) return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    ULONGLONG peb = (ULONGLONG)(ULONG_PTR)PsGetProcessPeb(proc);
    ObDereferenceObject(proc);

    if (!peb) return STATUS_UNSUCCESSFUL;
    *out = peb;
    return STATUS_SUCCESS;
}

static NTSTATUS NaRegion(ULONG pid, ULONGLONG addr, PNA_REGION out)
{
    if (!pid || addr >= 0x00007FFFFFFF0000ULL) return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    HANDLE hProc = NULL;
    st = ObOpenObjectByPointer(proc, OBJ_KERNEL_HANDLE, NULL,
                               PROCESS_ALL_ACCESS, *PsProcessType, KernelMode, &hProc);
    ObDereferenceObject(proc);
    if (!NT_SUCCESS(st)) return st;

    MEMORY_BASIC_INFORMATION mbi;
    RtlZeroMemory(&mbi, sizeof(mbi));
    SIZE_T ret = 0;
    st = ZwQueryVirtualMemory(hProc, (PVOID)(ULONG_PTR)addr,
                              MemoryBasicInformation, &mbi, sizeof(mbi), &ret);
    ZwClose(hProc);

    if (NT_SUCCESS(st)) {
        out->base    = (ULONGLONG)(ULONG_PTR)mbi.BaseAddress;
        out->size    = (ULONGLONG)mbi.RegionSize;
        out->state   = mbi.State;
        out->protect = mbi.Protect;
        out->type    = mbi.Type;
        out->pad     = 0;
    }
    return st;
}

static NTSTATUS NaAlloc(ULONG pid, ULONGLONG sz, ULONG prot, PULONGLONG out)
{
    if (!pid || !sz || sz > 0x2000000ULL) return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    HANDLE hProc = NULL;
    st = ObOpenObjectByPointer(proc, OBJ_KERNEL_HANDLE, NULL,
                               PROCESS_ALL_ACCESS, *PsProcessType, KernelMode, &hProc);
    ObDereferenceObject(proc);
    if (!NT_SUCCESS(st)) return st;

    PVOID base = NULL;
    SIZE_T size = (SIZE_T)sz;
    st = ZwAllocateVirtualMemory(hProc, &base, 0, &size, MEM_COMMIT | MEM_RESERVE, prot);
    ZwClose(hProc);

    if (NT_SUCCESS(st))
        *out = (ULONGLONG)(ULONG_PTR)base;
    return st;
}

static NTSTATUS NaBatchExec(ULONG pid, ULONG count, ULONG total, const NA_ITEM* items, PVOID outBuf)
{
    if (!pid || !count || count > NA_BATCH_MAX || !total || total > NA_MAX_XFER || !items || !outBuf)
        return STATUS_INVALID_PARAMETER;

    PEPROCESS proc = NULL;
    NTSTATUS st = PsLookupProcessByProcessId((HANDLE)(ULONG_PTR)pid, &proc);
    if (!NT_SUCCESS(st)) return st;

    ULONGLONG dirBase = NaProcessDirBase(proc);
    RtlZeroMemory(outBuf, total);

    for (ULONG i = 0; i < count; i++) {
        NA_ITEM it = items[i];
        if (!it.size || (ULONGLONG)it.offset + it.size > total)
            continue;
        if (!NaValidUserRange(it.address, it.size))
            continue;
        NTSTATUS ist = NaReadPhysical(dirBase, it.address, it.size, (PUCHAR)outBuf + it.offset);
        if (!NT_SUCCESS(ist)) {
            SIZE_T copied = 0;
            ist = MmCopyVirtualMemory(proc, (PVOID)(ULONG_PTR)it.address,
                                      PsGetCurrentProcess(), (PUCHAR)outBuf + it.offset,
                                      (SIZE_T)it.size, KernelMode, &copied);
            if (!NT_SUCCESS(ist) || copied != (SIZE_T)it.size)
                RtlZeroMemory((PUCHAR)outBuf + it.offset, it.size);
        }
    }

    ObDereferenceObject(proc);
    return STATUS_SUCCESS;
}

/* ---- IOCTL dispatch ---- */

static NTSTATUS NaDispatchSimple(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED_PARAMETER(dev);
    irp->IoStatus.Status = STATUS_SUCCESS;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS NaDispatch(PDEVICE_OBJECT dev, PIRP irp)
{
    UNREFERENCED_PARAMETER(dev);
    PIO_STACK_LOCATION stk = IoGetCurrentIrpStackLocation(irp);
    ULONG  code   = stk->Parameters.DeviceIoControl.IoControlCode;
    PVOID  sysbuf = irp->AssociatedIrp.SystemBuffer;
    ULONG  inlen  = stk->Parameters.DeviceIoControl.InputBufferLength;
    ULONG  outlen = stk->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS st   = STATUS_INVALID_PARAMETER;
    ULONG  info   = 0;

    __try {
        if (!g_key || !sysbuf) { st = STATUS_INVALID_PARAMETER; goto done; }

        if (code == NA_IOCTL_BATCH) {
            if (inlen < sizeof(NA_IOBATCH)) { st = STATUS_INVALID_PARAMETER; goto done; }
            NA_IOBATCH* req = (NA_IOBATCH*)sysbuf;
            if (req->key != g_key) { st = STATUS_ACCESS_DENIED; goto done; }
            ULONG count = req->count;
            ULONG total = req->total;
            ULONG pid   = req->pid;
            if (!count || count > NA_BATCH_MAX || !total || total > NA_MAX_XFER || total > outlen) {
                st = STATUS_INVALID_PARAMETER;
                goto done;
            }
            NA_ITEM items[NA_BATCH_MAX];
            RtlCopyMemory(items, req->items, count * sizeof(NA_ITEM));
            st = NaBatchExec(pid, count, total, items, sysbuf);
            if (NT_SUCCESS(st)) info = total;
            goto done;
        }

        if (inlen < sizeof(NA_IOCMD)) { st = STATUS_INVALID_PARAMETER; goto done; }
        NA_IOCMD cmd;
        RtlCopyMemory(&cmd, sysbuf, sizeof(cmd));

        if (cmd.key != g_key) { st = STATUS_ACCESS_DENIED; goto done; }

        if (code == NA_IOCTL_READ) {
            if (!cmd.size || cmd.size > NA_MAX_XFER || cmd.size > outlen) {
                st = STATUS_INVALID_PARAMETER; goto done;
            }
            st = NaRead(cmd.pid, cmd.address, cmd.size, sysbuf);
            if (NT_SUCCESS(st)) info = cmd.size;

        } else if (code == NA_IOCTL_WRITE) {
            ULONG doff = sizeof(NA_IOCMD);
            if (!cmd.size || cmd.size > NA_MAX_XFER || doff + cmd.size > inlen) {
                st = STATUS_INVALID_PARAMETER; goto done;
            }
            st = NaWrite(cmd.pid, cmd.address, cmd.size, (PUCHAR)sysbuf + doff);

        } else if (code == NA_IOCTL_BASE) {
            if (outlen < sizeof(ULONGLONG)) { st = STATUS_BUFFER_TOO_SMALL; goto done; }
            ULONGLONG val = 0;
            st = NaBase(cmd.pid, &val);
            if (NT_SUCCESS(st)) { *(ULONGLONG*)sysbuf = val; info = sizeof(ULONGLONG); }

        } else if (code == NA_IOCTL_PEB) {
            if (outlen < sizeof(ULONGLONG)) { st = STATUS_BUFFER_TOO_SMALL; goto done; }
            ULONGLONG val = 0;
            st = NaPeb(cmd.pid, &val);
            if (NT_SUCCESS(st)) { *(ULONGLONG*)sysbuf = val; info = sizeof(ULONGLONG); }

        } else if (code == NA_IOCTL_REGION) {
            if (outlen < sizeof(NA_REGION)) { st = STATUS_BUFFER_TOO_SMALL; goto done; }
            NA_REGION reg;
            RtlZeroMemory(&reg, sizeof(reg));
            st = NaRegion(cmd.pid, cmd.address, &reg);
            if (NT_SUCCESS(st)) { RtlCopyMemory(sysbuf, &reg, sizeof(reg)); info = sizeof(reg); }

        } else if (code == NA_IOCTL_ALLOC) {
            if (outlen < sizeof(ULONGLONG)) { st = STATUS_BUFFER_TOO_SMALL; goto done; }
            ULONGLONG val = 0;
            st = NaAlloc(cmd.pid, cmd.size ? cmd.size : cmd.address, cmd.protect, &val);
            if (NT_SUCCESS(st)) { *(ULONGLONG*)sysbuf = val; info = sizeof(ULONGLONG); }

        } else {
            st = STATUS_INVALID_DEVICE_REQUEST;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        st = STATUS_ACCESS_VIOLATION;
    }

done:
    irp->IoStatus.Status = st;
    irp->IoStatus.Information = info;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    return st;
}

/* ---- initialization ---- */

static NTSTATUS NaInit(PDRIVER_OBJECT driverObject, PUNICODE_STRING regPath)
{
    UNREFERENCED_PARAMETER(regPath);

    WCHAR devBuf[64];
    WCHAR devSuffix[9];
    NaToHex8(g_key ^ (ULONG)NA_SEED_SALT, devSuffix);

    WCHAR devRoot[32];
    NaDecodeW(devRoot, RTL_NUMBER_OF(devRoot), g_enc_DEV, sizeof(g_enc_DEV));
    SIZE_T rootLen = 0;
    while (devRoot[rootLen]) rootLen++;
    if (!rootLen || rootLen + 9 >= RTL_NUMBER_OF(devBuf))
        return STATUS_INVALID_PARAMETER;

    RtlCopyMemory(devBuf, devRoot, rootLen * sizeof(WCHAR));
    RtlCopyMemory(devBuf + rootLen, devSuffix, 9 * sizeof(WCHAR));
    RtlSecureZeroMemory(devRoot, sizeof(devRoot));

    UNICODE_STRING devName;
    RtlInitUnicodeString(&devName, devBuf);

    PDEVICE_OBJECT device = NULL;
    NTSTATUS st = IoCreateDevice(driverObject, 0, &devName,
                                  FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN,
                                  FALSE, &device);
    RtlSecureZeroMemory(devBuf, sizeof(devBuf));
    if (!NT_SUCCESS(st) || !device) {
        RtlSecureZeroMemory(devSuffix, sizeof(devSuffix));
        return st;
    }

    device->Flags |= DO_BUFFERED_IO;
    device->Flags &= ~DO_DEVICE_INITIALIZING;

    driverObject->MajorFunction[IRP_MJ_CREATE]         = NaDispatchSimple;
    driverObject->MajorFunction[IRP_MJ_CLOSE]          = NaDispatchSimple;
    driverObject->MajorFunction[IRP_MJ_CLEANUP]        = NaDispatchSimple;
    driverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL] = NaDispatch;

    g_device_obj = device;

    WCHAR regBuf[128];
    WCHAR vnKey[16];
    WCHAR vnDev[16];
    NaDecodeW(regBuf, RTL_NUMBER_OF(regBuf), g_enc_REG, sizeof(g_enc_REG));
    NaDecodeW(vnKey, RTL_NUMBER_OF(vnKey), g_enc_VNK, sizeof(g_enc_VNK));
    NaDecodeW(vnDev, RTL_NUMBER_OF(vnDev), g_enc_VNI, sizeof(g_enc_VNI));

    UNICODE_STRING rp;
    RtlInitUnicodeString(&rp, regBuf);
    OBJECT_ATTRIBUTES roa;
    InitializeObjectAttributes(&roa, &rp, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    HANDLE hk = NULL;
    ULONG disp = 0;
    if (NT_SUCCESS(ZwCreateKey(&hk, KEY_ALL_ACCESS, &roa, 0, NULL, REG_OPTION_VOLATILE, &disp))) {
        UNICODE_STRING vn;
        RtlInitUnicodeString(&vn, vnKey);
        ZwSetValueKey(hk, &vn, 0, REG_DWORD, &g_key, sizeof(g_key));
        RtlInitUnicodeString(&vn, vnDev);
        ZwSetValueKey(hk, &vn, 0, REG_SZ, devSuffix, 9 * sizeof(WCHAR));
        ZwClose(hk);
    }
    RtlSecureZeroMemory(regBuf, sizeof(regBuf));
    RtlSecureZeroMemory(vnKey, sizeof(vnKey));
    RtlSecureZeroMemory(vnDev, sizeof(vnDev));
    RtlSecureZeroMemory(devSuffix, sizeof(devSuffix));

    return STATUS_SUCCESS;
}

static VOID NaBootstrap(PVOID ctx)
{
    UNREFERENCED_PARAMETER(ctx);
    NaSpoofThreadStart((PVOID)NaBootstrap);

    LARGE_INTEGER tick;
    KeQueryTickCount(&tick);
    g_key = (ULONG)(tick.LowPart ^ (ULONG)NA_SEED_XOR_KEY ^ (ULONG)(ULONG_PTR)NaBootstrap ^ (ULONG)(ULONG_PTR)&tick);
    if (!g_key) g_key = (ULONG)(NA_SEED_XOR_KEY ^ 0xA5A55A5AUL);

    WCHAR drvRoot[32];
    NaDecodeW(drvRoot, RTL_NUMBER_OF(drvRoot), g_enc_DRV, sizeof(g_enc_DRV));
    SIZE_T len = 0;
    while (drvRoot[len]) len++;

    NTSTATUS st = STATUS_OBJECT_NAME_COLLISION;
    for (ULONG attempt = 0; attempt < 16 && st == STATUS_OBJECT_NAME_COLLISION; attempt++) {
        WCHAR drvBuf[48];
        WCHAR drvHex[9];
        NaToHex8(g_key ^ attempt, drvHex);
        if (!len || len + 9 >= RTL_NUMBER_OF(drvBuf)) break;
        RtlCopyMemory(drvBuf, drvRoot, len * sizeof(WCHAR));
        RtlCopyMemory(drvBuf + len, drvHex, 9 * sizeof(WCHAR));

        UNICODE_STRING drvName;
        RtlInitUnicodeString(&drvName, drvBuf);
        st = IoCreateDriver(&drvName, NaInit);
        RtlSecureZeroMemory(drvBuf, sizeof(drvBuf));
        if (st == STATUS_OBJECT_NAME_COLLISION)
            g_key ^= 0x9E3779B9UL;
    }
    RtlSecureZeroMemory(drvRoot, sizeof(drvRoot));

    PsTerminateSystemThread(STATUS_SUCCESS);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    UNREFERENCED_PARAMETER(drv);
    UNREFERENCED_PARAMETER(reg);

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    HANDLE hThread = NULL;
    NTSTATUS st = PsCreateSystemThread(&hThread, THREAD_ALL_ACCESS, &oa,
                                       NULL, NULL, NaBootstrap, NULL);
    if (NT_SUCCESS(st)) {
        PETHREAD sth = NULL;
        if (NT_SUCCESS(ObReferenceObjectByHandle(hThread, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID*)&sth, NULL)) && sth) {
            PUCHAR eth = (PUCHAR)sth;
            PVOID fake = (PVOID)(ULONG_PTR)MmCopyVirtualMemory;
            for (ULONG off = 0x200; off < 0x900; off += sizeof(PVOID)) {
                __try {
                    if (*(PVOID*)(eth + off) == (PVOID)NaBootstrap)
                        *(PVOID*)(eth + off) = fake;
                } __except (EXCEPTION_EXECUTE_HANDLER) { }
            }
            ObDereferenceObject(sth);
        }
        ZwClose(hThread);
    }
    return STATUS_SUCCESS;
}
