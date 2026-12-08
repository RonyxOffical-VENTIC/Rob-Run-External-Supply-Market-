#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <iphlpapi.h>
#include <windows.h>
#include <winternl.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <bcrypt.h>
#include <objbase.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "loader_backend.h"
#include "na_build_seed.h"

#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#define IDR_PAYLOAD_OVERLAY    202
#define IDR_PAYLOAD_MAPPER     203
#define IDR_PAYLOAD_DRIVER     204
#define IDR_PAYLOAD_WV2DLL     205

#ifndef NA_SEED_VN_IODEV
#define NA_SEED_VN_IODEV L"WS_1B9E"
#endif
#ifndef NA_SEED_DEV_PREFIX
#define NA_SEED_DEV_PREFIX L"\\Device\\NaCF"
#endif

namespace
{
	HWND g_hwnd = nullptr;
	wchar_t g_run_dir[MAX_PATH] = { 0 };

	std::mutex g_mtx;
	backend::status_snapshot g_state;
	std::string g_username = "supply";
	std::atomic<bool> g_cancel{ false };
	HANDLE g_worker_thread = nullptr;

	void set_progress(float p, const char* headline = nullptr)
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		g_state.progress = p;
		if (headline)
			g_state.headline = headline;
	}

	void send_log(const char* tag, const char* text, const char* cls = "")
	{
		backend::log_entry e;
		e.tag = tag ? tag : "Info";
		e.text = text ? text : "";
		if (cls && std::strcmp(cls, "ok") == 0)
			e.level = backend::log_level::ok;
		else if (cls && std::strcmp(cls, "err") == 0)
			e.level = backend::log_level::err;
		else if (cls && std::strcmp(cls, "warn") == 0)
			e.level = backend::log_level::warn;
		else
			e.level = backend::log_level::info;

		std::lock_guard<std::mutex> lk(g_mtx);
		g_state.logs.push_back(e);
		if (g_state.logs.size() > 250)
			g_state.logs.erase(g_state.logs.begin());
		if (e.level == backend::log_level::err)
			g_state.error_text = e.text;
	}

	bool sleep_interruptible(DWORD total_ms)
	{
		DWORD elapsed = 0;
		while (elapsed < total_ms)
		{
			if (g_cancel.load())
				return false;
			DWORD step = (total_ms - elapsed > 100) ? 100 : (total_ms - elapsed);
			Sleep(step);
			elapsed += step;
		}
		return !g_cancel.load();
	}

	bool is_driver_loaded()
	{
		HKEY hKey = nullptr;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, NA_SEED_REG_SUBKEY, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS || !hKey)
			return false;

		DWORD keyVal = 0, keySz = sizeof(keyVal), keyType = 0;
		wchar_t devSuffix[32] = { 0 };
		DWORD devSz = sizeof(devSuffix), devType = 0;
		LONG r1 = RegQueryValueExW(hKey, NA_SEED_VN_KEY, nullptr, &keyType, (LPBYTE)&keyVal, &keySz);
		LONG r2 = RegQueryValueExW(hKey, NA_SEED_VN_IODEV, nullptr, &devType, (LPBYTE)devSuffix, &devSz);
		RegCloseKey(hKey);
		if (r1 != ERROR_SUCCESS || r2 != ERROR_SUCCESS || keyVal == 0 || devSuffix[0] == L'\0')
			return false;
		if (devType != REG_SZ && devType != REG_EXPAND_SZ)
			return false;
		devSuffix[_countof(devSuffix) - 1] = L'\0';

		typedef NTSTATUS(WINAPI* fNtCF)(PHANDLE, ACCESS_MASK, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK,
			PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
		HMODULE nd = GetModuleHandleW(L"ntdll.dll");
		fNtCF pCF = nd ? (fNtCF)GetProcAddress(nd, "NtCreateFile") : nullptr;
		if (!pCF)
			return false;

		wchar_t devPath[64];
		swprintf_s(devPath, L"%ls%ls", NA_SEED_DEV_PREFIX, devSuffix);

		UNICODE_STRING un;
		un.Buffer = devPath;
		un.Length = (USHORT)(wcslen(devPath) * 2);
		un.MaximumLength = (USHORT)(un.Length + 2);

		OBJECT_ATTRIBUTES oa;
		InitializeObjectAttributes(&oa, &un, OBJ_CASE_INSENSITIVE, nullptr, nullptr);

		IO_STATUS_BLOCK ios{};
		HANDLE hDev = nullptr;
		NTSTATUS st = pCF(&hDev, GENERIC_READ | GENERIC_WRITE, &oa, &ios, nullptr, 0,
			FILE_SHARE_READ | FILE_SHARE_WRITE, 1 /*FILE_OPEN*/, 0, nullptr, 0);
		if (st < 0 || !hDev)
			return false;
		CloseHandle(hDev);
		return true;
	}

	DWORD find_game_pid()
	{
		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if (snap == INVALID_HANDLE_VALUE)
			return 0;
		PROCESSENTRY32W pe{};
		pe.dwSize = sizeof(pe);
		DWORD pid = 0;
		if (Process32FirstW(snap, &pe))
		{
			do
			{
				if (_wcsicmp(pe.szExeFile, L"ROB RUN.exe") == 0)
				{
					pid = pe.th32ProcessID;
					break;
				}
			} while (Process32NextW(snap, &pe));
		}
		CloseHandle(snap);
		return pid;
	}

	bool is_menu_running()
	{
		return FindWindowA("RR_Overlay", nullptr) != nullptr ||
			FindWindowW(L"mrzvCoreWebMenu", nullptr) != nullptr;
	}

	bool extract_payload(WORD res_id, const wchar_t* dest_path)
	{
		HMODULE mod = GetModuleHandleW(nullptr);
		HRSRC res = FindResourceW(mod, MAKEINTRESOURCEW(res_id), MAKEINTRESOURCEW(10));
		if (!res)
			return false;
		DWORD sz = SizeofResource(mod, res);
		HGLOBAL hg = LoadResource(mod, res);
		const unsigned char* bytes = hg ? static_cast<const unsigned char*>(LockResource(hg)) : nullptr;
		if (!bytes || sz == 0)
			return false;

		HANDLE hf_in = CreateFileW(dest_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
			nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hf_in != INVALID_HANDLE_VALUE)
		{
			DWORD fsz = GetFileSize(hf_in, nullptr);
			if (fsz == sz)
			{
				unsigned char* buf = (unsigned char*)std::malloc(sz);
				if (buf)
				{
					DWORD rd = 0;
					bool same = (ReadFile(hf_in, buf, sz, &rd, nullptr) && rd == sz && std::memcmp(buf, bytes, sz) == 0);
					std::free(buf);
					if (same)
					{
						CloseHandle(hf_in);
						return true;
					}
				}
			}
			CloseHandle(hf_in);
		}

		HANDLE hf = CreateFileW(dest_path, GENERIC_WRITE, FILE_SHARE_READ,
			nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hf == INVALID_HANDLE_VALUE)
		{
			wchar_t old_path[MAX_PATH];
			swprintf_s(old_path, L"%ls.old", dest_path);
			DeleteFileW(old_path);
			MoveFileExW(dest_path, old_path, MOVEFILE_REPLACE_EXISTING);
			hf = CreateFileW(dest_path, GENERIC_WRITE, FILE_SHARE_READ,
				nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf == INVALID_HANDLE_VALUE)
				return GetFileAttributesW(dest_path) != INVALID_FILE_ATTRIBUTES;
		}
		DWORD wr = 0;
		BOOL ok = WriteFile(hf, bytes, sz, &wr, nullptr);
		CloseHandle(hf);
		return ok && wr == sz;
	}

	bool ensure_payloads_extracted()
	{
		if (!g_run_dir[0])
			return false;
		CreateDirectoryW(g_run_dir, nullptr);

		wchar_t p_wv2[MAX_PATH], p_ov[MAX_PATH], p_kd[MAX_PATH], p_drv1[MAX_PATH], p_drv2[MAX_PATH];
		swprintf_s(p_wv2,  L"%ls\\WebView2Loader.dll", g_run_dir);
		swprintf_s(p_ov,   L"%ls\\RobRunPort.exe",     g_run_dir);
		swprintf_s(p_kd,   L"%ls\\kd2.exe",            g_run_dir);
		swprintf_s(p_drv1, L"%ls\\driver.sys",         g_run_dir);
		swprintf_s(p_drv2, L"%ls\\kernel-mode.sys",    g_run_dir);

		bool ok5 = extract_payload(IDR_PAYLOAD_WV2DLL,  p_wv2);
		bool ok1 = extract_payload(IDR_PAYLOAD_OVERLAY, p_ov);
		bool ok2 = extract_payload(IDR_PAYLOAD_MAPPER,  p_kd);
		bool ok3 = extract_payload(IDR_PAYLOAD_DRIVER,  p_drv1);
		bool ok4 = extract_payload(IDR_PAYLOAD_DRIVER,  p_drv2);

		return ok1 && ok2 && (ok3 || ok4) && ok5;
	}

	void resolve_run_dir()
	{
		wchar_t exe[MAX_PATH] = { 0 };
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		wchar_t* slash = wcsrchr(exe, L'\\');
		if (slash)
			*slash = 0;

		const wchar_t* candidates[] = { L"", L"\\1_run", L"\\..\\1_run" };
		for (int i = 0; i < 3; ++i)
		{
			wchar_t dir[MAX_PATH] = { 0 };
			swprintf_s(dir, L"%ls%ls", exe, candidates[i]);
			wchar_t test_ov[MAX_PATH] = { 0 }, test_kd[MAX_PATH] = { 0 };
			swprintf_s(test_ov, L"%ls\\RobRunPort.exe", dir);
			swprintf_s(test_kd, L"%ls\\kd2.exe", dir);
			if (GetFileAttributesW(test_ov) != INVALID_FILE_ATTRIBUTES &&
				GetFileAttributesW(test_kd) != INVALID_FILE_ATTRIBUTES)
			{
				GetFullPathNameW(dir, MAX_PATH, g_run_dir, nullptr);
				SetCurrentDirectoryW(g_run_dir);
				SetDllDirectoryW(g_run_dir);
				return;
			}
		}

		wchar_t appdata[MAX_PATH] = { 0 };
		DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", appdata, MAX_PATH);
		if (n > 0 && n < MAX_PATH - 24)
			swprintf_s(g_run_dir, L"%ls\\SupplyWare", appdata);
		else if (GetTempPathW(MAX_PATH - 24, appdata) > 0)
			swprintf_s(g_run_dir, L"%lsSupplyWare", appdata);
		else
			wcscpy_s(g_run_dir, exe);

		CreateDirectoryW(g_run_dir, nullptr);
		SetCurrentDirectoryW(g_run_dir);
		SetDllDirectoryW(g_run_dir);
	}

	struct RegDwordCheck
	{
		HKEY root;
		const wchar_t* subkey;
		const wchar_t* value_name;
		DWORD expected_val;
	};

	const RegDwordCheck REQUIRED_SECURITY_SETTINGS[] = {
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity", L"Enabled", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\KernelShadowStacks", L"Enabled", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable", 0 },
		{ HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVulnerableDriverBlocklist", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPL", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPLBoot", 0 },
		{ HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\System", L"RunAsPPL", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\SystemGuard", L"Enabled", 0 },
		{ HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"ConfigureSystemGuardLaunch", 2 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"LsaCfgFlags", 0 },
		{ HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"LsaCfgFlags", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0 },
		{ HKEY_LOCAL_MACHINE, L"SOFTWARE\\Policies\\Microsoft\\Windows\\DeviceGuard", L"EnableVirtualizationBasedSecurity", 0 },
		{ HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HyperVVirtualizationBasedSecurityOptout", 1 }
	};

	bool is_reg_dword_ok(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD expected)
	{
		HKEY hKey = nullptr;
		if (RegOpenKeyExW(root, subkey, 0, KEY_READ | KEY_WOW64_64KEY, &hKey) != ERROR_SUCCESS)
			return false;
		DWORD type = 0, data = 0, size = sizeof(data);
		LSTATUS st = RegQueryValueExW(hKey, val_name, nullptr, &type, (LPBYTE)&data, &size);
		RegCloseKey(hKey);
		if (st != ERROR_SUCCESS || type != REG_DWORD)
			return false;
		return (data == expected);
	}

	bool set_reg_dword_val(HKEY root, const wchar_t* subkey, const wchar_t* val_name, DWORD val)
	{
		HKEY hKey = nullptr;
		if (RegCreateKeyExW(root, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE | KEY_WOW64_64KEY, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
			return false;
		LSTATUS st = RegSetValueExW(hKey, val_name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
		RegCloseKey(hKey);
		return (st == ERROR_SUCCESS);
	}

	bool is_hypervisor_launch_type_off()
	{
		HANDLE hRead = nullptr, hWrite = nullptr;
		SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
		if (!CreatePipe(&hRead, &hWrite, &sa, 0))
			return false;
		SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

		STARTUPINFOW si = { sizeof(si) };
		si.dwFlags = STARTF_USESHOWWINDOW | STARTF_USESTDHANDLES;
		si.wShowWindow = SW_HIDE;
		si.hStdOutput = hWrite;
		si.hStdError = hWrite;

		PROCESS_INFORMATION pi{};
		wchar_t cmd[] = L"bcdedit.exe /enum {current}";
		bool is_off = false;

		if (CreateProcessW(nullptr, cmd, nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
		{
			CloseHandle(hWrite);
			hWrite = nullptr;

			char buf[4096];
			DWORD bytes_read = 0;
			std::string output;
			while (ReadFile(hRead, buf, sizeof(buf) - 1, &bytes_read, nullptr) && bytes_read > 0)
			{
				buf[bytes_read] = '\0';
				output += buf;
			}
			WaitForSingleObject(pi.hProcess, 5000);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);

			std::string lower = output;
			for (char& c : lower) c = (char)std::tolower((unsigned char)c);
			size_t p = lower.find("hypervisorlaunchtype");
			if (p != std::string::npos)
			{
				size_t endp = lower.find_first_of("\r\n", p);
				std::string line = (endp != std::string::npos) ? lower.substr(p, endp - p) : lower.substr(p);
				if (line.find("off") != std::string::npos)
				{
					is_off = true;
					set_reg_dword_val(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
				}
			}
		}
		if (hWrite) CloseHandle(hWrite);
		if (hRead) CloseHandle(hRead);
		return is_off;
	}

	DWORD run_privileged_cmd(const wchar_t* cmd)
	{
		wchar_t cmd_buf[256] = { 0 };
		wcscpy_s(cmd_buf, cmd);
		STARTUPINFOW si = { sizeof(si) };
		si.dwFlags = STARTF_USESHOWWINDOW;
		si.wShowWindow = SW_HIDE;
		PROCESS_INFORMATION pi{};
		DWORD exit_code = (DWORD)-1;
		if (CreateProcessW(nullptr, cmd_buf, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
		{
			WaitForSingleObject(pi.hProcess, 10000);
			GetExitCodeProcess(pi.hProcess, &exit_code);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
		}
		return exit_code;
	}

	void set_hypervisor_launch_type_off()
	{
		DWORD rc = run_privileged_cmd(L"bcdedit.exe /set hypervisorlaunchtype off");
		(void)run_privileged_cmd(L"bcdedit.exe /set vsmlaunchtype off");
		if (rc == 0)
			set_reg_dword_val(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"HypervisorLaunchTypeConfigured", 1);
	}

	bool is_live_hvci_active(DWORD* out_opts = nullptr)
	{
		struct SYS_CI_INFO { ULONG Length; ULONG CodeIntegrityOptions; };
		typedef NTSTATUS(WINAPI* fNtQSI)(ULONG, PVOID, ULONG, PULONG);
		HMODULE nd = GetModuleHandleW(L"ntdll.dll");
		fNtQSI pQSI = nd ? (fNtQSI)GetProcAddress(nd, "NtQuerySystemInformation") : nullptr;
		if (!pQSI)
			return false;
		SYS_CI_INFO ci = { sizeof(ci), 0 };
		ULONG retLen = 0;
		if (pQSI(103, &ci, sizeof(ci), &retLen) != 0)
			return false;
		if (out_opts)
			*out_opts = ci.CodeIntegrityOptions;
		return (ci.CodeIntegrityOptions & 0x3C00u) != 0;
	}

	bool is_kernel_service_running(const wchar_t* svc_name)
	{
		SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
		if (!scm)
			return false;
		SC_HANDLE svc = OpenServiceW(scm, svc_name, SERVICE_QUERY_STATUS);
		bool running = false;
		if (svc)
		{
			SERVICE_STATUS ss{};
			if (QueryServiceStatus(svc, &ss))
				running = (ss.dwCurrentState == SERVICE_RUNNING || ss.dwCurrentState == SERVICE_START_PENDING);
			CloseServiceHandle(svc);
		}
		CloseServiceHandle(scm);
		return running;
	}

	void run_hidden_cmd(const wchar_t* cmd_args, DWORD wait_ms = 12000)
	{
		wchar_t full[1024];
		swprintf_s(full, L"cmd.exe /c %ls", cmd_args);
		STARTUPINFOW si{};
		PROCESS_INFORMATION pi{};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESHOWWINDOW;
		si.wShowWindow = SW_HIDE;
		if (CreateProcessW(nullptr, full, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
		{
			WaitForSingleObject(pi.hProcess, wait_ms);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
		}
	}

	bool ensure_system_security_configured()
	{
		bool already_clean = true;
		for (const auto& item : REQUIRED_SECURITY_SETTINGS)
		{
			if (!is_reg_dword_ok(item.root, item.subkey, item.value_name, item.expected_val))
			{
				already_clean = false;
				break;
			}
		}
		if (already_clean && !is_hypervisor_launch_type_off())
			already_clean = false;

		if (already_clean)
		{
			DWORD ci_opts = 0;
			if (is_live_hvci_active(&ci_opts))
			{
				char msg[256];
				snprintf(msg, sizeof(msg), "Kernel CI flags 0x%lX reported; BCD and registry are off - continuing.", (unsigned long)ci_opts);
				send_log("System", msg, "");
			}
			return true;
		}

		send_log("System", "Configuring system security settings (HVCI, VBS, Hypervisor)...", "info");

		for (const auto& item : REQUIRED_SECURITY_SETTINGS)
			set_reg_dword_val(item.root, item.subkey, item.value_name, item.expected_val);
		set_hypervisor_launch_type_off();

		HKEY hCiKey = nullptr;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hCiKey) == ERROR_SUCCESS)
		{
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
		if (ShellExecuteExW(&sei) && sei.hProcess)
		{
			WaitForSingleObject(sei.hProcess, 15000);
			CloseHandle(sei.hProcess);
		}

		{
			std::lock_guard<std::mutex> lk(g_mtx);
			g_state.needs_reboot = true;
		}
		send_log("System", "System configured. Please restart your PC and load again.", "err");
		MessageBoxW(g_hwnd,
			L"System configured.\n\nPlease restart your PC and load again.",
			L"System Configured - Restart Required",
			MB_ICONINFORMATION | MB_OK);
		return false;
	}

	bool do_map_driver()
	{
		if (is_driver_loaded())
		{
			send_log("Driver", "Kernel IOCTL driver is already loaded and active.", "ok");
			return true;
		}

		if (!IsUserAnAdmin())
		{
			send_log("Error", "Mapping requires Administrator privileges! Run SupplyWare.RobRun.exe as Administrator.", "err");
			return false;
		}

		if (!ensure_system_security_configured())
			return false;

		if (is_kernel_service_running(L"vgk"))
		{
			send_log("Prep", "Stopping Riot Vanguard (vgk/vgc) before mapping...", "");
			run_hidden_cmd(L"sc stop vgc & sc stop vgk & taskkill /F /IM vgtray.exe", 10000);
			Sleep(400);
			if (is_kernel_service_running(L"vgk"))
			{
				send_log("Error", "Riot Vanguard kernel driver (vgk) is active and cannot be unloaded live. Exit Vanguard & restart PC to avoid BSOD.", "err");
				return false;
			}
		}
		if (is_kernel_service_running(L"FACEIT"))
		{
			send_log("Prep", "Stopping FACEIT driver before mapping...", "");
			run_hidden_cmd(L"sc stop FACEIT", 8000);
		}

		if (!ensure_payloads_extracted())
		{
			send_log("Error", "Failed to extract embedded payloads (check antivirus exclusions).", "err");
			return false;
		}

		wchar_t drv_src[MAX_PATH], drv_dst[MAX_PATH], kd2_path[MAX_PATH];
		swprintf_s(drv_src, L"%ls\\driver.sys", g_run_dir);
		swprintf_s(drv_dst, L"%ls\\kernel-mode.sys", g_run_dir);
		swprintf_s(kd2_path, L"%ls\\kd2.exe", g_run_dir);

		if (GetFileAttributesW(kd2_path) == INVALID_FILE_ATTRIBUTES)
		{
			send_log("Error", "kd2.exe payload missing!", "err");
			return false;
		}
		if (GetFileAttributesW(drv_src) != INVALID_FILE_ATTRIBUTES)
			CopyFileW(drv_src, drv_dst, FALSE);
		if (GetFileAttributesW(drv_dst) == INVALID_FILE_ATTRIBUTES)
		{
			send_log("Error", "driver.sys / kernel-mode.sys payload missing!", "err");
			return false;
		}

		send_log("CI Policy", "Configuring CI Policy (VerifiedAndReputablePolicyState=0)...", "info");
		HKEY hCiKey = nullptr;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\CI\\Policy", 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hCiKey) == ERROR_SUCCESS)
		{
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
		if (ShellExecuteExW(&sei) && sei.hProcess)
		{
			WaitForSingleObject(sei.hProcess, 15000);
			CloseHandle(sei.hProcess);
		}

		wchar_t cmd[MAX_PATH * 2 + 32];
		swprintf_s(cmd, L"\"%ls\" \"%ls\" --auto", kd2_path, drv_dst);

		HANDLE hPipeRead = nullptr, hPipeWrite = nullptr;
		SECURITY_ATTRIBUTES saPipe = { sizeof(saPipe), nullptr, TRUE };
		CreatePipe(&hPipeRead, &hPipeWrite, &saPipe, 0);
		if (hPipeRead)
			SetHandleInformation(hPipeRead, HANDLE_FLAG_INHERIT, 0);

		{
			std::lock_guard<std::mutex> lk(g_mtx);
			SetEnvironmentVariableA("PRESTIGE_USER", g_username.empty() ? "supply" : g_username.c_str());
		}

		STARTUPINFOW si{};
		PROCESS_INFORMATION pi{};
		si.cb = sizeof(si);
		si.dwFlags = STARTF_USESHOWWINDOW | (hPipeWrite ? STARTF_USESTDHANDLES : 0);
		si.wShowWindow = SW_HIDE;
		si.hStdOutput = hPipeWrite;
		si.hStdError = hPipeWrite;

		if (!CreateProcessW(kd2_path, cmd, nullptr, nullptr, hPipeWrite ? TRUE : FALSE, CREATE_NO_WINDOW, nullptr, g_run_dir, &si, &pi))
		{
			if (hPipeWrite) CloseHandle(hPipeWrite);
			if (hPipeRead) CloseHandle(hPipeRead);
			send_log("Error", "Could not start kd2.exe mapper.", "err");
			return false;
		}
		if (hPipeWrite)
			CloseHandle(hPipeWrite);

		std::string kd_out;
		if (hPipeRead)
		{
			char buf[1024];
			DWORD rd = 0;
			while (ReadFile(hPipeRead, buf, sizeof(buf) - 1, &rd, nullptr) && rd > 0)
			{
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

		for (int wait_i = 0; wait_i < 50; ++wait_i)
		{
			if (g_cancel.load())
				return false;
			if (is_driver_loaded())
			{
				send_log("Driver", "Kernel driver mapped and verified (UD IOCTL active)!", "ok");
				return true;
			}
			Sleep(200);
		}

		if (!kd_out.empty())
		{
			size_t pos = 0;
			while (pos < kd_out.size())
			{
				size_t eol = kd_out.find_first_of("\r\n", pos);
				std::string line = (eol == std::string::npos) ? kd_out.substr(pos) : kd_out.substr(pos, eol - pos);
				if (!line.empty())
					send_log("Mapper", line.c_str(), "err");
				if (eol == std::string::npos)
					break;
				pos = kd_out.find_first_not_of("\r\n", eol);
				if (pos == std::string::npos)
					break;
			}
		}
		char err[128];
		snprintf(err, sizeof(err), "Mapper finished with code %lu, but kernel IOCTL device is not responding.", (unsigned long)exit_code);
		send_log("Error", err, "err");
		return false;
	}

	struct EnumGameWndCtx
	{
		DWORD pid;
		HWND hwnd;
	};

	BOOL CALLBACK enum_game_wnd_cb(HWND hw, LPARAM lp)
	{
		EnumGameWndCtx* ctx = (EnumGameWndCtx*)lp;
		DWORD wpid = 0;
		GetWindowThreadProcessId(hw, &wpid);
		if (wpid == ctx->pid && IsWindowVisible(hw) && GetWindowTextLengthW(hw) > 0)
		{
			RECT rc{};
			GetWindowRect(hw, &rc);
			if ((rc.right - rc.left) > 200 && (rc.bottom - rc.top) > 150)
			{
				ctx->hwnd = hw;
				return FALSE;
			}
		}
		return TRUE;
	}

	HWND find_game_window(DWORD pid)
	{
		if (!pid)
			return nullptr;
		EnumGameWndCtx ctx = { pid, nullptr };
		EnumWindows(enum_game_wnd_cb, (LPARAM)&ctx);
		return ctx.hwnd;
	}

	bool wait_for_game_ready(DWORD timeout_ms)
	{
		DWORD start = GetTickCount();
		DWORD pid = 0;
		bool announced_proc = false;

		while (GetTickCount() - start < timeout_ms)
		{
			if (g_cancel.load())
				return false;

			DWORD cur_pid = find_game_pid();
			if (cur_pid != pid)
			{
				pid = cur_pid;
				announced_proc = false;
			}

			float frac = (float)(GetTickCount() - start) / (float)timeout_ms;
			set_progress(0.55f + 0.25f * (frac > 1.f ? 1.f : frac));

			if (pid)
			{
				if (!announced_proc)
				{
					announced_proc = true;
					send_log("Game", "ROB RUN.exe detected, waiting for game window...", "");
					set_progress(0.75f, "Waiting for ROB RUN window...");
				}
				HWND hw = find_game_window(pid);
				if (hw != nullptr)
				{
					DWORD_PTR res = 0;
					if (SendMessageTimeoutW(hw, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, &res) != 0)
					{
						send_log("Game", "Game window active - waiting 15s for game to finish loading...", "");
						set_progress(0.82f, "Waiting for game initialization...");
						for (int w = 0; w < 30; ++w)
						{
							if (g_cancel.load())
								return false;
							Sleep(500);
							if (find_game_pid() == 0)
							{
								send_log("Error", "ROB RUN.exe closed during startup.", "err");
								return false;
							}
							set_progress(0.82f + 0.12f * ((float)(w + 1) / 30.f));
						}
						return true;
					}
				}
			}
			Sleep(400);
		}
		return false;
	}

	bool do_launch_menu()
	{
		if (is_menu_running())
		{
			HWND menu_wnd = FindWindowW(L"mrzvCoreWebMenu", nullptr);
			if (menu_wnd)
			{
				ShowWindow(menu_wnd, SW_SHOW);
				SetForegroundWindow(menu_wnd);
			}
			send_log("Menu", "RobRun External is already running (Right Shift to toggle).", "ok");
			return true;
		}
		if (!ensure_payloads_extracted())
		{
			send_log("Error", "Could not extract RobRunPort.exe / WebView2Loader.dll.", "err");
			return false;
		}

		{
			std::lock_guard<std::mutex> lk(g_mtx);
			SetEnvironmentVariableA("PRESTIGE_USER", g_username.empty() ? "supply" : g_username.c_str());
		}

		wchar_t exe_path[MAX_PATH], cmd[MAX_PATH + 32];
		swprintf_s(exe_path, L"%ls\\RobRunPort.exe", g_run_dir);
		swprintf_s(cmd, L"\"%ls\" --open", exe_path);

		STARTUPINFOW si{};
		PROCESS_INFORMATION pi{};
		si.cb = sizeof(si);
		if (!CreateProcessW(exe_path, cmd, nullptr, nullptr, FALSE, 0, nullptr, g_run_dir, &si, &pi))
		{
			char msg[128];
			snprintf(msg, sizeof(msg), "Could not launch RobRunPort.exe (error %lu).", (unsigned long)GetLastError());
			send_log("Error", msg, "err");
			return false;
		}

		DWORD waitRc = WaitForSingleObject(pi.hProcess, 500);
		if (waitRc == WAIT_OBJECT_0)
		{
			DWORD ec = 0;
			GetExitCodeProcess(pi.hProcess, &ec);
			CloseHandle(pi.hThread);
			CloseHandle(pi.hProcess);
			char msg[128];
			snprintf(msg, sizeof(msg), "RobRunPort.exe exited immediately with code %lu.", (unsigned long)ec);
			send_log("Error", msg, "err");
			return false;
		}

		CloseHandle(pi.hThread);
		CloseHandle(pi.hProcess);
		send_log("Menu", "RobRun External started! Use Right Shift to open/close.", "ok");
		return true;
	}

	/* ===== Full Spoofer ===== */
	void spoof_random_bytes(BYTE* buf, DWORD len)
	{
		if (BCryptGenRandom(nullptr, buf, len, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
		{
			ULONGLONG seed = GetTickCount64() ^ (ULONGLONG)GetCurrentProcessId();
			for (DWORD i = 0; i < len; ++i)
			{
				seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
				buf[i] = (BYTE)(seed >> 32);
			}
		}
	}

	std::wstring spoof_new_hex(int len)
	{
		int byte_len = (len + 1) / 2;
		std::vector<BYTE> buf((size_t)byte_len, 0);
		spoof_random_bytes(buf.data(), (DWORD)byte_len);
		static const wchar_t hex[] = L"0123456789ABCDEF";
		std::wstring out;
		out.reserve((size_t)len);
		for (int i = 0; i < byte_len && (int)out.size() < len; ++i)
		{
			out.push_back(hex[(buf[i] >> 4) & 0xF]);
			if ((int)out.size() < len)
				out.push_back(hex[buf[i] & 0xF]);
		}
		return out;
	}

	std::wstring spoof_new_guid(bool braces, bool upper)
	{
		GUID g{};
		if (FAILED(CoCreateGuid(&g)))
			spoof_random_bytes((BYTE*)&g, sizeof(g));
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

	std::string spoof_w2a(const std::wstring& ws)
	{
		std::string s;
		s.reserve(ws.size());
		for (wchar_t c : ws)
			s.push_back((c >= 32 && c < 127) ? (char)c : '?');
		return s;
	}

	int spoof_kill_processes(const wchar_t* const* names, int count)
	{
		int killed = 0;
		HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
		if (snap == INVALID_HANDLE_VALUE)
			return 0;
		PROCESSENTRY32W pe{};
		pe.dwSize = sizeof(pe);
		if (Process32FirstW(snap, &pe))
		{
			do
			{
				bool match = false;
				for (int i = 0; i < count; ++i)
				{
					if (_wcsicmp(pe.szExeFile, names[i]) == 0)
					{
						match = true;
						break;
					}
				}
				if (match && pe.th32ProcessID != GetCurrentProcessId())
				{
					HANDLE hProc = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pe.th32ProcessID);
					if (hProc)
					{
						if (TerminateProcess(hProc, 0))
						{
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

	int spoof_kill_game()
	{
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

	int spoof_kill_steam()
	{
		static const wchar_t* const procs[] = {
			L"ROB RUN.exe", L"RobRun.exe", L"start_protected_game.exe",
			L"UnityCrashHandler64.exe", L"UnityCrashHandler32.exe",
			L"steam.exe", L"steamwebhelper.exe",
			L"GameOverlayUI.exe", L"steamservice.exe",
			L"steamerrorreporter.exe", L"steamerrorreporter64.exe"
		};
		return spoof_kill_processes(procs, (int)(sizeof(procs) / sizeof(procs[0])));
	}

	int spoof_set_hklm_sz_both(const wchar_t* subKey, const wchar_t* name, const std::wstring& val)
	{
		int ok = 0;
		const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
		for (REGSAM v : views)
		{
			HKEY hKey = nullptr;
			if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
				KEY_SET_VALUE | v, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey)
			{
				DWORD cb = (DWORD)((val.size() + 1) * sizeof(wchar_t));
				if (RegSetValueExW(hKey, name, 0, REG_SZ, (const BYTE*)val.c_str(), cb) == ERROR_SUCCESS)
					ok++;
				RegCloseKey(hKey);
			}
		}
		return ok;
	}

	int spoof_set_hklm_dword_both(const wchar_t* subKey, const wchar_t* name, DWORD val)
	{
		int ok = 0;
		const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
		for (REGSAM v : views)
		{
			HKEY hKey = nullptr;
			if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
				KEY_SET_VALUE | v, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey)
			{
				if (RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val)) == ERROR_SUCCESS)
					ok++;
				RegCloseKey(hKey);
			}
		}
		return ok;
	}

	int spoof_set_hklm_bin_both(const wchar_t* subKey, const wchar_t* name, const BYTE* data, DWORD len)
	{
		int ok = 0;
		const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
		for (REGSAM v : views)
		{
			HKEY hKey = nullptr;
			if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
				KEY_SET_VALUE | v, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey)
			{
				if (RegSetValueExW(hKey, name, 0, REG_BINARY, data, len) == ERROR_SUCCESS)
					ok++;
				RegCloseKey(hKey);
			}
		}
		return ok;
	}

	int spoof_set_hklm_multisz_both(const wchar_t* subKey, const wchar_t* name, const std::wstring& val)
	{
		int ok = 0;
		std::vector<wchar_t> buf(val.begin(), val.end());
		buf.push_back(L'\0');
		buf.push_back(L'\0');
		const REGSAM views[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
		for (REGSAM v : views)
		{
			HKEY hKey = nullptr;
			if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, subKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
				KEY_SET_VALUE | v, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey)
			{
				DWORD cb = (DWORD)(buf.size() * sizeof(wchar_t));
				if (RegSetValueExW(hKey, name, 0, REG_MULTI_SZ, (const BYTE*)buf.data(), cb) == ERROR_SUCCESS)
					ok++;
				RegCloseKey(hKey);
			}
		}
		return ok;
	}

	void spoof_del_tree_root(HKEY root, const wchar_t* subKey, REGSAM view)
	{
		std::wstring full(subKey);
		size_t pos = full.find_last_of(L'\\');
		if (pos == std::wstring::npos)
		{
			HKEY hOpen = nullptr;
			if (RegOpenKeyExW(root, L"", 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | view, &hOpen) == ERROR_SUCCESS && hOpen)
			{
				RegDeleteTreeW(hOpen, full.c_str());
				RegCloseKey(hOpen);
			}
			return;
		}
		std::wstring parent = full.substr(0, pos);
		std::wstring leaf = full.substr(pos + 1);
		HKEY hParent = nullptr;
		if (RegOpenKeyExW(root, parent.c_str(), 0, DELETE | KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE | view, &hParent) == ERROR_SUCCESS && hParent)
		{
			RegDeleteTreeW(hParent, leaf.c_str());
			RegCloseKey(hParent);
		}
	}

	void spoof_del_hklm_both(const wchar_t* subKey)
	{
		spoof_del_tree_root(HKEY_LOCAL_MACHINE, subKey, KEY_WOW64_64KEY);
		spoof_del_tree_root(HKEY_LOCAL_MACHINE, subKey, KEY_WOW64_32KEY);
	}

	void spoof_del_hkcu(const wchar_t* subKey)
	{
		spoof_del_tree_root(HKEY_CURRENT_USER, subKey, 0);
	}

	bool spoof_dir_exists(const wchar_t* path)
	{
		DWORD a = GetFileAttributesW(path);
		return (a != INVALID_FILE_ATTRIBUTES) && (a & FILE_ATTRIBUTE_DIRECTORY);
	}

	bool spoof_file_exists(const wchar_t* path)
	{
		DWORD a = GetFileAttributesW(path);
		return (a != INVALID_FILE_ATTRIBUTES) && !(a & FILE_ATTRIBUTE_DIRECTORY);
	}

	void spoof_force_del_file(const wchar_t* path)
	{
		if (!path || !*path)
			return;
		if (spoof_file_exists(path))
		{
			SetFileAttributesW(path, FILE_ATTRIBUTE_NORMAL);
			DeleteFileW(path);
		}
	}

	void spoof_force_del_dir(const std::wstring& dir)
	{
		if (dir.empty() || !spoof_dir_exists(dir.c_str()))
			return;
		WIN32_FIND_DATAW fd{};
		std::wstring pattern = dir + L"\\*";
		HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
		if (hFind != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
					continue;
				std::wstring item = dir + L"\\" + fd.cFileName;
				SetFileAttributesW(item.c_str(), FILE_ATTRIBUTE_NORMAL);
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					spoof_force_del_dir(item);
				else
					DeleteFileW(item.c_str());
			} while (FindNextFileW(hFind, &fd));
			FindClose(hFind);
		}
		SetFileAttributesW(dir.c_str(), FILE_ATTRIBUTE_NORMAL);
		RemoveDirectoryW(dir.c_str());
	}

	std::wstring spoof_get_known_dir(int csidl)
	{
		wchar_t buf[MAX_PATH] = { 0 };
		if (SUCCEEDED(SHGetFolderPathW(nullptr, csidl, nullptr, SHGFP_TYPE_CURRENT, buf)))
			return buf;
		return L"";
	}

	std::wstring spoof_get_env_dir(const wchar_t* name)
	{
		wchar_t buf[MAX_PATH] = { 0 };
		DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
		return (n > 0 && n < MAX_PATH) ? std::wstring(buf) : L"";
	}

	std::wstring spoof_reg_get_hkcu_str(const wchar_t* subKey, const wchar_t* valName)
	{
		HKEY hKey = nullptr;
		if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_READ, &hKey) != ERROR_SUCCESS || !hKey)
			return L"";
		wchar_t buf[MAX_PATH] = { 0 };
		DWORD cb = sizeof(buf), type = 0;
		LONG r = RegQueryValueExW(hKey, valName, nullptr, &type, (LPBYTE)buf, &cb);
		RegCloseKey(hKey);
		if (r == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
		{
			buf[MAX_PATH - 1] = L'\0';
			return buf;
		}
		return L"";
	}

	std::wstring spoof_get_steam_exe()
	{
		std::wstring path = spoof_reg_get_hkcu_str(L"Software\\Valve\\Steam", L"SteamExe");
		for (wchar_t& ch : path) if (ch == L'/') ch = L'\\';
		if (!path.empty() && spoof_file_exists(path.c_str()))
			return path;

		std::wstring pf86 = spoof_get_known_dir(CSIDL_PROGRAM_FILESX86);
		if (!pf86.empty())
		{
			std::wstring c = pf86 + L"\\Steam\\steam.exe";
			if (spoof_file_exists(c.c_str()))
				return c;
		}
		std::wstring pf = spoof_get_known_dir(CSIDL_PROGRAM_FILES);
		if (!pf.empty())
		{
			std::wstring c = pf + L"\\Steam\\steam.exe";
			if (spoof_file_exists(c.c_str()))
				return c;
		}
		return L"";
	}

	std::vector<std::wstring> spoof_get_steam_dirs()
	{
		std::vector<std::wstring> dirs;
		auto add_unique = [&](std::wstring d) {
			for (wchar_t& ch : d) if (ch == L'/') ch = L'\\';
			while (!d.empty() && d.back() == L'\\') d.pop_back();
			if (d.empty() || !spoof_dir_exists(d.c_str()))
				return;
			for (const auto& ex : dirs)
				if (_wcsicmp(ex.c_str(), d.c_str()) == 0)
					return;
			dirs.push_back(d);
		};

		std::wstring exe = spoof_get_steam_exe();
		if (!exe.empty())
		{
			size_t pos = exe.find_last_of(L'\\');
			if (pos != std::wstring::npos)
				add_unique(exe.substr(0, pos));
		}
		add_unique(spoof_reg_get_hkcu_str(L"Software\\Valve\\Steam", L"SteamPath"));
		{
			HKEY hLm = nullptr;
			const REGSAM views[2] = { KEY_WOW64_32KEY, KEY_WOW64_64KEY };
			for (REGSAM v : views)
			{
				if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", 0, KEY_READ | v, &hLm) == ERROR_SUCCESS && hLm)
				{
					wchar_t buf[MAX_PATH] = { 0 };
					DWORD cb = sizeof(buf), type = 0;
					if (RegQueryValueExW(hLm, L"InstallPath", nullptr, &type, (LPBYTE)buf, &cb) == ERROR_SUCCESS &&
						(type == REG_SZ || type == REG_EXPAND_SZ))
					{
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

	void spoof_clean_steam_dir_files(const std::wstring& steamDir)
	{
		WIN32_FIND_DATAW fd{};
		HANDLE hFind = FindFirstFileW((steamDir + L"\\ssfn*").c_str(), &fd);
		if (hFind != INVALID_HANDLE_VALUE)
		{
			do
			{
				if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
					spoof_force_del_file((steamDir + L"\\" + fd.cFileName).c_str());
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

		std::wstring cfgPath = steamDir + L"\\config\\config.vdf";
		HANDLE hCfg = CreateFileW(cfgPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hCfg != INVALID_HANDLE_VALUE)
		{
			DWORD sz = GetFileSize(hCfg, nullptr);
			if (sz > 0 && sz < 4 * 1024 * 1024)
			{
				std::string raw(sz, '\0');
				DWORD rd = 0;
				if (ReadFile(hCfg, &raw[0], sz, &rd, nullptr) && rd == sz)
				{
					CloseHandle(hCfg);
					hCfg = INVALID_HANDLE_VALUE;
					static const char* const stripKeys[] = { "\"Accounts\"", "\"ConnectCache\"", "\"SentryFile\"", "\"MTBF\"" };
					bool modified = false;
					for (const char* sk : stripKeys)
					{
						for (;;)
						{
							size_t kpos = raw.find(sk);
							if (kpos == std::string::npos)
								break;
							size_t lineStart = raw.rfind('\n', kpos);
							lineStart = (lineStart == std::string::npos) ? 0 : lineStart + 1;
							size_t afterKey = kpos + std::strlen(sk);
							while (afterKey < raw.size() && (raw[afterKey] == ' ' || raw[afterKey] == '\t' || raw[afterKey] == '\r' || raw[afterKey] == '\n'))
								++afterKey;
							if (afterKey < raw.size() && raw[afterKey] == '{')
							{
								int depth = 0;
								bool inStr = false;
								size_t endPos = afterKey;
								for (; endPos < raw.size(); ++endPos)
								{
									char c = raw[endPos];
									if (c == '"' && (endPos == 0 || raw[endPos - 1] != '\\'))
										inStr = !inStr;
									else if (!inStr)
									{
										if (c == '{') ++depth;
										else if (c == '}' && --depth == 0) { ++endPos; break; }
									}
								}
								while (endPos < raw.size() && (raw[endPos] == '\r' || raw[endPos] == '\n'))
									++endPos;
								raw.erase(lineStart, endPos - lineStart);
								modified = true;
							}
							else
							{
								size_t eol = raw.find('\n', afterKey);
								size_t endPos = (eol == std::string::npos) ? raw.size() : eol + 1;
								raw.erase(lineStart, endPos - lineStart);
								modified = true;
							}
						}
					}
					if (modified)
					{
						HANDLE hOut = CreateFileW(cfgPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
						if (hOut != INVALID_HANDLE_VALUE)
						{
							DWORD wr = 0;
							WriteFile(hOut, raw.data(), (DWORD)raw.size(), &wr, nullptr);
							CloseHandle(hOut);
						}
					}
				}
			}
			if (hCfg != INVALID_HANDLE_VALUE)
				CloseHandle(hCfg);
		}
	}

	std::vector<std::wstring> spoof_get_robrun_game_dirs()
	{
		std::vector<std::wstring> dirs;
		auto add_dir = [&](const std::wstring& d) {
			if (!d.empty() && spoof_dir_exists(d.c_str()))
				dirs.push_back(d);
		};
		for (const auto& sd : spoof_get_steam_dirs())
		{
			add_dir(sd + L"\\steamapps\\common\\ROB RUN");
			std::wstring libPath = sd + L"\\steamapps\\libraryfolders.vdf";
			HANDLE hf = CreateFileW(libPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (hf != INVALID_HANDLE_VALUE)
			{
				DWORD sz = GetFileSize(hf, nullptr);
				if (sz > 0 && sz < 1024 * 1024)
				{
					std::string raw(sz, '\0');
					DWORD rd = 0;
					if (ReadFile(hf, &raw[0], sz, &rd, nullptr) && rd == sz)
					{
						size_t pos = 0;
						while ((pos = raw.find("\"path\"", pos)) != std::string::npos)
						{
							size_t q1 = raw.find('"', pos + 6);
							size_t q2 = (q1 != std::string::npos) ? raw.find('"', q1 + 1) : std::string::npos;
							if (q2 == std::string::npos)
								break;
							std::string p = raw.substr(q1 + 1, q2 - q1 - 1);
							std::wstring wp;
							for (size_t i = 0; i < p.size(); ++i)
							{
								if (p[i] == '\\' && i + 1 < p.size() && p[i + 1] == '\\')
								{
									wp.push_back(L'\\');
									++i;
								}
								else
									wp.push_back((wchar_t)(unsigned char)p[i]);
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

	int spoof_clean_steam_app_cache()
	{
		int removed = 0;
		for (const auto& steamDir : spoof_get_steam_dirs())
		{
			std::wstring userdata = steamDir + L"\\userdata";
			if (!spoof_dir_exists(userdata.c_str()))
				continue;
			WIN32_FIND_DATAW fd{};
			HANDLE hFind = FindFirstFileW((userdata + L"\\*").c_str(), &fd);
			if (hFind == INVALID_HANDLE_VALUE)
				continue;
			do
			{
				if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
					continue;
				if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				{
					std::wstring appCache = userdata + L"\\" + fd.cFileName + L"\\4262460";
					if (spoof_dir_exists(appCache.c_str()))
					{
						spoof_force_del_dir(appCache);
						if (!spoof_dir_exists(appCache.c_str()))
							removed++;
					}
				}
			} while (FindNextFileW(hFind, &fd));
			FindClose(hFind);
		}
		return removed;
	}

	void spoof_steam_logout()
	{
		run_hidden_cmd(L"sc stop \"Steam Client Service\"", 3000);
		spoof_kill_steam();
		Sleep(500);
		spoof_kill_steam();

		HKEY hSteam = nullptr;
		if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, nullptr, REG_OPTION_NON_VOLATILE,
			KEY_SET_VALUE, nullptr, &hSteam, nullptr) == ERROR_SUCCESS && hSteam)
		{
			RegDeleteValueW(hSteam, L"AutoLoginUser");
			RegDeleteValueW(hSteam, L"PseudoUUID");
			DWORD zero = 0;
			RegSetValueExW(hSteam, L"RememberPassword", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
			RegSetValueExW(hSteam, L"AlreadyRetriedOfflineMode", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
			RegCloseKey(hSteam);
		}

		HKEY hAp = nullptr;
		if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam\\ActiveProcess", 0, nullptr, REG_OPTION_NON_VOLATILE,
			KEY_SET_VALUE, nullptr, &hAp, nullptr) == ERROR_SUCCESS && hAp)
		{
			DWORD zero = 0;
			RegSetValueExW(hAp, L"ActiveUser", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
			RegCloseKey(hAp);
		}

		spoof_del_hkcu(L"Software\\Valve\\Steam\\Users");

		for (const auto& steamDir : spoof_get_steam_dirs())
			spoof_clean_steam_dir_files(steamDir);

		std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
		if (!localAppData.empty())
			spoof_force_del_dir(localAppData + L"\\Steam");
		std::wstring appData = spoof_get_known_dir(CSIDL_APPDATA);
		if (!appData.empty())
			spoof_force_del_dir(appData + L"\\Steam");
		spoof_clean_steam_app_cache();
	}

	bool spoof_launch_unelevated(const wchar_t* exePath, const wchar_t* args, const wchar_t* workDir)
	{
		HWND shellWnd = GetShellWindow();
		if (!shellWnd)
			return false;
		DWORD shellPid = 0;
		GetWindowThreadProcessId(shellWnd, &shellPid);
		if (!shellPid)
			return false;

		HANDLE hShellProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, shellPid);
		if (!hShellProc)
			return false;

		HANDLE hShellTok = nullptr;
		HANDLE hDupTok = nullptr;
		bool launched = false;
		if (OpenProcessToken(hShellProc, TOKEN_DUPLICATE, &hShellTok) && hShellTok)
		{
			if (DuplicateTokenEx(hShellTok, TOKEN_QUERY | TOKEN_ASSIGN_PRIMARY | TOKEN_DUPLICATE | TOKEN_ADJUST_DEFAULT | TOKEN_ADJUST_SESSIONID,
				nullptr, SecurityImpersonation, TokenPrimary, &hDupTok) && hDupTok)
			{
				std::wstring cmdLine = std::wstring(L"\"") + exePath + L"\"";
				if (args && *args)
					cmdLine += std::wstring(L" ") + args;
				std::vector<wchar_t> cmdBuf(cmdLine.begin(), cmdLine.end());
				cmdBuf.push_back(L'\0');

				STARTUPINFOW si{};
				PROCESS_INFORMATION pi{};
				si.cb = sizeof(si);
				if (CreateProcessWithTokenW(hDupTok, 0, exePath, cmdBuf.data(), 0, nullptr, workDir, &si, &pi))
				{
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

	bool spoof_start_steam_manual()
	{
		std::wstring path = spoof_get_steam_exe();
		if (path.empty())
			return false;

		HKEY hSteam = nullptr;
		if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", 0, nullptr, REG_OPTION_NON_VOLATILE,
			KEY_SET_VALUE, nullptr, &hSteam, nullptr) == ERROR_SUCCESS && hSteam)
		{
			RegDeleteValueW(hSteam, L"AutoLoginUser");
			DWORD zero = 0;
			RegSetValueExW(hSteam, L"RememberPassword", 0, REG_DWORD, (const BYTE*)&zero, sizeof(zero));
			RegCloseKey(hSteam);
		}

		std::wstring workDir = path;
		size_t pos = workDir.find_last_of(L'\\');
		if (pos != std::wstring::npos)
			workDir = workDir.substr(0, pos);
		if (spoof_launch_unelevated(path.c_str(), L"-login", workDir.c_str()))
			return true;

		HINSTANCE hi = ShellExecuteW(nullptr, L"open", path.c_str(), L"-login", workDir.c_str(), SW_SHOWNORMAL);
		return (INT_PTR)hi > 32;
	}

	bool spoof_contains_ci(const std::wstring& hay, const wchar_t* needle)
	{
		if (!needle || !*needle)
			return true;
		std::wstring h = hay, n = needle;
		for (wchar_t& c : h) c = (wchar_t)std::towlower(c);
		for (wchar_t& c : n) c = (wchar_t)std::towlower(c);
		return h.find(n) != std::wstring::npos;
	}

	bool spoof_is_physical_nic(const IP_ADAPTER_ADDRESSES* aa)
	{
		if (!aa)
			return false;
		if (aa->IfType != IF_TYPE_ETHERNET_CSMACD && aa->IfType != IF_TYPE_IEEE80211)
			return false;
		std::wstring desc;
		if (aa->Description) desc += aa->Description;
		desc += L" ";
		if (aa->FriendlyName) desc += aa->FriendlyName;
		static const wchar_t* const skip[] = {
			L"Virtual", L"Bluetooth", L"WireSock", L"TAP", L"TUN", L"Loopback",
			L"Hyper-V", L"VMware", L"VirtualBox", L"Kernel Debug", L"WAN Miniport", L"Wi-Fi Direct"
		};
		for (const wchar_t* s : skip)
			if (spoof_contains_ci(desc, s))
				return false;
		return true;
	}

	std::wstring spoof_fmt_mac_bytes(const BYTE* addr, ULONG len)
	{
		if (!addr || len != 6)
			return L"";
		wchar_t buf[20];
		swprintf_s(buf, L"%02X%02X%02X%02X%02X%02X", addr[0], addr[1], addr[2], addr[3], addr[4], addr[5]);
		return buf;
	}

	void spoof_new_mac_pair(BYTE outBytes[6], std::wstring& outHex)
	{
		spoof_random_bytes(outBytes, 6);
		outBytes[0] = (BYTE)((outBytes[0] & 0xFC) | 0x02);
		outHex = spoof_fmt_mac_bytes(outBytes, 6);
	}

	std::map<std::wstring, std::wstring> spoof_snapshot_physical_macs()
	{
		std::map<std::wstring, std::wstring> macs;
		ULONG sz = 16384;
		std::vector<BYTE> buf(sz);
		ULONG ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
		if (ret == ERROR_BUFFER_OVERFLOW)
		{
			buf.resize(sz);
			ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
		}
		if (ret == NO_ERROR)
		{
			for (PIP_ADAPTER_ADDRESSES aa = (PIP_ADAPTER_ADDRESSES)buf.data(); aa; aa = aa->Next)
			{
				if (!spoof_is_physical_nic(aa) || !aa->AdapterName)
					continue;
				std::wstring id;
				for (const char* p = aa->AdapterName; *p; ++p)
					id.push_back((wchar_t)std::towupper((unsigned char)*p));
				macs[id] = spoof_fmt_mac_bytes(aa->PhysicalAddress, aa->PhysicalAddressLength);
			}
		}
		return macs;
	}

	void spoof_mac_step()
	{
		struct NicInfo { std::wstring friendly; std::wstring oldMac; bool wasUp; };
		std::map<std::wstring, NicInfo> targets;

		ULONG sz = 16384;
		std::vector<BYTE> buf(sz);
		ULONG ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
		if (ret == ERROR_BUFFER_OVERFLOW)
		{
			buf.resize(sz);
			ret = GetAdaptersAddresses(AF_UNSPEC, GAA_FLAG_INCLUDE_PREFIX, nullptr, (PIP_ADAPTER_ADDRESSES)buf.data(), &sz);
		}
		if (ret == NO_ERROR)
		{
			for (PIP_ADAPTER_ADDRESSES aa = (PIP_ADAPTER_ADDRESSES)buf.data(); aa; aa = aa->Next)
			{
				if (!spoof_is_physical_nic(aa) || !aa->AdapterName)
					continue;
				std::wstring id;
				for (const char* p = aa->AdapterName; *p; ++p)
					id.push_back((wchar_t)std::towupper((unsigned char)*p));
				NicInfo ni;
				ni.friendly = aa->FriendlyName ? aa->FriendlyName : L"";
				ni.oldMac = spoof_fmt_mac_bytes(aa->PhysicalAddress, aa->PhysicalAddressLength);
				ni.wasUp = (aa->OperStatus == IfOperStatusUp);
				targets[id] = ni;
			}
		}

		const wchar_t* netClassPath = L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e972-e325-11ce-bfc1-08002be10318}";
		HKEY hCls = nullptr;
		int changed = 0;
		std::wstring firstNew;
		BYTE firstMacBytes[6] = { 0 };
		bool haveFirstMac = false;
		std::vector<std::wstring> restartedGuids;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, netClassPath, 0, KEY_READ | KEY_WOW64_64KEY, &hCls) == ERROR_SUCCESS && hCls)
		{
			wchar_t subName[128];
			for (DWORD idx = 0;; ++idx)
			{
				DWORD subLen = 128;
				if (RegEnumKeyExW(hCls, idx, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
					break;
				if (_wcsicmp(subName, L"Properties") == 0)
					continue;
				HKEY hSub = nullptr;
				if (RegOpenKeyExW(hCls, subName, 0, KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY, &hSub) == ERROR_SUCCESS && hSub)
				{
					wchar_t cfgId[128] = { 0 };
					DWORD cb = sizeof(cfgId), type = 0;
					if (RegQueryValueExW(hSub, L"NetCfgInstanceId", nullptr, &type, (LPBYTE)cfgId, &cb) == ERROR_SUCCESS && type == REG_SZ)
					{
						std::wstring keyId;
						for (wchar_t* p = cfgId; *p; ++p)
							keyId.push_back((wchar_t)std::towupper(*p));
						auto it = targets.find(keyId);
						if (it != targets.end())
						{
							BYTE macBytes[6] = { 0 };
							std::wstring newMac;
							spoof_new_mac_pair(macBytes, newMac);
							if (RegSetValueExW(hSub, L"NetworkAddress", 0, REG_SZ,
								(const BYTE*)newMac.c_str(), (DWORD)((newMac.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS)
							{
								if (firstNew.empty())
								{
									firstNew = newMac;
									std::memcpy(firstMacBytes, macBytes, 6);
									haveFirstMac = true;
								}
								changed++;
								restartedGuids.push_back(keyId);

								std::wstring psCmd = L"powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \""
									L"$a = Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object { $_.InterfaceGuid -eq '" + keyId + L"' }; "
									L"if ($a) { try { $a | Restart-NetAdapter -Confirm:$false -ErrorAction Stop } "
									L"catch { try { if ($a.PnPDeviceID) { pnputil /restart-device $a.PnPDeviceID | Out-Null } } catch {} } }\"";
								run_hidden_cmd(psCmd.c_str(), 10000);

								if (!it->second.friendly.empty())
								{
									std::wstring safeName;
									for (wchar_t c : it->second.friendly)
										if (c != L'"') safeName.push_back(c);
									auto liveNow = spoof_snapshot_physical_macs();
									auto lit = liveNow.find(keyId);
									if (lit == liveNow.end() || _wcsicmp(lit->second.c_str(), newMac.c_str()) != 0)
									{
										std::wstring cmdOff = L"netsh interface set interface name=\"" + safeName + L"\" admin=disabled";
										std::wstring cmdOn = L"netsh interface set interface name=\"" + safeName + L"\" admin=enabled";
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

		if (haveFirstMac)
		{
			BYTE duid[14] = { 0x00, 0x01, 0x00, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
			spoof_random_bytes(duid + 4, 4);
			std::memcpy(duid + 8, firstMacBytes, 6);
			spoof_set_hklm_bin_both(L"SYSTEM\\CurrentControlSet\\Services\\Tcpip6\\Parameters", L"Dhcpv6DUID", duid, sizeof(duid));
		}

		if (changed > 0)
		{
			int verified = 0;
			for (int wait = 0; wait < 12; ++wait)
			{
				Sleep(450);
				auto after = spoof_snapshot_physical_macs();
				for (const auto& g : restartedGuids)
				{
					auto oit = targets.find(g);
					auto nit = after.find(g);
					if (oit != targets.end() && nit != after.end() && !nit->second.empty() &&
						_wcsicmp(oit->second.oldMac.c_str(), nit->second.c_str()) != 0)
						verified++;
				}
				if (verified > 0)
					break;
			}
			char msg[200];
			if (verified > 0)
			{
				snprintf(msg, sizeof(msg), "MAC spoofed (%d adapter(s), %d verified live) -> %s",
					changed, verified, spoof_w2a(firstNew).c_str());
				send_log("Spoof", msg, "ok");
			}
			else
			{
				snprintf(msg, sizeof(msg), "MAC registry updated (%d adapter(s) -> %s); driver kept old MAC or still reconnecting.",
					changed, spoof_w2a(firstNew).c_str());
				send_log("Spoof", msg, "");
			}
		}
		else
		{
			send_log("Spoof", "MAC spoof skipped/failed (check Admin rights or physical NICs).", "err");
		}
	}

	void spoof_scsi_and_disk_reg(int& written)
	{
		HKEY hScsi = nullptr;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DEVICEMAP\\Scsi", 0, KEY_READ | KEY_WOW64_64KEY, &hScsi) == ERROR_SUCCESS && hScsi)
		{
			wchar_t portName[128];
			for (DWORD pi = 0;; ++pi)
			{
				DWORD plen = 128;
				if (RegEnumKeyExW(hScsi, pi, portName, &plen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
					break;
				std::wstring portPath = std::wstring(L"HARDWARE\\DEVICEMAP\\Scsi\\") + portName;
				HKEY hPort = nullptr;
				if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, portPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hPort) != ERROR_SUCCESS || !hPort)
					continue;
				wchar_t busName[128];
				for (DWORD bi = 0;; ++bi)
				{
					DWORD blen = 128;
					if (RegEnumKeyExW(hPort, bi, busName, &blen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
						break;
					if (_wcsnicmp(busName, L"Scsi Bus", 8) != 0)
						continue;
					std::wstring busPath = portPath + L"\\" + busName;
					HKEY hBus = nullptr;
					if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, busPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hBus) != ERROR_SUCCESS || !hBus)
						continue;
					wchar_t tgtName[128];
					for (DWORD ti = 0;; ++ti)
					{
						DWORD tlen = 128;
						if (RegEnumKeyExW(hBus, ti, tgtName, &tlen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
							break;
						if (_wcsnicmp(tgtName, L"Target Id", 9) != 0)
							continue;
						std::wstring tgtPath = busPath + L"\\" + tgtName;
						HKEY hTgt = nullptr;
						if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, tgtPath.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &hTgt) != ERROR_SUCCESS || !hTgt)
							continue;
						wchar_t lunName[128];
						for (DWORD li = 0;; ++li)
						{
							DWORD llen = 128;
							if (RegEnumKeyExW(hTgt, li, lunName, &llen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
								break;
							std::wstring lunPath = tgtPath + L"\\" + lunName;
							HKEY hLun = nullptr;
							if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, lunPath.c_str(), 0, KEY_READ | KEY_SET_VALUE | KEY_WOW64_64KEY, &hLun) == ERROR_SUCCESS && hLun)
							{
								DWORD t = 0, cb = 0;
								if (RegQueryValueExW(hLun, L"SerialNumber", nullptr, &t, nullptr, &cb) == ERROR_SUCCESS)
								{
									std::wstring sn = spoof_new_hex(16);
									if (RegSetValueExW(hLun, L"SerialNumber", 0, REG_SZ,
										(const BYTE*)sn.c_str(), (DWORD)((sn.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS)
										written++;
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
		HKEY hDisks = nullptr;
		if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, diskBase, 0, KEY_READ | KEY_WOW64_64KEY, &hDisks) == ERROR_SUCCESS && hDisks)
		{
			wchar_t dName[64];
			for (DWORD di = 0;; ++di)
			{
				DWORD dlen = 64;
				if (RegEnumKeyExW(hDisks, di, dName, &dlen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
					break;
				std::wstring dPath = std::wstring(diskBase) + L"\\" + dName;
				std::wstring ident = spoof_new_hex(8) + L"-" + spoof_new_hex(8) + L"-A";
				written += spoof_set_hklm_sz_both(dPath.c_str(), L"Identifier", ident);
			}
			RegCloseKey(hDisks);
		}
	}

	bool do_full_spoof()
	{
		if (!IsUserAnAdmin())
		{
			send_log("Error", "Spoofer requires Administrator privileges! Run SupplyWare.RobRun.exe as Administrator.", "err");
			return false;
		}

		set_progress(0.06f, "Stopping Anti-Cheat, game & Steam...");
		send_log("Spoof", "Starting ROB RUN Full Spoof + Deep Clean...", "");
		send_log("Spoof", "Stopping Anti-Cheat services, ROB RUN & Steam...", "");
		run_hidden_cmd(L"sc stop EasyAntiCheat_EOS & sc stop EasyAntiCheat_EOSSys & sc stop EasyAntiCheat & sc stop BEService", 4000);
		spoof_kill_game();
		spoof_steam_logout();

		if (g_cancel.load()) return false;

		/* 1. Registry Spoof */
		set_progress(0.16f, "[1/8] Spoofing Registry (64-Bit & 32-Bit)...");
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
			HKEY hDisp = nullptr;
			if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, dispClass, 0, KEY_READ | KEY_WOW64_64KEY, &hDisp) == ERROR_SUCCESS && hDisp)
			{
				wchar_t dsub[64];
				for (DWORD di = 0;; ++di)
				{
					DWORD dlen = 64;
					if (RegEnumKeyExW(hDisp, di, dsub, &dlen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
						break;
					if (wcslen(dsub) == 4 && std::iswdigit(dsub[0]))
					{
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

		if (g_cancel.load()) return false;

		/* 2. Rob Run Deep Clean */
		set_progress(0.28f, "[2/8] Running Rob Run Deep Clean...");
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

			if (spoof_dir_exists(robRunLow.c_str()))
			{
				static const wchar_t* const critDirs[] = { L"player_prefs", L"settings", L"Sentry", L".sentry-native", L"Unity" };
				for (const wchar_t* sub : critDirs)
				{
					std::wstring p = robRunLow + L"\\" + sub;
					spoof_force_del_dir(p);
					spoof_force_del_file(p.c_str());
				}
				static const wchar_t* const critFiles[] = { L"Player.log", L"Player-prev.log", L"sentry-unity.lock" };
				for (const wchar_t* cf : critFiles)
					spoof_force_del_file((robRunLow + L"\\" + cf).c_str());
			}

			spoof_force_del_dir(robRunLow);
			spoof_force_del_dir(kefirDir + L"\\Rob Run");
			spoof_force_del_dir(kefirDir);

			std::wstring unityLow = localLow + L"\\Unity";
			if (spoof_dir_exists(unityLow.c_str()))
			{
				spoof_force_del_dir(unityLow + L"\\Kefir_ROB RUN");
				spoof_force_del_dir(unityLow + L"\\Kefir_Rob Run");
			}

			if (!localAppData.empty())
			{
				spoof_force_del_dir(localAppData + L"\\Rob Run");
				spoof_force_del_dir(localAppData + L"\\Kefir\\Rob Run");
				spoof_force_del_dir(localAppData + L"\\Kefir");
				spoof_force_del_dir(localAppData + L"\\DevToDev");
				spoof_force_del_dir(localAppData + L"\\AppsFlyer");
				spoof_force_del_dir(localAppData + L"\\Sentry");
			}
			if (!appData.empty())
			{
				spoof_force_del_dir(appData + L"\\Rob Run");
				spoof_force_del_dir(appData + L"\\Kefir");
				spoof_force_del_dir(appData + L"\\DevToDev");
				spoof_force_del_dir(appData + L"\\AppsFlyer");
			}
			spoof_force_del_dir(localLow + L"\\DevToDev");
			if (!userProfile.empty())
			{
				spoof_force_del_dir(userProfile + L"\\Saved Games\\Kefir");
				spoof_force_del_dir(userProfile + L"\\Saved Games\\ROB RUN");
				spoof_force_del_dir(userProfile + L"\\Documents\\Kefir");
				spoof_force_del_dir(userProfile + L"\\Documents\\ROB RUN");
			}
			if (!tempDir.empty())
			{
				spoof_force_del_dir(tempDir + L"\\Rob Run");
				spoof_force_del_dir(tempDir + L"\\Kefir");
			}

			for (const auto& gd : spoof_get_robrun_game_dirs())
			{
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

		if (g_cancel.load()) return false;

		/* 3. MAC Spoof */
		set_progress(0.42f, "[3/8] Spoofing MAC addresses...");
		send_log("Spoof", "[3/8] Spoofing MAC addresses...", "");
		spoof_mac_step();

		if (g_cancel.load()) return false;

		/* 4. Network Reset */
		set_progress(0.56f, "[4/8] Resetting network (Winsock/ARP/DNS/IP)...");
		send_log("Spoof", "[4/8] Resetting network (Winsock/ARP/DNS/IP)...", "");
		run_hidden_cmd(L"netsh winsock reset", 5000);
		run_hidden_cmd(L"netsh int ip reset", 5000);
		run_hidden_cmd(L"arp -d *", 3000);
		run_hidden_cmd(L"ipconfig /release", 5000);
		run_hidden_cmd(L"ipconfig /flushdns", 4000);
		run_hidden_cmd(L"ipconfig /renew", 8000);
		send_log("Spoof", "Network reset done.", "ok");

		if (g_cancel.load()) return false;

		/* 5. Anti-Cheat Clean */
		set_progress(0.68f, "[5/8] Cleaning Anti-Cheat traces (EAC/EOS/BE)...");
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

			if (!appData.empty())
			{
				spoof_force_del_dir(appData + L"\\EasyAntiCheat");
				spoof_force_del_dir(appData + L"\\Epic\\EOS");
				spoof_force_del_dir(appData + L"\\Epic");
				spoof_force_del_dir(appData + L"\\EOS");
			}
			if (!localAppData.empty())
			{
				spoof_force_del_dir(localAppData + L"\\EasyAntiCheat");
				spoof_force_del_dir(localAppData + L"\\Epic\\EOS");
				spoof_force_del_dir(localAppData + L"\\Epic");
				spoof_force_del_dir(localAppData + L"\\EOS");
				spoof_force_del_dir(localAppData + L"\\EpicGamesLauncher\\Saved\\Logs");
				spoof_force_del_dir(localAppData + L"\\EpicGamesLauncher\\Saved\\webcache_4430");
			}
			spoof_del_hklm_both(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\NetworkList\\Signatures\\Unmanaged");
			if (!programData.empty())
			{
				spoof_force_del_dir(programData + L"\\EasyAntiCheat");
				spoof_force_del_dir(programData + L"\\Epic\\EOS");
				spoof_force_del_dir(programData + L"\\Epic");
			}

			spoof_del_hkcu(L"Software\\Epic Games");
			spoof_del_hkcu(L"Software\\EasyAntiCheat");

			const REGSAM eacViews[2] = { KEY_WOW64_32KEY, KEY_WOW64_64KEY };
			for (REGSAM ev : eacViews)
			{
				HKEY hEac = nullptr;
				if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\EasyAntiCheat_EOS", 0,
					KEY_QUERY_VALUE | KEY_SET_VALUE | ev, &hEac) == ERROR_SUCCESS && hEac)
				{
					std::vector<std::wstring> toDel;
					wchar_t vName[256];
					for (DWORD i = 0;; ++i)
					{
						DWORD vLen = 256;
						if (RegEnumValueW(hEac, i, vName, &vLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
							break;
						if (_wcsnicmp(vName, L"ErrRpt_", 7) == 0 ||
							_wcsicmp(vName, L"UserId") == 0 ||
							_wcsicmp(vName, L"ProductUserId") == 0)
							toDel.push_back(vName);
					}
					for (const auto& vn : toDel)
						RegDeleteValueW(hEac, vn.c_str());
					RegCloseKey(hEac);
				}
			}
			send_log("Spoof", "Anti-Cheat clean done.", "ok");
		}

		if (g_cancel.load()) return false;

		/* 6. Cache Wipe */
		set_progress(0.79f, "[6/8] Wiping GPU, Temp & Prefetch caches...");
		send_log("Spoof", "[6/8] Wiping GPU, Temp & Prefetch caches...", "");
		{
			std::wstring localAppData = spoof_get_known_dir(CSIDL_LOCAL_APPDATA);
			std::wstring winDir = spoof_get_known_dir(CSIDL_WINDOWS);
			if (!localAppData.empty())
			{
				spoof_force_del_dir(localAppData + L"\\D3DSCache");
				spoof_force_del_dir(localAppData + L"\\AMD\\DxCache");
				spoof_force_del_dir(localAppData + L"\\AMD\\VkCache");
				spoof_force_del_dir(localAppData + L"\\NVIDIA\\DXCache");
				spoof_force_del_dir(localAppData + L"\\NVIDIA\\GLCache");
				spoof_force_del_dir(localAppData + L"\\CrashDumps");
				spoof_force_del_dir(localAppData + L"\\Microsoft\\Windows\\INetCache");
			}
			wchar_t tempPath[MAX_PATH] = { 0 };
			if (GetTempPathW(MAX_PATH, tempPath) > 0)
			{
				std::wstring td(tempPath);
				while (!td.empty() && td.back() == L'\\') td.pop_back();
				std::wstring runLeaf;
				std::wstring runDirW(g_run_dir);
				size_t sl = runDirW.find_last_of(L'\\');
				if (sl != std::wstring::npos)
					runLeaf = runDirW.substr(sl + 1);

				WIN32_FIND_DATAW fd{};
				HANDLE hFind = FindFirstFileW((td + L"\\*").c_str(), &fd);
				if (hFind != INVALID_HANDLE_VALUE)
				{
					do
					{
						if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
							continue;
						std::wstring item = td + L"\\" + fd.cFileName;
						if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
						{
							if (_wcsnicmp(fd.cFileName, L"RobRunSpoofer", 13) == 0) continue;
							if (!runLeaf.empty() && _wcsicmp(fd.cFileName, runLeaf.c_str()) == 0) continue;
							if (_wcsnicmp(fd.cFileName, L"Prestige", 8) == 0) continue;
							if (_wcsnicmp(fd.cFileName, L"Supply", 6) == 0) continue;
							spoof_force_del_dir(item);
						}
						else
							spoof_force_del_file(item.c_str());
					} while (FindNextFileW(hFind, &fd));
					FindClose(hFind);
				}
			}
			if (!winDir.empty())
			{
				std::wstring prefetch = winDir + L"\\Prefetch";
				if (spoof_dir_exists(prefetch.c_str()))
				{
					WIN32_FIND_DATAW fd{};
					HANDLE hFind = FindFirstFileW((prefetch + L"\\*").c_str(), &fd);
					if (hFind != INVALID_HANDLE_VALUE)
					{
						do
						{
							if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
								spoof_force_del_file((prefetch + L"\\" + fd.cFileName).c_str());
						} while (FindNextFileW(hFind, &fd));
						FindClose(hFind);
					}
				}
				std::wstring winTemp = winDir + L"\\Temp";
				if (spoof_dir_exists(winTemp.c_str()))
				{
					WIN32_FIND_DATAW fd{};
					HANDLE hFind = FindFirstFileW((winTemp + L"\\*").c_str(), &fd);
					if (hFind != INVALID_HANDLE_VALUE)
					{
						do
						{
							if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
								continue;
							std::wstring item = winTemp + L"\\" + fd.cFileName;
							if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
								spoof_force_del_dir(item);
							else
								spoof_force_del_file(item.c_str());
						} while (FindNextFileW(hFind, &fd));
						FindClose(hFind);
					}
				}
			}
			send_log("Spoof", "Cache wipe done.", "ok");
		}

		if (g_cancel.load()) return false;

		/* 7. HWID Spoof */
		set_progress(0.89f, "[7/8] Spoofing HWIDs, SCSI/Disk & Windows IDs...");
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

		if (g_cancel.load()) return false;

		/* 8. Final Steam Logout + Verification & Manual Login (de-elevated) */
		set_progress(0.96f, "[8/8] Clearing Steam session & verifying state...");
		send_log("Spoof", "[8/8] Clearing Steam session, verifying state & opening Steam login...", "");
		spoof_steam_logout();

		{
			wchar_t curMach[128] = { 0 };
			HKEY hCry = nullptr;
			if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Cryptography", 0, KEY_READ | KEY_WOW64_64KEY, &hCry) == ERROR_SUCCESS && hCry)
			{
				DWORD cb = sizeof(curMach), tp = 0;
				if (RegQueryValueExW(hCry, L"MachineGuid", nullptr, &tp, (LPBYTE)curMach, &cb) == ERROR_SUCCESS)
					curMach[127] = L'\0';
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
			steamStarted ? "Full Spoof completed (Steam opened with new login prompt)."
						 : "Full Spoof completed (steam.exe not found - launch Steam manually with a NEW account).",
			"ok");
		send_log("Warn", "Usermode spoof cannot alter Ring-0 disk/NVMe serials, SMBIOS tables, permanent NIC MACs, TPM EK, or public IP.", "warn");
		set_progress(1.0f, "Spoof completed.");
		return true;
	}

	struct WorkerJob
	{
		backend::job_kind kind;
		bool auto_close;
	};

	DWORD WINAPI worker_proc(LPVOID param)
	{
		CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		WorkerJob* job = static_cast<WorkerJob*>(param);
		bool ok = true;

		if (job->kind == backend::job_kind::driver_map_only)
		{
			set_progress(0.25f, "Mapping kernel driver...");
			ok = do_map_driver();
			if (ok)
				set_progress(1.0f, "Kernel driver active.");
		}
		else if (job->kind == backend::job_kind::external_menu_only)
		{
			if (find_game_pid() == 0)
			{
				send_log("Error", "ROB RUN is not open! Start ROB RUN first or use Launch.", "err");
				ok = false;
			}
			else
			{
				if (!is_driver_loaded())
				{
					set_progress(0.35f, "Mapping kernel driver...");
					send_log("Warn", "Driver is not loaded yet - mapping driver first...", "warn");
					ok = do_map_driver();
				}
				if (ok)
				{
					set_progress(0.85f, "Launching RobRun External...");
					ok = do_launch_menu();
				}
				if (ok)
					set_progress(1.0f, "Launched. Switch to the game.");
			}
		}
		else if (job->kind == backend::job_kind::external_load)
		{
			if (find_game_pid() != 0 && is_driver_loaded())
			{
				set_progress(0.45f, "Driver & ROB RUN already active...");
				send_log("Info", "Driver and ROB RUN.exe are already active - launching RobRun External...", "");
				set_progress(0.85f, "Starting RobRun External...");
				ok = do_launch_menu();
				if (ok)
					set_progress(1.0f, "Launched. Switch to the game.");
			}
			else
			{
				set_progress(0.08f, "Stopping conflicting anti-cheat services...");
				send_log("Prep", "Stopping FACEIT service (sc stop FACEIT)...", "");
				run_hidden_cmd(L"sc stop FACEIT", 10000);

				send_log("Prep", "Closing Riot Vanguard (vgc/vgk/vgtray)...", "");
				run_hidden_cmd(L"sc stop vgc & sc stop vgk & taskkill /F /IM vgtray.exe", 10000);

				if (find_game_pid() != 0)
				{
					set_progress(0.18f, "Closing stale ROB RUN.exe...");
					send_log("Prep", "Closing running ROB RUN.exe so driver maps cleanly...", "");
					run_hidden_cmd(L"taskkill /F /IM \"ROB RUN.exe\"", 6000);
					for (int i = 0; i < 15 && find_game_pid() != 0 && !g_cancel.load(); ++i)
						Sleep(300);
				}

				if (!g_cancel.load())
				{
					set_progress(0.32f, "Mapping kernel driver...");
					send_log("Driver", "Loading kernel driver...", "");
					ok = do_map_driver();
				}
				else
				{
					ok = false;
				}

				if (ok && !g_cancel.load())
				{
					set_progress(0.50f, "Launching ROB RUN via Steam...");
					send_log("Game", "Launching ROB RUN via Steam...", "");
					HINSTANCE hExec = ShellExecuteW(nullptr, L"open", L"steam://rungameid/4262460", nullptr, nullptr, SW_SHOWNORMAL);
					if ((INT_PTR)hExec <= 32)
					{
						send_log("Error", "Could not invoke steam://rungameid/4262460.", "err");
						ok = false;
					}
					else
					{
						send_log("Game", "Waiting 8s before scanning for ROB RUN...", "");
						if (sleep_interruptible(8000))
						{
							set_progress(0.58f, "Waiting for ROB RUN.exe...");
							if (wait_for_game_ready(120000))
							{
								Sleep(300);
								set_progress(0.95f, "Launching RobRun External...");
								ok = do_launch_menu();
								if (ok)
									set_progress(1.0f, "Launched. Switch to the game.");
							}
							else if (!g_cancel.load())
							{
								send_log("Error", "Timed out waiting for ROB RUN to finish loading.", "err");
								ok = false;
							}
						}
						else
						{
							ok = false;
						}
					}
				}
			}
		}
		else if (job->kind == backend::job_kind::full_spoof)
		{
			ok = do_full_spoof();
		}

		bool drv = is_driver_loaded();
		unsigned long gpid = (unsigned long)find_game_pid();
		bool mrun = is_menu_running();

		{
			std::lock_guard<std::mutex> lk(g_mtx);
			g_state.driver_loaded = drv;
			g_state.game_pid = gpid;
			g_state.menu_running = mrun;
			g_state.busy = false;
			g_state.finished = true;
			g_state.succeeded = ok;
			if (!ok && g_state.error_text.empty())
				g_state.error_text = "Operation did not complete.";
		}

		if (ok && job->auto_close &&
			(job->kind == backend::job_kind::external_load || job->kind == backend::job_kind::external_menu_only))
		{
			if (sleep_interruptible(1800) && g_hwnd)
				PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
		}

		delete job;
		CoUninitialize();
		return 0;
	}
}

namespace backend
{
	void init(HWND hwnd)
	{
		g_hwnd = hwnd;
		resolve_run_dir();
		ensure_payloads_extracted();
		refresh_telemetry();
	}

	void shutdown()
	{
		g_cancel.store(true);
		if (g_worker_thread)
		{
			WaitForSingleObject(g_worker_thread, 3000);
			CloseHandle(g_worker_thread);
			g_worker_thread = nullptr;
		}
	}

	void set_username(const std::string& user)
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		g_username = user.empty() ? "supply" : user;
	}

	void refresh_telemetry()
	{
		bool drv = is_driver_loaded();
		unsigned long pid = (unsigned long)find_game_pid();
		bool menu = is_menu_running();

		std::lock_guard<std::mutex> lk(g_mtx);
		g_state.driver_loaded = drv;
		g_state.game_pid = pid;
		g_state.menu_running = menu;
	}

	bool start_job(job_kind kind, bool auto_close)
	{
		{
			std::lock_guard<std::mutex> lk(g_mtx);
			if (g_state.busy)
				return false;
			g_state.busy = true;
			g_state.finished = false;
			g_state.succeeded = false;
			g_state.needs_reboot = false;
			g_state.active_job = kind;
			g_state.progress = 0.02f;
			g_state.headline = (kind == job_kind::full_spoof) ? "Starting RobRun Spoofer..." : "Starting RobRun External...";
			g_state.error_text.clear();
			g_state.logs.clear();
		}

		if (g_worker_thread)
		{
			WaitForSingleObject(g_worker_thread, 1000);
			CloseHandle(g_worker_thread);
			g_worker_thread = nullptr;
		}

		g_cancel.store(false);
		WorkerJob* job = new WorkerJob{ kind, auto_close };
		g_worker_thread = CreateThread(nullptr, 0, worker_proc, job, 0, nullptr);
		if (!g_worker_thread)
		{
			delete job;
			std::lock_guard<std::mutex> lk(g_mtx);
			g_state.busy = false;
			g_state.finished = true;
			g_state.succeeded = false;
			g_state.error_text = "Failed to spawn worker thread.";
			return false;
		}
		return true;
	}

	void reset_finished_state()
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		if (!g_state.busy)
		{
			g_state.finished = false;
			g_state.succeeded = false;
			g_state.needs_reboot = false;
			g_state.error_text.clear();
		}
	}

	status_snapshot snapshot()
	{
		std::lock_guard<std::mutex> lk(g_mtx);
		return g_state;
	}
}
