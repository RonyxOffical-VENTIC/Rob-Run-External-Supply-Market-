/* rr_bypass.c - local EAC flag patch through the RRTool kernel transport.
 *
 * Uses the same device, session key and IOCTLs as rr_mem.c. No new driver
 * interface is introduced. Scans committed regions for a managed object
 * whose slot 0 holds the EosGlobalModel TypeInfo pointer, then writes 0
 * to HasAntiCheat at +0x10.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "sc.h"
#include "rr_bypass.h"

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

static HANDLE  g_dev  = NULL;
static ULONG   g_key  = 0;
static fNtDIOC g_dioc = NULL;
static ULONG   g_pid  = 0;

static int transport_open(void)
{
    HMODULE nd = GetModuleHandleW(L"ntdll.dll");
    fNtCF pCF = nd ? (fNtCF)GetProcAddress(nd, "NtCreateFile") : NULL;
    fNtDIOC pDIOC = nd ? (fNtDIOC)GetProcAddress(nd, "NtDeviceIoControlFile") : NULL;
    if (!pCF || !pDIOC) return 0;

    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, NA_SEED_REG_SUBKEY, 0,
                      KEY_READ | KEY_WOW64_64KEY, &hk) != ERROR_SUCCESS || !hk)
        return 0;

    WCHAR suffix[16];
    DWORD key = 0, keySz = sizeof(key), suffSz = sizeof(suffix), ty = 0, sty = 0;
    memset(suffix, 0, sizeof(suffix));
    LONG r1 = RegQueryValueExW(hk, NA_SEED_VN_KEY,   NULL, &ty,  (LPBYTE)&key,   &keySz);
    LONG r2 = RegQueryValueExW(hk, NA_SEED_VN_IODEV, NULL, &sty, (LPBYTE)suffix, &suffSz);
    RegCloseKey(hk);
    if (r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS || !key || !suffix[0]) return 0;

    WCHAR devpath[64];
    const WCHAR pfx[] = NA_SEED_DEV_PREFIX;
    int i = 0;
    for (; pfx[i] && i < 60; i++) devpath[i] = pfx[i];
    for (int j = 0; suffix[j] && i < 60; j++, i++) devpath[i] = suffix[j];
    devpath[i] = 0;

    UNICODE_STRING un;
    un.Buffer = devpath;
    un.Length = (USHORT)(i * sizeof(WCHAR));
    un.MaximumLength = (USHORT)(un.Length + sizeof(WCHAR));

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, &un, OBJ_CASE_INSENSITIVE, NULL, NULL);

    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    HANDLE h = NULL;
    NTSTATUS st = pCF(&h, GENERIC_READ | GENERIC_WRITE, &oa, &ios, NULL, 0,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN, 0, NULL, 0);
    if (st < 0 || !h) return 0;

    g_dev = h;
    g_key = key;
    g_dioc = pDIOC;

    volatile uint32_t probe = 0x5A5A1234u;
    uint32_t got = 0;
    NA_IOCMD cmd = { g_key, GetCurrentProcessId(), (ULONGLONG)(uintptr_t)&probe, sizeof(probe), 0 };
    memset(&ios, 0, sizeof(ios));
    st = g_dioc(g_dev, NULL, NULL, NULL, &ios, NA_IOCTL_READ,
                &cmd, (ULONG)sizeof(cmd), &got, (ULONG)sizeof(got));
    if (st >= 0 && ios.Information == sizeof(got) && got == probe) return 1;

    CloseHandle(g_dev);
    g_dev = NULL;
    g_key = 0;
    g_dioc = NULL;
    return 0;
}

static void transport_close(void)
{
    if (g_dev) CloseHandle(g_dev);
    g_dev = NULL;
    g_key = 0;
    g_dioc = NULL;
}

static int transport_read(ULONGLONG addr, void* out, ULONG n)
{
    if (!g_dev || !g_dioc || !out || !n || n > NA_MAX_XFER) return 0;
    NA_IOCMD cmd = { g_key, g_pid, addr, n, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_dioc(g_dev, NULL, NULL, NULL, &ios, NA_IOCTL_READ,
                         &cmd, (ULONG)sizeof(cmd), out, n);
    return (st >= 0 && ios.Information == n) ? 1 : 0;
}

static int transport_write(ULONGLONG addr, const void* in, ULONG n)
{
    if (!g_dev || !g_dioc || !in || !n || n > NA_MAX_XFER) return 0;
    ULONG total = (ULONG)sizeof(NA_IOCMD) + n;
    UCHAR* buf = (UCHAR*)malloc(total);
    if (!buf) return 0;
    NA_IOCMD* cmd = (NA_IOCMD*)buf;
    cmd->key = g_key;
    cmd->pid = g_pid;
    cmd->address = addr;
    cmd->size = n;
    cmd->protect = 0;
    memcpy(buf + sizeof(NA_IOCMD), in, n);

    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_dioc(g_dev, NULL, NULL, NULL, &ios, NA_IOCTL_WRITE,
                         buf, total, NULL, 0);
    free(buf);
    return st >= 0 ? 1 : 0;
}

static int transport_region(ULONGLONG addr, NA_REGION* out)
{
    if (!g_dev || !g_dioc || !out) return 0;
    NA_IOCMD cmd = { g_key, g_pid, addr, 0, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    memset(out, 0, sizeof(*out));
    NTSTATUS st = g_dioc(g_dev, NULL, NULL, NULL, &ios, NA_IOCTL_REGION,
                         &cmd, (ULONG)sizeof(cmd), out, (ULONG)sizeof(*out));
    return (st >= 0 && ios.Information >= sizeof(*out)) ? 1 : 0;
}

static int transport_base(ULONGLONG* out)
{
    if (!g_dev || !g_dioc || !out) return 0;
    NA_IOCMD cmd = { g_key, g_pid, 0, 0, 0 };
    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    NTSTATUS st = g_dioc(g_dev, NULL, NULL, NULL, &ios, NA_IOCTL_BASE,
                         &cmd, (ULONG)sizeof(cmd), out, (ULONG)sizeof(*out));
    return (st >= 0 && ios.Information == sizeof(*out)) ? 1 : 0;
}

static ULONG find_game_pid(void)
{
    const WCHAR* wanted = L"ROB RUN.exe";
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    ULONG pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, wanted) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

int rr_bypass_run(int mode, RR_RESULT* out)
{
    if (!out) return 0;
    memset(out, 0, sizeof(*out));

    if (!transport_open()) {
        printf("[-] Treiber-Kanal nicht erreichbar (kd2 nicht gemappt oder Key fehlt)\n");
        return 0;
    }

    g_pid = find_game_pid();
    if (!g_pid) {
        printf("[-] ROB RUN.exe nicht gefunden\n");
        transport_close();
        return 0;
    }
    printf("[*] PID: %u\n", g_pid);

    if (!transport_base(&out->module_base) || !out->module_base) {
        printf("[-] Modulbasis nicht lesbar\n");
        transport_close();
        return 0;
    }
    printf("[*] GameAssembly Basis: 0x%llX\n", (unsigned long long)out->module_base);

    const ULONGLONG target = out->module_base + RR_TI_EOS_GLOBAL_MODEL;
    ULONGLONG addr = 0;
    UCHAR* buf = (UCHAR*)malloc(NA_MAX_XFER);
    if (!buf) {
        transport_close();
        return 0;
    }

    while (out->regions < RR_MAX_REGIONS && addr < RR_SCAN_LIMIT) {
        NA_REGION reg;
        if (!transport_region(addr, &reg)) break;
        if (reg.size == 0) {
            if (reg.base <= addr) break;
            addr = reg.base;
            out->regions++;
            continue;
        }

        ULONGLONG p = reg.base;
        ULONGLONG end = reg.base + reg.size;
        if (end <= p) break;

        if (reg.state == MEM_COMMIT) {
            while (p + 8 <= end) {
                ULONG want = (ULONG)(end - p);
                if (want > NA_MAX_XFER) want = NA_MAX_XFER;
                want &= ~7UL;
                if (want < 8) break;
                if (!transport_read(p, buf, want)) {
                    p += NA_MAX_XFER;
                    continue;
                }
                for (ULONG i = 0; i + 8 <= want; i += 8) {
                    ULONGLONG slot = 0;
                    memcpy(&slot, buf + i, sizeof(slot));
                    if (slot != target) continue;
                    ULONGLONG obj = p + i;
                    UCHAR flag = 0xFF;
                    if (!transport_read(obj + RR_OFF_HAS_ANTICHEAT, &flag, 1)) continue;
                    if (flag > 1) continue;
                    out->candidates++;
                    if (mode == RR_MODE_SCAN) {
                        printf("[*] EosGlobalModel @ 0x%llX HasAntiCheat=%u\n",
                               (unsigned long long)obj, (unsigned)flag);
                        continue;
                    }
                    UCHAR zero = 0;
                    if (transport_write(obj + RR_OFF_HAS_ANTICHEAT, &zero, 1)) {
                        printf("[+] EosGlobalModel @ 0x%llX HasAntiCheat %u -> 0\n",
                               (unsigned long long)obj, (unsigned)flag);
                        out->patched++;
                    } else {
                        printf("[-] Schreibfehler bei 0x%llX\n", (unsigned long long)obj);
                    }
                }
                p += want;
            }
        }

        out->regions++;
        addr = end;
    }

    free(buf);
    transport_close();
    return 1;
}
