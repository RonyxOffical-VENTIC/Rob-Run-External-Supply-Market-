/* rr_mem.c - Lock-free pure IOCTL memory reader for ROB RUN (UD).
 *
 * Connects directly to \Device\NaCF<suffix> via NtCreateFile (no DOS symlink)
 * using the session key + suffix published in the volatile registry key.
 * All reads/writes/batches go straight through NtDeviceIoControlFile in parallel
 * with zero usermode spinning and zero global lock contention.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "rr_mem.h"
#include "sc.h"

#ifndef NA_SEED_VN_IODEV
#define NA_SEED_VN_IODEV L"WS_1B9E"
#endif
#ifndef NA_SEED_DEV_PREFIX
#define NA_SEED_DEV_PREFIX L"\\Device\\NaCF"
#endif

typedef NTSTATUS (WINAPI* fNtCF)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK,
                                 PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
typedef NTSTATUS (WINAPI* fNtDIOC)(HANDLE, HANDLE, PIO_APC_ROUTINE, PVOID, PIO_STATUS_BLOCK,
                                   ULONG, PVOID, ULONG, PVOID, ULONG);

static HANDLE           g_iodev  = NULL;
static ULONG            g_iokey  = 0;
static fNtDIOC          g_ntdioc = NULL;
static SRWLOCK          g_io_lock = SRWLOCK_INIT;
static INIT_ONCE        g_open_once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION g_open_lock;

static __declspec(thread) int g_ok = 0;
static uint64_t g_peb = 0;
uint32_t g_rr_pid = 0;

static volatile LONG g_calls = 0;
static volatile LONG g_bytes = 0;

long rr_stat_calls(void) { return (long)g_calls; }
long rr_stat_bytes(void) { return (long)g_bytes; }
void rr_stat_reset(void) { InterlockedExchange(&g_calls, 0); InterlockedExchange(&g_bytes, 0); }

static BOOL CALLBACK init_open_lock_cb(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&g_open_lock);
    return TRUE;
}

static void lock_open(void) {
    InitOnceExecuteOnce(&g_open_once, init_open_lock_cb, NULL, NULL);
    EnterCriticalSection(&g_open_lock);
}

static void unlock_open(void) {
    LeaveCriticalSection(&g_open_lock);
}

static int verify_live_unlocked(void) {
    if (!g_iodev || !g_iokey || !g_ntdioc) return 0;
    volatile uint32_t probe = 0x5A5A1234u;
    uint32_t got = 0;
    NA_IOCMD cmd = { g_iokey, GetCurrentProcessId(), (ULONGLONG)(uintptr_t)&probe, sizeof(probe), 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_READ,
                           &cmd, (ULONG)sizeof(cmd), &got, (ULONG)sizeof(got));
    return (st >= 0 && ios.Information == sizeof(got) && got == probe) ? 1 : 0;
}

static int ioctl_open_device_unlocked(void) {
    HMODULE nd = GetModuleHandleW(L"ntdll.dll");
    fNtCF pCF = nd ? (fNtCF)GetProcAddress(nd, "NtCreateFile") : NULL;
    fNtDIOC pDIOC = nd ? (fNtDIOC)GetProcAddress(nd, "NtDeviceIoControlFile") : NULL;
    if (!pCF || !pDIOC) return 0;

    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, NA_SEED_REG_SUBKEY, 0,
                      KEY_READ | KEY_WOW64_64KEY, &hk) != ERROR_SUCCESS || !hk)
        return 0;

    WCHAR suffix[16] = {0};
    DWORD key = 0, keySz = sizeof(key), suffSz = sizeof(suffix), ty = 0, sty = 0;
    LONG r1 = RegQueryValueExW(hk, NA_SEED_VN_KEY,   NULL, &ty,  (LPBYTE)&key,   &keySz);
    LONG r2 = RegQueryValueExW(hk, NA_SEED_VN_IODEV, NULL, &sty, (LPBYTE)suffix, &suffSz);
    RegCloseKey(hk);

    if (r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS || !key || !suffix[0]) return 0;

    WCHAR devpath[64];
    const WCHAR pfx[] = NA_SEED_DEV_PREFIX;
    int i = 0;
    for (; pfx[i]; i++) devpath[i] = pfx[i];
    for (int j = 0; suffix[j] && i < 60; j++, i++) devpath[i] = suffix[j];
    devpath[i] = 0;

    UNICODE_STRING un;
    un.Buffer = devpath;
    un.Length = (USHORT)(i * 2);
    un.MaximumLength = (USHORT)(un.Length + 2);

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, &un, OBJ_CASE_INSENSITIVE, NULL, NULL);

    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    HANDLE h = NULL;
    NTSTATUS st = pCF(&h, GENERIC_READ | GENERIC_WRITE, &oa, &ios, NULL, 0,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, 0, NULL, 0);
    if (st < 0 || !h) return 0;

    g_iodev  = h;
    g_iokey  = key;
    g_ntdioc = pDIOC;

    if (!verify_live_unlocked()) {
        CloseHandle(g_iodev);
        g_iodev  = NULL;
        g_iokey  = 0;
        g_ntdioc = NULL;
        return 0;
    }
    return 1;
}

int rr_drv_open(void) {
    AcquireSRWLockShared(&g_io_lock);
    int quick = (g_iodev && g_iokey && g_ntdioc) ? 1 : 0;
    ReleaseSRWLockShared(&g_io_lock);
    if (quick) return 1;
    lock_open();
    AcquireSRWLockExclusive(&g_io_lock);
    if (!g_iodev) ioctl_open_device_unlocked();
    int ok = (g_iodev && g_iokey && g_ntdioc) ? 1 : 0;
    ReleaseSRWLockExclusive(&g_io_lock);
    unlock_open();
    return ok;
}

void rr_drv_close(void) {
    lock_open();
    AcquireSRWLockExclusive(&g_io_lock);
    if (g_iodev) {
        CloseHandle(g_iodev);
        g_iodev = NULL;
    }
    g_iokey  = 0;
    g_ntdioc = NULL;
    g_peb    = 0;
    g_ok     = 0;
    ReleaseSRWLockExclusive(&g_io_lock);
    unlock_open();
}

int rr_drv_live(void) { return g_ok; }

int rr_drv_ready(void) {
    AcquireSRWLockShared(&g_io_lock);
    int ready = (g_iodev && g_iokey && g_ntdioc) ? 1 : 0;
    ReleaseSRWLockShared(&g_io_lock);
    return ready;
}

int rr_drv_hide_process(uint32_t pid, int hide) {
    (void)pid; (void)hide;
    return 0;
}

int rr_drv_alloc_remote(uint32_t pid, size_t size, uint32_t protect, uint64_t* out) {
    if (out) *out = 0;
    if (!pid || size == 0 || size > 0x2000000u || !out) return 0;

    AcquireSRWLockShared(&g_io_lock);
    if (!g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        return 0;
    }
    ULONGLONG result = 0;
    NA_IOCMD cmd = { g_iokey, pid, (ULONGLONG)size, (ULONG)size, protect };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_ALLOC,
                           &cmd, (ULONG)sizeof(cmd), &result, (ULONG)sizeof(result));
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    if (st >= 0 && ios.Information == sizeof(result) && result) {
        *out = (uint64_t)result;
        return 1;
    }
    return 0;
}

long rr_drv_get_context(uint32_t thread_id, RR_THREAD_CTX* out) {
    (void)thread_id;
    if (out) memset(out, 0, sizeof(*out));
    return (long)0xC0000002L; /* STATUS_NOT_IMPLEMENTED */
}

