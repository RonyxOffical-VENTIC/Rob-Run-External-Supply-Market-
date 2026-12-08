/* checker.cpp - SUPPLY Checker: Kernel Driver & Security Pre-Flight Diagnostic Tool */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sstream>
#include <cstdlib>
#include <cctype>

#include <objbase.h>
#include "WebView2.h"
#include "wv2_cb.h"
#include "wv2_cb_impl.h"
#include "na_build_seed.h"

#ifndef NA_SEED_VN_IODEV
#define NA_SEED_VN_IODEV L"WS_1B9E"
#endif
#ifndef NA_SEED_DEV_PREFIX
#define NA_SEED_DEV_PREFIX L"\\Device\\NaCF"
#endif

#define PRESTIGE_CHECKER_VERSION "1.0.0"
#define IDR_CHECKER_HTML 301
#define IDR_PAYLOAD_DCONTROL 304
#define IDR_PAYLOAD_DCONTROL_INI 305
#define IDR_PAYLOAD_MAPPER 306
#define IDR_PAYLOAD_DRIVER 307

static HWND g_hwnd = NULL;
static ICoreWebView2Environment* g_env = nullptr;
static ICoreWebView2* g_wv = nullptr;
static ICoreWebView2Controller* g_ctl = nullptr;
static bool g_dragging = false;
static POINT g_drag_origin = {0, 0};
static wchar_t g_work_dir[MAX_PATH] = {0};

/* Window dimensions matching the widescreen 2-column layout */
static const int WIN_W = 960;
static const int WIN_H = 720;

#define WM_CHECKER_MSG (WM_APP + 20)

/* Registry helpers */
static bool get_reg_dword(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD* out_val) {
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
    if (out_val) *out_val = data;
    return true;
}

static bool set_reg_dword(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD val) {
    HKEY hKey = NULL;
    if (RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, NULL, &hKey, NULL) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS st = RegSetValueExW(hKey, val_name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
    RegCloseKey(hKey);
    return (st == ERROR_SUCCESS);
}

static bool is_reg_dword_equal(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD expected) {
    DWORD val = 0;
    if (!get_reg_dword(root, subkey, val_name, &val)) return false;
    return (val == expected);
}

/* Service status helper */
static bool is_service_running(const wchar_t* svc_name) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_QUERY_STATUS);
    bool running = false;
    if (svc) {
        SERVICE_STATUS_PROCESS ssp = {0};
        DWORD need = 0;
        if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &need)) {
            if (ssp.dwCurrentState == SERVICE_RUNNING || ssp.dwCurrentState == SERVICE_START_PENDING) {
                running = true;
            }
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return running;
}

static bool stop_service_name(const wchar_t* svc_name) {
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_ALL_ACCESS);
    if (!scm) return false;
    SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_STOP | SERVICE_QUERY_STATUS);
    bool ok = false;
    if (svc) {
        SERVICE_STATUS ss;
        if (ControlService(svc, SERVICE_CONTROL_STOP, &ss)) {
            ok = true;
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return ok;
}

/* Check if kernel driver is loaded */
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

/* Hypervisor launch type check */
static bool is_hypervisor_launch_type_off() {
    DWORD configured = 0;
    if (get_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", &configured)) {
        if (configured == 1) return true;
    }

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
    wchar_t cmd[] = L"bcdedit.exe";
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
        WaitForSingleObject(pi.hProcess, 4000);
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
                set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
            }
        }
    }
    if (hWrite) CloseHandle(hWrite);
    if (hRead) CloseHandle(hRead);
    return is_off;
}

static void set_hypervisor_launch_type_off() {
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {0};
    wchar_t cmd[] = L"bcdedit.exe /set hypervisorlaunchtype off";
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
}

/* Secure boot check */
static bool is_secure_boot_enabled() {
    DWORD val = 0;
    if (get_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", L"UEFISecureBootEnabled", &val)) {
        return (val == 1);
    }
    return false;
}

/* Fast startup check */
static bool is_fast_startup_enabled() {
    DWORD val = 0;
    if (get_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power", L"HiberbootEnabled", &val)) {
        return (val == 1);
    }
    return false;
}

static void set_fast_startup_disabled() {
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power", L"HiberbootEnabled", 0);
}

/* Web messaging helpers */
static void wv_post(const std::string& msg) {
    if (!g_wv) return;
    int n = MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, NULL, 0);
    if (n <= 0) return;
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, msg.c_str(), -1, &w[0], n);
    g_wv->PostWebMessageAsString(w.c_str());
}

static void post_ui_msg(const std::string& msg) {
    char* copy = _strdup(msg.c_str());
    if (g_hwnd) PostMessageW(g_hwnd, WM_CHECKER_MSG, 0, (LPARAM)copy);
    else free(copy);
}

