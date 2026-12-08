/* loader.cpp - SUPPLY ROB RUN CHEAT (1-Click Kernel Driver & Menu Launcher) */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <iphlpapi.h>
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <bcrypt.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <cstdlib>
#include <cctype>

#pragma comment(lib, "iphlpapi.lib")

#include <objbase.h>
#include <rpc.h>
#include <rpcndr.h>
#include <combaseapi.h>
#ifndef RR_CONSOLE_MODE
#include "WebView2.h"
#include "wv2_cb.h"
#include "wv2_cb_impl.h"
#endif
#include "na_build_seed.h"

#define PRESTIGE_LOADER_VERSION "1.4.0"

#define IDR_LOADER_HTML        201
#define IDR_PAYLOAD_OVERLAY    202
#define IDR_PAYLOAD_MAPPER     203
#define IDR_PAYLOAD_DRIVER     204
#define IDR_PAYLOAD_WV2DLL     205

static HWND g_hwnd = NULL;
#ifndef RR_CONSOLE_MODE
static ICoreWebView2Environment* g_env = nullptr;
static ICoreWebView2* g_wv = nullptr;
static ICoreWebView2Controller* g_ctl = nullptr;
#endif
static bool g_dragging = false;
static POINT g_drag_origin = {0, 0};
static wchar_t g_run_dir[MAX_PATH] = {0};

static const int WIN_W = 480;
#ifdef RR_SPOOFER_ONLY
static const int WIN_H = 540;
#else
static const int WIN_H = 600;
#endif

#define WM_LOADER_MSG (WM_APP + 10)
#define WM_LOADER_QUIT (WM_APP + 11)

#ifndef NA_SEED_VN_IODEV
#define NA_SEED_VN_IODEV L"WS_1B9E"
#endif
#ifndef NA_SEED_DEV_PREFIX
#define NA_SEED_DEV_PREFIX L"\\Device\\NaCF"
#endif

static bool is_driver_loaded() {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, NA_SEED_REG_SUBKEY, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS || !hKey) {
        return false;
    }
    DWORD keyVal = 0, keySz = sizeof(keyVal), keyType = 0;
    wchar_t devSuffix[32] = {0};
    DWORD devSz = sizeof(devSuffix), devType = 0;
    LONG r1 = RegQueryValueExW(hKey, NA_SEED_VN_KEY, NULL, &keyType, (LPBYTE)&keyVal, &keySz);
    LONG r2 = RegQueryValueExW(hKey, NA_SEED_VN_IODEV, NULL, &devType, (LPBYTE)devSuffix, &devSz);
    RegCloseKey(hKey);
    if (r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS || keyVal == 0 || devSuffix[0] == L'\0') {
        return false;
    }
    if (devType != REG_SZ && devType != REG_EXPAND_SZ) {
        return false;
    }
    devSuffix[_countof(devSuffix) - 1] = L'\0';

    typedef NTSTATUS (WINAPI* fNtCF)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK,
                                     PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
    HMODULE nd = GetModuleHandleW(L"ntdll.dll");
    fNtCF pCF = nd ? (fNtCF)GetProcAddress(nd, "NtCreateFile") : NULL;
    if (!pCF) return false;

    wchar_t devPath[64];
    swprintf_s(devPath, L"%ls%ls", NA_SEED_DEV_PREFIX, devSuffix);

    UNICODE_STRING un;
    un.Buffer = devPath;
    un.Length = (USHORT)(wcslen(devPath) * 2);
    un.MaximumLength = (USHORT)(un.Length + 2);

    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, &un, OBJ_CASE_INSENSITIVE, NULL, NULL);

    IO_STATUS_BLOCK ios;
    memset(&ios, 0, sizeof(ios));
    HANDLE hDev = NULL;
    NTSTATUS st = pCF(&hDev, GENERIC_READ | GENERIC_WRITE, &oa, &ios, NULL, 0,
                      FILE_SHARE_READ | FILE_SHARE_WRITE, 1 /*FILE_OPEN*/, 0, NULL, 0);
    if (st < 0 || !hDev) return false;
    CloseHandle(hDev);
    return true;
}

static DWORD find_game_pid() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    DWORD pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"ROB RUN.exe") == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

static bool is_menu_running() {
    return FindWindowA("RR_Overlay", NULL) != NULL ||
           FindWindowW(L"mrzvCoreWebMenu", NULL) != NULL;
}

static bool extract_payload(WORD res_id, const wchar_t* dest_path) {
    HMODULE mod = GetModuleHandleW(NULL);
    HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(res_id), MAKEINTRESOURCEW(10));
    if (!res) return false;
    DWORD sz = SizeofResource(mod, res);
    HGLOBAL hg = LoadResource(mod, res);
    const unsigned char* bytes = hg ? static_cast<const unsigned char*>(LockResource(hg)) : nullptr;
    if (!bytes || sz == 0) return false;

    /* Check if destination already has the exact same content */
    HANDLE hf_in = CreateFileW(dest_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf_in != INVALID_HANDLE_VALUE) {
        DWORD fsz = GetFileSize(hf_in, NULL);
        if (fsz == sz) {
            unsigned char* buf = (unsigned char*)malloc(sz);
            if (buf) {
                DWORD rd = 0;
                bool same = (ReadFile(hf_in, buf, sz, &rd, NULL) && rd == sz && memcmp(buf, bytes, sz) == 0);
                free(buf);
                if (same) {
                    CloseHandle(hf_in);
                    return true;
                }
            }
        }
        CloseHandle(hf_in);
    }

    HANDLE hf = CreateFileW(dest_path, GENERIC_WRITE, FILE_SHARE_READ,
                            NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) {
        /* File might be locked (e.g. running exe/dll); try renaming old file first */
        wchar_t old_path[MAX_PATH];
        swprintf_s(old_path, L"%ls.old", dest_path);
        DeleteFileW(old_path);
        MoveFileExW(dest_path, old_path, MOVEFILE_REPLACE_EXISTING);
        hf = CreateFileW(dest_path, GENERIC_WRITE, FILE_SHARE_READ,
                         NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf == INVALID_HANDLE_VALUE) {
            return GetFileAttributesW(dest_path) != INVALID_FILE_ATTRIBUTES;
        }
    }
    DWORD wr = 0;
    BOOL ok = WriteFile(hf, bytes, sz, &wr, NULL);
    CloseHandle(hf);
    return ok && wr == sz;
}

static bool ensure_payloads_extracted() {
    if (!g_run_dir[0]) return false;
    CreateDirectoryW(g_run_dir, NULL);

    wchar_t p_wv2[MAX_PATH];
    swprintf_s(p_wv2, L"%ls\\WebView2Loader.dll", g_run_dir);
    bool ok5 = extract_payload(IDR_PAYLOAD_WV2DLL, p_wv2);
#ifdef RR_SPOOFER_ONLY
    return ok5;
#else
    wchar_t p_ov[MAX_PATH], p_kd[MAX_PATH], p_drv1[MAX_PATH], p_drv2[MAX_PATH];
    swprintf_s(p_ov,   L"%ls\\RobRunPort.exe",    g_run_dir);
    swprintf_s(p_kd,   L"%ls\\kd2.exe",           g_run_dir);
    swprintf_s(p_drv1, L"%ls\\driver.sys",        g_run_dir);
    swprintf_s(p_drv2, L"%ls\\kernel-mode.sys",   g_run_dir);

    bool ok1 = extract_payload(IDR_PAYLOAD_OVERLAY, p_ov);
    bool ok2 = extract_payload(IDR_PAYLOAD_MAPPER,  p_kd);
    bool ok3 = extract_payload(IDR_PAYLOAD_DRIVER,  p_drv1);
    bool ok4 = extract_payload(IDR_PAYLOAD_DRIVER,  p_drv2);

    return ok1 && ok2 && (ok3 || ok4) && ok5;
#endif
}

static void resolve_run_dir() {
    wchar_t exe[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    wchar_t* slash = wcsrchr(exe, L'\\');
    if (slash) *slash = 0;

    const wchar_t* candidates[] = { L"", L"\\1_run", L"\\..\\1_run" };
    for (int i = 0; i < 3; ++i) {
        wchar_t dir[MAX_PATH] = {0};
        swprintf_s(dir, L"%ls%ls", exe, candidates[i]);
        wchar_t test_ov[MAX_PATH] = {0}, test_kd[MAX_PATH] = {0};
        swprintf_s(test_ov, L"%ls\\RobRunPort.exe", dir);
        swprintf_s(test_kd, L"%ls\\kd2.exe", dir);
        if (GetFileAttributesW(test_ov) != INVALID_FILE_ATTRIBUTES &&
            GetFileAttributesW(test_kd) != INVALID_FILE_ATTRIBUTES) {
            GetFullPathNameW(dir, MAX_PATH, g_run_dir, NULL);
            SetCurrentDirectoryW(g_run_dir);
            SetDllDirectoryW(g_run_dir);
            return;
        }
    }

    /* Standalone single-file mode: extract runtime bundle into %LOCALAPPDATA%\PrestigeSuite */
    wchar_t appdata[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH);
    if (n > 0 && n < MAX_PATH - 24) {
        swprintf_s(g_run_dir, L"%ls\\PrestigeSuite", appdata);
    } else if (GetTempPathW(MAX_PATH - 24, appdata) > 0) {
        swprintf_s(g_run_dir, L"%lsPrestigeSuite", appdata);
    } else {
        wcscpy_s(g_run_dir, exe);
    }
    CreateDirectoryW(g_run_dir, NULL);
    SetCurrentDirectoryW(g_run_dir);
    SetDllDirectoryW(g_run_dir);
}

static void wv_post(const std::string& msg) {
#ifdef RR_CONSOLE_MODE
    (void)msg;
#else
    if (!g_wv) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, NULL, 0);
    if (n <= 0) return;
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, &w[0], n);
    g_wv->PostWebMessageAsString(w.c_str());
#endif
}

static void post_ui_msg(const std::string& s) {
#ifdef RR_CONSOLE_MODE
    (void)s;
#else
    if (!g_hwnd) return;
    char* copy = _strdup(s.c_str());
    if (copy) PostMessageW(g_hwnd, WM_LOADER_MSG, 0, (LPARAM)copy);
#endif
}

static std::string build_state_msg() {
    char buf[256];
    snprintf(buf, sizeof(buf), "state:{\"driver\":%d,\"game_pid\":%lu,\"menu_running\":%d}",
             is_driver_loaded() ? 1 : 0,
             (unsigned long)find_game_pid(),
             is_menu_running() ? 1 : 0);
    return std::string(buf);
}

static std::string json_escape(const char* s) {
    std::string out;
    if (!s) return out;
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\r' || c == '\n' || c == '\t') out += ' ';
        else if (c >= 0x20) out += (char)c;
    }
    return out;
}

static void send_log(const char* tag, const char* text, const char* cls = "") {
#ifdef RR_CONSOLE_MODE
    const char* color = "\x1b[95m";
    if (cls && strcmp(cls, "ok") == 0) color = "\x1b[92m";
    else if (cls && strcmp(cls, "err") == 0) color = "\x1b[91m";
    printf("%s[%s]\x1b[0m %s\n", color, tag ? tag : "Info", text ? text : "");
    fflush(stdout);
#else
    std::string e_tag = json_escape(tag);
    std::string e_text = json_escape(text);
    char buf[1024];
    snprintf(buf, sizeof(buf), "log:{\"tag\":\"%s\",\"text\":\"%s\",\"cls\":\"%s\"}",
             e_tag.c_str(), e_text.c_str(), cls);
    post_ui_msg(buf);
#endif
}

struct RegDwordCheck {
    HKEY root;
    const wchar_t* subkey;
    const wchar_t* value_name;
    DWORD expected_val;
};