int rr_query_region(uint64_t addr, RR_REGION* out) {
    if (!out) return 0;
    memset(out, 0, sizeof(*out));

    AcquireSRWLockShared(&g_io_lock);
    if (!g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        return 0;
    }
    NA_REGION reg;
    memset(&reg, 0, sizeof(reg));
    NA_IOCMD cmd = { g_iokey, g_rr_pid, addr, 0, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_REGION,
                           &cmd, (ULONG)sizeof(cmd), &reg, (ULONG)sizeof(reg));
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    if (st < 0 || ios.Information < sizeof(reg)) return 0;

    out->base    = reg.base;
    out->size    = reg.size;
    out->state   = reg.state;
    out->protect = reg.protect;
    out->type    = reg.type;
    return 1;
}

long g_batch_status = 0, g_batch_info = 0, g_batch_expected = 0;

int rr_read_batch(RR_RD_REQ* items, int n) {
    if (!items || n <= 0) return 0;
    if (!g_iodev || !g_iokey || !g_ntdioc || !g_rr_pid) return 0;

    size_t total = 0;
    for (int i = 0; i < n; i++) {
        if (items[i].size > NA_MAX_XFER) return 0;
        if (items[i].size > 0 && !items[i].dst) return 0;
        total += items[i].size;
    }
    if (total == 0) return 0;

    if (n > (int)NA_BATCH_MAX || total > NA_MAX_XFER) {
        int head = 0;
        size_t acc = 0;
        while (head < n && head < (int)NA_BATCH_MAX && acc + items[head].size <= NA_MAX_XFER) {
            acc += items[head].size;
            head++;
        }
        if (head == 0 || head == n) return 0;
        int a = rr_read_batch(items, head);
        int b = rr_read_batch(items + head, n - head);
        if (a < 0 && b < 0) return -1;
        return (a > 0 ? a : 0) + (b > 0 ? b : 0);
    }

    NA_IOBATCH req;
    req.key   = g_iokey;
    req.pid   = g_rr_pid;
    req.count = (ULONG)n;
    uint32_t off = 0;
    for (int i = 0; i < n; i++) {
        req.items[i].address = items[i].addr;
        req.items[i].offset  = off;
        req.items[i].size    = items[i].size;
        off += items[i].size;
    }
    req.total = off;

    uint8_t stack_buf[4096];
    uint8_t* out_buf = (off <= sizeof(stack_buf)) ? stack_buf : (uint8_t*)malloc(off);
    if (!out_buf) return -1;

    AcquireSRWLockShared(&g_io_lock);
    if (!g_iodev || !g_iokey || !g_ntdioc || !g_rr_pid) {
        ReleaseSRWLockShared(&g_io_lock);
        if (out_buf != stack_buf) free(out_buf);
        return 0;
    }
    req.key = g_iokey;
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_BATCH,
                           &req, (ULONG)sizeof(req), out_buf, (ULONG)off);
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    g_batch_status   = (long)st;
    g_batch_info     = (long)ios.Information;
    g_batch_expected = (long)off;

    int res = -1;
    if (st >= 0 && ios.Information == off) {
        for (int i = 0; i < n; i++) {
            if (items[i].size > 0 && items[i].dst)
                memcpy(items[i].dst, out_buf + req.items[i].offset, items[i].size);
        }
        InterlockedExchangeAdd(&g_bytes, (LONG)off);
        res = n;
    }

    if (out_buf != stack_buf) free(out_buf);
    return res;
}