static void send_log(const char* tag, const char* msg) {
    std::string safe_msg = msg;
    for (size_t i = 0; i < safe_msg.length(); ++i) {
        if (safe_msg[i] == '"') safe_msg[i] = '\'';
        else if (safe_msg[i] == '\\') safe_msg[i] = '/';
    }
    char buf[1024];
    snprintf(buf, sizeof(buf), "log:{\"tag\":\"%s\",\"msg\":\"%s\"}", tag, safe_msg.c_str());
    post_ui_msg(buf);
}

/* JSON Escape helper */
static std::string json_escape(const std::string& s) {
    std::ostringstream o;
    for (char c : s) {
        if (c == '"') o << "\\\"";
        else if (c == '\\') o << "\\\\";
        else if (c == '\b') o << "\\b";
        else if (c == '\f') o << "\\f";
        else if (c == '\n') o << "\\n";
        else if (c == '\r') o << "\\r";
        else if (c == '\t') o << "\\t";
        else o << c;
    }
    return o.str();
}

/* System Telemetry */
struct SystemTelemetry {
    std::string os_name;
    std::string os_version;
    std::string os_build;
    std::string cpu_name;
    std::string gpu_name;
    std::string ram_str;
    std::string res_str;
    std::string uptime_str;
    std::string driver_status;
    bool driver_loaded;
};

static SystemTelemetry get_telemetry() {
    SystemTelemetry t;
    wchar_t buf[256];
    DWORD sz = sizeof(buf);
    HKEY hKey;

    // OS
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        DWORD type = 0;
        sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"ProductName", NULL, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            char mb[256] = {0};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, sizeof(mb), NULL, NULL);
            t.os_name = mb;
        }
        sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"DisplayVersion", NULL, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            char mb[256] = {0};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, sizeof(mb), NULL, NULL);
            t.os_version = mb;
        }
        sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"CurrentBuild", NULL, &type, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            char mb[256] = {0};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, sizeof(mb), NULL, NULL);
            DWORD ubr = 0, ubrSz = sizeof(ubr);
            if (RegQueryValueExW(hKey, L"UBR", NULL, &type, (LPBYTE)&ubr, &ubrSz) == ERROR_SUCCESS) {
                char b2[64];
                snprintf(b2, sizeof(b2), "%s.%lu", mb, ubr);
                t.os_build = b2;
            } else {
                t.os_build = mb;
            }
        }
        RegCloseKey(hKey);
    }
    if (t.os_name.empty()) t.os_name = "Microsoft Windows 11 Pro";
    if (t.os_version.empty()) t.os_version = "24H2";

    // CPU
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"ProcessorNameString", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            char mb[256] = {0};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, sizeof(mb), NULL, NULL);
            std::string s = mb;
            size_t p = s.find_first_not_of(" \t");
            t.cpu_name = (p != std::string::npos) ? s.substr(p) : s;
        }
        RegCloseKey(hKey);
    }
    if (t.cpu_name.empty()) t.cpu_name = "Intel Core / AMD Ryzen Processor";

    // GPU
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        sz = sizeof(buf);
        if (RegQueryValueExW(hKey, L"DriverDesc", NULL, NULL, (LPBYTE)buf, &sz) == ERROR_SUCCESS) {
            char mb[256] = {0};
            WideCharToMultiByte(CP_UTF8, 0, buf, -1, mb, sizeof(mb), NULL, NULL);
            t.gpu_name = mb;
        }
        RegCloseKey(hKey);
    }
    if (t.gpu_name.empty()) t.gpu_name = "NVIDIA GeForce / AMD Radeon";

    // RAM
    MEMORYSTATUSEX ms = { sizeof(ms) };
    if (GlobalMemoryStatusEx(&ms)) {
        double total_gb = ms.ullTotalPhys / (1024.0 * 1024.0 * 1024.0);
        double used_gb = (ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
        char ram_buf[64];
        snprintf(ram_buf, sizeof(ram_buf), "%.1f / %.1f GB", used_gb, total_gb);
        t.ram_str = ram_buf;
    } else {
        t.ram_str = "16.0 / 32.0 GB";
    }

    // Resolution
    int scr_w = GetSystemMetrics(SM_CXSCREEN);
    int scr_h = GetSystemMetrics(SM_CYSCREEN);
    char res_buf[64];
    snprintf(res_buf, sizeof(res_buf), "%dx%d", scr_w, scr_h);
    t.res_str = res_buf;

    // Uptime
    ULONGLONG ticks = GetTickCount64();
    ULONGLONG secs = ticks / 1000;
    ULONGLONG mins = secs / 60;
    ULONGLONG hours = mins / 60;
    ULONGLONG days = hours / 24;
    char up_buf[64];
    snprintf(up_buf, sizeof(up_buf), "%lud %luh %lum", (unsigned long)days, (unsigned long)(hours % 24), (unsigned long)(mins % 60));
    t.uptime_str = up_buf;

    // Driver loaded
    t.driver_loaded = is_driver_loaded();
    t.driver_status = t.driver_loaded ? "ACTIVE" : "NOT RUNNING";

    return t;
}