static const RegDwordCheck REQUIRED_SECURITY_SETTINGS[] = {
    // 1. Speicher-Integritaet (HVCI)
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled", 0 },
    // 2. Kernelmodus-Hardware-erzwungener Stapelschutz
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\KernelShadowStacks", L"Enabled", 0 },
    // 3. Microsoft-Sperrliste fuer gefaehrdete Treiber
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 0 },
    { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVulnerableDriverBlocklist", 0 },
    // 4. Schutz der lokalen Sicherheitsautoritaet (LSA)
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPL", 0 },
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPLBoot", 0 },
    { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\System", L"RunAsPPL", 0 },
    // 5. Firmware-Schutz (System Guard Secure Launch) & DMA-Schutz
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\SystemGuard", L"Enabled", 0 },
    { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"ConfigureSystemGuardLaunch", 2 },
    // 6. Credential Guard deaktivieren
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"LsaCfgFlags", 0 },
    { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"LsaCfgFlags", 0 },
    // 7. Virtualisierungsbasierte Sicherheit (VBS) & Hypervisor komplett aus
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0 },
    { HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0 },
    // 8. VBS trotz installierter Hyper-V-Funktionen abschalten
    { HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HyperVVirtualizationBasedSecurityOptout", 1 }
};

static bool is_reg_dword_ok(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD expected) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, data = 0, size = sizeof(data);
    LSTATUS st = RegQueryValueExW(hKey, val_name, NULL, &type, (LPBYTE)&data, &size);
    RegCloseKey(hKey);
    if (st != ERROR_SUCCESS || type != REG_DWORD) {
        return false;
    }
    return (data == expected);
}

static bool set_reg_dword_val(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD val) {
    HKEY hKey = NULL;
    if (RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, NULL, &hKey, NULL) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS st = RegSetValueExW(hKey, val_name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
    RegCloseKey(hKey);
    return (st == ERROR_SUCCESS);
}

static bool is_hypervisor_launch_type_off() {
    HANDLE hRead = NULL, hWrite = NULL;
    SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) return false;
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;

    PROCESS_INFORMATION pi = {0};
    wchar_t cmd[] = L"bcdedit.exe /enum {current}";
    bool is_off = false;

    if (CreateProcessW(NULL, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        CloseHandle(hWrite);
        hWrite = NULL;

        char buf[4096];
        DWORD bytes_read = 0;
        std::string output;
        while (ReadFile(hRead, buf, sizeof(buf) - 1, &bytes_read, NULL) && bytes_read > 0) {
            buf[bytes_read] = '\0';
            output += buf;
        }
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);

        std::string lower = output;
        for (char& c : lower) c = (char)tolower((unsigned char)c);
        size_t p = lower.find("hypervisorlaunchtype");
        if (p != std::string::npos) {
            size_t endp = lower.find_first_of("\r\n", p);
            std::string line = (endp != std::string::npos) ? lower.substr(p, endp - p) : lower.substr(p);
            if (line.find("off") != std::string::npos) {
                is_off = true;
                set_reg_dword_val(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
            }
        }
    }
    if (hWrite) CloseHandle(hWrite);
    if (hRead) CloseHandle(hRead);
    return is_off;
}

static DWORD run_privileged_cmd(const wchar_t* cmd) {
    wchar_t cmd_buf[256] = {0};
    wcscpy_s(cmd_buf, cmd);
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {0};
    DWORD exit_code = (DWORD)-1;
    if (CreateProcessW(NULL, cmd_buf, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10000);
        GetExitCodeProcess(pi.hProcess, &exit_code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    return exit_code;
}

static void set_hypervisor_launch_type_off() {
    DWORD rc = run_privileged_cmd(L"bcdedit.exe /set hypervisorlaunchtype off");
    (void)run_privileged_cmd(L"bcdedit.exe /set vsmlaunchtype off");
    /* Only set the marker when bcdedit actually succeeded. */
    if (rc == 0) {
        set_reg_dword_val(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
    }
}

static bool is_live_hvci_active(DWORD* out_opts = nullptr) {
    struct SYS_CI_INFO { ULONG Length; ULONG CodeIntegrityOptions; };
    typedef NTSTATUS (WINAPI* fNtQSI)(ULONG, PVOID, ULONG, PULONG);
    HMODULE nd = GetModuleHandleW(L"ntdll.dll");
    fNtQSI pQSI = nd ? (fNtQSI)GetProcAddress(nd, "NtQuerySystemInformation") : NULL;
    if (!pQSI) return false;
    SYS_CI_INFO ci = { sizeof(ci), 0 };
    ULONG retLen = 0;
    if (pQSI(103 /* SystemCodeIntegrityInformation */, &ci, sizeof(ci), &retLen) != 0) return false;
    if (out_opts) *out_opts = ci.CodeIntegrityOptions;
    /* winternl.h: 0x400=HVCI_KMCI_ENABLED, 0x800=AUDIT, 0x1000=STRICT, 0x2000=IUM.
     * 0x200 is CODEINTEGRITY_OPTION_FLIGHTING_ENABLED and is unrelated to HVCI. */
    return (ci.CodeIntegrityOptions & 0x3C00u) != 0;
}

static bool is_kernel_service_running(const wchar_t* svc_name) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_QUERY_STATUS);
    bool running = false;
    if (svc) {
        SERVICE_STATUS ss = {};
        if (QueryServiceStatus(svc, &ss)) {
            running = (ss.dwCurrentState == SERVICE_RUNNING || ss.dwCurrentState == SERVICE_START_PENDING);
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return running;
}

static bool ensure_system_security_configured() {
    bool already_clean = true;
    for (const auto& item : REQUIRED_SECURITY_SETTINGS) {
        if (!is_reg_dword_ok(item.root, item.subkey, item.value_name, item.expected_val)) {
            already_clean = false;
            break;
        }
    }
    if (already_clean && !is_hypervisor_launch_type_off()) {
        already_clean = false;
    }

    if (already_clean) {
        DWORD ci_opts = 0;
        if (is_live_hvci_active(&ci_opts)) {
            /* BCD and the registry are both off, and WMI reports no running HVCI
             * service. These CI option bits can remain set as policy remnants, so
             * they are diagnostic only and must not block mapping. */
            char msg[256];
            snprintf(msg, sizeof(msg), "Kernel CI flags 0x%lX reported; BCD and registry are off - continuing.", (unsigned long)ci_opts);
            send_log("System", msg, "");
        }
        return true;
    }

    send_log("System", "Configuring system security settings (HVCI, VBS, Hypervisor)...", "info");

    for (const auto& item : REQUIRED_SECURITY_SETTINGS) {
        set_reg_dword_val(item.root, item.subkey, item.value_name, item.expected_val);
    }
    set_hypervisor_launch_type_off();

    /* Also configure CI policy (VerifiedAndReputablePolicyState = 0) and refresh */
    HKEY hCiKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hCiKey) == ERROR_SUCCESS) {
        DWORD policyVal = 0;
        RegSetValueExW(hCiKey, L"VerifiedAndReputablePolicyState", 0, REG_DWORD, (const BYTE*)&policyVal, sizeof(policyVal));
        RegCloseKey(hCiKey);
    }

    wchar_t ps_ci_cmd[] = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "
        L"\"try { Set-ItemProperty -Path 'HKLM:\\SYSTEM\\CurrentControlSet\\Control\\CI\\Policy' -Name 'VerifiedAndReputablePolicyState' -Type DWord -Value 0 } catch {}; "
        L"try { Set-MpPreference -EnableVulnerableDriverBlocklist $false } catch {}; "
        L"try { '' | citool.exe -r } catch {}\"";
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = ps_ci_cmd;
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei) && sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 15000);
        CloseHandle(sei.hProcess);
    }

    send_log("System", "System configured. Please restart your PC and load again.", "err");
    MessageBoxW(g_hwnd,
        L"System configured.\n\nPlease restart your PC and load again.",
        L"System Configured - Restart Required",
        MB_ICONINFORMATION | MB_OK);

    return false;
}

static void run_hidden_cmd(const wchar_t* cmd_args, DWORD wait_ms = 12000);

static bool do_map_driver() {
    if (is_driver_loaded()) {
        send_log("Driver", "Kernel IOCTL driver is already loaded and active.", "ok");
        return true;
    }

    if (!ensure_system_security_configured()) {
        return false;
    }

    if (is_kernel_service_running(L"vgk")) {
        send_log("Prep", "Stopping Riot Vanguard (vgk/vgc) before mapping...", "");
        run_hidden_cmd(L"sc stop vgc & sc stop vgk & taskkill /F /IM vgtray.exe", 10000);
        Sleep(400);
        if (is_kernel_service_running(L"vgk")) {
            send_log("Error", "Riot Vanguard kernel driver (vgk) is active and cannot be unloaded live. Exit Vanguard & restart PC to avoid BSOD.", "err");
            return false;
        }
    }
    if (is_kernel_service_running(L"FACEIT")) {
        send_log("Prep", "Stopping FACEIT driver before mapping...", "");
        run_hidden_cmd(L"sc stop FACEIT", 8000);
    }

    ensure_payloads_extracted();
    wchar_t drv_src[MAX_PATH], drv_dst[MAX_PATH], kd2_path[MAX_PATH];
    swprintf_s(drv_src, L"%ls\\driver.sys", g_run_dir);
    swprintf_s(drv_dst, L"%ls\\kernel-mode.sys", g_run_dir);
    swprintf_s(kd2_path, L"%ls\\kd2.exe", g_run_dir);

    if (GetFileAttributesW(kd2_path) == INVALID_FILE_ATTRIBUTES) {
        send_log("Error", "kd2.exe not found in 1_run folder!", "err");
        return false;
    }
    if (GetFileAttributesW(drv_src) != INVALID_FILE_ATTRIBUTES) {
        CopyFileW(drv_src, drv_dst, FALSE);
    }
    if (GetFileAttributesW(drv_dst) == INVALID_FILE_ATTRIBUTES) {
        send_log("Error", "driver.sys / kernel-mode.sys not found!", "err");
        return false;
    }

    /* Disable vulnerable driver blocklist (CI policy) before loading driver:
     * Set-ItemProperty -Path "HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy" -Name "VerifiedAndReputablePolicyState" -Type DWord -Value 0; citool.exe -r
     */
    send_log("CI Policy", "Configuring CI Policy (VerifiedAndReputablePolicyState=0)...", "info");

    HKEY hCiKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", 0, KEY_SET_VALUE, &hCiKey) == ERROR_SUCCESS) {
        DWORD policyVal = 0;
        RegSetValueExW(hCiKey, L"VerifiedAndReputablePolicyState", 0, REG_DWORD, (const BYTE*)&policyVal, sizeof(policyVal));
        RegCloseKey(hCiKey);
    }

    wchar_t ps_ci_cmd[] = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "
        L"\"try { Set-ItemProperty -Path 'HKLM:\\SYSTEM\\CurrentControlSet\\Control\\CI\\Policy' -Name 'VerifiedAndReputablePolicyState' -Type DWord -Value 0 } catch {}; "
        L"try { Set-MpPreference -EnableVulnerableDriverBlocklist $false } catch {}; "
        L"try { '' | citool.exe -r } catch {}\"";

    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = ps_ci_cmd;
    sei.nShow = SW_HIDE;

    if (ShellExecuteExW(&sei)) {
        if (sei.hProcess) {
            WaitForSingleObject(sei.hProcess, 15000);
            CloseHandle(sei.hProcess);
        }
    }

    wchar_t cmd[MAX_PATH * 2 + 32];
    swprintf_s(cmd, L"\"%ls\" \"%ls\" --auto", kd2_path, drv_dst);

    HANDLE hPipeRead = NULL, hPipeWrite = NULL;
    SECURITY_ATTRIBUTES saPipe = { sizeof(saPipe), NULL, TRUE };
    CreatePipe(&hPipeRead, &hPipeWrite, &saPipe, 0);
    if (hPipeRead) SetHandleInformation(hPipeRead, HANDLE_FLAG_INHERIT, 0);

    SetEnvironmentVariableA("PRESTIGE_USER", "supply");

    STARTUPINFOW si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW | (hPipeWrite ? STARTF_USESTDHANDLES : 0);
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = hPipeWrite;
    si.hStdError = hPipeWrite;

    if (!CreateProcessW(kd2_path, cmd, NULL, NULL, hPipeWrite ? TRUE : FALSE, CREATE_NO_WINDOW, NULL, g_run_dir, &si, &pi)) {
        if (hPipeWrite) CloseHandle(hPipeWrite);
        if (hPipeRead) CloseHandle(hPipeRead);
        send_log("Error", "Could not start kd2.exe mapper.", "err");
        return false;
    }
    if (hPipeWrite) CloseHandle(hPipeWrite);

    std::string kd_out;
    if (hPipeRead) {
        char buf[1024];
        DWORD rd = 0;
        while (ReadFile(hPipeRead, buf, sizeof(buf) - 1, &rd, NULL) && rd > 0) {
            buf[rd] = '\0';
            kd_out += buf;
        }
        CloseHandle(hPipeRead);
    }

    WaitForSingleObject(pi.hProcess, 60000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    /* sc_drv initializes its private IOCTL device via IoCreateDriver on a
     * system thread, so wait briefly for \Device\NaCF<suffix> after kd2 exits. */
    for (int wait_i = 0; wait_i < 50; ++wait_i) {
        if (is_driver_loaded()) {
            send_log("Driver", "Kernel driver mapped and verified (UD IOCTL active)!", "ok");
            return true;
        }
        Sleep(200);
    }
    if (!kd_out.empty()) {
        size_t pos = 0;
        while (pos < kd_out.size()) {
            size_t eol = kd_out.find_first_of("\r\n", pos);
            std::string line = (eol == std::string::npos) ? kd_out.substr(pos) : kd_out.substr(pos, eol - pos);
            if (!line.empty()) send_log("Mapper", line.c_str(), "err");
            if (eol == std::string::npos) break;
            pos = kd_out.find_first_not_of("\r\n", eol);
            if (pos == std::string::npos) break;
        }
    }
    char err[128];
    snprintf(err, sizeof(err), "Mapper finished with code %lu, but kernel IOCTL device is not responding.", (unsigned long)exit_code);
    send_log("Error", err, "err");
    return false;
}