int rr_read(uint64_t addr, void* out, size_t n) {
    if (!out || n == 0 || n > NA_MAX_XFER) return 0;

    AcquireSRWLockShared(&g_io_lock);
    if (!g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        g_ok = 0;
        return 0;
    }
    NA_IOCMD cmd = { g_iokey, g_rr_pid, addr, (ULONG)n, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_READ,
                           &cmd, (ULONG)sizeof(cmd), out, (ULONG)n);
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    if (st >= 0 && ios.Information == n) {
        InterlockedExchangeAdd(&g_bytes, (LONG)n);
        g_ok = 1;
        return 1;
    }
    g_ok = 0;
    return 0;
}

int rr_write(uint64_t addr, const void* in, size_t n) {
    if (!in || n == 0 || n > NA_MAX_XFER) return 0;

    size_t total = sizeof(NA_IOCMD) + n;
    uint8_t stack_buf[256];
    uint8_t* buf = (total <= sizeof(stack_buf)) ? stack_buf : (uint8_t*)malloc(total);
    if (!buf) return 0;

    AcquireSRWLockShared(&g_io_lock);
    if (!g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        if (buf != stack_buf) free(buf);
        return 0;
    }

    NA_IOCMD* cmd = (NA_IOCMD*)buf;
    cmd->key     = g_iokey;
    cmd->pid     = g_rr_pid;
    cmd->address = addr;
    cmd->size    = (ULONG)n;
    cmd->protect = 0;
    memcpy(buf + sizeof(NA_IOCMD), in, n);

    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_WRITE,
                           buf, (ULONG)total, NULL, 0);
    ReleaseSRWLockShared(&g_io_lock);
    if (buf != stack_buf) free(buf);

    InterlockedIncrement(&g_calls);
    if (st >= 0) {
        InterlockedExchangeAdd(&g_bytes, (LONG)n);
        return 1;
    }
    return 0;
}