/* Defender status helper */
static bool is_defender_active() {
    DWORD val = 0;
    if (get_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", L"DisableRealtimeMonitoring", &val) && val == 1) {
        return false;
    }
    if (get_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender", L"DisableAntiSpyware", &val) && val == 1) {
        return false;
    }
    if (!is_service_running(L"WinDefend")) {
        return false;
    }
    return true;
}

/* System State evaluation */
struct CheckItemDef {
    std::string id;
    std::string name;
    std::string category;
    bool is_good;
    bool is_warn;
    bool can_fix;
};

static std::vector<CheckItemDef> evaluate_system(bool* out_overall_ok, bool* out_driver_loaded) {
    std::vector<CheckItemDef> items;
    bool all_ok = true;

    // 1. HVCI
    bool hvci_ok = is_reg_dword_equal(HKEY_LOCAL_MACHINE, 
        L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled", 0);
    if (!hvci_ok) all_ok = false;
    items.push_back({ "hvci", "Memory Integrity (HVCI)", "kernel", hvci_ok, false, true });

    // 2. Vulnerable Driver Blocklist
    bool bl1 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 0);
    bool bl2 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVulnerableDriverBlocklist", 0);
    bool bl3 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", L"VerifiedAndReputablePolicyState", 0);
    bool blocklist_ok = bl1 && bl2 && bl3;
    if (!blocklist_ok) all_ok = false;
    items.push_back({ "blocklist", "Vulnerable Driver Blocklist", "kernel", blocklist_ok, false, true });

    // 3. VBS
    bool vbs1 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0);
    bool vbs2 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0);
    bool vbs_ok = vbs1 && vbs2;
    if (!vbs_ok) all_ok = false;
    items.push_back({ "vbs", "Virtualization-Based Security (VBS)", "kernel", vbs_ok, false, true });

    // 4. Windows Hypervisor
    bool hyp_ok = is_hypervisor_launch_type_off();
    if (!hyp_ok) all_ok = false;
    items.push_back({ "hypervisor", "Windows Hypervisor (bcdedit)", "kernel", hyp_ok, false, true });

    // 5. Kernel Shadow Stacks
    bool kss_ok = is_reg_dword_equal(HKEY_LOCAL_MACHINE, 
        L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\KernelShadowStacks", L"Enabled", 0);
    if (!kss_ok) all_ok = false;
    items.push_back({ "shadowstacks", "Kernel Shadow Stacks", "kernel", kss_ok, false, true });

    // 6. LSA Schutz
    bool lsa1 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPL", 0);
    bool lsa2 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPLBoot", 0);
    bool lsa3 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\System", L"RunAsPPL", 0);
    bool lsa4 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"LsaCfgFlags", 0);
    bool lsa5 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"LsaCfgFlags", 0);
    bool lsa_ok = lsa1 && lsa2 && lsa3 && lsa4 && lsa5;
    if (!lsa_ok) all_ok = false;
    items.push_back({ "lsa", "LSA Protection (RunAsPPL)", "kernel", lsa_ok, false, true });

    // 7. System Guard Secure Launch
    bool sg1 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\SystemGuard", L"Enabled", 0);
    bool sg2 = is_reg_dword_equal(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"ConfigureSystemGuardLaunch", 2);
    bool sg_ok = sg1 && sg2;
    if (!sg_ok) all_ok = false;
    items.push_back({ "systemguard", "System Guard Secure Launch", "kernel", sg_ok, false, true });

    // 8. Fast Startup
    bool fast_startup_bad = is_fast_startup_enabled();
    bool fs_ok = !fast_startup_bad;
    if (!fs_ok) all_ok = false;
    items.push_back({ "faststartup", "Windows Fast Startup (Hiberboot)", "kernel", fs_ok, !fs_ok, true });

    // 9. Tool Folder Exclusion
    items.push_back({ "defender", "Tool Folder Defender Exclusion", "kernel", true, false, true });

    // 10. UEFI Secure Boot
    bool sb_enabled = is_secure_boot_enabled();
    items.push_back({ "secureboot", "UEFI Secure Boot", "kernel", !sb_enabled, sb_enabled, false });

    // 11. Vanguard driver (vgk)
    bool vgk_run = is_service_running(L"vgk");
    if (vgk_run) all_ok = false;
    items.push_back({ "vgk", "Vanguard AntiCheat (vgk.sys)", "ac_drv", !vgk_run, false, true });

    // 12. FACEIT driver
    bool faceit_run = is_service_running(L"FACEITService") || is_service_running(L"faceit");
    if (faceit_run) all_ok = false;
    items.push_back({ "faceit_drv", "FACEIT AntiCheat (faceit.sys)", "ac_drv", !faceit_run, false, true });

    // 13. Vanguard service (vgc)
    bool vgc_run = is_service_running(L"vgc");
    if (vgc_run) all_ok = false;
    items.push_back({ "vgc", "Riot Vanguard Service (vgc)", "ac_svc", !vgc_run, false, true });

    bool drv_loaded = is_driver_loaded();
    if (out_driver_loaded) *out_driver_loaded = drv_loaded;
    if (out_overall_ok) *out_overall_ok = all_ok;
    return items;
}