static void run_hidden_cmd(const wchar_t* cmd_args, DWORD wait_ms) {
    wchar_t full[1024];
    swprintf_s(full, L"cmd.exe /c %ls", cmd_args);
    STARTUPINFOW si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    if (CreateProcessW(NULL, full, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, wait_ms);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static bool has_module_loaded(DWORD pid, const wchar_t* mod_name) {
    if (!pid) return false;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me;
    me.dwSize = sizeof(me);
    bool found = false;
    if (Module32FirstW(snap, &me)) {
        do {
            if (_wcsicmp(me.szModule, mod_name) == 0) {
                found = true;
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return found;
}

struct EnumGameWndCtx {
    DWORD pid;
    HWND  hwnd;
};

static BOOL CALLBACK enum_game_wnd_cb(HWND hw, LPARAM lp) {
    EnumGameWndCtx* ctx = (EnumGameWndCtx*)lp;
    DWORD wpid = 0;
    GetWindowThreadProcessId(hw, &wpid);
    if (wpid == ctx->pid && IsWindowVisible(hw) && GetWindowTextLengthW(hw) > 0) {
        RECT rc = {0};
        GetWindowRect(hw, &rc);
        if ((rc.right - rc.left) > 200 && (rc.bottom - rc.top) > 150) {
            ctx->hwnd = hw;
            return FALSE;
        }
    }
    return TRUE;
}

static HWND find_game_window(DWORD pid) {
    if (!pid) return NULL;
    EnumGameWndCtx ctx = { pid, NULL };
    EnumWindows(enum_game_wnd_cb, (LPARAM)&ctx);
    return ctx.hwnd;
}

static bool wait_for_game_ready(DWORD timeout_ms) {
    DWORD start = GetTickCount();
    DWORD pid = 0;
    bool announced_proc = false;
    DWORD last_state_post = 0;

    while (GetTickCount() - start < timeout_ms) {
        DWORD cur_pid = find_game_pid();
        if (cur_pid != pid) {
            pid = cur_pid;
            announced_proc = false;
        }
        DWORD now = GetTickCount();
        if (now - last_state_post >= 1000) {
            last_state_post = now;
            post_ui_msg(build_state_msg());
        }
        if (pid) {
            if (!announced_proc) {
                announced_proc = true;
                send_log("Game", "ROB RUN.exe detected, waiting for game window...", "");
            }
            HWND hw = find_game_window(pid);
            if (hw != NULL) {
                DWORD_PTR res = 0;
                if (SendMessageTimeoutW(hw, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &res) != 0) {
                    send_log("Game", "Game window active — waiting 15s for game to finish loading...", "");
                    for (int w = 0; w < 30; ++w) {
                        Sleep(500);
                        if (find_game_pid() == 0) return false;
                    }
                    return true;
                }
            }
        }
        Sleep(400);
    }
    return false;
}

__declspec(noinline) static bool do_launch_menu() {
    if (is_menu_running()) {
        HWND menu_wnd = FindWindowW(L"mrzvCoreWebMenu", NULL);
        if (menu_wnd) {
            ShowWindow(menu_wnd, SW_SHOW);
            SetForegroundWindow(menu_wnd);
        }
        send_log("Menu", "SUPPLY Menu is already running (Right Shift to toggle).", "ok");
        return true;
    }
    ensure_payloads_extracted();
    wchar_t exe_path[MAX_PATH], cmd[MAX_PATH + 32];
    swprintf_s(exe_path, L"%ls\\RobRunPort.exe", g_run_dir);
    swprintf_s(cmd, L"\"%ls\" --open", exe_path);

    STARTUPINFOW si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof(si);
    if (!CreateProcessW(exe_path, cmd, NULL, NULL, FALSE, 0, NULL, g_run_dir, &si, &pi)) {
        send_log("Error", "Could not launch RobRunPort.exe!", "err");
        return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    send_log("Menu", "SUPPLY Menu started! Use Right Shift to open/close.", "ok");
    return true;
}

/* ===== 1:1 Full Spoofer (Prestige_Menu_Komplett_SteamVault) ===== */
static void spoof_random_bytes(BYTE* buf, DWORD len) {
    if (BCryptGenRandom(NULL, buf, len, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) {
        ULONGLONG seed = GetTickCount64() ^ (ULONGLONG)GetCurrentProcessId();
        for (DWORD i = 0; i < len; ++i) {
            seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
            buf[i] = (BYTE)(seed >> 32);
        }
    }
}

static std::wstring spoof_new_hex(int len) {
    int byte_len = (len + 1) / 2;
    std::vector<BYTE> buf((size_t)byte_len, 0);
    spoof_random_bytes(buf.data(), (DWORD)byte_len);
    static const wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring out;
    out.reserve((size_t)len);
    for (int i = 0; i < byte_len && (int)out.size() < len; ++i) {
        out.push_back(hex[(buf[i] >> 4) & 0xF]);
        if ((int)out.size() < len) out.push_back(hex[buf[i] & 0xF]);
    }
    return out;
}

static std::wstring spoof_new_guid(bool braces, bool upper) {
    GUID g = {};
    if (FAILED(CoCreateGuid(&g))) {
        spoof_random_bytes((BYTE*)&g, sizeof(g));
    }
    wchar_t buf[64];
    swprintf_s(buf,
        upper ? (braces ? L"{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}"
                        : L"%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X")
              : (braces ? L"{%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}"
                        : L"%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x"),
        g.Data1, g.Data2, g.Data3,
        g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
        g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}

static std::string spoof_w2a(const std::wstring& ws) {
    std::string s;
    s.reserve(ws.size());
    for (wchar_t c : ws) s.push_back((c >= 32 && c < 127) ? (char)c : '?');
    return s;
}

static int spoof_kill_processes(const wchar_t* const* names, int count) {
    int killed = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe = {};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            bool match = false;
            for (int i = 0; i < count; ++i) {
                if (_wcsicmp(pe.szExeFile, names[i]) == 0) {
                    match = true;
                    break;
                }
            }
            if (match && pe.th32ProcessID != GetCurrentProcessId()) {
                HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
                if (hProc) {
                    if (TerminateProcess(hProc, 0)) {
                        WaitForSingleObject(hProc, 3500);
                        killed++;
                    }
                    CloseHandle(hProc);
                }
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return killed;
}

static int spoof_kill_game() {
    static const wchar_t* const procs[] = {
        L"ROB RUN.exe", L"RobRun.exe", L"start_protected_game.exe",
        L"UnityCrashHandler64.exe", L"UnityCrashHandler32.exe",
        L"EasyAntiCheat.exe", L"EasyAntiCheat_EOS.exe",
        L"eac_launcher.exe", L"BEService.exe",
        L"EpicGamesLauncher.exe", L"EpicWebHelper.exe",
        L"EOSOverlayRenderer-Win64-Shipping.exe", L"EOSOverlayRenderer-Win32-Shipping.exe",
        L"CrashReportClient.exe"
    };
    return spoof_kill_processes(procs, (int)(sizeof(procs) / sizeof(procs[0])));
}

static int spoof_kill_steam() {
    static const wchar_t* const procs[] = {
        L"ROB RUN.exe", L"RobRun.exe", L"start_protected_game.exe",
        L"UnityCrashHandler64.exe", L"UnityCrashHandler32.exe",
        L"steam.exe", L"steamwebhelper.exe",
        L"GameOverlayUI.exe", L"steamservice.exe",
        L"steamerrorreporter.exe", L"steamerrorreporter64.exe"
    };
    return spoof_kill_processes(procs, (int)(sizeof(procs) / sizeof(procs[0])));
}

static int spoof_set_hklm_sz_both(const wchar_t* subKey, const wchar_t* name, const std::wstring& val) {
    int ok = 0;
    const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM v : views) {
        HKEY hKey = NULL;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, NULL, REG_OPTION_NON_VOLATILE,
                            KEY_SET_VALUE | v, NULL, &hKey, NULL) == ERROR_SUCCESS && hKey) {
            DWORD cb = (DWORD)((val.size() + 1) * sizeof(wchar_t));
            if (RegSetValueExW(hKey, name, 0, REG_SZ, (const BYTE*)val.c_str(), cb) == ERROR_SUCCESS) ok++;
            RegCloseKey(hKey);
        }
    }
    return ok;
}

static int spoof_set_hklm_dword_both(const wchar_t* subKey, const wchar_t* name, DWORD val) {
    int ok = 0;
    const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM v : views) {
        HKEY hKey = NULL;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, NULL, REG_OPTION_NON_VOLATILE,
                            KEY_SET_VALUE | v, NULL, &hKey, NULL) == ERROR_SUCCESS && hKey) {
            if (RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val)) == ERROR_SUCCESS) ok++;
            RegCloseKey(hKey);
        }
    }
    return ok;
}

static int spoof_set_hklm_bin_both(const wchar_t* subKey, const wchar_t* name, const BYTE* data, DWORD len) {
    int ok = 0;
    const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM v : views) {
        HKEY hKey = NULL;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, NULL, REG_OPTION_NON_VOLATILE,
                            KEY_SET_VALUE | v, NULL, &hKey, NULL) == ERROR_SUCCESS && hKey) {
            if (RegSetValueExW(hKey, name, 0, REG_BINARY, data, len) == ERROR_SUCCESS) ok++;
            RegCloseKey(hKey);
        }
    }
    return ok;
}

static int spoof_set_hklm_multisz_both(const wchar_t* subKey, const wchar_t* name, const std::wstring& val) {
    int ok = 0;
    std::vector<wchar_t> buf(val.begin(), val.end());
    buf.push_back(L'\0');
    buf.push_back(L'\0');
    const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    for (REGSAM v : views) {
        HKEY hKey = NULL;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, NULL, REG_OPTION_NON_VOLATILE,
                            KEY_SET_VALUE | v, NULL, &hKey, NULL) == ERROR_SUCCESS && hKey) {
            DWORD cb = (DWORD)(buf.size() * sizeof(wchar_t));
            if (RegSetValueExW(hKey, name, 0, REG_MULTI_SZ, (const BYTE*)buf.data(), cb) == ERROR_SUCCESS) ok++;
            RegCloseKey(hKey);
        }
    }
    return ok;
}