int rr_ok(void) { return g_ok; }

uint64_t rr_u64(uint64_t a) { uint64_t v = 0; g_ok = 0; rr_read(a, &v, 8); return v; }
uint32_t rr_u32(uint64_t a) { uint32_t v = 0; g_ok = 0; rr_read(a, &v, 4); return v; }
int32_t  rr_i32(uint64_t a) { int32_t  v = 0; g_ok = 0; rr_read(a, &v, 4); return v; }
float    rr_f32(uint64_t a) { float    v = 0; g_ok = 0; rr_read(a, &v, 4); return v; }

/* Process. */

typedef struct _RR_PE32 { DWORD dwSize, cntUsage, th32ProcessID; ULONG_PTR th32DefaultHeapID;
    DWORD th32ModuleID, cntThreads, th32ParentProcessID; LONG pcPriClassBase; DWORD dwFlags;
    CHAR szExeFile[MAX_PATH]; } RR_PE32;

int rr_process_visible(uint32_t pid) {
    if (!pid) return 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    RR_PE32 e;
    e.dwSize = sizeof(e);
    typedef BOOL (WINAPI* F)(HANDLE, RR_PE32*);
    F first = (F)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Process32First");
    F next  = (F)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Process32Next");
    int found = 0;
    if (first && first(snap, &e)) {
        do {
            if (e.th32ProcessID == pid) { found = 1; break; }
        } while (next && next(snap, &e));
    }
    CloseHandle(snap);
    return found;
}

static uint32_t g_forced_pid = 0;

void rr_force_pid(uint32_t pid) {
    lock_open();
    if (pid != g_forced_pid) g_peb = 0;
    g_forced_pid = pid;
    unlock_open();
}

int rr_attach(const char* exe_name) {
    if (g_forced_pid) {
        lock_open();
        if (g_rr_pid != g_forced_pid) g_peb = 0;
        g_rr_pid = g_forced_pid;
        unlock_open();
        return 1;
    }
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    RR_PE32 e;
    e.dwSize = sizeof(e);
    typedef BOOL (WINAPI* F)(HANDLE, RR_PE32*);
    F first = (F)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Process32First");
    F next  = (F)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "Process32Next");
    int found = 0;
    if (first && first(snap, &e)) {
        do {
            if (!_stricmp(e.szExeFile, exe_name)) {
                lock_open();
                if (g_rr_pid != e.th32ProcessID) g_peb = 0;
                g_rr_pid = e.th32ProcessID;
                unlock_open();
                found = 1;
                break;
            }
        } while (next && next(snap, &e));
    }
    CloseHandle(snap);
    return found;
}

uint64_t rr_image_base(void) {
    AcquireSRWLockShared(&g_io_lock);
    if (!g_rr_pid || !g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        return 0;
    }
    ULONGLONG b = 0;
    NA_IOCMD cmd = { g_iokey, g_rr_pid, 0, 0, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_BASE,
                           &cmd, (ULONG)sizeof(cmd), &b, (ULONG)sizeof(b));
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    return (st >= 0 && b) ? (uint64_t)b : 0;
}