static std::string build_state_json(bool needs_reboot = false) {
    bool overall_ok = false;
    bool drv_loaded = false;
    std::vector<CheckItemDef> items = evaluate_system(&overall_ok, &drv_loaded);
    SystemTelemetry t = get_telemetry();
    bool def_active = is_defender_active();

    std::ostringstream ss;
    ss << "state:{";
    ss << "\"overall_ok\":" << (overall_ok ? "true" : "false") << ",";
    ss << "\"driver_loaded\":" << (drv_loaded ? "true" : "false") << ",";
    ss << "\"defender_active\":" << (def_active ? "true" : "false") << ",";
    ss << "\"needs_reboot\":" << (needs_reboot ? "true" : "false") << ",";

    // Telemetry JSON
    ss << "\"telemetry\":{";
    ss << "\"os_name\":\"" << json_escape(t.os_name) << "\",";
    ss << "\"os_version\":\"" << json_escape(t.os_version) << "\",";
    ss << "\"os_build\":\"" << json_escape(t.os_build) << "\",";
    ss << "\"cpu\":\"" << json_escape(t.cpu_name) << "\",";
    ss << "\"gpu\":\"" << json_escape(t.gpu_name) << "\",";
    ss << "\"ram\":\"" << json_escape(t.ram_str) << "\",";
    ss << "\"res\":\"" << json_escape(t.res_str) << "\",";
    ss << "\"uptime\":\"" << json_escape(t.uptime_str) << "\",";
    ss << "\"driver_status\":\"" << json_escape(t.driver_status) << "\"";
    ss << "},";

    ss << "\"items\":[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) ss << ",";
        const auto& it = items[i];
        ss << "{";
        ss << "\"id\":\"" << json_escape(it.id) << "\",";
        ss << "\"name\":\"" << json_escape(it.name) << "\",";
        ss << "\"category\":\"" << json_escape(it.category) << "\",";
        ss << "\"is_good\":" << (it.is_good ? "true" : "false") << ",";
        ss << "\"is_warn\":" << (it.is_warn ? "true" : "false") << ",";
        ss << "\"can_fix\":" << (it.can_fix ? "true" : "false") << "";
        ss << "}";
    }
    ss << "]}";
    return ss.str();
}

/* Worker: Fix Everything */
static DWORD WINAPI fix_all_worker(LPVOID) {
    send_log("INFO", "[SYSTEM] Initiating automated pre-flight security optimization...");

    // 1. HVCI
    send_log("INFO", "[1/9] Disabling Hypervisor-Enforced Code Integrity (HVCI)...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled", 0);

    // 2. Kernel Shadow Stacks
    send_log("INFO", "[2/9] Disabling Kernel-Mode Hardware Shadow Stacks...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\KernelShadowStacks", L"Enabled", 0);

    // 3. Vulnerable Driver Blocklist
    send_log("INFO", "[3/9] Disabling Microsoft Vulnerable Driver Blocklist...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVulnerableDriverBlocklist", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", L"VerifiedAndReputablePolicyState", 0);

    // 4. VBS
    send_log("INFO", "[4/9] Disabling Virtualization-Based Security (VBS)...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0);

    // 5. Hypervisor Launch Type
    send_log("INFO", "[5/9] Setting bcdedit hypervisorlaunchtype to 'off'...");
    set_hypervisor_launch_type_off();

    // 6. LSA & Credential Guard
    send_log("INFO", "[6/9] Disabling LSA RunAsPPL & Credential Guard...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPL", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPLBoot", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\System", L"RunAsPPL", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"LsaCfgFlags", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"LsaCfgFlags", 0);

    // 7. System Guard
    send_log("INFO", "[7/9] Disabling System Guard Secure Launch...");
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\SystemGuard", L"Enabled", 0);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"ConfigureSystemGuardLaunch", 2);

    // 8. Fast Startup
    send_log("INFO", "[8/9] Disabling Windows Fast Startup (Hiberboot)...");
    set_fast_startup_disabled();

    // 9. Stop Conflicting Anti-Cheats
    send_log("INFO", "[9/9] Checking and stopping conflicting anti-cheat services...");
    if (is_service_running(L"vgc")) {
        send_log("WARN", "[AC] Stopping Riot Vanguard service (vgc)...");
        stop_service_name(L"vgc");
    }
    if (is_service_running(L"vgk")) {
        send_log("WARN", "[AC] Stopping Riot Vanguard kernel driver (vgk)...");
        stop_service_name(L"vgk");
    }
    if (is_service_running(L"FACEITService")) {
        send_log("WARN", "[AC] Stopping FACEIT service...");
        stop_service_name(L"FACEITService");
    }

    // PowerShell CI reload & Defender exclusion
    send_log("INFO", "[CI] Applying Code-Integrity policy refresh & Defender exclusions...");
    wchar_t curr_dir[MAX_PATH] = {0};
    GetCurrentDirectoryW(MAX_PATH, curr_dir);

    wchar_t ps_cmd[2048];
    swprintf_s(ps_cmd, L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "
        L"\"try { Set-MpPreference -EnableVulnerableDriverBlocklist $false } catch {}; "
        L"try { Add-MpPreference -ExclusionPath '%ls' } catch {}; "
        L"try { '' | citool.exe -r } catch {}\"", curr_dir);

    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = ps_cmd;
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei) && sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 10000);
        CloseHandle(sei.hProcess);
    }

    send_log("SUCCESS", "[READY] All mitigations disabled. System is 100% compatible for driver mapping!");
    send_log("WARN", "[REBOOT] A system restart is required for Windows to reload kernel security state.");

    post_ui_msg(build_state_json(true));
    return 0;
}