static void spoof_del_tree_root(HKEY root, const wchar_t* subKey, REGSAM view) {
    std::wstring full(subKey);
    size_t pos = full.find_last_of(L'\\');
    if (pos == std::wstring::npos) {
        HKEY hOpen = NULL;
        if (RegOpenKeyExW(root, L"", 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | view, &hOpen) == ERROR_SUCCESS && hOpen) {
            RegDeleteTreeW(hOpen, full.c_str());
            RegCloseKey(hOpen);
        }
        return;
    }
    std::wstring parent = full.substr(0, pos);
    std::wstring leaf = full.substr(pos + 1);
    HKEY hParent = NULL;
    if (RegOpenKeyExW(root, parent.c_str(), 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | view, &hParent) == ERROR_SUCCESS && hParent) {
        RegDeleteTreeW(hParent, leaf.c_str());
        RegCloseKey(hParent);
    }
}

static void spoof_del_hklm_both(const wchar_t* subKey) {
    spoof_del_tree_root(HKEY_LOCAL_MACHINE, subKey, KEY_WOW64_64KEY);
    spoof_del_tree_root(HKEY_LOCAL_MACHINE, subKey, KEY_WOW64_32KEY);
}

static void spoof_del_hkcu(const wchar_t* subKey) {
    spoof_del_tree_root(HKEY_CURRENT_USER, subKey, 0);
}

static bool spoof_dir_exists(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static bool spoof_file_exists(const wchar_t* path) {
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES) && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void spoof_force_del_file(const wchar_t* path) {
    if (!path || !*path) return;
    if (spoof_file_exists(path)) {
        SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(path);
    }
}

static void spoof_force_del_dir(const std::wstring& dir) {
    if (dir.empty() || !spoof_dir_exists(dir.c_str())) return;
    WIN32_FIND_DATAW fd = {};
    std::wstring pattern = dir + L"\\*";
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            std::wstring item = dir + L"\\" + fd.cFileName;
            SetFileAttributesW(item.c_str(), FILE_ATTRIBUTE_NORMAL);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                spoof_force_del_dir(item);
            } else {
                DeleteFileW(item.c_str());
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    SetFileAttributesW(dir.c_str(), FILE_ATTRIBUTE_NORMAL);
    RemoveDirectoryW(dir.c_str());
}

static std::wstring spoof_get_known_dir(int csidl) {
    wchar_t buf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, csidl, NULL, SHGFP_TYPE_CURRENT, buf))) {
        return buf;
    }
    return L"";
}

static std::wstring spoof_get_env_dir(const wchar_t* name) {
    wchar_t buf[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
    return (n > 0 && n < MAX_PATH) ? std::wstring(buf) : L"";
}

static std::wstring spoof_reg_get_hkcu_str(const wchar_t* subKey, const wchar_t* valName) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey) return L"";
    wchar_t buf[MAX_PATH] = {0};
    DWORD cb = sizeof(buf), type = 0;
    LONG r = RegQueryValueExW(hKey, valName, NULL, &type, (LPBYTE)buf, &cb);
    RegCloseKey(hKey);
    if (r == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        buf[MAX_PATH - 1] = L'\0';
        return buf;
    }
    return L"";
}

static std::wstring spoof_get_steam_exe() {
    std::wstring path = spoof_reg_get_hkcu_str(L"Software\\Valve\\Steam", L"SteamExe");
    for (wchar_t& ch : path) if (ch == L'/') ch = L'\\';
    if (!path.empty() && spoof_file_exists(path.c_str())) return path;

    std::wstring pf86 = spoof_get_known_dir(CSIDL_PROGRAM_FILESX86);
    if (!pf86.empty()) {
        std::wstring c = pf86 + L"\\Steam\\steam.exe";
        if (spoof_file_exists(c.c_str())) return c;
    }
    std::wstring pf = spoof_get_known_dir(CSIDL_PROGRAM_FILES);
    if (!pf.empty()) {
        std::wstring c = pf + L"\\Steam\\steam.exe";
        if (spoof_file_exists(c.c_str())) return c;
    }
    return L"";
}

static std::vector<std::wstring> spoof_get_steam_dirs() {
    std::vector<std::wstring> dirs;
    auto add_unique = [&](std::wstring d) {
        for (wchar_t& ch : d) if (ch == L'/') ch = L'\\';
        while (!d.empty() && d.back() == L'\\') d.pop_back();
        if (d.empty() || !spoof_dir_exists(d.c_str())) return;
        for (const auto& ex : dirs) if (_wcsicmp(ex.c_str(), d.c_str()) == 0) return;
        dirs.push_back(d);
    };

    std::wstring exe = spoof_get_steam_exe();
    if (!exe.empty()) {
        size_t pos = exe.find_last_of(L'\\');
        if (pos != std::wstring::npos) add_unique(exe.substr(0, pos));
    }
    add_unique(spoof_reg_get_hkcu_str(L"Software\\Valve\\Steam", L"SteamPath"));
    {
        HKEY hLm = NULL;
        const REGSAM views[2] = { KEY_WOW64_32KEY, KEY_WOW64_64KEY };
        for (REGSAM v : views) {
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", 0, KEY_READ | v, &hLm) == ERROR_SUCCESS && hLm) {
                wchar_t buf[MAX_PATH] = {0};
                DWORD cb = sizeof(buf), type = 0;
                if (RegQueryValueExW(hLm, L"InstallPath", NULL, &type, (LPBYTE)buf, &cb) == ERROR_SUCCESS &&
                    (type == REG_SZ || type == REG_EXPAND_SZ)) {
                    buf[MAX_PATH - 1] = L'\0';
                    add_unique(buf);
                }
                RegCloseKey(hLm);
            }
        }
    }
    std::wstring pf86 = spoof_get_known_dir(CSIDL_PROGRAM_FILESX86);
    if (!pf86.empty()) add_unique(pf86 + L"\\Steam");
    std::wstring pf = spoof_get_known_dir(CSIDL_PROGRAM_FILES);
    if (!pf.empty()) add_unique(pf + L"\\Steam");
    return dirs;
}

static void spoof_clean_steam_dir_files(const std::wstring& steamDir) {
    /* Delete ssfn* sentry tokens inside the Steam root. */
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW((steamDir + L"\\ssfn*").c_str(), &fd);
    if (hFind != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                spoof_force_del_file((steamDir + L"\\" + fd.cFileName).c_str());
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }

    spoof_force_del_file((steamDir + L"\\config\\loginusers.vdf").c_str());
    spoof_force_del_file((steamDir + L"\\config\\SteamAppData.vdf").c_str());
    spoof_force_del_dir(steamDir + L"\\config\\htmlcache");
    spoof_force_del_dir(steamDir + L"\\config\\avatarcache");
    spoof_force_del_dir(steamDir + L"\\appcache\\httpcache");
    spoof_force_del_dir(steamDir + L"\\dumps");
    spoof_force_del_dir(steamDir + L"\\logs");

    /* Strip ConnectCache / Accounts / Sentry / MTBF blocks from config.vdf if present, keeping game/library settings. */
    std::wstring cfgPath = steamDir + L"\\config\\config.vdf";
    HANDLE hCfg = CreateFileW(cfgPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hCfg != INVALID_HANDLE_VALUE) {
        DWORD sz = GetFileSize(hCfg, NULL);
        if (sz > 0 && sz < 4 * 1024 * 1024) {
            std::string raw(sz, '\0');
            DWORD rd = 0;
            if (ReadFile(hCfg, &raw[0], sz, &rd, NULL) && rd == sz) {
                CloseHandle(hCfg);
                hCfg = INVALID_HANDLE_VALUE;
                static const char* const stripKeys[] = { "\"Accounts\"", "\"ConnectCache\"", "\"SentryFile\"", "\"MTBF\"" };
                bool modified = false;
                for (const char* sk : stripKeys) {
                    for (;;) {
                        size_t kpos = raw.find(sk);
                        if (kpos == std::string::npos) break;
                        size_t lineStart = raw.rfind('\n', kpos);
                        lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
                        size_t afterKey = kpos + strlen(sk);
                        while (afterKey < raw.size() && (raw[afterKey] == ' ' || raw[afterKey] == '\t' || raw[afterKey] == '\r' || raw[afterKey] == '\n'))
                            ++afterKey;
                        if (afterKey < raw.size() && raw[afterKey] == '{') {
                            int depth = 0;
                            bool inStr = false;
                            size_t endPos = afterKey;
                            for (; endPos < raw.size(); ++endPos) {
                                char c = raw[endPos];
                                if (c == '"' && (endPos == 0 || raw[endPos - 1] != '\\')) inStr = !inStr;
                                else if (!inStr) {
                                    if (c == '{') ++depth;
                                    else if (c == '}' && --depth == 0) { ++endPos; break; }
                                }
                            }
                            while (endPos < raw.size() && (raw[endPos] == '\r' || raw[endPos] == '\n')) ++endPos;
                            raw.erase(lineStart, endPos - lineStart);
                            modified = true;
                        } else {
                            size_t eol = raw.find('\n', afterKey);
                            size_t endPos = (eol == std::string::npos) ? raw.size() : eol + 1;
                            raw.erase(lineStart, endPos - lineStart);
                            modified = true;
                        }
                    }
                }
                if (modified) {
                    HANDLE hOut = CreateFileW(cfgPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (hOut != INVALID_HANDLE_VALUE) {
                        DWORD wr = 0;
                        WriteFile(hOut, raw.data(), (DWORD)raw.size(), &wr, NULL);
                        CloseHandle(hOut);
                    }
                }
            }
        }
        if (hCfg != INVALID_HANDLE_VALUE) CloseHandle(hCfg);
    }
}

static std::vector<std::wstring> spoof_get_robrun_game_dirs() {
    std::vector<std::wstring> dirs;
    auto add_dir = [&](const std::wstring& d) {
        if (!d.empty() && spoof_dir_exists(d.c_str())) dirs.push_back(d);
    };
    for (const auto& sd : spoof_get_steam_dirs()) {
        add_dir(sd + L"\\steamapps\\common\\ROB RUN");
        std::wstring libPath = sd + L"\\steamapps\\libraryfolders.vdf";
        HANDLE hf = CreateFileW(libPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            DWORD sz = GetFileSize(hf, NULL);
            if (sz > 0 && sz < 1024 * 1024) {
                std::string raw(sz, '\0');
                DWORD rd = 0;
                if (ReadFile(hf, &raw[0], sz, &rd, NULL) && rd == sz) {
                    size_t pos = 0;
                    while ((pos = raw.find("\"path\"", pos)) != std::string::npos) {
                        size_t q1 = raw.find('"', pos + 6);
                        size_t q2 = (q1 != std::string::npos) ? raw.find('"', q1 + 1) : std::string::npos;
                        if (q2 == std::string::npos) break;
                        std::string p = raw.substr(q1 + 1, q2 - q1 - 1);
                        std::wstring wp;
                        for (size_t i = 0; i < p.size(); ++i) {
                            if (p[i] == '\\' && i + 1 < p.size() && p[i + 1] == '\\') { wp.push_back(L'\\'); ++i; }
                            else wp.push_back((wchar_t)(unsigned char)p[i]);
                        }
                        add_dir(wp + L"\\steamapps\\common\\ROB RUN");
                        pos = q2 + 1;
                    }
                }
            }
            CloseHandle(hf);
        }
    }
    return dirs;
}

static int spoof_clean_steam_app_cache() {
    int removed = 0;
    for (const auto& steamDir : spoof_get_steam_dirs()) {
        std::wstring userdata = steamDir + L"\\userdata";
        if (!spoof_dir_exists(userdata.c_str())) continue;
        WIN32_FIND_DATAW fd = {};
        HANDLE hFind = FindFirstFileW((userdata + L"\\*").c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) continue;
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                std::wstring appCache = userdata + L"\\" + fd.cFileName + L"\\4262460";
                if (spoof_dir_exists(appCache.c_str())) {
                    spoof_force_del_dir(appCache);
                    if (!spoof_dir_exists(appCache.c_str())) removed++;
                }
            }
        } while (FindNextFileW(hFind, &fd));
        FindClose(hFind);
    }
    return removed;
}