uint64_t rr_peb(void) {
    if (!g_rr_pid) return 0;
    if (g_peb) return g_peb;

    AcquireSRWLockShared(&g_io_lock);
    if (!g_rr_pid || !g_iodev || !g_iokey || !g_ntdioc) {
        ReleaseSRWLockShared(&g_io_lock);
        return 0;
    }
    ULONGLONG b = 0;
    NA_IOCMD cmd = { g_iokey, g_rr_pid, 0, 0, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_ntdioc(g_iodev, NULL, NULL, NULL, &ios, NA_IOCTL_PEB,
                           &cmd, (ULONG)sizeof(cmd), &b, (ULONG)sizeof(b));
    ReleaseSRWLockShared(&g_io_lock);
    InterlockedIncrement(&g_calls);
    if (st >= 0 && b) g_peb = (uint64_t)b;
    return g_peb;
}

#ifdef RR_MEM_TEST_HOOKS
void rr_mem_test_bind(NA_SHM* shm, ULONG key) {
    (void)shm;
    g_iokey = key;
    g_peb = 0;
    g_ok  = 0;
}
#endif

#define PL(v) ((v) >= 0x10000ULL && (v) < 0x00007FFFFFFFFFFFULL)

int rr_module(const char* name, uint64_t* base, uint32_t* size) {
    *base = 0;
    if (size) *size = 0;
    uint64_t peb = rr_peb();
    if (!peb) return 0;

    uint64_t ldr = rr_u64(peb + 0x18);
    if (!PL(ldr)) return 0;
    uint64_t head = ldr + 0x10;
    uint64_t cur  = rr_u64(head);
    if (!PL(cur)) return 0;

    wchar_t want[64];
    MultiByteToWideChar(CP_ACP, 0, name, -1, want, 64);

    for (int i = 0; i < 512; i++) {
        if (cur == head || !PL(cur)) break;

        USHORT blen = (USHORT)rr_u32(cur + 0x58);
        uint64_t bbuf = rr_u64(cur + 0x60);
        if (blen > 0 && blen < 512 && PL(bbuf)) {
            wchar_t got[256];
            size_t chars = blen / 2;
            if (chars > 255) chars = 255;
            if (rr_read(bbuf, got, chars * 2)) {
                got[chars] = 0;
                if (_wcsicmp(got, want) == 0) {
                    *base = rr_u64(cur + 0x30);
                    if (size) *size = rr_u32(cur + 0x40);
                    return PL(*base) ? 1 : 0;
                }
            }
        }
        cur = rr_u64(cur);
    }
    return 0;
}

int rr_modules(char* names, uint64_t* bases, uint32_t* sizes, int max) {
    if (!names || !bases || max <= 0) return 0;
    uint64_t peb = rr_peb();
    if (!peb) return 0;
    uint64_t ldr = rr_u64(peb + 0x18);
    if (!PL(ldr)) return 0;
    uint64_t head = ldr + 0x10;
    uint64_t cur = rr_u64(head);
    if (!PL(cur)) return 0;

    int n = 0;
    for (int i = 0; i < 512 && n < max; i++) {
        if (cur == head || !PL(cur)) break;
        USHORT blen = (USHORT)rr_u32(cur + 0x58);
        uint64_t bbuf = rr_u64(cur + 0x60);
        char* slot = names + (size_t)n * 64;
        slot[0] = 0;
        if (blen > 0 && blen < 512 && PL(bbuf)) {
            wchar_t got[256];
            size_t chars = blen / 2;
            if (chars > 255) chars = 255;
            if (rr_read(bbuf, got, chars * 2)) {
                got[chars] = 0;
                WideCharToMultiByte(CP_ACP, 0, got, -1, slot, 64, NULL, NULL);
            }
        }
        bases[n] = rr_u64(cur + 0x30);
        if (sizes) sizes[n] = rr_u32(cur + 0x40);
        if (slot[0]) n++;
        cur = rr_u64(cur);
    }
    return n;
}

int rr_scan(uint64_t start, uint64_t size, const uint8_t* pat, const char* mask,
            uint64_t* hits, int max_hits) {
    if (!size || !pat || !mask) return 0;
    size_t plen = strlen(mask);
    if (!plen || plen > 128 || size < plen) return 0;

    enum { CHUNK = 0x10000 - 128 };
    const size_t buf_sz = 0x10000;
    uint8_t* buf = (uint8_t*)malloc(buf_sz);
    if (!buf) return 0;
    int found = 0;

    for (uint64_t off = 0; off + plen <= size; off += CHUNK) {
        size_t want = (size_t)((size - off) < CHUNK ? (size - off) : CHUNK);
        size_t read_n = want + plen - 1;
        if (read_n > buf_sz) read_n = buf_sz;
        if (!rr_read(start + off, buf, read_n)) continue;

        for (size_t i = 0; i + plen <= read_n; i++) {
            size_t k = 0;
            for (; k < plen; k++) {
                if (mask[k] == 'x' && buf[i + k] != pat[k]) break;
            }
            if (k == plen) {
                if (found < max_hits) hits[found] = start + off + i;
                found++;
                if (found >= max_hits) {
                    free(buf);
                    return found;
                }
            }
        }
    }
    free(buf);
    return found;
}