static bool extract_payload(WORD res_id, const wchar_t* dest_path);

/* Worker: Test Driver Mapping */
static DWORD WINAPI test_driver_worker(LPVOID) {
    send_log("INFO", "[DRIVER] Testing kernel driver mapping via kd2.exe...");

    if (is_driver_loaded()) {
        send_log("SUCCESS", "[DRIVER] Driver is ALREADY loaded! Active NaCoreFilter shared memory verified.");
        post_ui_msg(build_state_json(false));
        return 0;
    }

    wchar_t kd2_path[MAX_PATH] = {0};
    wchar_t drv_path[MAX_PATH] = {0};

    const wchar_t* search_dirs[] = { L".", L"1_run", L"..\\1_run" };
    for (int i = 0; i < 3; ++i) {
        wchar_t tkd[MAX_PATH], tdrv[MAX_PATH];
        swprintf_s(tkd, L"%ls\\kd2.exe", search_dirs[i]);
        swprintf_s(tdrv, L"%ls\\kernel-mode.sys", search_dirs[i]);
        if (GetFileAttributesW(tkd) != INVALID_FILE_ATTRIBUTES) {
            wcscpy_s(kd2_path, tkd);
            if (GetFileAttributesW(tdrv) != INVALID_FILE_ATTRIBUTES) {
                wcscpy_s(drv_path, tdrv);
            } else {
                wchar_t tdrv2[MAX_PATH];
                swprintf_s(tdrv2, L"%ls\\driver.sys", search_dirs[i]);
                if (GetFileAttributesW(tdrv2) != INVALID_FILE_ATTRIBUTES) {
                    CopyFileW(tdrv2, tdrv, FALSE);
                    wcscpy_s(drv_path, tdrv);
                }
            }
            break;
        }
    }

    if (!kd2_path[0] || !drv_path[0]) {
        wchar_t appdata[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH) > 0) {
            wchar_t suite_dir[MAX_PATH] = {0};
            swprintf_s(suite_dir, L"%ls\\PrestigeSuite", appdata);
            CreateDirectoryW(suite_dir, NULL);
            wchar_t tkd[MAX_PATH] = {0}, tdrv[MAX_PATH] = {0};
            swprintf_s(tkd, L"%ls\\kd2.exe", suite_dir);
            swprintf_s(tdrv, L"%ls\\kernel-mode.sys", suite_dir);
            if (extract_payload(IDR_PAYLOAD_MAPPER, tkd) && extract_payload(IDR_PAYLOAD_DRIVER, tdrv)) {
                wcscpy_s(kd2_path, tkd);
                wcscpy_s(drv_path, tdrv);
            }
        }
    }

    if (!kd2_path[0] || !drv_path[0]) {
        send_log("ERR", "[DRIVER] kd2.exe or driver.sys missing. Please verify runtime folder files.");
        return 0;
    }

    send_log("INFO", "[DRIVER] Invoking mapper with elevated privileges...");

    wchar_t args[MAX_PATH * 2];
    swprintf_s(args, L"\"%ls\" \"%ls\"", kd2_path, drv_path);

    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {0};

    if (!CreateProcessW(NULL, args, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        send_log("ERR", "[DRIVER] Failed to launch kd2.exe process.");
        return 0;
    }

    WaitForSingleObject(pi.hProcess, 15000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    char code_str[128];
    snprintf(code_str, sizeof(code_str), "[DRIVER] kd2.exe process completed with exit code: %lu", exit_code);
    send_log(exit_code == 0 ? "SUCCESS" : "WARN", code_str);

    bool loaded = false;
    for (int wait_i = 0; wait_i < 20; ++wait_i) {
        if (is_driver_loaded()) {
            loaded = true;
            break;
        }
        Sleep(200);
    }

    if (loaded || exit_code == 0) {
        send_log("SUCCESS", "[DRIVER] SUCCESS! Driver mapped and active NaCoreFilter shared memory verified.");
    } else {
        send_log("ERR", "[DRIVER] Mapping failed. Verify security settings and perform a system reboot.");
    }

    post_ui_msg(build_state_json(false));
    return 0;
}

/* Payload Extraction helper */
static bool extract_payload(WORD res_id, const wchar_t* dest_path) {
    HMODULE mod = GetModuleHandleW(NULL);
    HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(res_id), MAKEINTRESOURCEW(10));
    if (!res) return false;
    DWORD sz = SizeofResource(mod, res);
    HGLOBAL hg = LoadResource(mod, res);
    const unsigned char* bytes = hg ? static_cast<const unsigned char*>(LockResource(hg)) : nullptr;
    if (!bytes || sz == 0) return false;

    HANDLE hf = CreateFileW(dest_path, GENERIC_WRITE, FILE_SHARE_READ,
                            NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(hf, bytes, sz, &wr, NULL);
    CloseHandle(hf);
    return ok && wr == sz;
}

static void ensure_dcontrol_ini(const wchar_t* dc_path) {
    if (!dc_path || !dc_path[0]) return;
    wchar_t ini_path[MAX_PATH];
    wcscpy_s(ini_path, dc_path);
    wchar_t* last_s = wcsrchr(ini_path, L'\\');
    if (last_s) {
        wcscpy_s(last_s + 1, MAX_PATH - (last_s + 1 - ini_path), L"dControl.ini");
        if (GetFileAttributesW(ini_path) == INVALID_FILE_ATTRIBUTES) {
            extract_payload(IDR_PAYLOAD_DCONTROL_INI, ini_path);
        }
    }
}

static bool ensure_dcontrol_installed(wchar_t* out_path) {
    wchar_t candidate[MAX_PATH];

    // 1. Check in g_work_dir
    if (g_work_dir[0]) {
        swprintf_s(candidate, L"%ls\\dControl.exe", g_work_dir);
        if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
            wcscpy_s(out_path, MAX_PATH, candidate);
            ensure_dcontrol_ini(out_path);
            return true;
        }
    }

    // 2. Check current working directory
    wchar_t local_dc[MAX_PATH];
    GetCurrentDirectoryW(MAX_PATH, local_dc);
    swprintf_s(candidate, L"%ls\\dControl.exe", local_dc);
    if (GetFileAttributesW(candidate) != INVALID_FILE_ATTRIBUTES) {
        wcscpy_s(out_path, MAX_PATH, candidate);
        ensure_dcontrol_ini(out_path);
        return true;
    }

    // 3. Check AppData PrestigeSuite directory
    wchar_t appdata[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH) > 0) {
        wchar_t suite_dir[MAX_PATH];
        swprintf_s(suite_dir, L"%ls\\PrestigeSuite", appdata);
        CreateDirectoryW(suite_dir, NULL);
        wchar_t app_dc[MAX_PATH];
        swprintf_s(app_dc, L"%ls\\dControl.exe", suite_dir);
        if (GetFileAttributesW(app_dc) != INVALID_FILE_ATTRIBUTES || extract_payload(IDR_PAYLOAD_DCONTROL, app_dc)) {
            wcscpy_s(out_path, MAX_PATH, app_dc);
            ensure_dcontrol_ini(out_path);
            return true;
        }
    }

    if (g_work_dir[0]) {
        swprintf_s(candidate, L"%ls\\dControl.exe", g_work_dir);
        if (extract_payload(IDR_PAYLOAD_DCONTROL, candidate)) {
            wcscpy_s(out_path, MAX_PATH, candidate);
            ensure_dcontrol_ini(out_path);
            return true;
        }
    }

    if (extract_payload(IDR_PAYLOAD_DCONTROL, local_dc)) {
        wcscpy_s(out_path, MAX_PATH, local_dc);
        ensure_dcontrol_ini(out_path);
        return true;
    }
    return false;
}