static void spoof_steam_logout() {
    run_hidden_cmd(L"sc stop \"Steam Client Service\"", 3000);
    spoof_kill_steam();
    Sleep(500);
    spoof_kill_steam();

    HKEY hSteam = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, NULL, &hSteam, NULL) == ERROR_SUCCESS && hSteam) {
        RegDeleteValueW(hSteam, L"AutoLoginUser");
        RegDeleteValueW(hSteam, L"PseudoUUID");
        DWORD zero = 0;
        RegSetValueExW(hSteam, L"RememberPassword", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
        RegSetValueExW(hSteam, L"AlreadyRetriedOfflineMode", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
        RegCloseKey(hSteam);
    }

    HKEY hAp = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, NULL, &hAp, NULL) == ERROR_SUCCESS && hAp) {
        DWORD zero = 0;
        RegSetValueExW(hAp, L"ActiveUser", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
        RegCloseKey(hAp);
    }

    spoof_del_hkcu(L"Software\\Valve\\Steam\\Users");

    for (const auto& steamDir : spoof_get_steam_dirs()) {
        spoof_clean_steam_dir_files(steamDir);
    }
    std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
    if (!localAppData.empty()) {
        spoof_force_del_dir(localAppData + L"\\Steam");
    }
    std::wstring appData = spoof_get_known_dir(CSIDL_APPDATA);
    if (!appData.empty()) {
        spoof_force_del_dir(appData + L"\\Steam");
    }
    spoof_clean_steam_app_cache();
}

static bool spoof_launch_unelevated(const wchar_t* exePath, const wchar_t* args, const wchar_t* workDir) {
    HWND shellWnd = GetShellWindow();
    if (!shellWnd) return false;
    DWORD shellPid = 0;
    GetWindowThreadProcessId(shellWnd, &shellPid);
    if (!shellPid) return false;

    HANDLE hShellProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, shellPid);
    if (!hShellProc) return false;

    HANDLE hShellTok = NULL;
    HANDLE hDupTok = NULL;
    bool launched = false;
    if (OpenProcessToken(hShellProc, TOKEN_DUPLICATE, &hShellTok) && hShellTok) {
        if (DuplicateTokenEx(hShellTok, TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
                             NULL, SecurityImpersonation, TokenPrimary, &hDupTok) && hDupTok) {
            std::wstring cmdLine = std::wstring(L"\"") + exePath + L"\"";
            if (args && *args) cmdLine += std::wstring(L" ") + args;
            std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
            cmdBuf.push_back(L'\0');

            STARTUPINFOW si = {0};
            PROCESS_INFORMATION pi = {0};
            si.cb = sizeof(si);
            if (CreateProcessWithTokenW(hDupTok, 0, exePath, cmdBuf.data(), 0, NULL, workDir, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
                launched = true;
            }
            CloseHandle(hDupTok);
        }
        CloseHandle(hShellTok);
    }
    CloseHandle(hShellProc);
    return launched;
}

static bool spoof_start_steam_manual() {
    std::wstring path = spoof_get_steam_exe();
    if (path.empty()) return false;

    HKEY hSteam = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_SET_VALUE, NULL, &hSteam, NULL) == ERROR_SUCCESS && hSteam) {
        RegDeleteValueW(hSteam, L"AutoLoginUser");
        DWORD zero = 0;
        RegSetValueExW(hSteam, L"RememberPassword", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
        RegCloseKey(hSteam);
    }

    std::wstring workDir = path;
    size_t pos = workDir.find_last_of(L'\\');
    if (pos != std::wstring::npos) workDir = workDir.substr(0, pos);
    if (spoof_launch_unelevated(path.c_str(), L"-login", workDir.c_str())) {
        return true;
    }
    HINSTANCE hi = ShellExecuteW(NULL, L"open", path.c_str(), L"-login", workDir.c_str(), SW_SHOWNORMAL);
    return (INT_PTR)hi > 32;
}

static bool spoof_contains_ci(const std::wstring& hay, const wchar_t* needle) {
    if (!needle || !*needle) return true;
    std::wstring h = hay, n = needle;
    for (wchar_t& c : h) c = (wchar_t)towlower(c);
    for (wchar_t& c : n) c = (wchar_t)towlower(c);
    return h.find(n) != std::wstring::npos;
}

static bool spoof_is_physical_nic(const IP_ADAPTER_ADDRESSES* aa) {
    if (!aa) return false;
    if (aa->IfType != IF_TYPE_ETHERNET_CSMACD && aa->IfType != IF_TYPE_IEEE80211) return false;
    std::wstring desc;
    if (aa->Description) desc += aa->Description;
    desc += L" ";
    if (aa->FriendlyName) desc += aa->FriendlyName;
    static const wchar_t* const skip[] = {
        L"Virtual", L"Bluetooth", L"WireSock", L"TAP", L"TUN", L"Loopback",
        L"Hyper-V", L"VMware", L"VirtualBox", L"Kernel Debug", L"WAN Miniport", L"Wi-Fi Direct"
    };
    for (const wchar_t* s : skip) {
        if (spoof_contains_ci(desc, s)) return false;
    }
    return true;
}

static std::wstring spoof_fmt_mac_bytes(const BYTE* addr, ULONG len) {
    if (!addr || len != 6) return L"";
    wchar_t buf[20];
    swprintf_s(buf, L"%02X%02X%02X%02X%02X%02X", addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
    return buf;
}

static void spoof_new_mac_pair(BYTE outBytes[6], std::wstring& outHex) {
    spoof_random_bytes(outBytes, 6);
    outBytes[0] = (BYTE)((outBytes[0] & 0xFC) | 0x02);
    outHex = spoof_fmt_mac_bytes(outBytes, 6);
}

static std::map<std::wstring, std::wstring> spoof_snapshot_physical_macs() {
    std::map<std::wstring, std::wstring> macs;
    ULONG sz = 16384;
    std::vector<BYTE> buf(sz);
    ULONG ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, NULL, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buf.resize(sz);
        ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, NULL, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
    }
    if (ret == NO_ERROR) {
        for (PIP_ADAPTER_ADDRESSES aa = (PIP_ADAPTER_ADDRESSES)buf.data(); aa; aa = aa->Next) {
            if (!spoof_is_physical_nic(aa) || !aa->AdapterName) continue;
            std::wstring id;
            for (const char* p = aa->AdapterName; *p; ++p) id.push_back((wchar_t)towupper((unsigned char)*p));
            macs[id] = spoof_fmt_mac_bytes(aa->PhysicalAddress, aa->PhysicalAddressLength);
        }
    }
    return macs;
}