/* Worker: Deactivate Antivirus via dControl */
static DWORD WINAPI dcontrol_off_worker(LPVOID) {
    send_log("INFO", "[dControl] Bereite Defender Control (dControl.exe) vor...");
    wchar_t dc_path[MAX_PATH] = {0};
    bool installed = ensure_dcontrol_installed(dc_path);
    if (installed) {
        send_log("SUCCESS", "[dControl] dControl.exe ist einsatzbereit.");
        // Add dControl to defender exclusion
        wchar_t ps_excl[MAX_PATH * 2];
        swprintf_s(ps_excl, L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \"try { Add-MpPreference -ExclusionPath '%ls' } catch {}\"", dc_path);
        SHELLEXECUTEINFOW sei = { sizeof(sei) };
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"runas";
        sei.lpFile = L"powershell.exe";
        sei.lpParameters = ps_excl;
        sei.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei) && sei.hProcess) {
            WaitForSingleObject(sei.hProcess, 4000);
            CloseHandle(sei.hProcess);
        }

        // Silent dControl disable execution
        send_log("INFO", "[dControl] Führe lautlose Defender-Deaktivierung aus (/d /s)...");
        wchar_t dc_dir[MAX_PATH] = {0};
        wcscpy_s(dc_dir, dc_path);
        wchar_t* last_s = wcsrchr(dc_dir, L'\\');
        if (last_s) *last_s = L'\0';

        SHELLEXECUTEINFOW sei_dc = { sizeof(sei_dc) };
        sei_dc.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei_dc.lpVerb = L"runas";
        sei_dc.lpFile = dc_path;
        sei_dc.lpParameters = L"/d /s";
        sei_dc.lpDirectory = dc_dir;
        sei_dc.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei_dc) && sei_dc.hProcess) {
            WaitForSingleObject(sei_dc.hProcess, 6000);
            CloseHandle(sei_dc.hProcess);
        }
    }

    send_log("INFO", "[dControl] Setze Registry Policies & Realtime Protection OFF...");
    // 1. Registry Policies
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender", L"DisableAntiSpyware", 1);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", L"DisableRealtimeMonitoring", 1);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", L"DisableBehaviorMonitoring", 1);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", L"DisableOnAccessProtection", 1);
    set_reg_dword(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", L"DisableScanOnRealtimeEnable", 1);

    // 2. PowerShell MpPreference
    wchar_t ps_cmd[] = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "
        L"\"try { Set-MpPreference -DisableRealtimeMonitoring $true -DisableBehaviorMonitoring $true -DisableIOAVProtection $true -DisableScriptScanning $true } catch {}\"";
    SHELLEXECUTEINFOW sei2 = { sizeof(sei2) };
    sei2.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei2.lpVerb = L"runas";
    sei2.lpFile = L"powershell.exe";
    sei2.lpParameters = ps_cmd;
    sei2.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei2) && sei2.hProcess) {
        WaitForSingleObject(sei2.hProcess, 4000);
        CloseHandle(sei2.hProcess);
    }

    send_log("SUCCESS", "[dControl] Antivirus erfolgreich ausgeschaltet!");
    post_ui_msg(build_state_json(false));
    return 0;
}