static void spoof_mac_step() {
    struct NicInfo { std::wstring friendly; std::wstring oldMac; bool wasUp; };
    std::map<std::wstring, NicInfo> targets;

    ULONG sz = 16384;
    std::vector<BYTE> buf(sz);
    ULONG ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, NULL, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buf.resize(sz);
        ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, NULL, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
    }
    if (ret == NO_ERROR) {
        for (PIP_ADAPTER_ADDRESSES aa = (PIP_ADAPTER_ADDRESSES)buf.data(); aa; aa = aa->Next) {
            if (!spoof_is_physical_nic(aa) || !aa->AdapterName) continue;
            std::wstring id;
            for (const char* p = aa->AdapterName; *p; ++p) id.push_back((wchar_t)towupper((unsigned char)*p));
            NicInfo ni;
            ni.friendly = aa->FriendlyName ? aa->FriendlyName : L"";
            ni.oldMac = spoof_fmt_mac_bytes(aa->PhysicalAddress, aa->PhysicalAddressLength);
            ni.wasUp = (aa->OperStatus == IfOperStatusUp);
            targets[id] = ni;
        }
    }

    const wchar_t* netClassPath = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e972-e325-11ce-bfc1-08002be10318}";
    HKEY hCls = NULL;
    int changed = 0;
    std::wstring firstNew;
    BYTE firstMacBytes[6] = {0};
    bool haveFirstMac = false;
    std::vector<std::wstring> restartedGuids;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, netClassPath, 0, KEY_READ | KEY_WOW64_64KEY, &hCls) == ERROR_SUCCESS && hCls) {
        wchar_t subName[128];
        for (DWORD idx = 0; ; ++idx) {
            DWORD subLen = 128;
            if (RegEnumKeyExW(hCls, idx, subName, &subLen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            if (_wcsicmp(subName, L"Properties") == 0) continue;
            HKEY hSub = NULL;
            if (RegOpenKeyExW(hCls, subName, 0, KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY, &hSub) == ERROR_SUCCESS && hSub) {
                wchar_t cfgId[128] = {0};
                DWORD cb = sizeof(cfgId), type = 0;
                if (RegQueryValueExW(hSub, L"NetCfgInstanceId", NULL, &type, (LPBYTE)cfgId, &cb) == ERROR_SUCCESS && type == REG_SZ) {
                    std::wstring keyId;
                    for (wchar_t* p = cfgId; *p; ++p) keyId.push_back((wchar_t)towupper(*p));
                    auto it = targets.find(keyId);
                    if (it != targets.end()) {
                        BYTE macBytes[6] = {0};
                        std::wstring newMac;
                        spoof_new_mac_pair(macBytes, newMac);
                        if (RegSetValueExW(hSub, L"NetworkAddress", 0, REG_SZ,
                                           (const BYTE*)newMac.c_str(), (DWORD)((newMac.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS) {
                            if (firstNew.empty()) {
                                firstNew = newMac;
                                memcpy(firstMacBytes, macBytes, 6);
                                haveFirstMac = true;
                            }
                            changed++;
                            restartedGuids.push_back(keyId);

                            /* Primary: restart physical NIC cleanly via NetAdapter CIM + PnP restart fallback. */
                            std::wstring psCmd = L"powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \""
                                L"$a = Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object { $_.InterfaceGuid -eq '" + keyId + L"' }; "
                                L"if ($a) { try { $a | Restart-NetAdapter -Confirm:$false -ErrorAction Stop } "
                                L"catch { try { if ($a.PnPDeviceID) { pnputil /restart-device $a.PnPDeviceID | Out-Null } } catch {} } }\"";
                            run_hidden_cmd(psCmd.c_str(), 10000);

                            if (!it->second.friendly.empty()) {
                                std::wstring safeName;
                                for (wchar_t c : it->second.friendly) if (c != L'"') safeName.push_back(c);
                                auto liveNow = spoof_snapshot_physical_macs();
                                auto lit = liveNow.find(keyId);
                                if (lit == liveNow.end() || _wcsicmp(lit->second.c_str(), newMac.c_str()) != 0) {
                                    std::wstring cmdOff = L"netsh interface set interface name=\"" + safeName + L"\" admin=disabled";
                                    std::wstring cmdOn  = L"netsh interface set interface name=\"" + safeName + L"\" admin=enabled";
                                    run_hidden_cmd(cmdOff.c_str(), 6000);
                                    Sleep(1000);
                                    run_hidden_cmd(cmdOn.c_str(), 6000);
                                }
                            }
                        }
                    }
                }
                RegCloseKey(hSub);
            }
        }
        RegCloseKey(hCls);
    }

    if (haveFirstMac) {
        /* Replace IPv6 Dhcpv6DUID (contains old hardware MAC + timestamp). */
        BYTE duid[14] = { 0x00, 0x01, 0x00, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        spoof_random_bytes(duid + 4, 4);
        memcpy(duid + 8, firstMacBytes, 6);
        spoof_set_hklm_bin_both(L"SYSTEM\\CurrentControlSet\\Services\\Tcpip6\\Parameters", L"Dhcpv6DUID", duid, sizeof(duid));
    }

    if (changed > 0) {
        /* Poll briefly for at least one physical interface to settle and verify live MAC change. */
        int verified = 0;
        for (int wait = 0; wait < 12; ++wait) {
            Sleep(450);
            auto after = spoof_snapshot_physical_macs();
            for (const auto& g : restartedGuids) {
                auto oit = targets.find(g);
                auto nit = after.find(g);
                if (oit != targets.end() && nit != after.end() && !nit->second.empty() &&
                    _wcsicmp(oit->second.oldMac.c_str(), nit->second.c_str()) != 0) {
                    verified++;
                }
            }
            if (verified > 0) break;
        }
        char msg[200];
        if (verified > 0) {
            snprintf(msg, sizeof(msg), "MAC spoofed (%d adapter(s), %d verified live) -> %s",
                     changed, verified, spoof_w2a(firstNew).c_str());
            send_log("Spoof", msg, "ok");
        } else {
            snprintf(msg, sizeof(msg), "MAC registry updated (%d adapter(s) -> %s); driver kept old MAC or still reconnecting.",
                     changed, spoof_w2a(firstNew).c_str());
            send_log("Spoof", msg, "");
        }
    } else {
        send_log("Spoof", "MAC spoof skipped/failed (check Admin rights or physical NICs).", "err");
    }
}

static void spoof_scsi_and_disk_reg(int& written) {
    /* Randomize registry SCSI Logical Unit SerialNumbers and DiskPeripheral identifiers. */
    HKEY hScsi = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\Scsi", 0, KEY_READ | KEY_WOW64_64KEY, &hScsi) == ERROR_SUCCESS && hScsi) {
        wchar_t portName[128];
        for (DWORD pi = 0; ; ++pi) {
            DWORD plen = 128;
            if (RegEnumKeyExW(hScsi, pi, portName, &plen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            std::wstring portPath = std::wstring(L"HARDWARE\\DEVICEMAP\\Scsi\\") + portName;
            HKEY hPort = NULL;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, portPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hPort) != ERROR_SUCCESS || !hPort) continue;
            wchar_t busName[128];
            for (DWORD bi = 0; ; ++bi) {
                DWORD blen = 128;
                if (RegEnumKeyExW(hPort, bi, busName, &blen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                if (_wcsnicmp(busName, L"Scsi Bus", 8) != 0) continue;
                std::wstring busPath = portPath + L"\\" + busName;
                HKEY hBus = NULL;
                if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, busPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hBus) != ERROR_SUCCESS || !hBus) continue;
                wchar_t tgtName[128];
                for (DWORD ti = 0; ; ++ti) {
                    DWORD tlen = 128;
                    if (RegEnumKeyExW(hBus, ti, tgtName, &tlen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                    if (_wcsnicmp(tgtName, L"Target Id", 9) != 0) continue;
                    std::wstring tgtPath = busPath + L"\\" + tgtName;
                    HKEY hTgt = NULL;
                    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, tgtPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hTgt) != ERROR_SUCCESS || !hTgt) continue;
                    wchar_t lunName[128];
                    for (DWORD li = 0; ; ++li) {
                        DWORD llen = 128;
                        if (RegEnumKeyExW(hTgt, li, lunName, &llen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                        std::wstring lunPath = tgtPath + L"\\" + lunName;
                        HKEY hLun = NULL;
                        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, lunPath.c_str(), 0, KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY, &hLun) == ERROR_SUCCESS && hLun) {
                            DWORD t = 0, cb = 0;
                            if (RegQueryValueExW(hLun, L"SerialNumber", NULL, &t, NULL, &cb) == ERROR_SUCCESS) {
                                std::wstring sn = spoof_new_hex(16);
                                if (RegSetValueExW(hLun, L"SerialNumber", 0, REG_SZ,
                                                   (const BYTE*)sn.c_str(), (DWORD)((sn.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS) {
                                    written++;
                                }
                            }
                            RegCloseKey(hLun);
                        }
                    }
                    RegCloseKey(hTgt);
                }
                RegCloseKey(hBus);
            }
            RegCloseKey(hPort);
        }
        RegCloseKey(hScsi);
    }

    const wchar_t* diskBase = L"HARDWARE\\DESCRIPTION\\System\\MultifunctionAdapter\\0\\DiskController\\0\\DiskPeripheral";
    HKEY hDisks = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, diskBase, 0, KEY_READ | KEY_WOW64_64KEY, &hDisks) == ERROR_SUCCESS && hDisks) {
        wchar_t dName[64];
        for (DWORD di = 0; ; ++di) {
            DWORD dlen = 64;
            if (RegEnumKeyExW(hDisks, di, dName, &dlen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
            std::wstring dPath = std::wstring(diskBase) + L"\\" + dName;
            std::wstring ident = spoof_new_hex(8) + L"-" + spoof_new_hex(8) + L"-A";
            written += spoof_set_hklm_sz_both(dPath.c_str(), L"Identifier", ident);
        }
        RegCloseKey(hDisks);
    }
}

static bool do_full_spoof() {
    if (!IsUserAnAdmin()) {
        send_log("Error", "Spoofer requires Administrator privileges! Run PrestigeConsole.exe as Administrator.", "err");
        return false;
    }

    send_log("Spoof", "Starting ROB RUN Full Spoof + Deep Clean...", "");

    /* Pre-spoof: Stop Anti-Cheat services, kill game & Steam processes cleanly */
    send_log("Spoof", "Stopping Anti-Cheat services, ROB RUN & Steam...", "");
    run_hidden_cmd(L"sc stop EasyAntiCheat_EOS & sc stop EasyAntiCheat_EOSSys & sc stop EasyAntiCheat & sc stop BEService", 4000);
    spoof_kill_game();
    spoof_steam_logout();

    /* 1. Registry Spoof */
    send_log("Spoof", "[1/8] Spoofing Registry (64-Bit & 32-Bit)...", "");
    {
        std::wstring pcName = L"DESKTOP-" + spoof_new_hex(7);
        std::wstring machGuid = spoof_new_guid(false, false);
        std::wstring sqmGuid = spoof_new_guid(true, true);
        std::wstring hwProfGuid = spoof_new_guid(true, false);
        std::wstring drvGuid = spoof_new_guid(true, true);
        std::wstring susId = spoof_new_guid(false, false);
        std::wstring boardProd = spoof_new_hex(12);
        std::wstring sysSku = L"SKU-" + spoof_new_hex(8);

        int written = 0;
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ComputerName", L"ComputerName", pcName);
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Control\\ComputerName\\ActiveComputerName", L"ComputerName", pcName);
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters", L"Hostname", pcName);
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Services\\Tcpip\\Parameters", L"NV Hostname", pcName);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\Microsoft\\Cryptography", L"MachineGuid", machGuid);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\Microsoft\\SQMClient", L"MachineId", sqmGuid);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\WindowsUpdate", L"SusClientId", susId);
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Control\\IDConfigDB\\Hardware Profiles\\0001", L"HwProfileGuid", hwProfGuid);
        written += spoof_set_hklm_sz_both(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BaseBoardProduct", boardProd);
        written += spoof_set_hklm_sz_both(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemProductName", L"System-" + spoof_new_hex(6));
        written += spoof_set_hklm_sz_both(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemSKU", sysSku);
        const wchar_t* dispClass = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}";
        HKEY hDisp = NULL;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, dispClass, 0, KEY_READ | KEY_WOW64_64KEY, &hDisp) == ERROR_SUCCESS && hDisp) {
            wchar_t dsub[64];
            for (DWORD di = 0; ; ++di) {
                DWORD dlen = 64;
                if (RegEnumKeyExW(hDisp, di, dsub, &dlen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                if (wcslen(dsub) == 4 && iswdigit(dsub[0])) {
                    std::wstring fullDisp = std::wstring(dispClass) + L"\\" + dsub;
                    written += spoof_set_hklm_sz_both(fullDisp.c_str(), L"UserModeDriverGUID", drvGuid);
                }
            }
            RegCloseKey(hDisp);
        }
        spoof_del_hkcu(L"Software\\Kefir");

        char msg[160];
        snprintf(msg, sizeof(msg), "Registry spoofed: %s (written=%d)", spoof_w2a(pcName).c_str(), written);
        send_log("Spoof", msg, written > 0 ? "ok" : "err");
    }

    /* 2. Rob Run Deep Clean */
    send_log("Spoof", "[2/8] Running Rob Run Deep Clean...", "");
    {
        spoof_kill_game();
        Sleep(300);
        spoof_kill_game();

        std::wstring userProfile = spoof_get_known_dir(CSIDL_PROFILE);
        if (userProfile.empty()) userProfile = spoof_get_env_dir(L"USERPROFILE");
        std::wstring localLow = userProfile + L"\\AppData\\LocalLow";
        std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
        std::wstring appData = spoof_get_known_dir(CSIDL_APPDATA);
        std::wstring tempDir = spoof_get_env_dir(L"TEMP");
        std::wstring kefirDir = localLow + L"\\Kefir";
        std::wstring robRunLow = kefirDir + L"\\ROB RUN";

        if (spoof_dir_exists(robRunLow.c_str())) {
            static const wchar_t* const critDirs[] = { L"player_prefs", L"settings", L"Sentry", L".sentry-native", L"Unity" };
            for (const wchar_t* sub : critDirs) {
                std::wstring p = robRunLow + L"\\" + sub;
                spoof_force_del_dir(p);
                spoof_force_del_file(p.c_str());
            }
            static const wchar_t* const critFiles[] = { L"Player.log", L"Player-prev.log", L"sentry-unity.lock" };
            for (const wchar_t* cf : critFiles) {
                spoof_force_del_file((robRunLow + L"\\" + cf).c_str());
            }
        }

        spoof_force_del_dir(robRunLow);
        spoof_force_del_dir(kefirDir + L"\\Rob Run");
        spoof_force_del_dir(kefirDir);

        std::wstring unityLow = localLow + L"\\Unity";
        if (spoof_dir_exists(unityLow.c_str())) {
            spoof_force_del_dir(unityLow + L"\\Kefir_ROB RUN");
            spoof_force_del_dir(unityLow + L"\\Kefir_Rob Run");
        }

        if (!localAppData.empty()) {
            spoof_force_del_dir(localAppData + L"\\Rob Run");
            spoof_force_del_dir(localAppData + L"\\Kefir\\Rob Run");
            spoof_force_del_dir(localAppData + L"\\Kefir");
            spoof_force_del_dir(localAppData + L"\\DevToDev");
            spoof_force_del_dir(localAppData + L"\\AppsFlyer");
            spoof_force_del_dir(localAppData + L"\\Sentry");
        }
        if (!appData.empty()) {
            spoof_force_del_dir(appData + L"\\Rob Run");
            spoof_force_del_dir(appData + L"\\Kefir");
            spoof_force_del_dir(appData + L"\\DevToDev");
            spoof_force_del_dir(appData + L"\\AppsFlyer");
        }
        spoof_force_del_dir(localLow + L"\\DevToDev");
        if (!userProfile.empty()) {
            spoof_force_del_dir(userProfile + L"\\Saved Games\\Kefir");
            spoof_force_del_dir(userProfile + L"\\Saved Games\\ROB RUN");
            spoof_force_del_dir(userProfile + L"\\Documents\\Kefir");
            spoof_force_del_dir(userProfile + L"\\Documents\\ROB RUN");
        }
        if (!tempDir.empty()) {
            spoof_force_del_dir(tempDir + L"\\Rob Run");
            spoof_force_del_dir(tempDir + L"\\Kefir");
        }

        for (const auto& gd : spoof_get_robrun_game_dirs()) {
            spoof_force_del_dir(gd + L"\\ROB RUN_Data\\PersistentData");
            spoof_force_del_dir(gd + L"\\CrashDumps");
            spoof_force_del_dir(gd + L"\\Logs");
            spoof_force_del_dir(gd + L"\\EasyAntiCheat\\Logs");
        }

        int cloudCleaned = spoof_clean_steam_app_cache();
        spoof_del_hkcu(L"Software\\Kefir");
        spoof_del_hkcu(L"Software\\DevToDev");
        spoof_del_hkcu(L"Software\\AppsFlyer");
        spoof_del_hkcu(L"Software\\Unity");
        spoof_del_hkcu(L"Software\\Unity Technologies");

        char msg[128];
        snprintf(msg, sizeof(msg), "Deep Clean done (Steam Cloud cleaned: %d).", cloudCleaned);
        send_log("Spoof", msg, "ok");
    }

    /* 3. MAC Spoof */
    send_log("Spoof", "[3/8] Spoofing MAC addresses...", "");
    spoof_mac_step();

    /* 4. Network Reset */
    send_log("Spoof", "[4/8] Resetting network (Winsock/ARP/DNS/IP)...", "");
    run_hidden_cmd(L"netsh winsock reset", 5000);
    run_hidden_cmd(L"netsh int ip reset", 5000);
    run_hidden_cmd(L"arp -d *", 3000);
    run_hidden_cmd(L"ipconfig /release", 5000);
    run_hidden_cmd(L"ipconfig /flushdns", 4000);
    run_hidden_cmd(L"ipconfig /renew", 8000);
    send_log("Spoof", "Network reset done.", "ok");

    /* 5. Anti-Cheat Clean */
    send_log("Spoof", "[5/8] Cleaning Anti-Cheat traces (EAC/EOS/BE)...", "");
    {
        spoof_kill_game();
        run_hidden_cmd(L"sc stop EasyAntiCheat_EOS", 3000);
        run_hidden_cmd(L"sc stop EasyAntiCheat_EOSSys", 3000);
        run_hidden_cmd(L"sc stop EasyAntiCheat", 3000);
        run_hidden_cmd(L"sc stop BEService", 3000);
        Sleep(250);
        spoof_kill_game();

        std::wstring appData = spoof_get_known_dir(CSIDL_APPDATA);
        std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
        std::wstring programData = spoof_get_known_dir(CSIDL_COMMON_APPDATA);
        std::wstring pf86 = spoof_get_known_dir(CSIDL_PROGRAM_FILESX86);

        if (!appData.empty()) {
            spoof_force_del_dir(appData + L"\\EasyAntiCheat");
            spoof_force_del_dir(appData + L"\\Epic\\EOS");
            spoof_force_del_dir(appData + L"\\Epic");
            spoof_force_del_dir(appData + L"\\EOS");
        }
        if (!localAppData.empty()) {
            spoof_force_del_dir(localAppData + L"\\EasyAntiCheat");
            spoof_force_del_dir(localAppData + L"\\Epic\\EOS");
            spoof_force_del_dir(localAppData + L"\\Epic");
            spoof_force_del_dir(localAppData + L"\\EOS");
            spoof_force_del_dir(localAppData + L"\\EpicGamesLauncher\\Saved\\Logs");
            spoof_force_del_dir(localAppData + L"\\EpicGamesLauncher\\Saved\\webcache_4430");
        }
        spoof_del_hklm_both(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\Signatures\\Unmanaged");
        if (programData.size() > 0) {
            spoof_force_del_dir(programData + L"\\EasyAntiCheat");
            spoof_force_del_dir(programData + L"\\Epic\\EOS");
            spoof_force_del_dir(programData + L"\\Epic");
        }

        spoof_del_hkcu(L"Software\\Epic Games");
        spoof_del_hkcu(L"Software\\EasyAntiCheat");

        const REGSAM eacViews[2] = { KEY_WOW64_32KEY, KEY_WOW64_64KEY };
        for (REGSAM ev : eacViews) {
            HKEY hEac = NULL;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\EasyAntiCheat_EOS", 0,
                              KEY_QUERY_VALUE | KEY_SET_VALUE | ev, &hEac) == ERROR_SUCCESS && hEac) {
                std::vector<std::wstring> toDel;
                wchar_t vName[256];
                for (DWORD i = 0; ; ++i) {
                    DWORD vLen = 256;
                    if (RegEnumValueW(hEac, i, vName, &vLen, NULL, NULL, NULL, NULL) != ERROR_SUCCESS) break;
                    if (_wcsnicmp(vName, L"ErrRpt_", 7) == 0 ||
                        _wcsicmp(vName, L"UserId") == 0 ||
                        _wcsicmp(vName, L"ProductUserId") == 0) {
                        toDel.push_back(vName);
                    }
                }
                for (const auto& vn : toDel) RegDeleteValueW(hEac, vn.c_str());
                RegCloseKey(hEac);
            }
        }
        send_log("Spoof", "Anti-Cheat clean done.", "ok");
    }

    /* 6. Cache Wipe */
    send_log("Spoof", "[6/8] Wiping GPU, Temp & Prefetch caches...", "");
    {
        std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
        std::wstring winDir = spoof_get_known_dir(CSIDL_WINDOWS);
        if (!localAppData.empty()) {
            spoof_force_del_dir(localAppData + L"\\D3DSCache");
            spoof_force_del_dir(localAppData + L"\\AMD\\DxCache");
            spoof_force_del_dir(localAppData + L"\\AMD\\VkCache");
            spoof_force_del_dir(localAppData + L"\\NVIDIA\\DXCache");
            spoof_force_del_dir(localAppData + L"\\NVIDIA\\GLCache");
            spoof_force_del_dir(localAppData + L"\\CrashDumps");
            spoof_force_del_dir(localAppData + L"\\Microsoft\\Windows\\INetCache");
        }
        wchar_t tempPath[MAX_PATH] = {0};
        if (GetTempPathW(MAX_PATH, tempPath) > 0) {
            std::wstring td(tempPath);
            while (!td.empty() && td.back() == L'\\') td.pop_back();
            std::wstring runLeaf;
            std::wstring runDirW(g_run_dir);
            size_t sl = runDirW.find_last_of(L'\\');
            if (sl != std::wstring::npos) runLeaf = runDirW.substr(sl + 1);

            WIN32_FIND_DATAW fd = {};
            HANDLE hFind = FindFirstFileW((td + L"\\*").c_str(), &fd);
            if (hFind != INVALID_HANDLE_VALUE) {
                do {
                    if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                    std::wstring item = td + L"\\" + fd.cFileName;
                    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                        if (_wcsnicmp(fd.cFileName, L"RobRunSpoofer", 13) == 0) continue;
                        if (!runLeaf.empty() && _wcsicmp(fd.cFileName, runLeaf.c_str()) == 0) continue;
                        if (_wcsnicmp(fd.cFileName, L"Prestige", 8) == 0) continue;
                        spoof_force_del_dir(item);
                    } else {
                        spoof_force_del_file(item.c_str());
                    }
                } while (FindNextFileW(hFind, &fd));
                FindClose(hFind);
            }
        }
        if (!winDir.empty()) {
            std::wstring prefetch = winDir + L"\\Prefetch";
            if (spoof_dir_exists(prefetch.c_str())) {
                WIN32_FIND_DATAW fd = {};
                HANDLE hFind = FindFirstFileW((prefetch + L"\\*").c_str(), &fd);
                if (hFind != INVALID_HANDLE_VALUE) {
                    do {
                        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                            spoof_force_del_file((prefetch + L"\\" + fd.cFileName).c_str());
                        }
                    } while (FindNextFileW(hFind, &fd));
                    FindClose(hFind);
                }
            }
            std::wstring winTemp = winDir + L"\\Temp";
            if (spoof_dir_exists(winTemp.c_str())) {
                WIN32_FIND_DATAW fd = {};
                HANDLE hFind = FindFirstFileW((winTemp + L"\\*").c_str(), &fd);
                if (hFind != INVALID_HANDLE_VALUE) {
                    do {
                        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                        std::wstring item = winTemp + L"\\" + fd.cFileName;
                        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) spoof_force_del_dir(item);
                        else spoof_force_del_file(item.c_str());
                    } while (FindNextFileW(hFind, &fd));
                    FindClose(hFind);
                }
            }
        }
        send_log("Spoof", "Cache wipe done.", "ok");
    }

    /* 7. HWID Spoof */
    send_log("Spoof", "[7/8] Spoofing HWIDs, SCSI/Disk Registry & Windows IDs...", "");
    {
        std::wstring hwGuid = spoof_new_guid(true, false);
        std::wstring lastCfg = spoof_new_guid(true, false);
        std::wstring nvUuid = spoof_new_guid(false, false);
        std::wstring buildGuid = spoof_new_guid(false, false);
        std::wstring serial = spoof_new_hex(16);
        std::wstring sysSerial = spoof_new_hex(16);
        std::wstring prodId = spoof_new_hex(5) + L"-" + spoof_new_hex(5) + L"-" + spoof_new_hex(5) + L"-" + spoof_new_hex(5);
        DWORD randInstallDate = 0;
        spoof_random_bytes((BYTE*)&randInstallDate, sizeof(randInstallDate));
        randInstallDate = 1700000000u + (randInstallDate % 60000000u);

        int written = 0;
        written += spoof_set_hklm_sz_both(L"SYSTEM\\CurrentControlSet\\Control\\SystemInformation", L"ComputerHardwareId", hwGuid);
        written += spoof_set_hklm_multisz_both(L"SYSTEM\\CurrentControlSet\\Control\\SystemInformation", L"ComputerHardwareIds", hwGuid);
        written += spoof_set_hklm_sz_both(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"BaseBoardSerialNumber", serial);
        written += spoof_set_hklm_sz_both(L"HARDWARE\\DESCRIPTION\\System\\BIOS", L"SystemSerialNumber", sysSerial);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductId", prodId);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"BuildGUID", buildGuid);
        written += spoof_set_hklm_dword_both(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"InstallDate", randInstallDate);
        written += spoof_set_hklm_sz_both(L"SYSTEM\\HardwareConfig", L"LastConfig", lastCfg);
        written += spoof_set_hklm_sz_both(L"SOFTWARE\\NVIDIA Corporation\\Global", L"ClientUUID", nvUuid);
        spoof_scsi_and_disk_reg(written);

        char msg[160];
        snprintf(msg, sizeof(msg), "HWID spoofed (written=%d, Serial=%s).", written, spoof_w2a(serial).c_str());
        send_log("Spoof", msg, written > 0 ? "ok" : "err");
    }

    /* 8. Final Steam Logout + Verification & Manual Login (de-elevated) */
    send_log("Spoof", "[8/8] Clearing Steam session, verifying state & opening Steam login...", "");
    spoof_steam_logout();

    {
        wchar_t curMach[128] = {0};
        HKEY hCry = NULL;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &hCry) == ERROR_SUCCESS && hCry) {
            DWORD cb = sizeof(curMach), tp = 0;
            if (RegQueryValueExW(hCry, L"MachineGuid", NULL, &tp, (LPBYTE)curMach, &cb) == ERROR_SUCCESS) {
                curMach[127] = L'\0';
            }
            RegCloseKey(hCry);
        }
        auto macSnap = spoof_snapshot_physical_macs();
        char vmsg[256];
        snprintf(vmsg, sizeof(vmsg), "Verified MachineGuid=%s, ActivePhysicalNICs=%zu",
                 curMach[0] ? spoof_w2a(curMach).c_str() : "?", macSnap.size());
        send_log("Verify", vmsg, curMach[0] ? "ok" : "err");
    }

    bool steamStarted = spoof_start_steam_manual();
    send_log("Spoof",
             steamStarted ? "Usermode Spoof completed (Steam opened with new login prompt)."
                          : "Usermode Spoof completed (steam.exe not found — launch Steam manually with a NEW account).",
             "ok");
    send_log("Warn", "NOTE: Usermode spoof cannot alter Ring-0 disk/NVMe serials, SMBIOS tables, permanent NIC MACs, TPM EK, or your public IP.", "");
    send_log("Warn", "If EasyAntiCheat_EOS still bans new Steam accounts, it is a hardware/TPM/IP ban that requires kernel/hardware/IP replacement.", "");
    return true;
}

struct WorkerArgs {
    int mode; /* 1 = map only, 2 = menu only, 3 = full 1-click load, 4 = full spoof */
    bool auto_close;
};

static DWORD WINAPI action_worker(LPVOID param) {
    WorkerArgs* a = (WorkerArgs*)param;
    bool ok = true;
    if (a->mode == 1) {
        ok = do_map_driver();
    } else if (a->mode == 2) {
        if (find_game_pid() == 0) {
            send_log("Error", "ROB RUN is not open! Start ROB RUN first or press LOAD.", "err");
            ok = false;
        } else {
            if (!is_driver_loaded()) {
                send_log("Warn", "Driver is not loaded yet - mapping driver first...", "");
                ok = do_map_driver();
            }
            if (ok) ok = do_launch_menu();
        }
    } else if (a->mode == 3) {
        send_log("Prep", "Stopping FACEIT service (sc stop FACEIT)...", "");
        run_hidden_cmd(L"sc stop FACEIT", 10000);

        send_log("Prep", "Closing Riot Vanguard (vgc/vgk/vgtray)...", "");
        run_hidden_cmd(L"sc stop vgc & sc stop vgk & taskkill /F /IM vgtray.exe", 10000);

        if (find_game_pid() != 0) {
            send_log("Prep", "Closing running ROB RUN.exe...", "");
            run_hidden_cmd(L"taskkill /F /IM \"ROB RUN.exe\"", 6000);
            for (int i = 0; i < 15 && find_game_pid() != 0; ++i) Sleep(300);
        }

        send_log("Driver", "Loading kernel driver...", "");
        ok = do_map_driver();
        post_ui_msg(build_state_msg());

        if (ok) {
            send_log("Game", "Launching ROB RUN via Steam...", "");
            ShellExecuteW(NULL, L"open", L"steam://rungameid/4262460", NULL, NULL, SW_SHOWNORMAL);
            send_log("Game", "Waiting 8s before scanning for ROB RUN...", "");
            Sleep(8000);
            if (wait_for_game_ready(120000)) {
                Sleep(300);
                ok = do_launch_menu();
            } else {
                send_log("Error", "Timed out waiting for ROB RUN to finish loading.", "err");
                ok = false;
            }
        }
    } else if (a->mode == 4) {
        ok = do_full_spoof();
    }
    Sleep(250);
    post_ui_msg(build_state_msg());
    if (ok && (a->mode == 2 || a->mode == 3) && a->auto_close) {
        Sleep(950);
        if (g_hwnd) PostMessageW(g_hwnd, WM_LOADER_QUIT, 0, 0);
    }
    delete a;
    return 0;
}

#ifndef RR_CONSOLE_MODE
static HRESULT navigate_loader(ICoreWebView2* webview) {
    HMODULE module = GetModuleHandleW(NULL);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_LOADER_HTML), MAKEINTRESOURCEW(10));
    if (!resource) return E_FAIL;
    HGLOBAL data = LoadResource(module, resource);
    const char* bytes = static_cast<const char*>(LockResource(data));
    int size = (int)SizeofResource(module, resource);
    if (!bytes || size <= 0) return E_FAIL;
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, NULL, 0);
    if (!count) return E_FAIL;
    std::wstring html((size_t)count, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, &html[0], count);
    return webview->NavigateToString(html.c_str());
}