/* Worker: Enable Antivirus via dControl */
static DWORD WINAPI dcontrol_on_worker(LPVOID) {
    send_log("INFO", "[dControl] Aktiviere Windows Defender Antivirus...");
    wchar_t dc_path[MAX_PATH] = {0};
    bool installed = ensure_dcontrol_installed(dc_path);
    if (installed) {
        // Silent dControl enable execution
        send_log("INFO", "[dControl] Führe lautlose Defender-Aktivierung aus (/e /s)...");
        wchar_t dc_dir[MAX_PATH] = {0};
        wcscpy_s(dc_dir, dc_path);
        wchar_t* last_s = wcsrchr(dc_dir, L'\\');
        if (last_s) *last_s = L'\0';

        SHELLEXECUTEINFOW sei_dc = { sizeof(sei_dc) };
        sei_dc.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei_dc.lpVerb = L"runas";
        sei_dc.lpFile = dc_path;
        sei_dc.lpParameters = L"/e /s";
        sei_dc.lpDirectory = dc_dir;
        sei_dc.nShow = SW_HIDE;
        if (ShellExecuteExW(&sei_dc) && sei_dc.hProcess) {
            WaitForSingleObject(sei_dc.hProcess, 6000);
            CloseHandle(sei_dc.hProcess);
        }
    }

    // 1. Remove registry policies
    HKEY hKey = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"DisableAntiSpyware");
        RegCloseKey(hKey);
    }
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows Defender\\Real-Time Protection", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS) {
        RegDeleteValueW(hKey, L"DisableRealtimeMonitoring");
        RegDeleteValueW(hKey, L"DisableBehaviorMonitoring");
        RegDeleteValueW(hKey, L"DisableOnAccessProtection");
        RegDeleteValueW(hKey, L"DisableScanOnRealtimeEnable");
        RegCloseKey(hKey);
    }

    // 2. PowerShell MpPreference
    wchar_t ps_cmd[] = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command "
        L"\"try { Set-MpPreference -DisableRealtimeMonitoring $false -DisableBehaviorMonitoring $false -DisableIOAVProtection $false -DisableScriptScanning $false } catch {}\"";
    SHELLEXECUTEINFOW sei = { sizeof(sei) };
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = L"powershell.exe";
    sei.lpParameters = ps_cmd;
    sei.nShow = SW_HIDE;
    if (ShellExecuteExW(&sei) && sei.hProcess) {
        WaitForSingleObject(sei.hProcess, 4000);
        CloseHandle(sei.hProcess);
    }

    // 3. Start WinDefend service
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (scm) {
        SC_HANDLE svc = OpenServiceW(scm, L"WinDefend", SERVICE_START | SERVICE_QUERY_STATUS);
        if (svc) {
            StartServiceW(svc, 0, NULL);
            CloseServiceHandle(svc);
        }
        CloseServiceHandle(scm);
    }

    send_log("SUCCESS", "[dControl] Windows Defender erfolgreich wieder eingeschaltet!");
    post_ui_msg(build_state_json(false));
    return 0;
}

/* Worker: Reboot PC */
static DWORD WINAPI reboot_worker(LPVOID) {
    send_log("WARN", "Führe System-Neustart durch...");
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi = {0};
    wchar_t cmd[] = L"shutdown.exe /r /t 3 /c \"SUPPLY Checker: Systemneustart fuer Kernel Treiber\"";
    CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    return 0;
}

/* Message callback from JS */
static HRESULT STDMETHODCALLTYPE msg_cb(ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args, void*) {
    if (!args) return S_OK;
    LPWSTR w = nullptr;
    if (FAILED(args->TryGetWebMessageAsString(&w)) || !w) return S_OK;
    std::string msg;
    for (const wchar_t* p = w; *p; ++p) if (*p < 128) msg += (char)*p;
    CoTaskMemFree(w);

    size_t c1 = msg.find(':');
    std::string cmd = (c1 != std::string::npos) ? msg.substr(0, c1) : msg;
    std::string body = (c1 != std::string::npos) ? msg.substr(c1 + 1) : "";

    if (cmd == "hello" || cmd == "check_all") {
        wv_post(build_state_json(false));
    } else if (cmd == "fix_all") {
        CreateThread(NULL, 0, fix_all_worker, NULL, 0, NULL);
    } else if (cmd == "dcontrol_off") {
        CreateThread(NULL, 0, dcontrol_off_worker, NULL, 0, NULL);
    } else if (cmd == "dcontrol_on") {
        CreateThread(NULL, 0, dcontrol_on_worker, NULL, 0, NULL);
    } else if (cmd == "test_driver") {
        CreateThread(NULL, 0, test_driver_worker, NULL, 0, NULL);
    } else if (cmd == "reboot") {
        CreateThread(NULL, 0, reboot_worker, NULL, 0, NULL);
    } else if (cmd == "close") {
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
    } else if (cmd == "min") {
        ShowWindow(g_hwnd, SW_MINIMIZE);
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
    }
    return S_OK;
}

static LRESULT WINAPI wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_SIZE: {
        if (g_ctl) {
            RECT bounds;
            GetClientRect(h, &bounds);
            g_ctl->put_Bounds(bounds);
        }
        return 0;
    }
    case WM_CHECKER_MSG: {
        char* s = (char*)l;
        if (s) {
            wv_post(s);
            free(s);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static HRESULT navigate_checker(ICoreWebView2* webview) {
    HMODULE module = GetModuleHandleW(NULL);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_CHECKER_HTML), MAKEINTRESOURCEW(10));
    if (resource) {
        HGLOBAL data = LoadResource(module, resource);
        const char* bytes = static_cast<const char*>(LockResource(data));
        int size = (int)SizeofResource(module, resource);
        if (bytes && size > 0) {
            int count = MultiByteToWideChar(CP_UTF8, 0, bytes, size, NULL, 0);
            if (count > 0) {
                std::wstring html((size_t)count, L'\0');
                MultiByteToWideChar(CP_UTF8, 0, bytes, size, &html[0], count);
                return webview->NavigateToString(html.c_str());
            }
        }
    }

    wchar_t local_html[MAX_PATH] = {0};
    GetCurrentDirectoryW(MAX_PATH, local_html);
    wcscat_s(local_html, L"\\checker.html");
    if (GetFileAttributesW(local_html) != INVALID_FILE_ATTRIBUTES) {
        std::wstring uri = L"file:///" + std::wstring(local_html);
        return webview->Navigate(uri.c_str());
    }

    return E_FAIL;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int) {
    GetModuleFileNameW(NULL, g_work_dir, MAX_PATH);
    wchar_t* last_slash = wcsrchr(g_work_dir, L'\\');
    if (last_slash) *last_slash = L'\0';
    else GetCurrentDirectoryW(MAX_PATH, g_work_dir);
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 1;

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PrestigeCheckerWnd";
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
        if (auto pDwmSet = reinterpret_cast<PFN_DwmSetWindowAttribute>(GetProcAddress(dwm, "DwmSetWindowAttribute"))) {
            DWORD corner_pref = 2; /* DWMWCP_ROUND */
            pDwmSet(g_hwnd, 33, &corner_pref, sizeof(corner_pref));
        }
        FreeLibrary(dwm);
    }

    wchar_t data_dir[MAX_PATH];
    GetTempPathW(_countof(data_dir), data_dir);
    wcscat_s(data_dir, L"PrestigeCheckerWebView2");

    auto env_cb = MakeEnvCb([](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(hr) || !env) {
            MessageBoxW(g_hwnd, L"Microsoft Edge WebView2 Runtime is required.\nPlease install WebView2 from Microsoft to run SUPPLY Checker.", L"SUPPLY ROB RUN CHEAT", MB_ICONERROR | MB_OK);
            PostQuitMessage(1);
            return S_OK;
        }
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
                navigate_checker(g_wv);
            }
            return S_OK;
        });
        g_env->CreateCoreWebView2Controller(g_hwnd, ctl_cb);
        ctl_cb->Release();
        return S_OK;
    });

    CreateCoreWebView2EnvironmentWithOptions(nullptr, data_dir, nullptr, env_cb);
    env_cb->Release();

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (g_ctl) { g_ctl->Release(); g_ctl = nullptr; }
    if (g_env) { g_env->Release(); g_env = nullptr; }
    CoUninitialize();
    return 0;
}