static HRESULT STDMETHODCALLTYPE msg_cb(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args, void*) {
    if (!args) return S_OK;
    LPWSTR w = nullptr;
    if (FAILED(args->TryGetWebMessageAsString(&w)) || !w) return S_OK;
    std::string msg;
    for (const wchar_t* p = w; *p; ++p) if (*p < 128) msg += (char)*p;
    CoTaskMemFree(w);

    size_t c1 = msg.find(':');
    if (c1 == std::string::npos) return S_OK;
    std::string cmd = msg.substr(0, c1), body = msg.substr(c1 + 1);

    if (cmd == "hello") {
        wv_post(build_state_msg());
    } else if (cmd == "close") {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (cmd == "drag") {
        int sx = 0, sy = 0, dx = 0, dy = 0;
        if (sscanf(body.c_str(), "%d,%d,%d,%d", &sx, &sy, &dx, &dy) == 4) {
            if (!g_dragging) {
                g_dragging = true;
                RECT wr; GetWindowRect(g_hwnd, &wr);
                g_drag_origin.x = wr.left; g_drag_origin.y = wr.top;
            }
            SetWindowPos(g_hwnd, NULL, g_drag_origin.x + dx, g_drag_origin.y + dy,
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    } else if (cmd == "dragend") {
        g_dragging = false;
    } else if (cmd == "act") {
        WorkerArgs* a = new WorkerArgs{0, false};
        if (body == "map") {
            a->mode = 1;
        } else if (body.rfind("menu:", 0) == 0) {
            a->mode = 2;
            a->auto_close = body.substr(5) == "1";
        } else if (body.rfind("all:", 0) == 0) {
            a->mode = 3;
            a->auto_close = body.substr(4) == "1";
        } else if (body.rfind("load:", 0) == 0) {
            a->mode = 3;
            a->auto_close = body.substr(5) == "1";
        } else if (body == "spoof") {
            a->mode = 4;
        }
        if (a->mode) {
            CreateThread(NULL, 0, action_worker, a, 0, NULL);
        } else {
            delete a;
        }
    }
    return S_OK;
}

static LRESULT WINAPI wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_TIMER:
        if (w == 1 && g_wv) wv_post(build_state_msg());
        return 0;
    case WM_LOADER_MSG: {
        char* s = (char*)l;
        if (s) {
            wv_post(s);
            free(s);
        }
        return 0;
    }
    case WM_LOADER_QUIT:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    resolve_run_dir();
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PrestigeLoaderWnd";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassExW(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    g_hwnd = CreateWindowExW(
        WS_EX_TOPMOST,
        wc.lpszClassName, L"SUPPLY ROB RUN CHEAT",
        WS_POPUP | WS_VISIBLE,
        (sw - WIN_W) / 2, (sh - WIN_H) / 2, WIN_W, WIN_H,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 2;

    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        typedef HRESULT (WINAPI* PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
        if (auto pDwmSet = reinterpret_cast<PFN_DwmSetWindowAttribute>(
                GetProcAddress(dwm, "DwmSetWindowAttribute"))) {
            DWORD corner_pref = 2; /* DWMWCP_ROUND */
            pDwmSet(g_hwnd, 33, &corner_pref, sizeof(corner_pref));
        }
        FreeLibrary(dwm);
    }

    wchar_t data_dir[MAX_PATH];
    DWORD len = GetTempPathW(_countof(data_dir), data_dir);
    wcscat_s(data_dir, L"PrestigeLoaderWebView2");

    auto env_cb = MakeEnvCb([](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(hr) || !env) return S_OK;
        g_env = env;
        g_env->AddRef();
        auto ctl_cb = MakeCtlCb([](HRESULT hr2, ICoreWebView2Controller* controller) -> HRESULT {
            if (FAILED(hr2) || !controller) return S_OK;
            g_ctl = controller;
            g_ctl->AddRef();
            RECT bounds;
            GetClientRect(g_hwnd, &bounds);
            g_ctl->put_Bounds(bounds);
            g_ctl->put_IsVisible(TRUE);
            if (SUCCEEDED(g_ctl->get_CoreWebView2(&g_wv)) && g_wv) {
                auto handler = MakeMsgCb([](ICoreWebView2* s, ICoreWebView2WebMessageReceivedEventArgs* a) {
                    return msg_cb(s, a, nullptr);
                });
                EventRegistrationToken tok{};
                g_wv->add_WebMessageReceived(handler, &tok);
                handler->Release();
                navigate_loader(g_wv);
            }
            return S_OK;
        });
        env->CreateCoreWebView2Controller(g_hwnd, ctl_cb);
        ctl_cb->Release();
        return S_OK;
    });
    CreateCoreWebView2EnvironmentWithOptions(nullptr, data_dir, nullptr, env_cb);
    env_cb->Release();

    SetTimer(g_hwnd, 1, 1200, NULL);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_ctl) { g_ctl->Close(); g_ctl->Release(); g_ctl = nullptr; }
    if (g_wv) { g_wv->Release(); g_wv = nullptr; }
    if (g_env) { g_env->Release(); g_env = nullptr; }
    CoUninitialize();
    return 0;
}
#else
static bool run_console_mode(int mode) {
    if (mode == 1) return do_map_driver();
    if (mode == 2) {
        if (find_game_pid() == 0) {
            send_log("Error", "ROB RUN is not open! Start ROB RUN first or use LOAD.", "err");
            return false;
        }
        bool ok = true;
        if (!is_driver_loaded()) {
            send_log("Warn", "Driver not loaded yet - mapping driver first...", "");
            ok = do_map_driver();
        }
        if (ok) ok = do_launch_menu();
        return ok;
    }
    if (mode == 3) {
        send_log("Prep", "Stopping FACEIT service (sc stop FACEIT)...", "");
        run_hidden_cmd(L"sc stop FACEIT", 10000);
        send_log("Prep", "Closing Riot Vanguard (vgc/vgk/vgtray)...", "");
        run_hidden_cmd(L"sc stop vgc & sc stop vgk & taskkill /F /IM vgtray.exe", 10000);
        if (find_game_pid() != 0) {
            send_log("Prep", "Closing running ROB RUN.exe...", "");
            run_hidden_cmd(L"taskkill /F /IM \"ROB RUN.exe\"", 6000);
            for (int i = 0; i < 15 && find_game_pid() != 0; ++i) Sleep(300);
        }
        send_log("Driver", "Loading kernel driver...", "");
        if (!do_map_driver()) return false;
        send_log("Game", "Launching ROB RUN via Steam...", "");
        ShellExecuteW(NULL, L"open", L"steam://rungameid/4262460", NULL, NULL, SW_SHOWNORMAL);
        send_log("Game", "Waiting 8s before scanning for ROB RUN...", "");
        Sleep(8000);
        if (!wait_for_game_ready(120000)) {
            send_log("Error", "Timed out waiting for ROB RUN to finish loading.", "err");
            return false;
        }
        Sleep(300);
        return do_launch_menu();
    }
    if (mode == 4) return do_full_spoof();
    return false;
}

int wmain(int argc, wchar_t** argv) {
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD cmode = 0;
    if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &cmode)) {
        SetConsoleMode(hOut, cmode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    SetConsoleTitleW(L"SUPPLY ROB RUN CHEAT");
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    resolve_run_dir();

    int mode = 0;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--load") == 0 || _wcsicmp(argv[i], L"-load") == 0) {
            mode = 3;
        } else if (_wcsicmp(argv[i], L"--menu") == 0 || _wcsicmp(argv[i], L"-menu") == 0) {
            mode = 2;
        } else if (_wcsicmp(argv[i], L"--spoof") == 0 || _wcsicmp(argv[i], L"-spoof") == 0) {
            mode = 4;
        } else if (_wcsicmp(argv[i], L"--map") == 0 || _wcsicmp(argv[i], L"-map") == 0) {
            mode = 1;
        }
    }

    if (mode > 0) {
        bool ok = run_console_mode(mode);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    for (;;) {
        DWORD gpid = find_game_pid();
        bool drv = is_driver_loaded();
        printf("\n\x1b[95m========================================\x1b[0m\n");
        printf("\x1b[95m   SUPPLY - ROB RUN CONSOLE LOADER\x1b[0m\n");
        printf("\x1b[95m========================================\x1b[0m\n");
        printf("  Kernel Driver : %s\n", drv ? "\x1b[92mActive\x1b[0m" : "\x1b[93mNot Loaded\x1b[0m");
        printf("  ROB RUN       : %s", gpid ? "\x1b[92mOpened\x1b[0m" : "\x1b[93mClosed\x1b[0m");
        if (gpid) printf(" (PID %lu)", (unsigned long)gpid);
        printf("\n\n");
        printf("  [1] LOAD (Prep + Driver + ROB RUN + Menu)\n");
        printf("  [2] Only Load Menu (ROB RUN must be open)\n");
        printf("  [3] Spoof Rob Run (Full Spoof)\n");
        printf("  [4] Map Driver Only\n");
        printf("  [0] Exit\n\n");
        printf("Select > ");
        fflush(stdout);

        char line[64] = {0};
        if (!fgets(line, sizeof(line), stdin)) break;
        int choice = atoi(line);
        if (choice == 0) break;
        int mode = 0;
        if (choice == 1) mode = 3;
        else if (choice == 2) mode = 2;
        else if (choice == 3) mode = 4;
        else if (choice == 4) mode = 1;
        if (mode > 0) {
            printf("\n");
            run_console_mode(mode);
            printf("\nPress ENTER to continue...");
            fflush(stdout);
            fgets(line, sizeof(line), stdin);
        }
    }
    CoUninitialize();
    return 0;
}
#endif
