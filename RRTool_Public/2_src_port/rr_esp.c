/* rr_esp.c - ROB RUN overlay entry point and application lifecycle.
 *
 * Owns the window, hotkeys, configuration, worker threads and diagnostic
 * command dispatch. rr_game.c supplies snapshots, rr_draw.c renders them,
 * and menu_webview.cpp hosts the embedded HTML settings page. The transport
 * in rr_mem.c sends game-memory requests to the SmxRing driver.
 *
 * Offline modes: --menu, --demo and --selftest.
 * Other diagnostics may attach to a process, use the driver or modify state;
 * read their implementations before running them.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#include <mmsystem.h>
#include <tlhelp32.h>      /* Thread enumeration for diagnostic requests. */
#include <stdio.h>
#include <stddef.h>
#include <stdarg.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <wchar.h>

#include "menu_bridge.h"
#include "gpu.h"
#include "rr_mem.h"
#include "rr_spawn.h"      /* Process-hide helper; success depends on the mapped driver. */

/* A focus-return event requests a rescan because scene pointers may have
 * changed while the game was inactive. The reader consumes the flag.
 */
static volatile LONG g_rescan_now = 0;
#include "rr_unity.h"
#include "rr_chain.h"
#include "rr_game.h"
#include "rr_draw.h"
#include "rr_aim.h"
#include "rr_body_joints.h"
#include "rr_los.h"
#include "rr_find.h"
#include "robrun_offsets.h"
#include "robrun_sdk_offsets.h"

#pragma comment(lib, "winmm.lib")

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

#define GAME_EXE      "ROB RUN.exe"

static HWND  g_hwnd   = NULL;
static int   g_sw = 0, g_sh = 0;
static volatile LONG g_quit = 0;

/* Snapshot. */

static CRITICAL_SECTION g_cs;
static RR_PLAYER g_buf[2][RR_MAX_PLAYERS];
static RR_CAMERA g_cam[2];
static int       g_nbuf[2];
static int       g_front = 0;
static unsigned  g_snapshot_seq;
static DWORD     g_snapshot_at;
static volatile LONG g_repaint_pending;
static volatile LONG g_present_retry;
static int       g_nrender = 0;
static RR_PLAYER g_render[RR_MAX_PLAYERS];
static RR_CAMERA g_rcam;
static volatile LONG g_cs_ready = 0;

static volatile LONG g_game_ok = 0;
static int g_show_footer = 1;   /* status line: useful while probing, hide once it works */

/* Hotkeys can arrive through WM_HOTKEY, Raw Input, a low-level hook or
 * GetAsyncKeyState polling. Each source is logged to distinguish missing
 * input from a failed action. Held-key state and a debounce interval combine
 * duplicate deliveries into one action.
 */
#define HK_MAX_ID 21
static int g_hk_menu = 0, g_hk_esp = 0, g_hk_quit = 0;
static HHOOK g_kb_hook = NULL;
static DWORD g_hk_last[HK_MAX_ID] = {0};
/* 1 while the physical key is held. Set when a press is acted on, cleared by
 * the release. This is what makes a held key one action instead of a stream. */
static volatile LONG g_hk_down[HK_MAX_ID] = {0};
static long g_cashfind_bad;

static void hklogf(const char* fmt, ...) {
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) *(slash + 1) = 0; else path[0] = 0;
    strncat(path, "hotkeys.log", MAX_PATH - strlen(path) - 1);
    FILE* f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "%lu ", (unsigned long)GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

static void hklogf_truncate_if_large(void) {
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    if (slash) *(slash + 1) = 0; else path[0] = 0;
    strncat(path, "hotkeys.log", MAX_PATH - strlen(path) - 1);
    WIN32_FILE_ATTRIBUTE_DATA fad;
    if (GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        if (fad.nFileSizeHigh > 0 || fad.nFileSizeLow > 524288u) {
            FILE* f = fopen(path, "w");
            if (f) {
                fprintf(f, "%lu hotkeys.log truncated\n", (unsigned long)GetTickCount());
                fclose(f);
            }
        }
    }
}


typedef struct {
    int id;
    const char* kb_field;
    const char* target_field;
    const char* label;
    size_t kb_off;
} HK_BIND_DEF;

static const HK_BIND_DEF g_hk_binds[] = {
    { 10, "kb_esp",          "enabled",        "Overlay",         offsetof(BR_Config, kb_esp) },
    { 11, "kb_freecam",      "freecam_on",     "Freecam",         offsetof(BR_Config, kb_freecam) },
    { 13, "kb_fov_changer",  "fov_changer_on", "FOV Changer",     offsetof(BR_Config, kb_fov_changer) },
    { 14, "kb_sky_changer",  "sky_changer_on", "Sky Changer",     offsetof(BR_Config, kb_sky_changer) },
    { 15, "kb_chams",        "cham_on",        "Player Chams",    offsetof(BR_Config, kb_chams) },
    { 16, "kb_crosshair",    "crosshair_on",   "Crosshair",       offsetof(BR_Config, kb_crosshair) },
    { 17, "kb_trig",         "trig_on",        "Triggerbot",      offsetof(BR_Config, kb_trig) },
    { 18, "kb_rcs",          "rcs_on",         "Recoil Control",  offsetof(BR_Config, kb_rcs) },
    { 19, "kb_instant_loot", "instant_loot",   "Instant Loot",    offsetof(BR_Config, kb_instant_loot) },
    { 20, "kb_streamproof",  "streamproof",    "Streamproof",     offsetof(BR_Config, kb_streamproof) },
};

static int menu_window_focused(void) {
    HWND mw = FindWindowW(L"mrzvCoreWebMenu", NULL);
    return (mw && IsWindowVisible(mw) && GetForegroundWindow() == mw) ? 1 : 0;
}

static void hk_action(int id) {
    BR_Config* b = br_get();
    if (id == 1) {
        br_request_toggle();
        hklogf("MENU key=%d state=%s", b->kb_menu, b->menu_open ? "open" : "closed");
        if (b->menu_open) g_show_footer = 1;
        return;
    }
    if (id == 3) {
        hklogf("QUIT key=%d", b->kb_quit);
        InterlockedExchange(&g_quit, 1);
        if (g_hwnd) PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
        return;
    }
    if (menu_window_focused()) return;
    for (size_t i = 0; i < sizeof(g_hk_binds) / sizeof(g_hk_binds[0]); ++i) {
        if (g_hk_binds[i].id != id) continue;
        int cur = br_config_get(b, g_hk_binds[i].target_field, NULL);
        int next = cur ? 0 : 1;
        br_config_set(b, g_hk_binds[i].target_field, next);
        char note[72];
        snprintf(note, sizeof(note), "%s %s", g_hk_binds[i].label, next ? "Enabled" : "Disabled");
        br_notify_push(note, next ? 1 : 2);
        hklogf("KEYBIND %s -> %d", g_hk_binds[i].target_field, next);
        return;
    }
}

static void overlay_exit(int code);

void br_request_unload(void) {
    hklogf("MENU unload");
    InterlockedExchange(&g_quit, 1);
    if (g_hwnd) PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
}

static int vk_to_id(int vk) {
    if (vk <= 0 || vk >= 255) return 0;
    const BR_Config* b = br_get();
    int menu_vk = (b->kb_menu > 0 && b->kb_menu < 255) ? b->kb_menu : VK_RSHIFT;
    if (vk == menu_vk) return 1;
    if (b->kb_quit > 0 && b->kb_quit < 255 && vk == b->kb_quit) return 3;
    for (size_t i = 0; i < sizeof(g_hk_binds) / sizeof(g_hk_binds[0]); ++i) {
        int bvk = *(const int*)((const char*)b + g_hk_binds[i].kb_off);
        if (bvk > 0 && bvk < 255 && vk == bvk) return g_hk_binds[i].id;
    }
    return 0;
}

static int resolve_shift_vk(int vk, UINT scan_code) {
    if (vk == VK_SHIFT) {
        UINT mapped = MapVirtualKeyW(scan_code & 0xFFu, MAPVK_VSC_TO_VK_EX);
        if (mapped == VK_RSHIFT || (scan_code & 0xFFu) == 0x36u) return VK_RSHIFT;
        return VK_LSHIFT;
    }
    return vk;
}

static void hk_release(int id) {
    if (id < 1 || id >= HK_MAX_ID) return;
    InterlockedExchange(&g_hk_down[id], 0);
}

static void hk_deliver(int id, const char* src) {
    DWORD now, prev, age;
    int was_down;
    if (id < 1 || id >= HK_MAX_ID) return;
    now = GetTickCount();

    /* Ignore auto-repeat while the key is down. Release clears the state;
     * a timeout recovers if the release event was lost.
     */
    was_down = (int)InterlockedCompareExchange(&g_hk_down[id], 1, 0);
    for (;;) {
        prev = (DWORD)InterlockedCompareExchange((volatile LONG*)&g_hk_last[id], 0, 0);
        age = now - prev;
        if (was_down && age < 2000) {
            return;
        }
        /* Use an atomic exchange because input sources can run on different
         * threads. Only advance g_hk_last when a delivery actually fires.
         */
        if (age < 250) {
            return;
        }
        if ((DWORD)InterlockedCompareExchange((volatile LONG*)&g_hk_last[id], (LONG)now, (LONG)prev) == prev)
            break;
    }
    hklogf("key id=%d src=%s act (age=%lu)", id, src, (unsigned long)age);
    hk_action(id);
}

/* Low-level hook: catches the key even when another process (the game) owns
 * the foreground and even when RegisterHotKey was refused. */

static LRESULT CALLBACK kb_hook_proc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)l;
        int vk = resolve_shift_vk((int)k->vkCode, (UINT)k->scanCode);
        if (w == WM_KEYDOWN || w == WM_SYSKEYDOWN) {
            int id = vk_to_id(vk);
            if (id) PostMessageA(g_hwnd, WM_APP + 2, (WPARAM)id, 0);
        } else if (w == WM_KEYUP || w == WM_SYSKEYUP) {
            /* The release is what separates a real second press from the
             * auto-repeat stream a held key produces. Without it, holding
             * INSERT flips the ESP on and off for as long as it is held. */
            int id = vk_to_id(vk);
            if (id) PostMessageA(g_hwnd, WM_APP + 3, (WPARAM)id, 0);
        }
    }
    return CallNextHookEx(NULL, code, w, l);
}

static int game_focused(void) {
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return g_rr_pid && pid == g_rr_pid;
}

static HWND g_game_window = NULL;
static HWND g_nv_hwnd     = NULL;
static int  g_nv_hooked   = 0;
static int  g_demo        = 0;     /* --demo: synthetic players, no driver/game */
static int overlay_should_render(void);

typedef struct { HWND best; long area; int best_score; } NV_SEARCH;

static BOOL CALLBACK enum_nv_overlay_cb(HWND w, LPARAM lp) {
    NV_SEARCH* s = (NV_SEARCH*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (!pid || pid == GetCurrentProcessId()) return TRUE;

    char cls[96] = {0};
    GetClassNameA(w, cls, sizeof(cls));
    int is_cef_osc = (strcmp(cls, "CEF-OSC-WIDGET") == 0);
    int is_chrome = (strcmp(cls, "Chrome_WidgetWin_1") == 0);
    if (!is_cef_osc && !is_chrome) return TRUE;

    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return TRUE;
    wchar_t img[MAX_PATH] = {0};
    DWORD n = MAX_PATH;
    int is_nv = 0;
    if (QueryFullProcessImageNameW(hProc, 0, img, &n)) {
        const wchar_t* base = wcsrchr(img, L'\\');
        base = base ? (base + 1) : img;
        if (_wcsicmp(base, L"NVIDIA Overlay.exe") == 0 ||
            _wcsicmp(base, L"NVIDIA Share.exe") == 0) {
            is_nv = 1;
        }
    }
    CloseHandle(hProc);
    if (!is_nv) return TRUE;

    char title[128] = {0};
    GetWindowTextA(w, title, sizeof(title));
    LONG_PTR ex = GetWindowLongPtrA(w, GWL_EXSTYLE);
    RECT r = {0};
    GetWindowRect(w, &r);
    long wpx = r.right - r.left, hpx = r.bottom - r.top;
    long area = (wpx > 0 && hpx > 0) ? (wpx * hpx) : 0;

    int score = 1;
    if (is_cef_osc) score += 20;
    if (strstr(title, "NVIDIA") || strstr(title, "GeForce")) score += 12;
    if (ex & WS_EX_TOPMOST) score += 6;
    if (ex & (WS_EX_LAYERED | WS_EX_TRANSPARENT)) score += 4;
    if (wpx >= 640 && hpx >= 360) score += 4;

    if (score > s->best_score || (score == s->best_score && area > s->area)) {
        s->best = w;
        s->best_score = score;
        s->area = area;
    }
    return TRUE;
}

static HWND find_nvidia_overlay_hwnd(void) {
    static const char* k_titles[] = {
        "NVIDIA GeForce Overlay",
        "NVIDIA GeForce Overlay DT",
        "NVIDIA Overlay"
    };
    for (size_t i = 0; i < sizeof(k_titles) / sizeof(k_titles[0]); ++i) {
        HWND h = FindWindowA("CEF-OSC-WIDGET", k_titles[i]);
        if (h && IsWindow(h)) return h;
    }
    NV_SEARCH s = { NULL, -1, 0 };
    EnumWindows(enum_nv_overlay_cb, (LPARAM)&s);
    return s.best;
}

static void sync_overlay_host_hook(int force) {
    static DWORD last_probe = 0;
    static int last_mode = -1;
    if (!g_hwnd || !IsWindow(g_hwnd)) return;

    int want = (!g_demo && br_get()->nv_overlay_hook) ? 1 : 0;
    if (!want) {
        if (g_nv_hooked || last_mode != 0) {
            SetWindowLongPtrA(g_hwnd, GWLP_HWNDPARENT, 0);
            SetWindowTextA(g_hwnd, "RobRunESP");
            g_nv_hwnd = NULL;
            g_nv_hooked = 0;
            last_mode = 0;
        }
        return;
    }

    if (g_nv_hooked && (!g_nv_hwnd || !IsWindow(g_nv_hwnd) || IsIconic(g_nv_hwnd))) {
        SetWindowLongPtrA(g_hwnd, GWLP_HWNDPARENT, 0);
        SetWindowTextA(g_hwnd, "NVIDIA GeForce Overlay Host");
        g_nv_hwnd = NULL;
        g_nv_hooked = 0;
    }

    DWORD now = timeGetTime();
    if (!g_nv_hooked && (force || last_mode != 1 || (now - last_probe) >= 1500u)) {
        last_probe = now;
        HWND nv = find_nvidia_overlay_hwnd();
        if (nv && IsWindow(nv) && !IsIconic(nv)) {
            g_nv_hwnd = nv;
            SetWindowLongPtrA(g_hwnd, GWLP_HWNDPARENT, (LONG_PTR)nv);
            SetWindowTextA(g_hwnd, "NVIDIA GeForce Overlay");
            g_nv_hooked = 1;
        } else if (last_mode != 1) {
            SetWindowLongPtrA(g_hwnd, GWLP_HWNDPARENT, 0);
            SetWindowTextA(g_hwnd, "NVIDIA GeForce Overlay Host");
        }
    }
    last_mode = 1;
}

static HWND overlay_insert_after(void) {
    HWND menu_w = FindWindowW(L"mrzvCoreWebMenu", NULL);
    if (menu_w && IsWindow(menu_w) && IsWindowVisible(menu_w)) return menu_w;
    return HWND_TOPMOST;
}

typedef struct { DWORD pid; HWND window; long area; } GAME_WINDOW_SEARCH;
static BOOL CALLBACK find_game_window(HWND window, LPARAM param) {
    GAME_WINDOW_SEARCH* s = (GAME_WINDOW_SEARCH*)param;
    DWORD pid = 0; RECT rc;
    GetWindowThreadProcessId(window, &pid);
    if (pid != s->pid || !IsWindowVisible(window) || IsIconic(window) ||
        GetWindow(window, GW_OWNER) || !GetClientRect(window, &rc)) return TRUE;
    long width = rc.right - rc.left, height = rc.bottom - rc.top;
    if (width > 16 && height > 16 && width * height > s->area) {
        s->area = width * height; s->window = window;
    }
    return TRUE;
}

static void sync_overlay_visibility(HWND h, int should) {
    if (!h || !IsWindow(h)) return;
    int vis = IsWindowVisible(h) ? 1 : 0;
    if (!should) {
        if (vis) ShowWindow(h, SW_HIDE);
    } else {
        if (!vis) {
            SetWindowPos(h, overlay_insert_after(), 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
        }
    }
}

static void sync_game_window(void) {
    if (!g_rr_pid || !g_hwnd) return;
    GAME_WINDOW_SEARCH s = { g_rr_pid, NULL, 0 };
    EnumWindows(find_game_window, (LPARAM)&s);
    if (!s.window) {
        g_game_window = NULL;
        sync_overlay_visibility(g_hwnd, g_demo ? 1 : 0);
        br_set_game_state(NULL, g_demo ? 1 : 0);
        return;
    }
    g_game_window = s.window;
    RECT client, overlay; POINT origin = {0, 0};
    if (!GetClientRect(s.window, &client) || !ClientToScreen(s.window, &origin) ||
        !GetWindowRect(g_hwnd, &overlay)) return;
    int width = client.right - client.left, height = client.bottom - client.top;
    if (width <= 16 || height <= 16) {
        sync_overlay_visibility(g_hwnd, 0);
        br_set_game_state(s.window, 0);
        return;
    }
    int should = overlay_should_render();
    br_set_game_state(s.window, should);
    HWND z_after = should ? overlay_insert_after() : HWND_NOTOPMOST;
    UINT flags = SWP_NOACTIVATE | SWP_NOOWNERZORDER | (should ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
    int pos_changed = (overlay.left != origin.x || overlay.top != origin.y ||
                       overlay.right - overlay.left != width || overlay.bottom - overlay.top != height);
    if (pos_changed || (should != (IsWindowVisible(g_hwnd) ? 1 : 0)) ||
        (should && GetTopWindow(NULL) != g_hwnd && z_after == HWND_TOPMOST)) {
        SetWindowPos(g_hwnd, z_after,
                     origin.x, origin.y, width, height, flags);
        if (pos_changed && should) InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

/* Raw Input: device-level delivery for keyboard and mouse, independent of the
 * async key table (which anti-cheats or security hooks can filter). */
static volatile LONG g_raw_vk[256];
static volatile LONG g_raw_vk_armed = 0;

static void raw_sync_focus(int active) {
    if (!active) {
        if (InterlockedExchange(&g_raw_vk_armed, 0) != 0) {
            for (int i = 0; i < 256; ++i) InterlockedExchange(&g_raw_vk[i], 0);
        }
    } else {
        InterlockedExchange(&g_raw_vk_armed, 1);
    }
}

static void raw_set_vk(int vk, int down) {
    if (vk <= 0 || vk >= 256) return;
    InterlockedExchange(&g_raw_vk[vk], down ? 1 : 0);
    if (vk == VK_LSHIFT || vk == VK_RSHIFT) {
        int any = InterlockedCompareExchange(&g_raw_vk[VK_LSHIFT], 0, 0) ||
                  InterlockedCompareExchange(&g_raw_vk[VK_RSHIFT], 0, 0);
        InterlockedExchange(&g_raw_vk[VK_SHIFT], any ? 1 : 0);
    } else if (vk == VK_LCONTROL || vk == VK_RCONTROL) {
        int any = InterlockedCompareExchange(&g_raw_vk[VK_LCONTROL], 0, 0) ||
                  InterlockedCompareExchange(&g_raw_vk[VK_RCONTROL], 0, 0);
        InterlockedExchange(&g_raw_vk[VK_CONTROL], any ? 1 : 0);
    } else if (vk == VK_LMENU || vk == VK_RMENU) {
        int any = InterlockedCompareExchange(&g_raw_vk[VK_LMENU], 0, 0) ||
                  InterlockedCompareExchange(&g_raw_vk[VK_RMENU], 0, 0);
        InterlockedExchange(&g_raw_vk[VK_MENU], any ? 1 : 0);
    }
}

static int raw_map_kb_vk(const RAWKEYBOARD* kb) {
    int vk = (int)kb->VKey;
    if (vk <= 0 || vk >= 255) return 0;
    if (vk == VK_SHIFT) {
        UINT mapped = MapVirtualKeyW((UINT)(kb->MakeCode & 0xFFu), MAPVK_VSC_TO_VK_EX);
        if (mapped == VK_RSHIFT || (kb->MakeCode & 0xFFu) == 0x36u) return VK_RSHIFT;
        return VK_LSHIFT;
    }
    if (vk == VK_CONTROL) return (kb->Flags & RI_KEY_E0) ? VK_RCONTROL : VK_LCONTROL;
    if (vk == VK_MENU)    return (kb->Flags & RI_KEY_E0) ? VK_RMENU    : VK_LMENU;
    return vk;
}

static void raw_update_mouse(const RAWMOUSE* ms) {
    USHORT f = ms->usButtonFlags;
    if (f & RI_MOUSE_LEFT_BUTTON_DOWN)   raw_set_vk(VK_LBUTTON, 1);
    if (f & RI_MOUSE_LEFT_BUTTON_UP)     raw_set_vk(VK_LBUTTON, 0);
    if (f & RI_MOUSE_RIGHT_BUTTON_DOWN)  raw_set_vk(VK_RBUTTON, 1);
    if (f & RI_MOUSE_RIGHT_BUTTON_UP)    raw_set_vk(VK_RBUTTON, 0);
    if (f & RI_MOUSE_MIDDLE_BUTTON_DOWN) raw_set_vk(VK_MBUTTON, 1);
    if (f & RI_MOUSE_MIDDLE_BUTTON_UP)   raw_set_vk(VK_MBUTTON, 0);
    if (f & RI_MOUSE_BUTTON_4_DOWN)      raw_set_vk(VK_XBUTTON1, 1);
    if (f & RI_MOUSE_BUTTON_4_UP)        raw_set_vk(VK_XBUTTON1, 0);
    if (f & RI_MOUSE_BUTTON_5_DOWN)      raw_set_vk(VK_XBUTTON2, 1);
    if (f & RI_MOUSE_BUTTON_5_UP)        raw_set_vk(VK_XBUTTON2, 0);
}

static int vk_is_down(int vk) {
    if (vk <= 0 || vk >= 255) return 0;
    if ((GetAsyncKeyState(vk) & 0x8000) != 0) return 1;
    if (InterlockedCompareExchange(&g_raw_vk_armed, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_raw_vk[vk], 0, 0) != 0)
        return 1;
    return 0;
}

static int raw_input_on(void) {
    RAWINPUTDEVICE rid[2];
    rid[0].usUsagePage = 0x01;       /* generic desktop */
    rid[0].usUsage = 0x06;           /* keyboard        */
    rid[0].dwFlags = RIDEV_INPUTSINK;
    rid[0].hwndTarget = g_hwnd;
    rid[1].usUsagePage = 0x01;       /* generic desktop */
    rid[1].usUsage = 0x02;           /* mouse           */
    rid[1].dwFlags = RIDEV_INPUTSINK;
    rid[1].hwndTarget = g_hwnd;
    if (RegisterRawInputDevices(rid, 2, sizeof(rid[0]))) return 1;
    return RegisterRawInputDevices(&rid[0], 1, sizeof(rid[0])) ? 1 : 0;
}
static char g_exe[64] = GAME_EXE;  /* overridable with --exe for driver tests */
static char g_status[192] = "starting";

static int game_window_exposed(HWND gw, DWORD game_pid) {
    RECT grc;
    if (!GetWindowRect(gw, &grc)) return 0;
    DWORD self_pid = GetCurrentProcessId();
    for (HWND w = GetWindow(gw, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        if (w == gw || w == g_hwnd || !IsWindowVisible(w) || IsIconic(w)) continue;
        DWORD wpid = 0;
        GetWindowThreadProcessId(w, &wpid);
        if (wpid == self_pid || wpid == game_pid) continue;
        LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
        if (ex & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)) continue;
        RECT wrc, inter;
        if (!GetWindowRect(w, &wrc)) continue;
        if (IntersectRect(&inter, &grc, &wrc)) {
            long iw = inter.right - inter.left;
            long ih = inter.bottom - inter.top;
            if (iw > 64 && ih > 64) return 0;
        }
    }
    return 1;
}

static int overlay_should_render(void) {
    if (g_demo) return 1;
    if (!g_rr_pid) return 0;
    DWORD pid = 0;
    HWND fg = GetForegroundWindow();
    if (!fg || IsIconic(fg)) return 0;
    GetWindowThreadProcessId(fg, &pid);
    if (pid == g_rr_pid) {
        HWND gw = (g_game_window && IsWindow(g_game_window)) ? g_game_window : fg;
        RECT rc;
        if (!IsWindowVisible(gw) || IsIconic(gw) || !GetClientRect(gw, &rc)) return 0;
        if ((rc.right - rc.left) <= 16 || (rc.bottom - rc.top) <= 16) return 0;
        return 1;
    }
    if (br_get()->menu_open && pid == GetCurrentProcessId()) {
        if (g_game_window && IsWindow(g_game_window) &&
            IsWindowVisible(g_game_window) && !IsIconic(g_game_window)) {
            RECT rc;
            if (GetClientRect(g_game_window, &rc) &&
                (rc.right - rc.left) > 16 && (rc.bottom - rc.top) > 16 &&
                game_window_exposed(g_game_window, g_rr_pid)) {
                return 1;
            }
        }
    }
    return 0;
}

/* Friends roster & player list bridge. */

static CRITICAL_SECTION g_friends_cs;
static INIT_ONCE g_friends_once = INIT_ONCE_STATIC_INIT;
static BR_Friend g_friends[BR_MAX_FRIENDS];
static int g_nfriends = 0;
static volatile LONG g_friends_gen = 1;

static BOOL CALLBACK friends_init_cb(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&g_friends_cs);
    return TRUE;
}

static void friends_lock(void) {
    InitOnceExecuteOnce(&g_friends_once, friends_init_cb, NULL, NULL);
    EnterCriticalSection(&g_friends_cs);
}

static unsigned char ascii_tolower(unsigned char c) {
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + 32) : c;
}

static void trim_friend_name(const char* in, char* out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = 0;
    if (!in) return;
    const unsigned char* s = (const unsigned char*)in;
    while (*s && *s <= ' ') ++s;
    size_t len = strlen((const char*)s);
    while (len > 0 && s[len - 1] <= ' ') --len;
    if (len >= cap) len = cap - 1;
    /* Avoid splitting a trailing multi-byte UTF-8 sequence at cap boundary. */
    while (len > 0 && (s[len - 1] & 0xC0u) == 0x80u && len + 1 >= cap) {
        size_t start = len - 1;
        while (start > 0 && (s[start] & 0xC0u) == 0x80u) --start;
        unsigned char lead = s[start];
        size_t need = (lead >= 0xF0u) ? 4 : (lead >= 0xE0u) ? 3 : (lead >= 0xC0u) ? 2 : 1;
        if (len - start < need) len = start;
        else break;
    }
    if (len > 0) memcpy(out, s, len);
    out[len] = 0;
}

static int friend_names_equal(const char* a, const char* b) {
    const unsigned char* pa = (const unsigned char*)a;
    const unsigned char* pb = (const unsigned char*)b;
    while (*pa && *pb) {
        if (ascii_tolower(*pa) != ascii_tolower(*pb)) return 0;
        ++pa; ++pb;
    }
    return *pa == *pb;
}

static int friend_is_placeholder(const char* s) {
    return !s || !s[0] || strncmp(s, "Player #", 8) == 0;
}

static int friend_ids_conflict(int64_t a_pid, uint64_t a_eos, int64_t b_pid, uint64_t b_eos) {
    if (a_pid > 0 && b_pid > 0 && a_pid != b_pid) return 1;
    if (a_eos != 0 && b_eos != 0 && a_eos != b_eos) return 1;
    return 0;
}

int br_friend_find(const char* name, int* out_use_color, unsigned char out_rgb[3]) {
    return br_friend_match_identity(name, 0, 0, 0, out_use_color, out_rgb);
}

int br_friend_match_identity(const char* name, int32_t id, int64_t public_id, uint64_t eos_hash,
                             int* out_use_color, unsigned char out_rgb[3]) {
    char key[BR_FRIEND_NAME_MAX];
    trim_friend_name(name, key, sizeof(key));
    if (!key[0] && id <= 0 && public_id <= 0 && !eos_hash) return 0;
    friends_lock();
    int hit = -1;
    /* 1. Exact persistent account identity match (PublicId / EOSProductUserId). */
    if (public_id > 0) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (g_friends[i].public_id == public_id) { hit = i; break; }
        }
    }
    if (hit < 0 && eos_hash != 0) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (g_friends[i].eos_hash == eos_hash &&
                !friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash)) {
                hit = i; break;
            }
        }
    }
    /* 2. Case-insensitive name or alias match when IDs do not conflict. */
    if (hit < 0 && key[0]) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash))
                continue;
            if (friend_names_equal(g_friends[i].name, key) ||
                (g_friends[i].alias[0] && friend_names_equal(g_friends[i].alias, key))) {
                hit = i; break;
            }
        }
    }
    /* 3. Entity ID fallback if the name temporarily cleared/placeholder-flipped. */
    if (hit < 0 && id > 0) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (g_friends[i].entity_id != id) continue;
            if (friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash))
                continue;
            if (friend_is_placeholder(key) || friend_is_placeholder(g_friends[i].name) ||
                (g_friends[i].public_id > 0 && g_friends[i].public_id == public_id) ||
                (g_friends[i].eos_hash != 0 && g_friends[i].eos_hash == eos_hash)) {
                hit = i; break;
            }
        }
    }
    if (hit >= 0) {
        BR_Friend* f = &g_friends[hit];
        int changed = 0;
        if (public_id > 0 && f->public_id <= 0) { f->public_id = public_id; changed = 1; }
        if (eos_hash != 0 && !f->eos_hash) { f->eos_hash = eos_hash; changed = 1; }
        if (id > 0 && f->entity_id != id &&
            ((public_id > 0 && f->public_id == public_id) ||
             (eos_hash != 0 && f->eos_hash == eos_hash) ||
             (key[0] && friend_names_equal(f->name, key)))) {
            f->entity_id = id;
        }
        if (key[0]) {
            if (!friend_is_placeholder(key) && friend_is_placeholder(f->name)) {
                if (f->name[0] && !f->alias[0])
                    snprintf(f->alias, sizeof(f->alias), "%s", f->name);
                snprintf(f->name, sizeof(f->name), "%s", key);
                changed = 1;
            } else if (!friend_names_equal(f->name, key) &&
                       (!f->alias[0] || !friend_names_equal(f->alias, key))) {
                snprintf(f->alias, sizeof(f->alias), "%s", key);
            }
        }
        if (out_use_color) *out_use_color = f->use_color;
        if (out_rgb) memcpy(out_rgb, f->rgb, 3);
        LeaveCriticalSection(&g_friends_cs);
        if (changed) InterlockedIncrement(&g_friends_gen);
        return 1;
    }
    LeaveCriticalSection(&g_friends_cs);
    return 0;
}

int br_friend_match_player(const RR_PLAYER* player, int* out_use_color, unsigned char out_rgb[3]) {
    if (!player || player->local || player->is_loot || player->is_vehicle) return 0;
    return br_friend_match_identity(player->name, player->id, player->public_id, player->eos_hash,
                                    out_use_color, out_rgb);
}

int br_friend_upsert_ex(const char* name, int32_t entity_id, int64_t public_id, uint64_t eos_hash,
                        int use_color, const unsigned char rgb[3]) {
    char key[BR_FRIEND_NAME_MAX];
    trim_friend_name(name, key, sizeof(key));
    if (!key[0] && public_id <= 0 && !eos_hash) return 0;
    unsigned char col[3] = { 57, 255, 106 };
    if (rgb) memcpy(col, rgb, 3);
    friends_lock();
    int hit = -1;
    if (public_id > 0) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (g_friends[i].public_id == public_id) { hit = i; break; }
        }
    }
    if (hit < 0 && eos_hash != 0) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (g_friends[i].eos_hash == eos_hash &&
                !friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash)) {
                hit = i; break;
            }
        }
    }
    if (hit < 0 && key[0]) {
        for (int i = 0; i < g_nfriends; ++i) {
            if (friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash))
                continue;
            if (friend_names_equal(g_friends[i].name, key) ||
                (g_friends[i].alias[0] && friend_names_equal(g_friends[i].alias, key))) {
                hit = i; break;
            }
        }
    }
    if (hit >= 0) {
        BR_Friend* f = &g_friends[hit];
        if (key[0]) {
            if (!friend_is_placeholder(key) || friend_is_placeholder(f->name))
                snprintf(f->name, sizeof(f->name), "%s", key);
            else if (!friend_names_equal(f->name, key))
                snprintf(f->alias, sizeof(f->alias), "%s", key);
        }
        if (entity_id > 0) f->entity_id = entity_id;
        if (public_id > 0) f->public_id = public_id;
        if (eos_hash != 0) f->eos_hash = eos_hash;
        f->use_color = use_color ? 1 : 0;
        memcpy(f->rgb, col, 3);
        LeaveCriticalSection(&g_friends_cs);
        InterlockedIncrement(&g_friends_gen);
        return 1;
    }
    if (g_nfriends >= BR_MAX_FRIENDS) {
        LeaveCriticalSection(&g_friends_cs);
        return 0;
    }
    BR_Friend* f = &g_friends[g_nfriends++];
    memset(f, 0, sizeof(*f));
    snprintf(f->name, sizeof(f->name), "%s", key);
    f->entity_id = entity_id;
    f->public_id = public_id;
    f->eos_hash = eos_hash;
    f->use_color = use_color ? 1 : 0;
    memcpy(f->rgb, col, 3);
    LeaveCriticalSection(&g_friends_cs);
    InterlockedIncrement(&g_friends_gen);
    return 1;
}

int br_friend_upsert(const char* name, int use_color, const unsigned char rgb[3]) {
    return br_friend_upsert_ex(name, 0, 0, 0, use_color, rgb);
}

int br_friend_remove_ex(const char* name, int32_t entity_id, int64_t public_id, uint64_t eos_hash) {
    char key[BR_FRIEND_NAME_MAX];
    trim_friend_name(name, key, sizeof(key));
    if (!key[0] && entity_id <= 0 && public_id <= 0 && !eos_hash) return 0;
    int removed = 0;
    friends_lock();
    for (int i = 0; i < g_nfriends; ++i) {
        int match = (public_id > 0 && g_friends[i].public_id == public_id) ||
                    (eos_hash != 0 && g_friends[i].eos_hash == eos_hash) ||
                    (key[0] && (friend_names_equal(g_friends[i].name, key) ||
                                (g_friends[i].alias[0] && friend_names_equal(g_friends[i].alias, key))));
        if (!match && entity_id > 0 && g_friends[i].entity_id == entity_id &&
            !friend_ids_conflict(g_friends[i].public_id, g_friends[i].eos_hash, public_id, eos_hash)) {
            match = 1;
        }
        if (match) {
            if (i + 1 < g_nfriends)
                memmove(&g_friends[i], &g_friends[i + 1], sizeof(BR_Friend) * (size_t)(g_nfriends - 1 - i));
            --g_nfriends;
            removed = 1;
            break;
        }
    }
    LeaveCriticalSection(&g_friends_cs);
    if (removed) InterlockedIncrement(&g_friends_gen);
    return removed;
}

int br_friend_remove(const char* name) {
    return br_friend_remove_ex(name, 0, 0, 0);
}

void br_friend_clear(void) {
    friends_lock();
    int had = g_nfriends > 0;
    g_nfriends = 0;
    LeaveCriticalSection(&g_friends_cs);
    if (had) InterlockedIncrement(&g_friends_gen);
}

static void br_friends_replace(const BR_Friend* list, int count) {
    if (count < 0) count = 0;
    if (count > BR_MAX_FRIENDS) count = BR_MAX_FRIENDS;
    friends_lock();
    g_nfriends = 0;
    for (int i = 0; i < count; ++i) {
        char key[BR_FRIEND_NAME_MAX];
        trim_friend_name(list[i].name, key, sizeof(key));
        if (!key[0]) continue;
        int dup = 0;
        for (int j = 0; j < g_nfriends; ++j) {
            if (friend_names_equal(g_friends[j].name, key)) { dup = 1; break; }
        }
        if (dup) continue;
        g_friends[g_nfriends] = list[i];
        snprintf(g_friends[g_nfriends].name, sizeof(g_friends[g_nfriends].name), "%s", key);
        g_friends[g_nfriends].use_color = list[i].use_color ? 1 : 0;
        ++g_nfriends;
    }
    LeaveCriticalSection(&g_friends_cs);
    InterlockedIncrement(&g_friends_gen);
}

int br_friends_snapshot(BR_Friend* out, int max) {
    if (!out || max <= 0) return 0;
    friends_lock();
    int n = g_nfriends < max ? g_nfriends : max;
    if (n > 0) memcpy(out, g_friends, sizeof(BR_Friend) * (size_t)n);
    LeaveCriticalSection(&g_friends_cs);
    return n;
}

unsigned int br_friends_gen(void) {
    return (unsigned int)InterlockedCompareExchange(&g_friends_gen, 0, 0);
}

static int cmp_player_summary_dist(const void* a, const void* b) {
    const BR_PlayerSummary* pa = (const BR_PlayerSummary*)a;
    const BR_PlayerSummary* pb = (const BR_PlayerSummary*)b;
    if (pa->dist < pb->dist) return -1;
    if (pa->dist > pb->dist) return 1;
    return _stricmp(pa->name, pb->name);
}

int br_live_players(BR_PlayerSummary* out, int max) {
    if (!out || max <= 0 || !InterlockedCompareExchange(&g_cs_ready, 0, 0)) return 0;
    RR_PLAYER* snap = (RR_PLAYER*)malloc(sizeof(RR_PLAYER) * RR_MAX_PLAYERS);
    if (!snap) return 0;
    int n = 0;
    EnterCriticalSection(&g_cs);
    n = g_nbuf[g_front];
    if (n < 0) n = 0;
    if (n > RR_MAX_PLAYERS) n = RR_MAX_PLAYERS;
    if (n > 0) memcpy(snap, g_buf[g_front], sizeof(RR_PLAYER) * (size_t)n);
    LeaveCriticalSection(&g_cs);

    int written = 0;
    for (int i = 0; i < n && written < max; ++i) {
        const RR_PLAYER* p = &snap[i];
        if (!p->valid || p->local || p->is_vehicle || p->is_loot) continue;
        char trimmed[BR_FRIEND_NAME_MAX];
        if (p->name[0]) {
            trim_friend_name(p->name, trimmed, sizeof(trimmed));
        } else if (p->id > 0) {
            snprintf(trimmed, sizeof(trimmed), "Player #%d", p->id);
        } else {
            trimmed[0] = 0;
        }
        if (!trimmed[0]) continue;
        int dup_i = -1;
        for (int j = 0; j < written; ++j) {
            if ((p->public_id > 0 && out[j].public_id == p->public_id) ||
                (p->eos_hash != 0 && out[j].eos_hash == p->eos_hash) ||
                friend_names_equal(out[j].name, trimmed)) {
                dup_i = j; break;
            }
        }
        float d = isfinite(p->dist) && p->dist >= 0.0f ? p->dist : 0.0f;
        if (dup_i >= 0) {
            if (d < out[dup_i].dist) out[dup_i].dist = d;
            if (p->public_id > 0 && out[dup_i].public_id <= 0) out[dup_i].public_id = p->public_id;
            if (p->eos_hash != 0 && !out[dup_i].eos_hash) out[dup_i].eos_hash = p->eos_hash;
            continue;
        }
        BR_PlayerSummary* dst = &out[written++];
        memset(dst, 0, sizeof(*dst));
        snprintf(dst->name, sizeof(dst->name), "%s", trimmed);
        snprintf(dst->role, sizeof(dst->role), "%s", p->role);
        dst->dist = d;
        dst->id = p->id;
        dst->public_id = p->public_id;
        dst->eos_hash = p->eos_hash;
        dst->dead = p->dead;
        dst->relationships = (int)p->relationships;
        dst->is_friend = br_friend_match_identity(trimmed, p->id, p->public_id, p->eos_hash,
                                                  &dst->use_color, dst->rgb);
    }
    free(snap);
    if (written > 1) qsort(out, (size_t)written, sizeof(out[0]), cmp_player_summary_dist);
    return written;
}

/* Cfg. */

typedef struct {
    const char* key;
    size_t offset;
    int minimum, maximum;
} CFG_INT;

#define CFG_FIELD(field, initial, minimum, maximum) { #field, offsetof(BR_Config, field), minimum, maximum },
static const CFG_INT g_cfg_ints[] = { BR_SETTINGS(CFG_FIELD) };
#undef CFG_FIELD

int br_config_set(BR_Config* b, const char* key, int value) {
    for (size_t i = 0; i < sizeof(g_cfg_ints) / sizeof(g_cfg_ints[0]); ++i) {
        const CFG_INT* field = &g_cfg_ints[i];
        if (strcmp(key, field->key) != 0) continue;
        if (value < field->minimum) value = field->minimum;
        if (value > field->maximum) value = field->maximum;
        *(int*)((char*)b + field->offset) = value;
        if (value != 0 && strcmp(key, "rcs_on") == 0) b->norecoil_on = 0;
        else if (value != 0 && strcmp(key, "norecoil_on") == 0) b->rcs_on = 0;
        return 1;
    }
    return 0;
}

int br_config_get(const BR_Config* b, const char* key, int* out_is_bool) {
    if (out_is_bool) *out_is_bool = 0;
    if (!b || !key) return 0;
    for (size_t i = 0; i < sizeof(g_cfg_ints) / sizeof(g_cfg_ints[0]); ++i) {
        const CFG_INT* field = &g_cfg_ints[i];
        if (strcmp(key, field->key) != 0) continue;
        if (out_is_bool) *out_is_bool = (field->minimum == 0 && field->maximum == 1) ? 1 : 0;
        return *(const int*)((const char*)b + field->offset);
    }
    return 0;
}

static int cfg_path(wchar_t* path, size_t capacity) {
    DWORD length = GetModuleFileNameW(NULL, path, (DWORD)capacity);
    if (!length || length >= capacity) return 0;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return 0;
    size_t prefix = (size_t)(slash + 1 - path);
    return wcscpy_s(path + prefix, capacity - prefix, L"CoreRR.cfg") == 0;
}

static CRITICAL_SECTION g_cfg_cs;
static INIT_ONCE g_cfg_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK cfg_init_cb(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&g_cfg_cs);
    return TRUE;
}

static void cfg_lock(void) {
    InitOnceExecuteOnce(&g_cfg_once, cfg_init_cb, NULL, NULL);
    EnterCriticalSection(&g_cfg_cs);
}

static int cfg_save_at(const wchar_t* path, const BR_Config* b) {
    wchar_t temp[MAX_PATH + 36];
    if (swprintf_s(temp, _countof(temp), L"%ls.%lu.%lu.tmp", path, GetCurrentProcessId(), GetCurrentThreadId()) < 0) return 0;
    cfg_lock();
    FILE* f = _wfopen(temp, L"w");
    if (!f) { LeaveCriticalSection(&g_cfg_cs); return 0; }
    fprintf(f, "# CoreRR settings\n");
    for (size_t i = 0; i < sizeof(g_cfg_ints) / sizeof(g_cfg_ints[0]); ++i) {
        const CFG_INT* field = &g_cfg_ints[i];
        int value = *(const int*)((const char*)b + field->offset);
        fprintf(f, "%s=%d\n", field->key, value);
    }
    for (int i = 0; i < BR_COLOR_COUNT; ++i)
        fprintf(f, "color%d=%u,%u,%u,0\n", i, (unsigned)b->color[i].rgb[0],
                (unsigned)b->color[i].rgb[1], (unsigned)b->color[i].rgb[2]);
    if (b == br_get()) {
        BR_Friend flist[BR_MAX_FRIENDS];
        int nf = br_friends_snapshot(flist, BR_MAX_FRIENDS);
        for (int i = 0; i < nf; ++i) {
            char safe_name[BR_FRIEND_NAME_MAX];
            snprintf(safe_name, sizeof(safe_name), "%s", flist[i].name);
            for (char* q = safe_name; *q; ++q) {
                if (*q == '|' || *q == '\r' || *q == '\n') *q = '/';
            }
            fprintf(f, "friend=%s|%d|%u,%u,%u|%lld|%llu\n", safe_name, flist[i].use_color ? 1 : 0,
                    (unsigned)flist[i].rgb[0], (unsigned)flist[i].rgb[1], (unsigned)flist[i].rgb[2],
                    (long long)flist[i].public_id, (unsigned long long)flist[i].eos_hash);
        }
    }
    int ok = !ferror(f);
    if (fclose(f) != 0) ok = 0;
    if (ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        LeaveCriticalSection(&g_cfg_cs);
        return 1;
    }
    DeleteFileW(temp);
    LeaveCriticalSection(&g_cfg_cs);
    return 0;
}

static int cfg_load_at(const wchar_t* path, BR_Config* b) {
    cfg_lock();
    FILE* f = _wfopen(path, L"r");
    if (!f) { LeaveCriticalSection(&g_cfg_cs); return 0; }
    BR_Config loaded = *b;
    BR_Friend loaded_friends[BR_MAX_FRIENDS];
    int n_loaded_friends = 0;
    int legacy_visible = -1, legacy_head = -1;
    int have_los = 0, have_bone = 0;
    char line[384];
    while (fgets(line, sizeof(line), f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (!line[0] || line[0] == '#') continue;
        char* value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        if (!strcmp(line, "friend")) {
            char* fields[5] = {0};
            int nf = 0;
            char* cur = value;
            fields[nf++] = cur;
            while (nf < 5) {
                char* sep = strchr(cur, '|');
                if (!sep) break;
                *sep = 0;
                cur = sep + 1;
                fields[nf++] = cur;
            }
            int r = 57, g = 255, bl = 106, uc = 0;
            if (nf >= 3 && fields[0][0] &&
                sscanf(fields[2], "%d,%d,%d", &r, &g, &bl) == 3 &&
                (unsigned)r <= 255 && (unsigned)g <= 255 && (unsigned)bl <= 255 &&
                n_loaded_friends < BR_MAX_FRIENDS) {
                uc = atoi(fields[1]) ? 1 : 0;
                BR_Friend* fr = &loaded_friends[n_loaded_friends++];
                memset(fr, 0, sizeof(*fr));
                trim_friend_name(fields[0], fr->name, sizeof(fr->name));
                fr->use_color = uc;
                fr->rgb[0] = (unsigned char)r;
                fr->rgb[1] = (unsigned char)g;
                fr->rgb[2] = (unsigned char)bl;
                if (nf >= 4 && fields[3][0]) {
                    long long pid = _strtoi64(fields[3], NULL, 10);
                    if (pid > 0) fr->public_id = (int64_t)pid;
                }
                if (nf >= 5 && fields[4][0]) {
                    fr->eos_hash = (uint64_t)_strtoui64(fields[4], NULL, 10);
                }
            }
            continue;
        }
        if (!strncmp(line, "color", 5)) {
            char* end;
            long index = strtol(line + 5, &end, 10);
            int red, green, blue;
            if (end != line + 5 && !*end && index >= 0 && index < BR_COLOR_COUNT &&
                sscanf(value, "%d,%d,%d", &red, &green, &blue) == 3 &&
                (unsigned)red <= 255 && (unsigned)green <= 255 && (unsigned)blue <= 255) {
                loaded.color[index].rgb[0] = (unsigned char)red;
                loaded.color[index].rgb[1] = (unsigned char)green;
                loaded.color[index].rgb[2] = (unsigned char)blue;
            }
            continue;
        }
        char* end;
        long number = strtol(value, &end, 10);
        if (end == value || *end) continue;
        if (!strcmp(line, "aa_visible") && (number == 0 || number == 1))
            legacy_visible = (int)number;
        else if (!strcmp(line, "aa_head") && (number == 0 || number == 1))
            legacy_head = (int)number;
        else if (br_config_set(&loaded, line, (int)number)) {
            if (!strcmp(line, "aa_los_on")) have_los = 1;
            if (!strcmp(line, "aa_bone")) have_bone = 1;
        }
    }
    int ok = !ferror(f);
    fclose(f);
    if (ok) {
        if (!have_los && legacy_visible >= 0) loaded.aa_los_on = legacy_visible;
        if (!have_bone && legacy_head >= 0) loaded.aa_bone = legacy_head ? 0 : 1;
#define BR_APPLY(field, initial, minimum, maximum) b->field = loaded.field;
        BR_SETTINGS(BR_APPLY)
#undef BR_APPLY
        memcpy(b->color, loaded.color, sizeof(b->color));
        if (b == br_get()) br_friends_replace(loaded_friends, n_loaded_friends);
    }
    LeaveCriticalSection(&g_cfg_cs);
    return ok;
}

int br_config_save(void) {
    wchar_t path[MAX_PATH];
    return cfg_path(path, MAX_PATH) && cfg_save_at(path, br_get());
}

int br_config_load(void) {
    wchar_t path[MAX_PATH];
    return cfg_path(path, MAX_PATH) && cfg_load_at(path, br_get());
}

/* Aim assist. */

static void aa_move_mouse(int dx, int dy) {
    static DWORD last_err_at = 0;
    if (!dx && !dy) return;
    INPUT in;
    memset(&in, 0, sizeof(in));
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    if (SendInput(1, &in, sizeof(in)) == 0) {
        DWORD err = GetLastError();
        DWORD now = GetTickCount();
        if (now - last_err_at > 2000) {
            last_err_at = now;
            hklogf("aim: SendInput failed err=%lu (trying mouse_event)", (unsigned long)err);
        }
        mouse_event(MOUSEEVENTF_MOVE, (DWORD)dx, (DWORD)dy, 0, 0);
    }
}

static int aa_clear_path(RR_V3 start, RR_V3 end) {
    return rr_los_check(start,end)!=RR_LOS_BLOCKED;
}

static int g_aa_engaged = 0;

/* The aim loop, the recoil loop and the residual accounting share one set of
 * state on purpose. The learned counts-per-radian belongs to the mouse, not to
 * either feature, and the disturbance can only be isolated if every command
 * from both loops is booked against the same camera observation. */
static RR_AIM_STEER    g_aim_steer;
static RR_AIM_RESIDUAL g_aim_resid;
static RR_AIM_RECOIL   g_rcs;

/* Called once per pass, before either loop runs, while g_rcam still holds the
 * bearing that the previous pass's commands acted on. */
static void aim_frame_begin(void) {
    float yaw = 0.0f, pitch = 0.0f;
    if (!g_rcam.valid || !rr_aim_camera_angles(&g_rcam, &yaw, &pitch)) {
        rr_aim_residual_reset(&g_aim_resid);
        return;
    }
    rr_aim_residual_update(&g_aim_resid, yaw, pitch);
}

static void aa_tick(unsigned snapshot_seq, DWORD snapshot_at) {
    (void)snapshot_seq;
    static DWORD last_update;
    static uint64_t locked_addr;
    static int32_t locked_id;
    static int last_group;
    static RR_AIM_TRACK track;
    static DWORD last_diag;
    static DWORD last_no_target_diag;
    static RR_V3 last_sent_fwd;
    static DWORD last_sent_at;
    static int   last_sent_mag;
    BR_Config* b = br_get();
    DWORD now = timeGetTime();

    int focused = game_focused();
    raw_sync_focus(focused && !b->menu_open);
    int aim_vk = (b->aa_key > 0 && b->aa_key < 255) ? b->aa_key : VK_MENU;
    int held = b->aa_on && vk_is_down(aim_vk);
    if (!held) {
        locked_addr = 0;
        locked_id = 0;
        g_aa_engaged = 0;
    }

    if (b->aa_on && now - last_diag > 2000u) {
        last_diag = now;
        hklogf("aim: on=%d held=%d key=0x%02X menu=%d focused=%d cam=%d n=%d age=%lu mode=%d bone=%d los=%d cal=%d "
               "cpr=%.0f/%.0f n=%d/%d conf=%.2f",
               b->aa_on, held, aim_vk, b->menu_open, focused,
               g_rcam.valid, g_nrender, (unsigned long)(now - snapshot_at),
               b->aa_mode, b->aa_bone, b->aa_los_on, b->aa_aim_cal,
               (double)g_aim_steer.cal.cpr_x, (double)g_aim_steer.cal.cpr_y,
               g_aim_steer.cal.samples_x, g_aim_steer.cal.samples_y, (double)track.confidence);
    }

    if (!held || b->menu_open ||
        !focused || !g_rcam.valid || !g_nrender || now - snapshot_at > 450u) {
        rr_aim_steer_reset(&g_aim_steer);
        rr_aim_track_reset(&track);
        last_sent_mag = 0;
        last_update = now;
        g_aa_engaged = 0;
        return;
    }
    int camlock = (b->aa_mode == 1);
    DWORD elapsed = now - last_update;
    DWORD min_step = camlock ? 4u : 5u;
    if (elapsed < min_step) return;
    /* Short guard (12 ms max) only after larger moves so back-to-back snaps do not
     * double-stack before the game frame processes the mouse packet, without ever
     * freezing smooth micro-tracking. */
    if (last_sent_mag > 4) {
        float dfx = fabsf(g_rcam.fwd.x - last_sent_fwd.x);
        float dfy = fabsf(g_rcam.fwd.y - last_sent_fwd.y);
        float dfz = fabsf(g_rcam.fwd.z - last_sent_fwd.z);
        if ((now - last_sent_at) < 12u && dfx < 1e-6f && dfy < 1e-6f && dfz < 1e-6f) return;
    }
    last_update = now;
    int group = b->aa_bone;
    RECT rc;
    int vw = 0, vh = 0;
    if (g_hwnd && GetClientRect(g_hwnd, &rc)) { vw = rc.right - rc.left; vh = rc.bottom - rc.top; }
    if (vw < 16 || vh < 16) { vw = g_sw; vh = g_sh; }
    RR_AIM_PICK pick = rr_aim_pick(g_render, g_nrender, &g_rcam, vw, vh, b,
                                  locked_addr, locked_id, b->aa_los_on ? aa_clear_path : NULL);
    if (!pick.player) {
        if (now - last_no_target_diag > 2000u) {
            last_no_target_diag = now;
            hklogf("aim: no target vw=%d vh=%d fov=%.1f mode=%d bone=%d fov_px=%d los=%d n=%d",
                   vw, vh, (double)g_rcam.fov, b->aa_mode, b->aa_bone, b->aa_fov_px, b->aa_los_on, g_nrender);
        }
        locked_addr = 0;
        locked_id = 0;
        rr_aim_steer_reset(&g_aim_steer);
        rr_aim_track_reset(&track);
        g_aa_engaged = 0;
        return;
    }
    g_aa_engaged = 1;
    const RR_PLAYER* p = pick.player;
    int switched = (!locked_addr || p->addr != locked_addr || p->id != locked_id || last_group != group);
    if (switched) {
        rr_aim_steer_reset(&g_aim_steer);
        rr_aim_track_reset(&track);
    }
    /* The filter runs on the character origin, which is the one position in the
     * snapshot that does not jump when joint selection changes. */
    rr_aim_track_update(&track, p->pos, (unsigned)snapshot_at);

    int firing = vk_is_down(VK_LBUTTON);
    int eff_smooth = camlock ? 1 : ((b->norecoil_on && firing) ? 1 : b->aa_smooth);
    /* Lead horizon: how stale the snapshot already is, plus the time this
     * controller needs to act on it. Both are measured, neither is a constant. */
    unsigned snap_age = (now >= snapshot_at) ? (unsigned)(now - snapshot_at) : 0u;
    if (snap_age > 120u) snap_age = 120u;
    float latency_s = (float)snap_age * 0.001f + rr_aim_response_s(eff_smooth, camlock);

    RR_V3 aim_point = pick.point;
    RR_V3 led;
    if (rr_aim_track_lead(&track, pick.point, latency_s, &led)) {
        /* A lead that moves the point behind cover is worse than no lead. */
        if (!b->aa_los_on || aa_clear_path(g_rcam.pos, led)) aim_point = led;
    }

    float cam_yaw = 0.0f, cam_pitch = 0.0f;
    float yaw_err = pick.yaw_err, pitch_err = pick.pitch_err;
    if (!rr_aim_camera_angles(&g_rcam, &cam_yaw, &cam_pitch) ||
        !rr_aim_angle_error(&g_rcam, aim_point, &yaw_err, &pitch_err)) {
        last_sent_mag = 0;
        return;
    }

    locked_addr = p->addr;
    locked_id = p->id;
    last_group = group;
    int mx = 0, my = 0;
    RR_AIM_INPUT drive = {0};
    drive.yaw_err = yaw_err;
    drive.pitch_err = pitch_err;
    drive.cam_yaw = cam_yaw;
    drive.cam_pitch = cam_pitch;
    drive.cam_pos = g_rcam.pos;
    drive.point = aim_point;
    drive.latency_s = latency_s;
    drive.smooth = eff_smooth;
    drive.cal = b->aa_aim_cal;
    drive.elapsed_ms = (unsigned)elapsed;
    drive.firing = firing;
    drive.camlock = camlock;
    rr_aim_drive(&g_aim_steer, &drive, &mx, &my);
    /* Book what we just commanded so the recoil loop does not read our own
     * rotation back as a gun kick. */
    rr_aim_residual_commanded(&g_aim_resid, g_aim_steer.last_cmd_yaw, g_aim_steer.last_cmd_pitch);
    int mag = abs(mx) + abs(my);
    if (mag > 0) {
        last_sent_fwd = g_rcam.fwd;
        last_sent_at = now;
        last_sent_mag = mag;
    } else {
        last_sent_mag = 0;
    }
    aa_move_mouse(mx, my);
}

static void recoil_tick(unsigned snapshot_seq) {
    static DWORD last_step_at = 0;
    static int   was_firing = 0;
    (void)snapshot_seq;

    BR_Config* b = br_get();
    if ((!b->rcs_on && !b->norecoil_on) || b->menu_open || !game_focused()) {
        rr_aim_recoil_reset(&g_rcs);
        was_firing = 0;
        return;
    }

    int lmb = vk_is_down(VK_LBUTTON);
    int rmb = vk_is_down(VK_RBUTTON);
    /* ADS-only applies to the legit mode; rage mode holds regardless. */
    int firing = lmb && (b->norecoil_on || !b->rcs_ads_only || rmb);
    if (!firing) {
        rr_aim_recoil_reset(&g_rcs);
        was_firing = 0;
        return;
    }

    DWORD now = timeGetTime();
    if (!was_firing) {
        rr_aim_recoil_reset(&g_rcs);
        g_rcs.fire_start_ms = (unsigned)now;
        last_step_at = now;
        was_firing = 1;
        return;
    }
    DWORD elapsed = now - last_step_at;
    if (elapsed < 2u) return;
    last_step_at = now;

    /* The calibration is the aim loop's, learned from the same camera. Seeding
     * it here keeps recoil working when the aim key was never held this round. */
    rr_aim_cal_seed(&g_aim_steer.cal, b->aa_aim_cal);

    RR_AIM_RECOIL_INPUT in;
    memset(&in, 0, sizeof(in));
    in.resid_yaw = g_aim_resid.primed ? g_aim_resid.resid_yaw : 0.0f;
    in.resid_pitch = g_aim_resid.primed ? g_aim_resid.resid_pitch : 0.0f;
    in.cpr_x = g_aim_steer.cal.cpr_x;
    in.cpr_y = g_aim_steer.cal.cpr_y;
    in.now_ms = (unsigned)now;
    in.elapsed_ms = (unsigned)elapsed;
    in.pitch_pct = b->rcs_pitch;
    in.yaw_pct = b->rcs_yaw;
    in.smooth = b->rcs_smooth;
    in.delay_ms = b->rcs_delay_ms;
    in.rage = b->norecoil_on ? 1 : 0;
    in.rage_strength = b->norecoil_strength;
    in.aim_engaged = g_aa_engaged;

    int mx = 0, my = 0;
    float cmd_yaw = 0.0f, cmd_pitch = 0.0f;
    rr_aim_recoil_step(&g_rcs, &in, &mx, &my, &cmd_yaw, &cmd_pitch);
    if (mx || my) {
        rr_aim_residual_commanded(&g_aim_resid, cmd_yaw, cmd_pitch);
        aa_move_mouse(mx, my);
    }
}

static volatile LONG g_trig_shot_down = 0;

static void triggerbot_release_held(void) {
    if (InterlockedExchange(&g_trig_shot_down, 0) != 0) {
        INPUT in;
        memset(&in, 0, sizeof(in));
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_LEFTUP;
        if (SendInput(1, &in, sizeof(in)) == 0)
            mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    }
}

/* Angular radius a sphere of `radius` metres subtends at `dist` metres. Exact,
 * and independent of FOV and resolution - the old pixel radius of 190/dist was
 * neither, so the same setting behaved differently at every FOV. */
static float trig_subtense(float radius, float dist) {
    if (!(dist > 0.2f) || !isfinite(dist) || !(radius > 0.0f)) return 0.0f;
    if (radius >= dist) return 1.5707963f;
    return asinf(radius / dist);
}

/* Hit radii in metres, from the joint groups the rig actually exposes. These
 * are body proportions, not measured collider sizes: the game's capsule radii
 * are not resolved yet, so a hit here means "the crosshair is within this much
 * of the joint", which is why trig_hitbox_pad exists to tune it. */
#define TRIG_R_HEAD   0.13f
#define TRIG_R_TORSO  0.22f
#define TRIG_R_LIMB   0.09f

static void triggerbot_tick(void) {
    static DWORD shot_down_at = 0;
    static DWORD last_shot_at = 0;
    static DWORD target_enter_at = 0;
    static uint64_t locked_target = 0;

    DWORD now = timeGetTime();
    BR_Config* b = br_get();
    int focused = game_focused();
    if (InterlockedCompareExchange(&g_trig_shot_down, 0, 0) != 0 &&
        (now - shot_down_at >= 22 || !b->trig_on || b->menu_open || !focused)) {
        triggerbot_release_held();
    }

    if (!b->trig_on || b->menu_open || !focused || !g_rcam.valid || g_nrender <= 0) {
        target_enter_at = 0;
        locked_target = 0;
        return;
    }

    int trig_vk = (b->trig_key > 0 && b->trig_key < 255) ? b->trig_key : 0x06;
    int active = b->trig_always_on || vk_is_down(trig_vk);
    if (!active) {
        target_enter_at = 0;
        locked_target = 0;
        return;
    }

    /* Weapon state gates. A press while reloading is a wasted click, and with
     * trig_always_on it used to queue one every burst window. Each gate only
     * applies when its field actually resolved - an unknown is not a "no". */
    RR_WEAPON_STATE ws;
    int have_ws = rr_weapon_state(&ws);
    if (have_ws && b->trig_reload_hold && ws.have_reload && ws.reload_end_ts != 0) {
        target_enter_at = 0;
        return;
    }
    float spread_frac = have_ws ? rr_weapon_spread_fraction(&ws) : -1.0f;
    if (spread_frac >= 0.0f && b->trig_spread_gate < 100) {
        /* Fire only once the gun has settled back toward its own minimum for
         * this stance. Unit-free: 0 is fully settled, 1 is fully bloomed. */
        float gate = (float)b->trig_spread_gate / 100.0f;
        if (spread_frac > gate) {
            target_enter_at = 0;
            return;
        }
    }

    float max_dist = (float)b->trig_max_dist;
    /* Padding scales the angular radius rather than adding pixels, so it means
     * the same thing at every distance. */
    float pad = 1.0f + (float)b->trig_hitbox_pad / 100.0f;
    if (pad < 0.2f) pad = 0.2f;

    int on_target = 0;
    uint64_t hit_addr = 0;
    float best_margin = -1.0f;
    for (int i = 0; i < g_nrender; ++i) {
        const RR_PLAYER* p = &g_render[i];
        if (!p->valid || p->local || p->is_loot || p->is_vehicle || (!b->aa_target_dead && p->dead)) continue;
        if (br_friend_match_player(p, NULL, NULL)) continue;
        if (!rr_relationship_allowed(p->relationships, b->aa_target_clan, b->aa_target_police)) continue;
        if (max_dist > 0.0f && p->dist > max_dist) continue;
        if (!isfinite(p->dist) || p->dist < 0.1f) continue;

        /* Candidate points, each with the radius that belongs to it. Ordered
         * head first so a head hit wins the margin comparison on ties. */
        RR_V3 pts[RR_MAX_BONES + 2];
        float radii[RR_MAX_BONES + 2];
        int n = 0;

        RR_V3 top = p->head;
        if (p->inveh && !p->mesh_bones) { top.x = p->pos.x; top.y = p->pos.y + 1.25f; top.z = p->pos.z; }
        if (isfinite(top.x) && isfinite(top.y) && isfinite(top.z)) {
            pts[n] = top; radii[n] = TRIG_R_HEAD; ++n;
        }
        if (p->nbones > 0) {
            int limit = p->nbones < RR_MAX_BONES ? p->nbones : RR_MAX_BONES;
            for (int k = 0; k < limit && n < (int)(sizeof(radii) / sizeof(radii[0])); ++k) {
                RR_V3 bp = { p->bone[k][0], p->bone[k][1], p->bone[k][2] };
                if (!isfinite(bp.x) || !isfinite(bp.y) || !isfinite(bp.z)) continue;
                pts[n] = bp;
                radii[n] = rr_rig_is_body_joint(k) ? TRIG_R_TORSO : TRIG_R_LIMB;
                ++n;
            }
        }
        if (n == 0 && isfinite(p->pos.x)) {
            RR_V3 mid = { p->pos.x, p->pos.y + 0.95f, p->pos.z };
            pts[n] = mid; radii[n] = TRIG_R_TORSO; ++n;
        }

        for (int k = 0; k < n; ++k) {
            float ye = 0.0f, pe = 0.0f;
            if (!rr_aim_angle_error(&g_rcam, pts[k], &ye, &pe)) continue;
            float off = sqrtf(ye * ye + pe * pe);
            if (!isfinite(off)) continue;
            float r = trig_subtense(radii[k], p->dist) * pad;
            if (r <= 0.0f || off > r) continue;
            /* Margin is how far inside the hit cone the crosshair sits,
             * normalised, so a solid centre-mass hit outranks a grazing one on
             * a nearer target. */
            float margin = 1.0f - off / r;
            if (margin <= best_margin) continue;
            if (b->trig_los_on) {
                if (rr_los_check(g_rcam.pos, pts[k]) == RR_LOS_BLOCKED) continue;
                if (!aa_clear_path(g_rcam.pos, pts[k])) continue;
            }
            best_margin = margin;
            on_target = 1;
            hit_addr = p->addr;
        }
    }

    if (!on_target) {
        target_enter_at = 0;
        locked_target = 0;
        return;
    }

    /* Switching targets restarts the delay: the reaction time belongs to the
     * target you acquired, not to whoever happened to cross the crosshair. */
    if (hit_addr != locked_target) {
        locked_target = hit_addr;
        target_enter_at = now;
    }
    if (!target_enter_at) target_enter_at = now;
    DWORD delay = (DWORD)(b->trig_delay_ms >= 0 ? b->trig_delay_ms : 0);
    DWORD burst = (DWORD)(b->trig_burst_ms >= 20 ? b->trig_burst_ms : 55);
    /* The game's own fire state is a better cadence source than a wall clock:
     * while it reports firing, the weapon has already accepted the input. */
    if (have_ws && ws.have_fire && ws.firing) return;
    if (now - target_enter_at >= delay && now - last_shot_at >= burst &&
        InterlockedCompareExchange(&g_trig_shot_down, 0, 0) == 0) {
        INPUT in;
        memset(&in, 0, sizeof(in));
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        if (SendInput(1, &in, sizeof(in)) == 0)
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
        InterlockedExchange(&g_trig_shot_down, 1);
        shot_down_at = now;
        last_shot_at = now;
    }
}

/* A snapshot older than this is not drawn. 220 ms is well past the reader's
 * normal period and well short of anything a person reads as a freeze, and it
 * sits under the 450 ms the aim loop already refuses to act on. */
#define RR_SNAPSHOT_STALE_MS 220u

static void misc_tick(void) {
    static int last_fps_boost = -1;
    static uint32_t boosted_pid = 0;
    static DWORD last_check_ms = 0;

    DWORD now = timeGetTime();
    if (last_fps_boost != -1 && (now - last_check_ms) < 250u) return;
    last_check_ms = now;

    BR_Config* b = br_get();

    if (b->fps_boost_on != last_fps_boost || (b->fps_boost_on && g_rr_pid != boosted_pid)) {
        last_fps_boost = b->fps_boost_on;
        boosted_pid = g_rr_pid;
        SetPriorityClass(GetCurrentProcess(), b->fps_boost_on ? ABOVE_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
        SetThreadPriority(GetCurrentThread(), b->fps_boost_on ? THREAD_PRIORITY_ABOVE_NORMAL : THREAD_PRIORITY_NORMAL);
        if (g_rr_pid) {
            HANDLE hProc = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, g_rr_pid);
            if (hProc) {
                SetPriorityClass(hProc, b->fps_boost_on ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
                SetProcessPriorityBoost(hProc, FALSE);
                CloseHandle(hProc);
            }
        }
    }
}

/* Threads. */

/* Demo. */

/* Deterministic synthetic players: six targets spread in front of a camera at
 * eye height looking down +Z. Positions rotate slowly so the frame is alive
 * and any projection mistake is obvious (boxes would slide together). */
static int demo_snapshot(RR_PLAYER* out, int max, RR_CAMERA* cam) {
    static const char* names[] = { "PLAYER ONE", "PLAYER TWO", "PLAYER THREE",
                                   "PLAYER FOUR", "PLAYER FIVE", "PLAYER SIX" };
    if (!out || max <= 0) return 0;

    memset(cam, 0, sizeof(*cam));
    cam->pos.x = 0.0f; cam->pos.y = 1.7f; cam->pos.z = 0.0f;
    cam->fwd.x = 0.0f; cam->fwd.y = -0.02f; cam->fwd.z = 1.0f;
    cam->rot.w = 1.0f;
    cam->fov = 70.0f;
    cam->valid = 1;

    static DWORD t0 = 0;
    if (!t0) t0 = GetTickCount();
    float t = (float)(GetTickCount() - t0) * 0.0004f;

    int n = max < 7 ? max : 7;
    for (int i = 0; i < n; i++) {
        RR_PLAYER* p = &out[i];
        memset(p, 0, sizeof(*p));
        float a = t + (float)i * 1.0472f;
        float dist = 9.0f + (float)i * 6.0f;
        p->addr = 0x1000 + (uint64_t)i;
        p->id = 100 + i;
        p->pos.x = sinf(a) * dist * 0.55f;
        p->pos.y = 0.0f;
        p->pos.z = cosf(a) * dist + 6.0f;
        p->head = p->pos;
        p->head.y += 1.8f;
        float dx = p->pos.x - cam->pos.x, dy = p->pos.y - cam->pos.y, dz = p->pos.z - cam->pos.z;
        p->dist = sqrtf(dx * dx + dy * dy + dz * dz);
        p->dead = (i == 4);
        p->health = p->dead ? 0 : (100 - (i * 17) % 65);
        p->max_health = 100;
        p->armor = (i % 2 == 0) ? 1 : 0;
        p->crouch = (i == 3) ? 1 : 0;
        if (i == 6) { p->local = RR_LOCAL_CONFIRMED; p->pos = (RR_V3){0}; }
        if (i == 1 || i == 3) p->relationships |= RR_REL_CLAN;
        if (i == 2 || i == 3) p->relationships |= RR_REL_POLICE;
        snprintf(p->role, sizeof(p->role), "%s", (i == 2 || i == 3) ? "cop" : (i == 5 ? "civilian" : "robber"));
        snprintf(p->weapon, sizeof(p->weapon), "%s", i % 2 ? "dp9_m1" : "ar15_m1");
        p->valid = 1;
        snprintf(p->name, sizeof(p->name), "%s", names[i % 6]);
    }
    return n;
}
/* Exit the overlay without requesting driver unload.
 * rr_drv_close() unmaps this client's shared-memory view only; the mapped
 * driver remains resident until reboot.
 */
static void overlay_exit(int code) {
    InterlockedExchange(&g_quit, 1);
    if (g_hwnd && IsWindow(g_hwnd)) {
        PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
        return;
    }
    br_config_save();
    rr_drv_close();
    ExitProcess((UINT)code);
}

static DWORD WINAPI ReadThread(LPVOID p) {
    (void)p;
    timeBeginPeriod(1);
    HANDLE tick_timer = NULL;
    int tick = 0;
    int dead_ticks = 0;
    int game_gone = 0;
    /* Measure snapshot construction separately from time since publication.
     * g_snapshot_at is stamped after sampling, so a fresh publication can still
     * contain data that took a long time to collect.
     */
    DWORD snap_started = 0, rate_t0 = 0, last_snap_ms = 0;
    int rate_n = 0, last_hz = 0;
    /* The snapshot grew with the skinned mesh; keeping two full player arrays
       on this thread's 1 MiB stack leaves too little room for rig traversal. */
    static RR_PLAYER tmp[RR_MAX_PLAYERS];
    for (;;) {
        /* The game can start after the overlay, or restart mid-session: keep
         * trying to attach so the tool recovers instead of reporting a
         * permanent "game not found". */
        if (!g_demo && g_rr_pid == 0) {
            if (rr_drv_open()) rr_attach(GAME_EXE);
            if (g_rr_pid) {
                br_get()->telem_game_pid = (int)g_rr_pid;
                game_init();
            } else {
                br_get()->telem_game_pid = 0;
                Sleep(200);
                continue;
            }
        }
        if (InterlockedCompareExchange(&g_quit, 0, 0)) break;

        /* --demo: the same snapshot the game produces, generated locally.
         * It exercises projection, culling, box/name/distance drawing and the
         * menu bridge without a driver, a game or an anchor. */
        if (g_demo) {
            RR_CAMERA cam;
            int n = demo_snapshot(tmp, RR_MAX_PLAYERS, &cam);
            EnterCriticalSection(&g_cs);
            int back = g_front ^ 1;
            memcpy(g_buf[back], tmp, sizeof(RR_PLAYER) * (size_t)n);
            g_nbuf[back] = n;
            g_cam[back] = cam;
            g_front = back;
            ++g_snapshot_seq;
            g_snapshot_at = timeGetTime();
            LeaveCriticalSection(&g_cs);
            InterlockedExchange(&g_game_ok, 1);
            Sleep(16);
            continue;
        }
        RR_CAMERA cam;
        memset(&cam, 0, sizeof(cam));
        int n = 0;
        snap_started = timeGetTime();
        __try {
            n = game_snapshot(tmp, RR_MAX_PLAYERS, &cam);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            hklogf("exception in game_snapshot");
            n = 0;
        }
        {
            DWORD finished = timeGetTime();
            last_snap_ms = finished - snap_started;
            if (!rate_t0) rate_t0 = finished;
            ++rate_n;
            if (finished - rate_t0 >= 1000) {
                last_hz = (int)((rate_n * 1000u) / (finished - rate_t0));
                rate_n = 0;
                rate_t0 = finished;
            }
        }

        /* Retry discovery when snapshots are empty or the world anchor is missing.
         * A nonzero entry count alone does not establish that discovery succeeded.
         */
        /* Retry after 40 empty/missing-world iterations. Elapsed time depends on
         * the actual reader cadence.
         */
        /* Reattach after a failed initialization or a process restart. */
        if (InterlockedExchange(&g_rescan_now, 0) && !game_discovery_active()) {
            game_init();
            n = game_snapshot(tmp, RR_MAX_PLAYERS, &cam);
        }
        /* Check the image signature for attachment liveness. Three failed checks
         * trigger reattachment while tolerating a brief read failure.
         */
        if ((tick % 20) == 0 && g_rr_pid) {
            uint8_t mz[2];
            uint64_t img = rr_image_base();
            if (img && rr_read(img, mz, sizeof(mz))) {
                dead_ticks = 0;
            } else if (++dead_ticks >= 3) {
                dead_ticks = 0;
                uint32_t old_pid = g_rr_pid;
                hklogf("target process lost - checking if game is still running");
                game_reattach_reset();
                if (rr_attach(g_exe)) {
                    hklogf("re-attached to pid %u", g_rr_pid);
                    game_init();
                    n = game_snapshot(tmp, RR_MAX_PLAYERS, &cam);
                } else if (rr_process_visible(old_pid) == 0) {
                    hklogf("target process '%s' (pid %u) closed - shutting down", g_exe, (unsigned)old_pid);
                    overlay_exit(0);
                } else {
                    g_rr_pid = 0;
                }
            }
        }
        /* Close after two successful process snapshots omit the game. Enumeration
         * errors are handled separately so they do not count as confirmed exits.
         */
        if ((tick % 60) == 0 && g_rr_pid) {
            if (rr_process_visible(g_rr_pid) == 0 && !rr_attach(g_exe)) {
                if (++game_gone >= 2) {
                    hklogf("target pid %u exited - shutting down", (unsigned)g_rr_pid);
                    overlay_exit(0);
                }
            } else {
                game_gone = 0;
            }
        }
        if (!game_discovery_active() && (tick % 10) == 0 &&
            (n == 0 || game_world_addr() == 0)) {
            game_init();
            n = game_snapshot(tmp, RR_MAX_PLAYERS, &cam);
        }

        EnterCriticalSection(&g_cs);
        int back = g_front ^ 1;
        memcpy(g_buf[back], tmp, sizeof(RR_PLAYER) * (size_t)n);
        g_nbuf[back] = n;
        g_cam[back] = cam;
        g_front = back;
        ++g_snapshot_seq;
        g_snapshot_at = timeGetTime();
        LeaveCriticalSection(&g_cs);

        InterlockedExchange(&g_game_ok, n > 0);
        if ((tick % 3000) == 0) {
            char dpath[MAX_PATH];
            GetModuleFileNameA(NULL, dpath, MAX_PATH);
            char* dslash = strrchr(dpath, 0x5C);
            if (dslash) *(dslash + 1) = 0;
            strncat(dpath, "status.log", MAX_PATH - strlen(dpath) - 1);
            FILE* df = fopen(dpath, "a");
            if (df) {
                char stx[192];
                game_status(stx, sizeof(stx));
                fprintf(df, "%lu pid=%lu n=%d inst=%d world=%llX snap=%lums hz=%d status=[%s]\n",
                        (unsigned long)GetTickCount(), (unsigned long)GetCurrentProcessId(), n, game_instance_mode(),
                        (unsigned long long)game_world_addr(), (unsigned long)last_snap_ms, last_hz, stx);
                fclose(df);
            }
        }
        if (n > 0 && !br_get()->menu_open) g_show_footer = 0;   /* it was only a probe aid */
        if ((tick % 250) == 0) {
            char st[192];
            game_status(st, sizeof(st));
            EnterCriticalSection(&g_cs);
            snprintf(g_status, sizeof(g_status), "%s players=%d", st, n);
            LeaveCriticalSection(&g_cs);
            BR_Config* b = br_get();
            b->telem_game_pid = (int)g_rr_pid;
        }
        tick++;

        /* 120 Hz while in a match is ample for aim corrections; the old 240 Hz
         * cadence quadrupled snapshot copies and IOCTLs for no visible gain. */
        {
            BR_Config* cfg = br_get();
            int active = (n > 0) && (cfg->enabled || cfg->aa_on || cfg->trig_on || cfg->radar_on);
            LONGLONG wait_100ns = active ? -60000LL : -330000LL; /* ~6 ms active (~166 Hz) / 33 ms idle */
            if (!tick_timer) {
                tick_timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /*HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
                if (!tick_timer) tick_timer = CreateWaitableTimerW(NULL, TRUE, NULL);
            }
            if (tick_timer) {
                LARGE_INTEGER due;
                due.QuadPart = wait_100ns;
                SetWaitableTimer(tick_timer, &due, 0, NULL, NULL, FALSE);
                WaitForSingleObject(tick_timer, active ? 10 : 40);
            } else {
                Sleep(active ? 6 : 33);
            }
        }
    }
    if (tick_timer) CloseHandle(tick_timer);
    timeEndPeriod(1);
    return 0;
}

static unsigned g_render_seq = 0;

#define BR_MAX_NOTIFY 5

typedef struct {
    char  text[72];
    DWORD t0;
    int   duration_ms;
    int   kind;
} BR_NOTIFY_SLOT;

static CRITICAL_SECTION g_notify_cs;
static INIT_ONCE        g_notify_once = INIT_ONCE_STATIC_INIT;
static BR_NOTIFY_SLOT   g_notifies[BR_MAX_NOTIFY];
static int              g_notify_count = 0;

static BOOL CALLBACK notify_init_cb(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&g_notify_cs);
    return TRUE;
}

static void notify_push_ex(const char* text, int kind, int duration_ms) {
    if (!text || !text[0]) return;
    InitOnceExecuteOnce(&g_notify_once, notify_init_cb, NULL, NULL);
    EnterCriticalSection(&g_notify_cs);
    if (g_notify_count >= BR_MAX_NOTIFY) {
        memmove(&g_notifies[0], &g_notifies[1], sizeof(BR_NOTIFY_SLOT) * (size_t)(BR_MAX_NOTIFY - 1));
        g_notify_count = BR_MAX_NOTIFY - 1;
    }
    BR_NOTIFY_SLOT* slot = &g_notifies[g_notify_count++];
    snprintf(slot->text, sizeof(slot->text), "%s", text);
    slot->t0 = timeGetTime();
    slot->duration_ms = duration_ms > 200 ? duration_ms : 2100;
    slot->kind = kind;
    LeaveCriticalSection(&g_notify_cs);
    if (g_hwnd && IsWindow(g_hwnd)) PostMessageA(g_hwnd, WM_NULL, 0, 0);
}

void br_notify_push(const char* text, int kind) {
    notify_push_ex(text, kind, 2100);
}

static int collect_active_notifies(DWORD now, BR_OverlayNotify* out, int cap,
                                   int* out_animating, uint64_t* out_sig) {
    InitOnceExecuteOnce(&g_notify_once, notify_init_cb, NULL, NULL);
    EnterCriticalSection(&g_notify_cs);
    int keep = 0, animating = 0;
    uint64_t h = 1469598103934665603ULL;
    for (int i = 0; i < g_notify_count; ++i) {
        DWORD diff = now - g_notifies[i].t0;
        int dur = g_notifies[i].duration_ms;
        if (diff >= (DWORD)dur) continue;
        g_notifies[keep] = g_notifies[i];
        int el = (int)diff;
        int fade_start = dur > 360 ? (dur - 360) : (dur / 2);
        int bucket;
        if (el < 220) { bucket = 1 + (el / 16); animating = 1; }
        else if (el < fade_start) { bucket = 1000; }
        else { bucket = 2000 + ((el - fade_start) / 16); animating = 1; }
        h ^= (uint64_t)g_notifies[keep].kind; h *= 1099511628211ULL;
        h ^= (uint64_t)bucket; h *= 1099511628211ULL;
        for (const char* p = g_notifies[keep].text; *p; ++p) {
            h ^= (uint64_t)(unsigned char)*p; h *= 1099511628211ULL;
        }
        if (out && keep < cap) {
            snprintf(out[keep].text, sizeof(out[keep].text), "%s", g_notifies[keep].text);
            out[keep].elapsed_ms = el;
            out[keep].duration_ms = dur;
            out[keep].kind = g_notifies[keep].kind;
        }
        keep++;
    }
    g_notify_count = keep;
    LeaveCriticalSection(&g_notify_cs);
    if (out_animating) *out_animating = animating;
    if (out_sig) *out_sig = h;
    return keep < cap ? keep : cap;
}

static int notifies_animating_now(DWORD now) {
    int anim = 0;
    (void)collect_active_notifies(now, NULL, 0, &anim, NULL);
    return anim;
}

static int   g_inject_notify_armed   = 0;
static int   g_inject_notify_started = 0;

static void update_inject_notify_state(int should, DWORD now) {
    (void)now;
    if (!g_inject_notify_armed && br_menu_ready()) {
        g_inject_notify_armed = 1;
    }
    if (g_inject_notify_armed && !g_inject_notify_started && should) {
        g_inject_notify_started = 1;
        notify_push_ex("Menu successfuly Injectet :)", 0, 4000);
    }
}

/* Hash the exact data that render_overlay_frame() consumes so UI-thread camera
 * refreshes and player updates stay synchronized with redraw decisions. */
static uint64_t paint_signature(const RR_PLAYER* players, int count, const RR_CAMERA* cam,
                                int should, uint64_t notify_sig) {
    uint64_t h = 1469598103934665603ULL;
#define MIX(v)  do { h ^= (uint64_t)(v); h *= 1099511628211ULL; } while (0)
#define QF(v, s) ((uint64_t)((int)((v) * (s))) & 0xFFFFFFFFULL)

    int n = count > 64 ? 64 : count;
    MIX(n);
    for (int i = 0; i < n; ++i) {
        const RR_PLAYER* p = &players[i];
        MIX(p->id);
        MIX(p->dead);
        MIX(p->inveh);
        MIX(p->hidden_in_object);
        MIX(QF(p->pos.x, 100.0f));
        MIX(QF(p->pos.y, 100.0f));
        MIX(QF(p->pos.z, 100.0f));
        MIX(QF(p->head.y, 100.0f));
    }
    if (cam && cam->valid) {
        MIX(1);
        MIX(QF(cam->pos.x, 200.0f));
        MIX(QF(cam->pos.y, 200.0f));
        MIX(QF(cam->pos.z, 200.0f));
        MIX(QF(cam->fwd.x, 2000.0f));
        MIX(QF(cam->fwd.y, 2000.0f));
        MIX(QF(cam->fwd.z, 2000.0f));
        MIX(QF(cam->fov, 20.0f));
    } else {
        MIX(0);
    }

    BR_Config* b = br_get();
    for (size_t i = 0; i < sizeof(g_cfg_ints) / sizeof(g_cfg_ints[0]); ++i) {
        MIX(*(const int*)((const char*)b + g_cfg_ints[i].offset));
    }
    MIX(b->menu_open);
    MIX(br_menu_ready());
    MIX(notify_sig);
    MIX(g_nv_hooked);
    MIX(g_show_footer);
    if (g_show_footer) {
        for (const char* s = g_status; *s; ++s) MIX((unsigned char)*s);
    }
    MIX(should);
    for (int i = 0; i < BR_COLOR_COUNT; ++i) {
        MIX(b->color[i].rgb[0]); MIX(b->color[i].rgb[1]); MIX(b->color[i].rgb[2]);
    }
    MIX(br_friends_gen());
#undef QF
#undef MIX
    return h;
}

static int camera_effectively_same(const RR_CAMERA* a, const RR_CAMERA* b) {
    if (a->valid != b->valid) return 0;
    if (!a->valid) return 1;
    if (a->model_source != b->model_source) return 0;
    return fabsf(a->pos.x - b->pos.x) < 1e-4f &&
           fabsf(a->pos.y - b->pos.y) < 1e-4f &&
           fabsf(a->pos.z - b->pos.z) < 1e-4f &&
           fabsf(a->fwd.x - b->fwd.x) < 1e-4f &&
           fabsf(a->fwd.y - b->fwd.y) < 1e-4f &&
           fabsf(a->fwd.z - b->fwd.z) < 1e-4f &&
           fabsf(a->fov - b->fov) < 1e-3f;
}
#ifndef WDA_NONE
#define WDA_NONE 0x00000000
#endif
#ifndef WDA_MONITOR
#define WDA_MONITOR 0x00000001
#endif
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

static int g_last_streamproof = -1;

static void sync_overlay_streamproof(void) {
    if (!g_hwnd) return;
    int want = br_get()->streamproof ? 1 : 0;
    if (want == g_last_streamproof) return;
    DWORD aff = want ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    if (!SetWindowDisplayAffinity(g_hwnd, aff) && want) {
        SetWindowDisplayAffinity(g_hwnd, WDA_MONITOR);
    }
    g_last_streamproof = want;
}

static int KeyPressedId(int vk, int id, int* was) {
    int down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    int hit = down && !*was;
    if (!down && *was && id > 0) hk_release(id);
    *was = down;
    return hit;
}

static int camera_jumped(const RR_CAMERA* a, const RR_CAMERA* b) {
    if (!a->valid || !b->valid) return 1;
    if (a->model_source != b->model_source) return 1;
    float dx = a->pos.x - b->pos.x;
    float dy = a->pos.y - b->pos.y;
    float dz = a->pos.z - b->pos.z;
    float d2 = dx * dx + dy * dy + dz * dz;
    return !isfinite(d2) || d2 > 225.0f;
}

static DWORD WINAPI RenderThread(LPVOID p) {
    (void)p;
    timeBeginPeriod(1);
    int k_menu = 0, k_quit = 0;
    int k_binds[sizeof(g_hk_binds) / sizeof(g_hk_binds[0])] = {0};
    unsigned last_copied_seq = 0;
    HANDLE render_timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /*HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
    if (!render_timer) render_timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    if (render_timer) {
        LARGE_INTEGER due;
        due.QuadPart = -15000; /* 1.5 ms */
        SetWaitableTimer(render_timer, &due, 2, NULL, NULL, FALSE);
    }
    for (;;) {
        if (InterlockedCompareExchange(&g_quit, 0, 0)) break;

        BR_Config* b = br_get();
        int menu_vk = (b->kb_menu > 0 && b->kb_menu < 255) ? b->kb_menu : VK_RSHIFT;
        if (KeyPressedId(menu_vk, 1, &k_menu)) hk_deliver(1, "poll");
        if (b->kb_quit > 0 && b->kb_quit < 255) {
            if (KeyPressedId(b->kb_quit, 3, &k_quit)) { hk_deliver(3, "poll"); break; }
        } else {
            k_quit = 0;
        }
        int menu_focus = menu_window_focused();
        for (size_t i = 0; i < sizeof(g_hk_binds) / sizeof(g_hk_binds[0]); ++i) {
            int bvk = *(const int*)((const char*)b + g_hk_binds[i].kb_off);
            if (bvk > 0 && bvk < 255 && !menu_focus) {
                if (KeyPressedId(bvk, g_hk_binds[i].id, &k_binds[i])) {
                    hk_deliver(g_hk_binds[i].id, "poll");
                }
            } else {
                k_binds[i] = 0;
            }
        }
        int need_live_ticks = b->aa_on || b->trig_on || b->norecoil_on || b->rcs_on;

        /* publish a render snapshot only when a new snapshot arrived */
        EnterCriticalSection(&g_cs);
        unsigned snapshot_seq = g_snapshot_seq;
        DWORD snapshot_at = g_snapshot_at;
        RR_CAMERA snap_cam = g_cam[g_front];
        if (snapshot_seq != last_copied_seq) {
            int count = g_nbuf[g_front];
            if (count < 0) count = 0;
            if (count > RR_MAX_PLAYERS) count = RR_MAX_PLAYERS;
            g_nrender = count;
            if (count > 0) memcpy(g_render, g_buf[g_front], sizeof(RR_PLAYER) * (size_t)count);
            if (!need_live_ticks || g_demo || !snap_cam.valid || camera_jumped(&g_rcam, &snap_cam)) {
                g_rcam = snap_cam;
            }
            g_render_seq = snapshot_seq;
            last_copied_seq = snapshot_seq;
        } else if (!g_rcam.valid && snap_cam.valid) {
            g_rcam = snap_cam;
        }
        g_status[sizeof(g_status) - 1] = 0;
        LeaveCriticalSection(&g_cs);

        /* Refresh worker camera only when combat ticks consume g_rcam;
         * the overlay thread samples its own render camera directly before drawing. */
        if (!g_demo && need_live_ticks && g_rcam.valid) {
            RR_CAMERA live_cam = g_rcam;
            if (game_refresh_render_camera(&live_cam)) {
                EnterCriticalSection(&g_cs);
                g_rcam = live_cam;
                LeaveCriticalSection(&g_cs);
            } else if (snap_cam.valid && camera_jumped(&g_rcam, &snap_cam)) {
                EnterCriticalSection(&g_cs);
                g_rcam = snap_cam;
                LeaveCriticalSection(&g_cs);
            }
        }

        /* Demo mode must not generate mouse input from synthetic targets. */
        if (!g_demo) {
            __try {
                misc_tick();
                /* One camera observation per pass, booked before either loop
                 * commands anything against it. */
                aim_frame_begin();
                rr_no_spread_tick(br_get()->no_spread_on);
                aa_tick(snapshot_seq, snapshot_at);
                recoil_tick(snapshot_seq);
                triggerbot_tick();
            } __except (EXCEPTION_EXECUTE_HANDLER) {
                hklogf("exception in tick workers");
            }
        }

        int combat_active = !g_demo && g_nrender > 0 && (need_live_ticks || InterlockedCompareExchange(&g_trig_shot_down, 0, 0) != 0);
        if (combat_active && render_timer) {
            LARGE_INTEGER due;
            due.QuadPart = -50000LL; /* ~5 ms (200 Hz) for crisp aim/trigger tracking */
            SetWaitableTimer(render_timer, &due, 0, NULL, NULL, FALSE);
            WaitForSingleObject(render_timer, 8);
        } else {
            /* ESP only: redraw at roughly display rate, not at reader rate. */
            Sleep(g_nrender > 0 ? 16 : 35);
        }
    }
    triggerbot_release_held();
    if (render_timer) CloseHandle(render_timer);
    timeEndPeriod(1);
    return 0;
}

/* Window. */

/* Direct VBlank-synced overlay frame renderer running on the UI/D3D thread
 * to avoid PostMessage -> InvalidateRect -> WM_PAINT queuing latency. */
static int render_overlay_frame(HWND h, int force_redraw) {
    static RR_PLAYER paint_players[RR_MAX_PLAYERS];
    static RR_CAMERA paint_camera;
    static RR_CAMERA prev_drawn_cam;
    static unsigned paint_seq = 0;
    static unsigned drawn_seq = 0;
    static int paint_count = 0;
    static uint64_t last_sig = 0;
    static DWORD last_draw_ms = 0;
    static int last_should = -1;
    static int gpu_warned = 0;

    RECT rc;
    if (!GetClientRect(h, &rc)) return 0;
    int vw = rc.right - rc.left, vh = rc.bottom - rc.top;
    if (vw <= 0 || vh <= 0) return 0;

    if (!gpu_ready() && !gpu_init(h, vw, vh)) {
        if (!gpu_warned) {
            gpu_warned = 1;
            MessageBoxA(NULL, "GPU backend unavailable (D3D11/DComp)", "RobRunESP", 0);
        }
        return 0;
    }
    gpu_size(vw, vh);

    if (!force_redraw && !gpu_frame_ready()) return 0;

    int should = overlay_should_render();
    if (!g_demo) br_set_game_state(g_game_window, should);
    int retry = (int)InterlockedCompareExchange(&g_present_retry, 0, 0);
    if (!g_demo && should && last_should <= 0) {
        sync_game_window();
    }
    if (!should && last_should == 0 && !force_redraw && !retry) {
        sync_overlay_visibility(h, 0);
        return 0;
    }

    if (!g_demo && !should) {
        /* Focus left the game (Desktop/another window) or game minimized: clear backbuffer
         * once so no ghost ESP remains, then hide overlay window immediately. */
        int ok_clr = 0;
        __try {
            gpu_begin();
            ok_clr = gpu_present();
            InterlockedExchange(&g_present_retry, !ok_clr);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            InterlockedExchange(&g_present_retry, 1);
            ok_clr = 0;
        }
        if (ok_clr) {
            last_should = 0;
            last_draw_ms = timeGetTime();
        }
        sync_overlay_visibility(h, 0);
        return ok_clr;
    }

    EnterCriticalSection(&g_cs);
    unsigned snap_seq = g_snapshot_seq;
    DWORD snap_at = g_snapshot_at;
    if (snap_seq != paint_seq) {
        paint_count = g_nbuf[g_front];
        if (paint_count < 0) paint_count = 0;
        if (paint_count > RR_MAX_PLAYERS) paint_count = RR_MAX_PLAYERS;
        if (paint_count > 0) memcpy(paint_players, g_buf[g_front], sizeof(RR_PLAYER) * (size_t)paint_count);
        if (g_demo || !paint_camera.valid || camera_jumped(&paint_camera, &g_cam[g_front])) {
            paint_camera = g_cam[g_front];
        }
        paint_seq = snap_seq;
    }
    /* The camera below is refreshed live every frame while these joints are
     * whatever the last snapshot left behind. Once the reader stalls, drawing
     * stale world points against a moving camera is what produces the frozen
     * skeleton stretched across the screen, so the roster is dropped rather
     * than redrawn. The camera keeps updating: the crosshair and the FOV ring
     * are not snapshot data and stay correct. */
    if (!g_demo) {
        DWORD snap_age = (timeGetTime() >= snap_at) ? (timeGetTime() - snap_at) : 0u;
        if (snap_at == 0u || snap_age > RR_SNAPSHOT_STALE_MS) paint_count = 0;
    }
    /* Anything whose joints no longer describe a person is dropped on its own,
     * so one bad entity cannot take the rest of the overlay with it. */
    for (int gi = 0; gi < paint_count; ++gi) {
        if (!paint_players[gi].is_vehicle && !paint_players[gi].is_loot &&
            !rr_player_geometry_sane(&paint_players[gi])) {
            paint_players[gi].valid = 0;
            paint_players[gi].nbones = 0;
            paint_players[gi].cham_valid = 0;
        }
    }
    if (!paint_camera.valid && g_rcam.valid) paint_camera = g_rcam;
    RR_CAMERA snap_cam_fallback = g_cam[g_front];
    LeaveCriticalSection(&g_cs);

    if (!g_demo && should) {
        RR_CAMERA fresh = paint_camera;
        if (game_refresh_render_camera(&fresh)) {
            paint_camera = fresh;
        } else if (snap_cam_fallback.valid) {
            paint_camera = snap_cam_fallback;
        }
    }

    DWORD now = timeGetTime();
    update_inject_notify_state(should, now);
    BR_OverlayNotify notify_items[BR_MAX_NOTIFY];
    uint64_t notify_sig = 0;
    int notify_count = collect_active_notifies(now, notify_items, BR_MAX_NOTIFY, NULL, &notify_sig);
    uint64_t sig = paint_signature(paint_players, paint_count, &paint_camera, should, notify_sig);
    int cam_changed = !camera_effectively_same(&paint_camera, &prev_drawn_cam);
    int seq_changed = (paint_seq != drawn_seq);

    if (!force_redraw && !retry && should == last_should && !cam_changed && !seq_changed &&
        sig == last_sig && (now - last_draw_ms) < (should && paint_count > 0 ? 50u : 500u)) {
        return 0;
    }

    sync_overlay_visibility(h, should);
    int ok = 0;
    __try {
        gpu_begin();
        if (should) {
            __try { draw_esp(paint_players, paint_count, &paint_camera, vw, vh); }
            __except (EXCEPTION_EXECUTE_HANDLER) { hklogf("exception in draw_esp"); }

            if (notify_count > 0) {
                draw_overlay_notifies(vw, vh, notify_items, notify_count);
            }

            /* footer: state, so an empty screen says *why* it is empty */
            if (g_show_footer) {
                gpu_font(13.0f);
                char line[300];
                const char* hook_tag = g_demo ? "DEMO" :
                    (br_get()->nv_overlay_hook ? (g_nv_hooked ? "NV HOOK" : "NV WAIT") : "STD");
                snprintf(line, sizeof(line), "ROB RUN [%s]  %s", hook_tag, g_status);
                r_text(12.0f, (float)vh - 18.0f, line, RARGB(170, 170, 170, 170),
                       RT_LEFT | RT_OUTLINE);
            }
        }
        ok = gpu_present();
        InterlockedExchange(&g_present_retry, !ok);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        hklogf("exception in paint");
        InterlockedExchange(&g_present_retry, 1);
        ok = 0;
    }

    if (ok) {
        prev_drawn_cam = paint_camera;
        drawn_seq = paint_seq;
        last_sig = sig;
        last_should = should;
        last_draw_ms = now;
    }
    return ok;
}

static LRESULT CALLBACK OverlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    (void)l;
    switch (m) {
    case WM_TIMER:
        if (w == 18 && !g_demo) {
            static int timer_game_gone = 0;
            static DWORD last_exit_check = 0;
            DWORD tnow = GetTickCount();
            if (tnow - last_exit_check >= 500u) {
                last_exit_check = tnow;
                if (g_rr_pid && rr_process_visible(g_rr_pid) == 0 && !rr_attach(g_exe)) {
                    if (++timer_game_gone >= 2) {
                        hklogf("target process '%s' closed (timer) - shutting down", g_exe);
                        overlay_exit(0);
                    }
                } else {
                    timer_game_gone = 0;
                }
            }
            sync_game_window();
        }
        return 0;
    case WM_CLOSE:
        InterlockedExchange(&g_quit, 1);
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_ACTIVATE:
    case WM_SETFOCUS:
        /* Request discovery when focus returns so changed world/camera pointers
         * can be checked again.
         */
        InterlockedExchange(&g_rescan_now, 1);
        return 0;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_APP + 1:
        return 0;
    case WM_HOTKEY:
        hk_deliver((int)w, "hotkey");
        return 0;
    case WM_APP + 2:                      /* from the low-level hook */
        hk_deliver((int)w, "hook");
        return 0;
    case WM_APP + 3:                      /* key released (low-level hook) */
        hk_release((int)w);
        return 0;
    case WM_INPUT: {                      /* device-level keyboard + mouse */
        BYTE stack_buf[256];
        BYTE* dyn_buf = NULL;
        BYTE* raw_buf = stack_buf;
        UINT size = sizeof(stack_buf);
        UINT got = GetRawInputData((HRAWINPUT)l, RID_INPUT, raw_buf, &size, sizeof(RAWINPUTHEADER));
        if (got == (UINT)-1) {
            UINT need = 0;
            if (GetRawInputData((HRAWINPUT)l, RID_INPUT, NULL, &need, sizeof(RAWINPUTHEADER)) == 0 && need > sizeof(stack_buf) && need <= 4096) {
                dyn_buf = (BYTE*)malloc(need);
                if (dyn_buf) {
                    size = need;
                    raw_buf = dyn_buf;
                    got = GetRawInputData((HRAWINPUT)l, RID_INPUT, raw_buf, &size, sizeof(RAWINPUTHEADER));
                }
            }
        }
        if (got != (UINT)-1) {
            RAWINPUT* ri = (RAWINPUT*)raw_buf;
            if (ri->header.dwType == RIM_TYPEKEYBOARD) {
                const RAWKEYBOARD* kb = &ri->data.keyboard;
                int vk = resolve_shift_vk((int)kb->VKey, (UINT)kb->MakeCode);
                int id = vk_to_id(vk);
                if (id && (kb->Flags & RI_KEY_BREAK)) hk_release(id);
                else if (id) hk_deliver(id, "raw");
                if (ri->header.hDevice != NULL && InterlockedCompareExchange(&g_raw_vk_armed, 0, 0) != 0) {
                    int mvk = raw_map_kb_vk(kb);
                    if (mvk) raw_set_vk(mvk, (kb->Flags & RI_KEY_BREAK) == 0);
                }
            } else if (ri->header.dwType == RIM_TYPEMOUSE) {
                if ((ri->data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                    rr_freecam_add_mouse(ri->data.mouse.lLastX, ri->data.mouse.lLastY);
                }
                if (ri->header.hDevice != NULL && InterlockedCompareExchange(&g_raw_vk_armed, 0, 0) != 0) {
                    raw_update_mouse(&ri->data.mouse);
                }
            }
        }
        if (dyn_buf) free(dyn_buf);
        return DefWindowProc(h, m, w, l);
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        render_overlay_frame(h, 1);
        EndPaint(h, &ps);
        InterlockedExchange(&g_repaint_pending, 0);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProc(h, m, w, l);
}

/* Offline tests. */

/* A GUI-subsystem binary has no stdout of its own, so every test/probe line
 * goes to the console *and* to a log file: whoever runs --selftest from a
 * terminal sees it, whoever double-clicks it still has selftest.log. */
static FILE* g_out = NULL;

static void out_open(const char* path) {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) AllocConsole();
    freopen("CONOUT$", "w", stdout);
    g_out = fopen(path, "w");
}

static void out_close(void) {
    if (g_out) { fclose(g_out); g_out = NULL; }
    FreeConsole();
}

static void out(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    if (g_out) {
        va_start(ap, fmt);
        vfprintf(g_out, fmt, ap);
        va_end(ap);
        fflush(g_out);
    }
}

static int g_fail = 0;
static void check(int cond, const char* what) {
    out("  [%s] %s\n", cond ? "PASS" : "FAIL", what);
    if (!cond) g_fail++;
}

/* ---------------------------------------------------------------------------
 * Aim math, exercised without the game.
 *
 * The control loop is closed against a camera model instead of the process: a
 * yaw/pitch integrator with a known, deliberately wrong counts-per-radian. That
 * makes convergence, overshoot, axis sign and the live calibration all checkable
 * offline, which is the only way to tell a controller bug from a bad offset.
 * ------------------------------------------------------------------------ */
#define AIM_TEST_PI 3.14159265358979f

/* Build the camera the projection would see for a given bearing. right is
 * exactly perpendicular to fwd, so game_camera_basis takes its primary path. */
static RR_CAMERA aim_test_camera(float yaw, float pitch, RR_V3 eye) {
    RR_CAMERA c = {0};
    c.valid = 1;
    c.fov = 60.0f;
    c.pos = eye;
    c.fwd = (RR_V3){ sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch) };
    c.right = (RR_V3){ cosf(yaw), 0.0f, -sinf(yaw) };
    c.up = (RR_V3){ -sinf(yaw) * sinf(pitch), cosf(pitch), -cosf(yaw) * sinf(pitch) };
    return c;
}

/* Run the loop against the model. true_cpr is what the game really applies per
 * count; cal is what the operator configured. Returns the final absolute yaw
 * error in radians and reports whether the error ever crossed zero. */
typedef struct {
    float final_yaw_err, final_pitch_err;
    float peak_yaw_err;
    int   sign_flips;
    int   ticks_to_settle;
    float learned_cpr_x;
} AIM_TEST_RESULT;

static AIM_TEST_RESULT aim_test_loop(float start_yaw_err, float start_pitch_err,
                                     int cal, float true_cpr, int smooth,
                                     unsigned tick_ms, int ticks, RR_V3 target_vel) {
    AIM_TEST_RESULT r = {0};
    RR_AIM_STEER st = {0};
    RR_V3 eye = {0.0f, 1.6f, 0.0f};
    /* Place the target so that the untouched camera sees exactly the requested
     * error: bearing (start_yaw_err, start_pitch_err) at 20 m. */
    float range = 20.0f;
    RR_V3 target = {
        eye.x + range * sinf(start_yaw_err) * cosf(start_pitch_err),
        eye.y + range * sinf(start_pitch_err),
        eye.z + range * cosf(start_yaw_err) * cosf(start_pitch_err)
    };
    float cam_yaw = 0.0f, cam_pitch = 0.0f;
    int last_sign = 0;
    r.ticks_to_settle = ticks;
    for (int i = 0; i < ticks; ++i) {
        RR_CAMERA cam = aim_test_camera(cam_yaw, cam_pitch, eye);
        float ye = 0.0f, pe = 0.0f;
        if (!rr_aim_angle_error(&cam, target, &ye, &pe)) break;
        if (fabsf(ye) > r.peak_yaw_err) r.peak_yaw_err = fabsf(ye);
        int sign = (ye > 1e-4f) ? 1 : (ye < -1e-4f ? -1 : 0);
        if (sign && last_sign && sign != last_sign) ++r.sign_flips;
        if (sign) last_sign = sign;
        if (fabsf(ye) < 0.002f && fabsf(pe) < 0.002f && r.ticks_to_settle == ticks)
            r.ticks_to_settle = i;

        RR_AIM_INPUT in = {0};
        in.yaw_err = ye;
        in.pitch_err = pe;
        in.cam_yaw = cam_yaw;
        in.cam_pitch = cam_pitch;
        in.cam_pos = eye;
        in.point = target;
        in.latency_s = 0.0f;
        in.smooth = smooth;
        in.cal = cal;
        in.elapsed_ms = tick_ms;
        int mx = 0, my = 0;
        rr_aim_drive(&st, &in, &mx, &my);
        /* The model: counts rotate the view, +x right, +y down. */
        cam_yaw += (float)mx / true_cpr;
        cam_pitch -= (float)my / true_cpr;
        if (cam_pitch > 1.5f) cam_pitch = 1.5f;
        if (cam_pitch < -1.5f) cam_pitch = -1.5f;
        target.x += target_vel.x * (float)tick_ms * 0.001f;
        target.y += target_vel.y * (float)tick_ms * 0.001f;
        target.z += target_vel.z * (float)tick_ms * 0.001f;
    }
    RR_CAMERA cam = aim_test_camera(cam_yaw, cam_pitch, eye);
    float ye = 0.0f, pe = 0.0f;
    rr_aim_angle_error(&cam, target, &ye, &pe);
    r.final_yaw_err = fabsf(ye);
    r.final_pitch_err = fabsf(pe);
    r.learned_cpr_x = st.cal.cpr_x;
    return r;
}

static void aim_math_selftest(void) {
    const float deg = AIM_TEST_PI / 180.0f;
    RR_V3 eye = {0.0f, 0.0f, 0.0f};

    /* 1. Angular error is exact, not a small-angle approximation. A point at
     * (10, 10, 10) is 45 deg right and atan(10/hypot(10,10)) = 35.264 deg up. */
    {
        RR_CAMERA cam = aim_test_camera(0.0f, 0.0f, eye);
        float ye = 0.0f, pe = 0.0f;
        int ok = rr_aim_angle_error(&cam, (RR_V3){10.0f, 10.0f, 10.0f}, &ye, &pe);
        check(ok && fabsf(ye - 45.0f * deg) < 0.001f && fabsf(pe - 35.264f * deg) < 0.001f,
              "angular error is exact off centre (45 deg right, 35.26 deg up)");
    }

    /* 1b. The axes stay decoupled with the camera already yawed and pitched.
     * Measured in the camera's own frame, yaw would leak into pitch here. */
    {
        RR_CAMERA cam = aim_test_camera(50.0f * deg, 30.0f * deg, eye);
        RR_V3 target = { 10.0f, 10.0f, 10.0f };   /* bearing 45 deg / 35.264 deg */
        float ye = 0.0f, pe = 0.0f;
        int ok = rr_aim_angle_error(&cam, target, &ye, &pe);
        check(ok && fabsf(ye - (-5.0f * deg)) < 0.001f &&
              fabsf(pe - (5.264f * deg)) < 0.001f,
              "error stays decoupled from an already yawed and pitched camera");
    }

    /* 2. A target behind the camera yields a real rotation to make. The planar
     * projection cannot express this at all; it is where camlock used to stall. */
    {
        RR_CAMERA cam = aim_test_camera(0.0f, 0.0f, eye);
        float ye = 0.0f, pe = 0.0f;
        int ok = rr_aim_angle_error(&cam, (RR_V3){0.0f, 0.0f, -10.0f}, &ye, &pe);
        check(ok && fabsf(fabsf(ye) - AIM_TEST_PI) < 0.001f && fabsf(pe) < 0.001f,
              "target behind the camera reports a 180 deg yaw error, not a failure");
    }

    /* 3. Sign convention: right is +x counts, above is -y counts. */
    {
        RR_AIM_STEER st = {0};
        RR_AIM_INPUT in = {0};
        in.yaw_err = 0.05f;
        in.pitch_err = 0.05f;
        in.cam_pos = eye;
        in.point = (RR_V3){1.0f, 1.0f, 20.0f};
        in.smooth = 2;
        in.cal = 100;
        in.elapsed_ms = 8;
        int mx = 0, my = 0;
        rr_aim_drive(&st, &in, &mx, &my);
        check(mx > 0 && my < 0,
              "a target up and to the right produces +x and -y mouse counts");
    }

    /* 4. Correct calibration: converges, never crosses zero. */
    {
        AIM_TEST_RESULT r = aim_test_loop(20.0f * deg, 8.0f * deg, 100,
                                          1080.0f / ((2.0f * 0.57735027f)), 3,
                                          8u, 120, (RR_V3){0.0f, 0.0f, 0.0f});
        check(r.final_yaw_err < 0.002f && r.final_pitch_err < 0.002f && r.sign_flips == 0,
              "closed loop settles on a static target without overshooting");
        check(r.ticks_to_settle < 60,
              "closed loop settles inside 60 ticks at smooth 3");
    }

    /* 5. Wrong calibration by 2.5x: the learner pulls the scale back and the
     * loop still ends on target. Uncapped gain would ring here forever. */
    {
        float seed = 1080.0f / (2.0f * 0.57735027f);
        AIM_TEST_RESULT r = aim_test_loop(20.0f * deg, 0.0f, 100, seed * 2.5f, 3,
                                          8u, 300, (RR_V3){0.0f, 0.0f, 0.0f});
        check(r.final_yaw_err < 0.01f,
              "closed loop still converges when aa_aim_cal is 2.5x too small");
        check(r.learned_cpr_x > seed * 1.5f,
              "live calibration learns a counts-per-radian well above the wrong seed");
    }

    /* 6. Vector clamp preserves the direction of a large diagonal correction.
     * Independent per-axis clipping would square the ratio off toward 1. */
    {
        RR_AIM_STEER st = {0};
        RR_AIM_INPUT in = {0};
        in.yaw_err = 0.90f;
        in.pitch_err = 0.30f;      /* exactly 3:1 */
        in.cam_pos = eye;
        in.point = (RR_V3){18.0f, 6.0f, 10.0f};
        in.smooth = 0;
        in.cal = 100;
        in.elapsed_ms = 8;
        int mx = 0, my = 0;
        rr_aim_drive(&st, &in, &mx, &my);
        float ratio = (my != 0) ? fabsf((float)mx / (float)my) : 0.0f;
        check(mx > 0 && my < 0 && fabsf(ratio - 3.0f) < 0.1f,
              "slew limiting scales both axes so the correction keeps its 3:1 direction");
    }

    /* 7. Alpha-beta tracker recovers a constant velocity and leads with it. */
    {
        RR_AIM_TRACK tr;
        rr_aim_track_reset(&tr);
        RR_V3 pos = {0.0f, 0.0f, 30.0f};
        const float vx = 5.0f;
        for (unsigned t = 0; t <= 600u; t += 20u) {
            RR_V3 obs = { pos.x + vx * (float)t * 0.001f, pos.y, pos.z };
            rr_aim_track_update(&tr, obs, t);
        }
        RR_V3 led = {0};
        int ok = rr_aim_track_lead(&tr, (RR_V3){3.0f, 1.7f, 30.0f}, 0.100f, &led);
        check(fabsf(tr.vel.x - vx) < 0.25f && tr.confidence > 0.9f,
              "alpha-beta tracker recovers a constant velocity and reports confidence");
        check(ok && fabsf(led.x - (3.0f + vx * 0.100f)) < 0.05f &&
              fabsf(led.y - 1.7f) < 1e-4f,
              "lead offsets the chosen joint by the tracked velocity, not the joint's own jitter");
    }

    /* 8. A teleport restarts the filter instead of being smeared into velocity. */
    {
        RR_AIM_TRACK tr;
        rr_aim_track_reset(&tr);
        for (unsigned t = 0; t <= 400u; t += 20u) {
            RR_V3 obs = { 5.0f * (float)t * 0.001f, 0.0f, 30.0f };
            rr_aim_track_update(&tr, obs, t);
        }
        int accepted = rr_aim_track_update(&tr, (RR_V3){400.0f, 0.0f, 30.0f}, 420u);
        check(!accepted && fabsf(tr.vel.x) < 1e-6f && tr.confidence == 0.0f,
              "a teleport-sized jump restarts the tracker and zeroes the lead");
    }

    /* 9. Tracking a crossing target: the residual error stays small because the
     * bearing-rate feedforward cancels the lag a pure P loop leaves behind. */
    {
        float true_cpr = 1080.0f / (2.0f * 0.57735027f);
        AIM_TEST_RESULT moving = aim_test_loop(0.0f, 0.0f, 100, true_cpr, 3,
                                               8u, 200, (RR_V3){6.0f, 0.0f, 0.0f});
        check(moving.final_yaw_err < 0.02f,
              "a target crossing at 6 m/s stays inside 0.02 rad of the crosshair");
    }

    /* 10. Resetting the controller keeps the learned calibration: a target
     * switch must not throw away what the mouse scale was measured to be. */
    {
        RR_AIM_STEER st = {0};
        rr_aim_cal_seed(&st.cal, 100);
        st.cal.cpr_x = 1234.0f;
        st.cal.samples_x = 42;
        st.carry_x = 0.4f;
        st.rate_yaw = 3.0f;
        rr_aim_steer_reset(&st);
        check(st.cal.cpr_x == 1234.0f && st.cal.samples_x == 42 &&
              st.carry_x == 0.0f && st.rate_yaw == 0.0f,
              "steer reset clears control state but keeps the learned calibration");
    }

    /* 11. Target subtense is exact: 0.13 m at 20 m is asin(0.0065). */
    {
        float a = trig_subtense(0.13f, 20.0f);
        float c = trig_subtense(0.13f, 2.0f);
        check(fabsf(a - asinf(0.0065f)) < 1e-6f &&
              fabsf(c - asinf(0.065f)) < 1e-6f &&
              trig_subtense(5.0f, 1.0f) > 1.57f &&
              trig_subtense(0.13f, 0.0f) == 0.0f,
              "trigger hitbox radius is an exact angular subtense, FOV independent");
    }

    /* 12. Residual accounting: a rotation we commanded ourselves leaves no
     * disturbance, and one we did not leaves exactly itself. */
    {
        RR_AIM_RESIDUAL r;
        rr_aim_residual_reset(&r);
        rr_aim_residual_update(&r, 0.0f, 0.0f);
        rr_aim_residual_commanded(&r, 0.20f, -0.05f);
        rr_aim_residual_update(&r, 0.20f, -0.05f);
        int ours_clean = fabsf(r.resid_yaw) < 1e-5f && fabsf(r.resid_pitch) < 1e-5f;
        rr_aim_residual_update(&r, 0.20f, -0.04f);
        check(ours_clean && fabsf(r.resid_pitch - 0.01f) < 1e-5f &&
              fabsf(r.resid_yaw) < 1e-5f,
              "residual accounting cancels our own commands and keeps the rest");
    }

    /* 13. Rage recoil closed loop: a gun kicking 4 mrad per tick is held near
     * the aim point instead of climbing away from it. */
    {
        float cpr = 1080.0f / (2.0f * 0.57735027f);
        RR_AIM_RESIDUAL r;
        RR_AIM_RECOIL rc;
        rr_aim_residual_reset(&r);
        rr_aim_recoil_reset(&rc);
        float cam_pitch = 0.0f, peak = 0.0f;
        int pulled_down = 1;
        unsigned t = 0;
        rr_aim_residual_update(&r, 0.0f, cam_pitch);
        rc.fire_start_ms = 0;
        for (int i = 0; i < 80; ++i) {
            t += 8u;
            cam_pitch += 0.004f;
            rr_aim_residual_update(&r, 0.0f, cam_pitch);
            RR_AIM_RECOIL_INPUT in;
            memset(&in, 0, sizeof(in));
            in.resid_yaw = r.resid_yaw;
            in.resid_pitch = r.resid_pitch;
            in.cpr_x = cpr;
            in.cpr_y = cpr;
            in.now_ms = t;
            in.elapsed_ms = 8u;
            in.rage = 1;
            in.rage_strength = 100;
            int mx = 0, my = 0;
            float cy = 0.0f, cp = 0.0f;
            rr_aim_recoil_step(&rc, &in, &mx, &my, &cy, &cp);
            if (i > 2 && my <= 0) pulled_down = 0;
            rr_aim_residual_commanded(&r, cy, cp);
            cam_pitch += cp;
            if (fabsf(cam_pitch) > peak) peak = fabsf(cam_pitch);
        }
        check(pulled_down && peak < 0.02f && fabsf(cam_pitch) < 0.012f,
              "rage recoil holds a 4 mrad per tick climb inside 0.02 rad");
    }

    /* 14. A downward disturbance is never answered: that is the player or the
     * aim loop pulling, and compensating it would push the view up. */
    {
        float cpr = 1080.0f / (2.0f * 0.57735027f);
        RR_AIM_RECOIL rc;
        rr_aim_recoil_reset(&rc);
        RR_AIM_RECOIL_INPUT in;
        memset(&in, 0, sizeof(in));
        in.resid_pitch = -0.01f;
        in.cpr_x = cpr;
        in.cpr_y = cpr;
        in.now_ms = 100u;
        in.elapsed_ms = 8u;
        in.rage = 1;
        in.rage_strength = 100;
        int mx = 0, my = 0;
        rr_aim_recoil_step(&rc, &in, &mx, &my, NULL, NULL);
        check(my == 0 && rc.acc_pitch == 0.0f,
              "a downward disturbance is ignored instead of being answered upward");
    }

    /* 15. The configured start delay stays silent, and the debt accrued during
     * it is still paid once the delay expires. */
    {
        float cpr = 1080.0f / (2.0f * 0.57735027f);
        RR_AIM_RECOIL rc;
        rr_aim_recoil_reset(&rc);
        rc.fire_start_ms = 1000u;
        RR_AIM_RECOIL_INPUT in;
        memset(&in, 0, sizeof(in));
        in.cpr_x = cpr;
        in.cpr_y = cpr;
        in.elapsed_ms = 8u;
        in.pitch_pct = 100;
        in.yaw_pct = 100;
        in.smooth = 1;
        in.delay_ms = 50;
        in.resid_pitch = 0.004f;
        int mx = 0, my = 0;
        in.now_ms = 1020u;
        rr_aim_recoil_step(&rc, &in, &mx, &my, NULL, NULL);
        int silent = (mx == 0 && my == 0);
        float owed = rc.acc_pitch;
        in.now_ms = 1200u;
        rr_aim_recoil_step(&rc, &in, &mx, &my, NULL, NULL);
        check(silent && owed > 0.003f && my > 0,
              "recoil start delay stays silent but still owes the kick it watched");
    }

    /* 16. Aim engaged: the recoil loop yields the axes instead of fighting it. */
    {
        float cpr = 1080.0f / (2.0f * 0.57735027f);
        RR_AIM_RECOIL free_rc, held_rc;
        rr_aim_recoil_reset(&free_rc);
        rr_aim_recoil_reset(&held_rc);
        RR_AIM_RECOIL_INPUT in;
        memset(&in, 0, sizeof(in));
        in.resid_pitch = 0.02f;
        in.cpr_x = cpr;
        in.cpr_y = cpr;
        in.now_ms = 500u;
        in.elapsed_ms = 8u;
        in.pitch_pct = 100;
        in.yaw_pct = 100;
        in.smooth = 1;
        in.delay_ms = 0;
        int fx = 0, fy = 0, hx = 0, hy = 0;
        rr_aim_recoil_step(&free_rc, &in, &fx, &fy, NULL, NULL);
        in.aim_engaged = 1;
        rr_aim_recoil_step(&held_rc, &in, &hx, &hy, NULL, NULL);
        check(fy > 0 && hy > 0 && hy < fy,
              "recoil yields most of the pitch authority while the aim loop steers");
    }

    /* 17. Geometry plausibility: a real skeleton passes, the stale one that
     * produces the screen-filling cage does not, and neither does a NaN. */
    {
        RR_PLAYER ok_p;
        memset(&ok_p, 0, sizeof(ok_p));
        ok_p.pos = (RR_V3){ 10.0f, 0.0f, 20.0f };
        ok_p.nbones = 8;
        for (int i = 0; i < 8; ++i) {
            ok_p.bone[i][0] = 10.0f + 0.25f * (float)(i % 3);
            ok_p.bone[i][1] = 0.15f * (float)i;
            ok_p.bone[i][2] = 20.0f - 0.2f * (float)(i % 2);
        }
        RR_PLAYER stale = ok_p;
        stale.bone[5][0] = 10.0f + 90.0f;
        RR_PLAYER spread_out = ok_p;
        for (int i = 0; i < 8; ++i) spread_out.bone[i][1] = 1.4f * (float)i;
        RR_PLAYER nan_p = ok_p;
        nan_p.pos.y = NAN;
        RR_PLAYER no_rig = ok_p;
        no_rig.nbones = 0;
        check(rr_player_geometry_sane(&ok_p) &&
              !rr_player_geometry_sane(&stale) &&
              !rr_player_geometry_sane(&spread_out) &&
              !rr_player_geometry_sane(&nan_p) &&
              rr_player_geometry_sane(&no_rig),
              "geometry gate keeps a real skeleton and drops a stretched or non-finite one");
    }

    /* 11. Garbage in does not produce motion. */
    {
        RR_AIM_STEER st = {0};
        RR_AIM_INPUT in = {0};
        in.yaw_err = NAN;
        in.cal = 100;
        in.elapsed_ms = 8;
        int mx = 1, my = 1;
        rr_aim_drive(&st, &in, &mx, &my);
        check(mx == 0 && my == 0,
              "a non-finite error commands no movement and resets the controller");
    }
}

static int run_selftest(void) {
    wchar_t temp_dir[MAX_PATH], config_path[MAX_PATH];
    /* Use the same writable working directory as the self-test log. */
    DWORD temp_len = GetCurrentDirectoryW(_countof(temp_dir), temp_dir);
    int have_temp = temp_len && temp_len < _countof(temp_dir) &&
        GetTempFileNameW(temp_dir, L"rrc", 0, config_path);
    BR_Config defaults = {0};
    defaults.magic = BR_MAGIC; defaults.version = BR_VERSION;
#define BR_DEF(field, initial, minimum, maximum) defaults.field = (initial);
    BR_SETTINGS(BR_DEF)
#undef BR_DEF
    check(defaults.show_healthbar == 0 &&
          defaults.cham_on == 0 && defaults.vehicle_chams == 0 &&
          defaults.aa_los_on == 0 && defaults.trig_los_on == 1,
          "show_healthbar, chams and aa_los_on default off; trig_los_on default on");
    BR_Config written = {0}, loaded = {0};
    written.radar_range = 275;
    written.radar_on = 1;
    written.radar_world = 1;
    written.show_health = written.show_healthbar = written.show_crouch = written.show_vehicle_markers = written.show_vehicle_occupants = 1;
    written.esp_pos_name = 1; written.esp_ord_name = 2; written.esp_pos_hpbar = 3;
    written.show_containers = written.show_doors = written.show_dropped_loot = written.show_vehicle_loot = 1;
    written.aa_los_on = 1;
    written.trig_los_on = 0;
    written.aa_closest_first = 1;
    written.show_loot = written.show_loot_nodes = written.vehicle_chams = 1;
    written.show_self = 1;
    written.loot_tier_none = written.loot_tier_uncommon = written.loot_tier_epic = written.loot_tier_exotic = 1;
    written.aa_key = VK_RBUTTON;
    written.aa_bone = RR_AIM_FEET;
    written.color[7].rgb[0] = 117;
    check(have_temp && cfg_save_at(config_path, &written) && cfg_load_at(config_path, &loaded) &&
          loaded.radar_range == 275 && loaded.radar_on == 1 && loaded.radar_world == 1 &&
          loaded.show_containers == 1 && loaded.show_doors == 1 && loaded.show_dropped_loot == 1 && loaded.show_vehicle_loot == 1 &&
          loaded.show_health == 1 && loaded.show_healthbar == 1 &&
          loaded.esp_pos_name == 1 && loaded.esp_ord_name == 2 && loaded.esp_pos_hpbar == 3 &&
          loaded.show_crouch == 1 && loaded.show_vehicle_markers == 1 && loaded.show_vehicle_occupants == 1 && loaded.aa_los_on == 1 &&
          loaded.trig_los_on == 0 &&
          loaded.aa_closest_first == 1 && loaded.aa_key == VK_RBUTTON && loaded.aa_bone == RR_AIM_FEET && loaded.color[7].rgb[0] == 117,
          "config round trip saves radar, aim and colors");
    check(loaded.show_loot && loaded.show_loot_nodes && loaded.vehicle_chams,
          "config round trip saves loot and vehicle chams switches");
    check(loaded.show_self == 1, "config round trip saves self ESP switch");
    {
        RR_PLAYER ap = {0};
        RR_CAMERA ac = {0};
        RR_V3 pt = {0};
        ap.addr = 0x1001; ap.id = 1; ap.valid = 1;
        ap.pos = (RR_V3){0.0f, 0.0f, 10.0f};
        ap.head = (RR_V3){0.0f, 1.75f, 10.0f};
        ac.valid = 1; ac.fov = 60.0f;
        ac.pos = (RR_V3){0.0f, 1.6f, 0.0f};
        ac.fwd = (RR_V3){0.0f, 0.0f, 1.0f};
        ac.right = (RR_V3){1.0f, 0.0f, 0.0f};
        ac.up = (RR_V3){0.0f, 1.0f, 0.0f};
        check(rr_aim_visible_point(&ap, RR_AIM_FACE, &ac, 1920, 1080, &pt, NULL) &&
              rr_aim_visible_point(&ap, RR_AIM_HANDS, &ac, 1920, 1080, &pt, NULL) &&
              rr_aim_visible_point(&ap, RR_AIM_FEET, &ac, 1920, 1080, &pt, NULL) &&
              rr_aim_visible_point(&ap, RR_AIM_ARMS, &ac, 1920, 1080, &pt, NULL) &&
              rr_aim_visible_point(&ap, RR_AIM_LEGS, &ac, 1920, 1080, &pt, NULL),
              "aim point resolution falls back cleanly when full rig or chams are missing");
        RR_AIM_STEER st = {0};
        int moved_4k = 0;
        for (int step_i = 0; step_i < 40; ++step_i) {
            int sx = 0, sy = 0;
            RR_AIM_INPUT tiny = {0};
            /* At aa_aim_cal = 25 one mouse count is 0.0043 rad. This error is
             * above half a count, so it is a real command, but smooth 5 scales
             * it to under half a count per tick: only the carry can turn it
             * into motion instead of truncating to zero forever. */
            tiny.yaw_err = 0.006f;
            tiny.cam_pos = ac.pos;
            tiny.point = (RR_V3){ 0.01f, 1.6f, 10.0f };
            tiny.smooth = 5;
            tiny.cal = 25;
            tiny.elapsed_ms = 8;
            rr_aim_drive(&st, &tiny, &sx, &sy);
            moved_4k += sx;
        }
        check(moved_4k > 0, "aim drive carries sub-count commands instead of truncating them");
    }
    aim_math_selftest();
    check(br_loot_rarity_visible(&loaded, 0) && !br_loot_rarity_visible(&loaded, 1) &&
          br_loot_rarity_visible(&loaded, 2) && !br_loot_rarity_visible(&loaded, 3) &&
          br_loot_rarity_visible(&loaded, 4) && !br_loot_rarity_visible(&loaded, 5) &&
          br_loot_rarity_visible(&loaded, 6) && br_loot_rarity_visible(&loaded, -1),
          "loot tier filters round trip and map each rarity");
    {
        unsigned char fr_rgb[3] = { 57, 255, 106 }, out_rgb[3] = {0};
        int out_uc = 0;
        br_friend_clear();
        check(br_friend_upsert("BuddyOne", 1, fr_rgb) &&
              br_friend_upsert("BuddyTwo", 0, fr_rgb) &&
              br_friend_upsert_ex("Player #17", 17, 987654321LL, 0xCAFEBABEULL, 1, fr_rgb) &&
              br_friend_find("buddyone", &out_uc, out_rgb) && out_uc == 1 && out_rgb[0] == 57 &&
              br_friend_find("BUDDYTWO", &out_uc, out_rgb) && out_uc == 0 &&
              br_friend_match_identity("RestoredNick", 22, 987654321LL, 0xCAFEBABEULL, &out_uc, out_rgb) &&
              out_uc == 1 && br_friend_find("RestoredNick", NULL, NULL) &&
              br_friend_match_identity("", 22, 0, 0xCAFEBABEULL, NULL, NULL) &&
              br_friend_remove("Player #17") && !br_friend_find("RestoredNick", NULL, NULL) &&
              br_friend_remove("BuddyOne") && !br_friend_find("BuddyOne", NULL, NULL) &&
              br_friend_find("BuddyTwo", NULL, NULL),
              "friends support persistent PublicId/EOS identity matching, placeholder upgrades and alias unfriend");
        br_friend_clear();
    }
    if (have_temp) {
        written.radar_range = 125;
        check(cfg_save_at(config_path, &written) && cfg_load_at(config_path, &loaded) &&
              loaded.radar_range == 125, "config save replaces the previous profile");
        FILE* legacy = _wfopen(config_path, L"w");
        int legacy_written = 0;
        if (legacy) {
            fputs("aa_visible=1\naa_head=0\n", legacy);
            legacy_written = fclose(legacy) == 0;
        }
        loaded.aa_los_on = 0;
        check(legacy_written && cfg_load_at(config_path, &loaded) &&
              loaded.aa_los_on == 1 && loaded.aa_bone == 1 && loaded.radar_range == 125,
              "config imports legacy aim settings and retains unspecified values");
        legacy = _wfopen(config_path, L"a");
        legacy_written = 0;
        if (legacy) {
            fputs("aa_los_on=0\naa_bone=2\naa_visible=1\naa_head=0\n", legacy);
            legacy_written = fclose(legacy) == 0;
        }
        check(legacy_written && cfg_load_at(config_path, &loaded) &&
              loaded.aa_los_on == 0 && loaded.aa_bone == 2,
              "config prefers current keys over legacy aliases");
        DeleteFileW(config_path);
    }

    /* 1. Check the IL2CPP layout constants used by this reader. */
    check(U_OBJ_HEADER == 0x10, "IL2CPP object header is 16 bytes");
    check(U_CLASS_STATIC == 0xB8, "Il2CppClass.static_fields at 0xB8 (metadata 39 layout)");
    check(U_STR_LEN == 0x10 && U_STR_CHARS == 0x14, "Il2CppString length/char layout");
    check(U_DICT_ENTRIES == 0x18 && U_DICT_COUNT == 0x20, "Dictionary _entries/_count layout");

    /* 2. generated offsets: present and plausible */
    check(RR_OFF_CHAR_TRANSFORM == 0x58, "BattleCharacterModel.Transform from dump (0x58)");
    check(RR_OFF_WEM_BATTLE_CHARS == 0x18, "WorldEntitiesModel._battleCharacters from dump (0x18)");
    check(RR_OFF_WORLD_ENTITIES == 0x38, "WorldModel.WorldEntitiesModel from dump (0x38)");
    check(RR_OFF_CAM_POS == 0x10 && RR_OFF_CAM_ROT == 0x1C, "BattleCameraModel Position/Orientation");

    /* 3. projection math: camera at origin looking +Z, 90 deg vertical FOV */
    RR_CAMERA cam;
    memset(&cam, 0, sizeof(cam));
    cam.pos.x = 0; cam.pos.y = 0; cam.pos.z = 0;
    cam.fwd.x = 0; cam.fwd.y = 0; cam.fwd.z = 1;
    cam.rot.w = 1.0f;
    cam.fov = 90.0f;
    cam.valid = 1;

    const int W = 1920, H = 1080;
    float sx = 0, sy = 0;
    RR_V3 p = { 0, 0, 10 };
    check(game_w2s(&cam, &p, W, H, &sx, &sy) == 1 &&
          fabsf(sx - 960.0f) < 0.5f && fabsf(sy - 540.0f) < 0.5f,
          "world point on the axis projects to the screen centre");

    p.x = 10; p.y = 0; p.z = 10;            /* 45 deg right */
    int inside = game_w2s(&cam, &p, W, H, &sx, &sy);
    /* 90 deg is the VERTICAL fov, so the horizontal half-angle is
     * atan(aspect * tan(45)) = 60.6 deg and a 45 deg ray is inside the frame:
     * ndc_x = tan(45) / aspect = 0.5625 -> x = 1500. */
    check(inside == 1 && fabsf(sx - 1500.0f) < 1.0f && fabsf(sy - 540.0f) < 0.5f,
          "45 deg right ray lands where the aspect ratio puts it");

    /* the ray exactly on the horizontal edge: atan(aspect*tan(45)) */
    p.x = 1.7777778f * 10.0f; p.y = 0; p.z = 10;
    game_w2s(&cam, &p, W, H, &sx, &sy);
    check(sx > 1918.0f && sx < 1922.0f, "ray on the horizontal edge lands on the right border");

    p.x = 0; p.y = 10; p.z = 10;            /* 45 deg up */
    game_w2s(&cam, &p, W, H, &sx, &sy);
    check(fabsf(sx - 960.0f) < 0.5f && sy < 5.0f, "45 deg up ray lands on the top edge");

    p.x = 0; p.y = 0; p.z = -5;
    check(game_w2s(&cam, &p, W, H, &sx, &sy) == 0, "point behind the camera is rejected");
    (void)inside;

    /* 4. chain file parser (no driver needed: parsing only) */
    {
        const char* tmp = "selftest_chain.txt";
        FILE* f = fopen(tmp, "w");
        if (f) {
            fprintf(f, "# test\nworld = GameAssembly.dll+0x81B7148\ncamera = world+0x38 +0x18\n");
            fclose(f);
        }
        int n = chain_load(tmp);
        check(n == 2, "chain file parsed two symbols");
        check(chain_defined("world") && chain_defined("camera"), "chain symbols are registered");
        DeleteFileA(tmp);
    }

    /* 5. hiding ESP persistence & signal synthesis */
    {
        int hide_fail = game_selftest_hiding();
        check(hide_fail == 0, "hiding ESP persists >60s, latches voicemute, reads occupant & party, and cleans up");
    }

    out("\n%s (%d failure%s)\n", g_fail ? "SELFTEST FAILED" : "SELFTEST OK",
           g_fail, g_fail == 1 ? "" : "s");
    return g_fail;
}

/* Probe. */

static void cls_of(uint64_t obj, char* out, size_t n) {
    out[0] = 0;
    uint64_t k = u_klass(obj);
    if (!k) { snprintf(out, n, "<no class>"); return; }
    char nm[120];
    if (!u_class_name(k, nm, sizeof(nm))) { snprintf(out, n, "<bad name>"); return; }
    snprintf(out, n, "%s", nm);
}

static int run_probe(void) {
    if (!rr_attach(g_exe)) {
        out("[probe] '%s' is not running\n", g_exe);
        return 2;
    }
    out("[probe] pid %u\n", g_rr_pid);
    if (!rr_drv_open()) {
        out("[probe] kernel backend unavailable (map kernel-mode.sys first)\n");
        return 3;
    }
    uint64_t mod = 0;
    uint32_t size = 0;
    if (!rr_module("GameAssembly.dll", &mod, &size)) {
        out("[probe] GameAssembly.dll not in the module list of '%s'\n", g_exe);
        /* List loaded modules to help diagnose a missing GameAssembly.dll and
         * check whether the PEB/loader walk returns plausible results.
         */
        {
            static char names[96][64];
            uint64_t bases[96];
            uint32_t sizes[96];
            int n = rr_modules(&names[0][0], bases, sizes, 96);
            out("[probe] target modules: %d\n", n);
            for (int i = 0; i < n && i < 16; i++)
                out("    %-40s base=%llX size=%X\n", names[i],
                    (unsigned long long)bases[i], sizes[i]);
        }
        return 4;
    }
    out("[probe] GameAssembly.dll base=%llX size=%X\n",
           (unsigned long long)mod, size);
    out("[probe] image base=%llX\n", (unsigned long long)rr_image_base());
    {
        uint64_t world = 0, battle = 0, camera = 0;
        int found = game_entry_probe(&world, &battle, &camera);
        out("[probe] UnityEntry: %s world=%llX battle=%llX camera=%llX\n",
            found ? "validated" : "unavailable; scan fallback",
            (unsigned long long)world, (unsigned long long)battle,
            (unsigned long long)camera);
    }

    chain_load("robrun_chain.txt");
    out("[probe] chain symbols: %d\n", chain_count());
    for (int i = 0; i < chain_count(); i++) {
        uint64_t v = chain_value(i);
        char cn[120];
        cls_of(v, cn, sizeof(cn));
        out("  %-12s = %llX  (%s)\n", chain_name(i), (unsigned long long)v, v ? cn : "null");
    }

    int ok = game_init();
    out("[probe] game_init: %s\n", ok ? "world found" : "no world");
    char st[192];
    game_status(st, sizeof(st));
    out("[probe] status: %s\n", st);
    out("[probe] prim offset=0x%X dict offset=0x%X\n",
           game_prim_offset(), game_dict_offset());

    static RR_PLAYER players[RR_MAX_PLAYERS];
    RR_CAMERA cam;
    int n = game_snapshot(players, RR_MAX_PLAYERS, &cam);
    out("[probe] players=%d camera=%s\n", n, cam.valid ? "valid" : "missing");
    for (int i = 0; i < n && i < 16; i++) {
        out("  #%-3d id=%-5d pos=(%.2f, %.2f, %.2f) dist=%.1f dead=%d\n",
               i, players[i].id, players[i].pos.x, players[i].pos.y, players[i].pos.z,
               players[i].dist, players[i].dead);
    }
    if (n > 0) {
        uint64_t obj = players[0].addr;
        char cn[120];
        cls_of(obj, cn, sizeof(cn));
        out("[probe] player[0] class=%s\n", cn);
        uint64_t hits[8];
        int h = chain_sweep_ptr(obj, 0x10, 0x200, "BattleCameraModel", hits, 8);
        out("[probe] player[0] -> BattleCameraModel hits: %d\n", h);
        for (int i = 0; i < h; i++) out("    %llX\n", (unsigned long long)hits[i]);
    }
    if (PL(chain_addr("world"))) {
        uint64_t w = chain_addr("world");
        uint64_t hits[8];
        int h = chain_sweep_ptr(w, 0x10, 0x200, "WorldEntitiesModel", hits, 8);
        out("[probe] world -> WorldEntitiesModel hits (offset 0x38 expected): %d\n", h);
        for (int i = 0; i < h; i++) {
            uint64_t e = hits[i];
            for (uint32_t off = 0x10; off <= 0x200; off += 8) {
                if (rr_u64(w + off) == e) out("    at +0x%X\n", off);
            }
        }
    }
    return n >= 0 ? 0 : 1;
}

/* Input test. */

/* --inputtest logs events from the same low-level keyboard hook used by
 * the overlay. Compare this log with the hotkey log to narrow down where
 * input delivery or action handling fails.
 */
static LRESULT CALLBACK inputtest_proc(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION && (w == WM_KEYDOWN || w == WM_SYSKEYDOWN)) {
        const KBDLLHOOKSTRUCT* k = (const KBDLLHOOKSTRUCT*)l;
        out("key vk=0x%02X %s ctrl=%d\n", (unsigned)k->vkCode,
            vk_to_id((int)k->vkCode) ? "<hotkey>" : "",
            (GetAsyncKeyState(VK_CONTROL) & 0x8000) ? 1 : 0);
    }
    return CallNextHookEx(NULL, code, w, l);
}

static int run_inputtest(int seconds) {
    if (seconds <= 0) seconds = 30;
    out("input test: %d s, press F1 / Ctrl+F1 / INSERT / END ...\n", seconds);
    HHOOK h = SetWindowsHookExW(WH_KEYBOARD_LL, inputtest_proc, GetModuleHandleW(NULL), 0);
    out("low-level hook: %s\n", h ? "installed" : "FAILED");
    if (!h) return 1;
    DWORD end = GetTickCount() + (DWORD)seconds * 1000;
    while (GetTickCount() < end) {
        MSG m;
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
        Sleep(10);
    }
    UnhookWindowsHookEx(h);
    out("input test done\n");
    return 0;
}

/* Crash log. */

/* Record unhandled exceptions so an unexpected exit leaves diagnostics. */
/* Proper x64 walk (StackWalk64), so a crash log names the caller, not just the
 * CRT routine that happened to fault. */
static void rr_log_stack(EXCEPTION_POINTERS* ep, FILE* f) {
    HMODULE dbg = LoadLibraryA("dbghelp.dll");
    if (!dbg) return;
    typedef BOOL (WINAPI *PFN_SW64)(DWORD,HANDLE,HANDLE,LPSTACKFRAME64,PVOID,
        PREAD_PROCESS_MEMORY_ROUTINE64,PFUNCTION_TABLE_ACCESS_ROUTINE64,
        PGET_MODULE_BASE_ROUTINE64,PTRANSLATE_ADDRESS_ROUTINE64);
    typedef BOOL (WINAPI *PFN_SYM)(HANDLE,PCSTR,BOOL);
    typedef BOOL (WINAPI *PFN_SF)(HANDLE,DWORD64,PSYMBOL_INFO,PDWORD64);
    PFN_SW64 pSW = (PFN_SW64)(void*)GetProcAddress(dbg, "StackWalk64");
    PFN_SYM pSI = (PFN_SYM)(void*)GetProcAddress(dbg, "SymInitialize");
    PFN_SF pSF = (PFN_SF)(void*)GetProcAddress(dbg, "SymFromAddr");
    if (!pSW || !pSI) return;
    static int inited = 0;
    if (!inited) { pSI(GetCurrentProcess(), NULL, TRUE); inited = 1; }

    CONTEXT ctx = *ep->ContextRecord;
    STACKFRAME64 sf;
    memset(&sf, 0, sizeof(sf));
    sf.AddrPC.Offset = ctx.Rip;    sf.AddrPC.Mode = AddrModeFlat;
    sf.AddrFrame.Offset = ctx.Rbp; sf.AddrFrame.Mode = AddrModeFlat;
    sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;

    for (int k = 0; k < 12; k++) {
        if (!pSW(IMAGE_FILE_MACHINE_AMD64, GetCurrentProcess(), GetCurrentThread(),
                 &sf, &ctx, NULL, NULL, NULL, NULL)) break;
        HMODULE hm = NULL;
        char m[MAX_PATH] = "?";
        if (GetModuleHandleExA(0x4 | 0x2, (LPCSTR)sf.AddrPC.Offset, &hm) && hm)
            GetModuleFileNameA(hm, m, MAX_PATH);
        fprintf(f, "  frame[%d] %s+0x%llX\n", k, m,
                (unsigned long long)(sf.AddrPC.Offset - (uint64_t)hm));
    }
}

static LONG WINAPI rr_crash_filter(EXCEPTION_POINTERS* ep) {
    FILE* f = fopen("crash.log", "a");
    if (f) {
        {
            /* Name the module and RVA so the fault can be placed in a source file */
            char mod[MAX_PATH] = "?";
            HMODULE hm = NULL;
            if (GetModuleHandleExA(0x00000004 /*FROM_ADDRESS*/ | 0x00000002 /*UNCHANGED_REFCOUNT*/,
                                  (LPCSTR)ep->ExceptionRecord->ExceptionAddress, &hm) && hm)
                GetModuleFileNameA(hm, mod, MAX_PATH);
            fprintf(f, "%lu exception=%08lX address=%p module=%s rva=0x%llX\n",
                    (unsigned long)GetTickCount(),
                    (unsigned long)ep->ExceptionRecord->ExceptionCode,
                    ep->ExceptionRecord->ExceptionAddress, mod,
                    (unsigned long long)((uintptr_t)ep->ExceptionRecord->ExceptionAddress - (uintptr_t)hm));
        }
        rr_log_stack(ep, f);
        fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

/* Loot object dump. */

/* --lootdump prints the cached objects behind displayed loot names.
 * Inspect the model, description, loot description and item description at
 * their resolved addresses to study fields not used by the renderer.
 */
static void loot_hexdump(uint64_t base, const uint8_t* p, unsigned len) {
    unsigned i, j;
    for (i = 0; i < len; i += 16) {
        unsigned n = len - i;
        if (n > 16) n = 16;
        out("    %016llX  ", (unsigned long long)(base + i));
        for (j = 0; j < 16; j++) {
            if (j < n) out("%02X ", p[i + j]);
            else out("   ");
        }
        out(" |");
        for (j = 0; j < n; j++) {
            unsigned char c = p[i + j];
            out("%c", (c >= 32 && c < 127) ? c : '.');
        }
        out("|\n");
    }
}

static void loot_dump_obj(uint64_t addr, const char* label) {
    static uint8_t buf[0x800];
    char cn[96];
    uint64_t klass;
    uint32_t isz_e8 = 0, isz_f0 = 0;
    int ok_e8, ok_f0;
    unsigned isize, want, o;

    if (!PL(addr)) {
        out("  %s ---\n", label);
        return;
    }
    klass = u_klass(addr);
    if (!u_class_name(klass, cn, sizeof cn)) strcpy(cn, "?");
    ok_e8 = PL(klass) ? rr_read(klass + U_CLASS_GENCONT, &isz_e8, 4) : 0;
    ok_f0 = PL(klass) ? rr_read(klass + U_CLASS_INST_SIZE, &isz_f0, 4) : 0;

    /* Try the current and older instance-size locations, then use a bounded
     * measured window. A fallback size is an estimate and may omit fields.
     */
    if (ok_f0 && isz_f0 >= 0x18 && isz_f0 <= 0x800) isize = isz_f0;
    else if (ok_e8 && isz_e8 >= 0x18 && isz_e8 <= 0x800) isize = isz_e8;
    else if (strstr(cn, "LootNodeModel") || strstr(cn, "RandomLootObjectModel")) isize = 0xC0;
    else isize = 0x100;

    out("  %s @ %016llX  class=%s  size=0x%X  [0xF0=%u/%s 0xE8=%u/%s]\n",
        label, (unsigned long long)addr, cn, isize,
        isz_f0, ok_f0 ? "ok" : "unreadable", isz_e8, ok_e8 ? "ok" : "unreadable");

    want = isize;
    while (want > 0x18 && !rr_read(addr, buf, want)) want -= 8;
    if (!rr_read(addr, buf, want)) { out("    (unreadable)\n"); return; }

    for (o = 0x10; o + 8 <= want; o += 8) {
        uint64_t v, k2;
        char c2[96];
        memcpy(&v, buf + o, 8);
        if (!v) continue;
        if (!PL(v)) {
            uint32_t lo;
            float fv;
            memcpy(&lo, &v, 4);
            memcpy(&fv, &lo, 4);
            out("    +0x%02X = %d, %d   (0x%016llX)  lo32 f=%g\n",
                o, (int)lo, (int)(uint32_t)(v >> 32),
                (unsigned long long)v, (double)fv);
            continue;
        }
        k2 = u_klass(v);
        if (!u_class_name(k2, c2, sizeof c2)) {
            /* Print both 32-bit halves when a value is not identified as a pointer;
             * a packed pair of integers can be numerically larger than the pointer cutoff.
             */
            uint32_t lo;
            float fv;
            memcpy(&lo, &v, 4);
            memcpy(&fv, &lo, 4);
            out("    +0x%02X = %d, %d   (0x%016llX)  lo32 f=%g\n",
                o, (int)lo, (int)(uint32_t)(v >> 32),
                (unsigned long long)v, (double)fv);
            continue;
        }
        out("    +0x%02X -> %s @ %016llX", o, c2, (unsigned long long)v);
        if (strcmp(c2, "String") == 0) {
            char s[128];
            if (u_string(v, s, sizeof s)) out("  \"%s\"", s);
        } else if (strstr(c2, "IntData")) {
            out("  value=%d", rr_i32(v + 0x18));
        } else if (strstr(c2, "BoolData")) {
            out("  value=%u", (unsigned)rr_u32(v + 0x18));
        } else if (strstr(c2, "FloatData")) {
            out("  value=%.3f", rr_f32(v + 0x18));
        }
        out("\n");

        /* One level deeper for the wrapper types. A PrimitiveModel`1 /
         * ReferenceData`1 holds the real value at +0x10, so a field whose class
         * is only a wrapper tells us nothing until it is opened: the node's
         * per-instance amount, if it has one, is exactly this shape -
         * node+0x20 -> PrimitiveModel`1 -> +0x10 -> IntData -> +0x18. */
        if (strstr(c2, "PrimitiveModel") || strstr(c2, "ReferenceData")) {
            uint64_t inner = rr_u64(v + 0x10);
            char c3[96];
            if (PL(inner) && u_class_name(u_klass(inner), c3, sizeof c3)) {
                out("        inner %s @ %016llX", c3, (unsigned long long)inner);
                if (strstr(c3, "IntData")) out(" value=%d", rr_i32(inner + 0x18));
                else if (strstr(c3, "FloatData")) out(" value=%.3f", rr_f32(inner + 0x18));
                else if (strstr(c3, "BoolData")) out(" value=%u", (unsigned)rr_u32(inner + 0x18));
                else if (strstr(c3, "StringData")) {
                    uint64_t sp = rr_u64(inner + 0x18);
                    char s[96];
                    if (PL(sp) && u_string(sp, s, sizeof s)) out(" \"%s\"", s);
                } else if (strcmp(c3, "String") == 0) {
                    char s[96];
                    if (u_string(inner, s, sizeof s)) out(" \"%s\"", s);
                }
                out("\n");
            }
        }
    }
    loot_hexdump(addr, buf, want);
}

/* Case-insensitive substring test. Used for the name filter because the item
 * name in the data does not have to match the case the ESP draws. */
static int ci_contains(const char* hay, const char* needle) {
    size_t nl = strlen(needle);
    if (!nl) return 1;
    for (; *hay; ++hay) {
        size_t k = 0;
        while (k < nl && hay[k]) {
            char a = hay[k], b = needle[k];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
            ++k;
        }
        if (k == nl) return 1;
    }
    return 0;
}

static void loot_dump_entry(const RR_LOOT_ENT* e, int idx, const char* tag) {
    out("\n%s[%d] id=%d kind=%d rarity=%d name=\"%s\" pos=(%.1f, %.1f, %.1f)\n",
        tag, idx, e->id, e->kind, e->rarity, e->name, e->pos.x, e->pos.y, e->pos.z);
    loot_dump_obj(e->obj, "node");
    loot_dump_obj(e->desc, "desc");
    loot_dump_obj(e->loot, "loot");
    loot_dump_obj(e->inv, "item");
}

static void loot_report(const RR_LOOT_DEBUG* d, int got) {
    out("[lootdump] world=%016llX nodes dict=%016llX count=%d loose dict=%016llX count=%d cached=%d\n",
        (unsigned long long)d->world,
        (unsigned long long)d->dict_nodes, d->entries_nodes,
        (unsigned long long)d->dict_loose, d->entries_loose, got);
    out("[lootdump] nodes: seen=%d empty=%d unresolved=%d   loose: seen=%d empty=%d unresolved=%d\n",
        d->nodes_seen, d->nodes_empty, d->nodes_bad,
        d->loose_seen, d->loose_empty, d->loose_bad);
}

static int run_lootdump(const char* filter) {
    static RR_LOOT_ENT ents[256];
    RR_LOOT_DEBUG dbg;
    int loops, n = 0, i, shown = 0, got;
    enum { MAX_SHOW = 3 };

    if (!rr_attach(g_exe)) { out("[lootdump] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[lootdump] kernel backend unavailable\n"); return 3; }
    if (!game_init()) { out("[lootdump] game_init: no world\n"); return 4; }
    out("[lootdump] pid %u filter=\"%s\"\n", g_rr_pid, filter ? filter : "");

    /* Drive the cache directly: the discovery worker only refreshes it every two
     * seconds and only when the overlay's loot switches are on, which a CLI
     * process cannot rely on. */
    memset(&dbg, 0, sizeof dbg);
    got = rr_loot_refresh(&dbg);
    loot_report(&dbg, got);
    for (loops = 0; got <= 0 && loops < 40; ++loops) {
        Sleep(200);
        got = rr_loot_refresh(&dbg);
    }
    if (got > 0) n = rr_loot_snapshot(ents, 256);
    out("[lootdump] %d loot entries after %d poll(s)\n", n, loops);
    if (!n) {
        loot_report(&dbg, got);
        out("[lootdump] nothing published.\n"
            "           world=0 means the scan found no WorldEntitiesModel;\n"
            "           count=0 means the dictionary is empty (area not streamed in);\n"
            "           count>0 with cached=0 means the entries failed validation.\n");
        return 5;
    }

    /* The names first: the filter is a convenience, and guessing at a name that
     * the data does not use is what makes a good dump look like an empty one. */
    out("\n[lootdump] all entries:\n");
    for (i = 0; i < n; ++i)
        out("  [%02d] kind=%d id=%-5d rarity=%d name=\"%s\"\n",
            i, ents[i].kind, ents[i].id, ents[i].rarity, ents[i].name);

    /* "#73" dumps exactly that index from the list above; otherwise nodes are
     * preferred over loose loot, because a filter like "cash" matches both and
     * the interesting one is the node. */
    {
        int want_idx = (filter && filter[0] == '#') ? atoi(filter + 1) : -1;
        if (want_idx >= 0) {
            if (want_idx < n) {
                loot_dump_entry(&ents[want_idx], want_idx, "");
                shown = 1;
            } else {
                out("\n[lootdump] index %d out of range (0..%d)\n", want_idx, n - 1);
            }
        } else {
            int pass, k;
            for (pass = 0; pass < 2 && shown < MAX_SHOW; ++pass) {
                int want_kind = pass == 0 ? 2 : 1;
                for (k = 0; k < n && shown < MAX_SHOW; ++k) {
                    if (ents[k].kind != want_kind) continue;
                    if (!ci_contains(ents[k].name, filter)) continue;
                    loot_dump_entry(&ents[k], k, "");
                    ++shown;
                }
            }
        }
    }

    /* Nothing matched: the node's structure does not depend on its name, so dump
     * a couple of them anyway rather than returning empty-handed again. */
    if (!shown) {
        int fallback = 0;
        out("\n[lootdump] no name matched \"%s\" - dumping nodes regardless\n", filter);
        for (i = 0; i < n && fallback < 2; ++i) {
            if (ents[i].kind != 2) continue;
            loot_dump_entry(&ents[i], i, "  ");
            ++fallback;
        }
        shown = fallback;
    }

    out("\n[lootdump] %d of %d entries dumped\n", shown, n);
    return shown ? 0 : 6;
}

/* --lootset writes a requested range to each distinct cached loot-table
 * record. Read back each write to check the client value at that moment.
 * This does not establish that the server accepted a change.
 */
static int run_lootset(const char* filter, int vmin, int vmax) {
    static RR_LOOT_ENT ents[256];
    static uint64_t done[32];
    RR_LOOT_DEBUG dbg;
    int n, i, k, ndone = 0, written = 0;

    if (!rr_attach(g_exe)) { out("[lootset] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[lootset] kernel backend unavailable\n"); return 3; }
    if (!game_init()) { out("[lootset] game_init: no world\n"); return 4; }
    (void)rr_loot_refresh(&dbg);
    n = rr_loot_snapshot(ents, 256);
    out("[lootset] %d entries, filter=\"%s\", target %d..%d\n",
        n, filter ? filter : "", vmin, vmax);
    if (!n) return 5;

    for (i = 0; i < n; ++i) {
        RR_LOOT_ENT* e = &ents[i];
        int old_min, old_max, new_min = -1, new_max = -1, dup = 0;

        if (!ci_contains(e->name, filter)) continue;
        if (!u_is(e->loot, "LootNodeLootDescription")) continue;
        for (k = 0; k < ndone; ++k) if (done[k] == e->loot) { dup = 1; break; }
        if (dup) continue;
        if (ndone < (int)(sizeof(done) / sizeof(done[0]))) done[ndone++] = e->loot;

        old_min = rr_i32(e->loot + 0x28);
        old_max = rr_i32(e->loot + 0x2C);
        if (rr_write(e->loot + 0x28, &vmin, 4) && rr_write(e->loot + 0x2C, &vmax, 4)) {
            new_min = rr_i32(e->loot + 0x28);
            new_max = rr_i32(e->loot + 0x2C);
        }
        out("  %-22s table %016llX  %d..%d -> %d..%d  %s\n",
            e->name, (unsigned long long)e->loot, old_min, old_max,
            new_min, new_max,
            (new_min == vmin && new_max == vmax) ? "VERIFIED" : "NOT APPLIED");
        if (new_min == vmin && new_max == vmax) written++;
    }
    out("[lootset] %d distinct table(s), %d written and verified\n", ndone, written);
    return written ? 0 : 6;
}

/* --itemset writes the shared item-description value and checks the
 * client result. The meaning and persistence of that value depend on the
 * game build; a successful local write does not prove a payout changed.
 */
static int run_itemset(const char* filter, int value) {
    static RR_LOOT_ENT ents[256];
    static uint64_t done[32];
    RR_LOOT_DEBUG dbg;
    int n, i, k, ndone = 0, written = 0;

    if (!rr_attach(g_exe)) { out("[itemset] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[itemset] kernel backend unavailable\n"); return 3; }
    if (!game_init()) { out("[itemset] game_init: no world\n"); return 4; }
    (void)rr_loot_refresh(&dbg);
    n = rr_loot_snapshot(ents, 256);
    out("[itemset] %d entries, filter=\"%s\", value=%d\n", n, filter ? filter : "", value);
    if (!n) return 5;

    for (i = 0; i < n; ++i) {
        RR_LOOT_ENT* e = &ents[i];
        int old_v, new_v = -1, dup = 0;

        if (!ci_contains(e->name, filter)) continue;
        if (!u_is(e->inv, "InventoryItemDescription")) continue;
        for (k = 0; k < ndone; ++k) if (done[k] == e->inv) { dup = 1; break; }
        if (dup) continue;
        if (ndone < (int)(sizeof(done) / sizeof(done[0]))) done[ndone++] = e->inv;

        old_v = rr_i32(e->inv + 0x2C);
        if (rr_write(e->inv + 0x2C, &value, 4)) new_v = rr_i32(e->inv + 0x2C);
        out("  %-22s item %016llX  value %d -> %d  %s\n",
            e->name, (unsigned long long)e->inv, old_v, new_v,
            (new_v == value) ? "VERIFIED" : "NOT APPLIED");
        if (new_v == value) written++;

        /* Loose loot also stores an instance quantity at +0x28 in this build.
         * Write it separately from the shared item-description value.
         */
        if (u_is(e->loot, "LootObjectItemDescription")) {
            int lo = rr_i32(e->loot + 0x28), ln = -1;
            if (rr_write(e->loot + 0x28, &value, 4)) ln = rr_i32(e->loot + 0x28);
            out("  %-22s loot %016llX  count %d -> %d  %s\n",
                e->name, (unsigned long long)e->loot, lo, ln,
                (ln == value) ? "VERIFIED" : "NOT APPLIED");
        }
    }
    out("[itemset] %d distinct item(s), %d written and verified\n", ndone, written);
    return written ? 0 : 6;
}

/* --cashscan searches the local character object graph for a supplied
 * amount as int32 and int64 values at four-byte alignment. Search depth
 * bounds traversal cost. A numeric match is a candidate, not proof that the
 * field controls the displayed balance. This diagnostic only reads memory.
 */
typedef struct { uint64_t addr, parent; uint32_t poff; int depth; } CASHNODE;

static int cash_visited(const CASHNODE* q, int n, uint64_t a) {
    int i;
    for (i = 0; i < n; ++i) if (q[i].addr == a) return 1;
    return 0;
}

static int run_cashscan(long long amount, int maxdepth) {
    static CASHNODE q[3000];
    char cn[96];
    uint64_t start;
    int qn = 0, head = 0, hits = 0;

    if (!rr_attach(g_exe)) { out("[cashscan] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[cashscan] kernel backend unavailable\n"); return 3; }
    if (!game_init()) { out("[cashscan] game_init: no world\n"); return 4; }

    start = rr_local_player();
    if (!start) {
        RR_CAMERA cam;
        static RR_PLAYER players[RR_MAX_PLAYERS];
        int n = game_snapshot(players, RR_MAX_PLAYERS, &cam);
        out("[cashscan] no local player flagged yet (%d entities) - try again in game\n", n);
        return 5;
    }
    if (!u_class_name(u_klass(start), cn, sizeof cn)) strcpy(cn, "?");
    out("[cashscan] local player %016llX (%s), looking for %lld, depth %d\n",
        (unsigned long long)start, cn, amount, maxdepth);

    q[qn].addr = start; q[qn].parent = 0; q[qn].poff = 0; q[qn].depth = 0; qn++;

    while (head < qn) {
        CASHNODE n = q[head++];
        uint64_t klass = u_klass(n.addr);
        uint32_t isz = 0;
        unsigned want = 0x120, o;
        static uint8_t buf[0x400];

        if (!u_class_name(klass, cn, sizeof cn)) strcpy(cn, "?");
        if (PL(klass)) {
            isz = rr_u32(klass + U_CLASS_INST_SIZE);
            if (isz >= 0x18 && isz < 0x401) want = isz;
        }
        while (want > 0x18 && !rr_read(n.addr, buf, want)) want -= 8;
        if (!rr_read(n.addr, buf, want)) continue;

        /* 4-byte granularity catches an int32 wallet that is not 8-aligned. */
        for (o = 0x10; o + 4 <= want; o += 4) {
            int32_t v32;
            memcpy(&v32, buf + o, 4);
            if ((long long)v32 == amount) {
                out("[cashscan] HIT int32 %lld at %016llX  [%s]%s\n", amount,
                    (unsigned long long)(n.addr + o), cn,
                    n.parent ? "" : " (root object)");
                if (n.parent)
                    out("[cashscan]    reached from %016llX +0x%X\n",
                        (unsigned long long)n.parent, n.poff);
                hits++;
            }
            if (o + 8 <= want) {
                int64_t v64;
                memcpy(&v64, buf + o, 8);
                if (v64 == amount) {
                    out("[cashscan] HIT int64 %lld at %016llX  [%s]\n", amount,
                        (unsigned long long)(n.addr + o), cn);
                    hits++;
                }
            }
        }

        /* Any IntData/Int32Data in the graph is worth listing by value even when
         * it does not match: it shows what the wallet-sized fields look like. */
        if (strstr(cn, "IntData") || strstr(cn, "Int32Data")) {
            out("[cashscan]   intdata %016llX %s value=%d\n",
                (unsigned long long)n.addr, cn, rr_i32(n.addr + 0x18));
        }

        if (n.depth >= maxdepth) continue;
        for (o = 0x10; o + 8 <= want; o += 8) {
            uint64_t v, k2;
            char c2[96];
            memcpy(&v, buf + o, 8);
            if (!PL(v)) continue;
            k2 = u_klass(v);
            if (!u_class_name(k2, c2, sizeof c2)) continue;
            if (qn >= (int)(sizeof(q) / sizeof(q[0]))) break;
            if (cash_visited(q, qn, v)) continue;
            q[qn].addr = v; q[qn].parent = n.addr; q[qn].poff = o; q[qn].depth = n.depth + 1; qn++;
        }
    }
    out("[cashscan] %d object(s) walked, %d hit(s)\n", qn, hits);
    return hits ? 0 : 6;
}

/* Read a printable class name from a candidate Il2CppClass. Check the
 * embedded type self-pointer at both supported offsets and report the result
 * as stronger/weaker evidence rather than assuming one universal layout.
 */
static int klass_name_at(uint64_t v, char* name, size_t n, int* strong) {
    uint64_t image, self;
    int i, any = 0;

    *strong = 0;
    if (!PL(v) || (v & 7)) return 0;
    image = rr_u64(v);
    if (!PL(image)) return 0;
    if (!u_class_name(v, name, n)) return 0;
    for (i = 0; name[i] && i < (int)n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 32 || c > 126) return 0;
        any = 1;
    }
    if (!any) return 0;
    if (rr_read(v + 0x20, &self, sizeof self) && self == v) *strong = 1;
    else if (rr_read(v + 0x18, &self, sizeof self) && self == v) *strong = 1;
    return 1;
}

/* Distinct class names seen behind the value matches, so a class that appears
 * many times can be told from a one-off false positive at a glance. */
typedef struct { char name[64]; int count, strong; } CASHCLS;
static CASHCLS g_cashcls[48];
static int g_ncashcls;

static void cashcls_note(const char* n, int strong) {
    int i;
    for (i = 0; i < g_ncashcls; ++i) {
        if (strcmp(g_cashcls[i].name, n) == 0) { g_cashcls[i].count++; g_cashcls[i].strong |= strong; return; }
    }
    if (g_ncashcls < (int)(sizeof(g_cashcls) / sizeof(g_cashcls[0]))) {
        memset(&g_cashcls[g_ncashcls], 0, sizeof(g_cashcls[g_ncashcls]));
        strncpy(g_cashcls[g_ncashcls].name, n, sizeof(g_cashcls[g_ncashcls].name) - 1);
        g_cashcls[g_ncashcls].count = 1;
        g_cashcls[g_ncashcls].strong = strong;
        g_ncashcls++;
    }
}

/* Report one hit, with the class of the object that contains it found by
 * scanning back for the object header (klass pointer at offset 0). Returns 1
 * when a class was identified, 0 when the hit was just a number. */
static int cashfind_report(uint64_t hit, long long amount, int verbose) {
    char cn[96];
    unsigned off;
    for (off = 0x10; off <= 0x400; off += 8) {
        uint64_t base = hit - off;
        int strong = 0;
        if (base < 0x10000) break;
        if (klass_name_at(base, cn, sizeof cn, &strong)) {
            cashcls_note(cn, strong);
            if (verbose)
                out("[cashfind] %016llX = %lld   in %s +0x%X (%s)\n",
                    (unsigned long long)hit, amount, cn, off, strong ? "strong" : "weak");
            return 1;
        }
    }
    return 0;
}

/* --cashfind searches committed memory for a supplied int32 value and
 * keeps matches near a plausible managed-object header. This filters noise
 * but does not prove that a matched field controls the displayed amount.
 */
static int run_cashfind(long long amount) {
    enum { BATCH = 64, CHUNK = 0x1000, MAXSHOW = 80 };
    uint64_t addr = 0x10000;
    const uint64_t limit = 0x7FFFFFFEFFFFull;
    uint8_t* pool;
    long chunks = 0;
    int hits = 0, raw = 0;
    long long last_mb = -1;

    if (!rr_attach(g_exe)) { out("[cashfind] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[cashfind] kernel backend unavailable\n"); return 3; }
    pool = (uint8_t*)malloc((size_t)BATCH * CHUNK);
    if (!pool) return 6;
    out("[cashfind] searching all private memory for the int32 %lld\n", amount);

    /* Check class identification against the independently resolved local
     * player before interpreting search results. Failure here makes negative
     * results from the same identification logic inconclusive.
     */
    {
        uint64_t lp = rr_local_player();
        if (!lp) {
            out("[cashfind] self-check skipped: no local player flagged yet\n");
        } else {
            uint64_t k = u_klass(lp);
            char n[96];
            int strong = 0;
            if (klass_name_at(k, n, sizeof n, &strong))
                out("[cashfind] self-check: player klass %016llX -> %s (%s)\n",
                    (unsigned long long)k, n, strong ? "strong" : "weak");
            else {
                free(pool);
                out("[cashfind] self-check FAILED: could not name the local player's own class\n"
                    "[cashfind] the identification logic is broken, so a scan would mean nothing - stop\n");
                return 7;
            }
        }
    }

    while (addr < limit) {
        RR_REGION rg;
        if (!rr_query_region(addr, &rg) || !rg.size) { addr += 0x10000; continue; }
        {
            uint64_t start = rg.base < 0x10000 ? 0x10000 : rg.base;
            uint64_t end = rg.base + rg.size;
            uint32_t pr = rg.protect & 0xFF;
            int usable = rg.state == 0x1000 && rg.type == 0x20000 &&
                         pr != 0 && !(pr & 0x01) && !(pr & 0x100);
            uint64_t q;
            for (q = start; usable && q < end; q += (uint64_t)BATCH * CHUNK) {
                RR_RD_REQ req[BATCH];
                int n = 0, i;
                for (i = 0; i < BATCH && q + (uint64_t)i * CHUNK < end; i++) {
                    uint64_t a = q + (uint64_t)i * CHUNK;
                    unsigned sz = (unsigned)((end - a) < CHUNK ? (end - a) : CHUNK);
                    req[n].addr = a; req[n].size = sz; req[n].dst = pool + (size_t)n * CHUNK;
                    memset(req[n].dst, 0, sz);
                    n++;
                }
                if (!n) break;
                if (rr_read_batch(req, n) <= 0) g_cashfind_bad++;
                for (i = 0; i < n; i++) {
                    uint8_t* p = (uint8_t*)(pool + (size_t)i * CHUNK);
                    unsigned o;
                    for (o = 0; o + 4 <= req[i].size; o += 4) {
                        int32_t v;
                        memcpy(&v, p + o, 4);
                        if ((long long)v != amount) continue;
                        raw++;
                        if (cashfind_report(req[i].addr + (uint64_t)o, amount, hits < MAXSHOW))
                            hits++;
                    }
                }
                chunks += n;
                {
                    long long mb = ((long long)chunks * CHUNK) >> 20;
                    if (mb != last_mb) {
                        last_mb = mb;
                        out("[cashfind] %lld MB read, %d raw, %d identified\n", mb, raw, hits);
                    }
                }
            }
            addr = (end > addr) ? end : addr + 0x10000;
        }
    }
    free(pool);
    out("[cashfind] %ld chunks, %d value(s) matched, %d inside an identifiable object%s\n",
        chunks, raw, hits, hits >= MAXSHOW ? " (display limit reached)" : "");
    /* Group matches by candidate class to highlight repeated patterns for
     * further inspection. Match frequency alone does not establish field meaning.
     */
    if (g_ncashcls) {
        int i, k;
        out("[cashfind] classes behind the matches:\n");
        for (i = 0; i < g_ncashcls; ++i) {
            int best = i;
            for (k = i + 1; k < g_ncashcls; ++k)
                if (g_cashcls[k].count > g_cashcls[best].count) best = k;
            if (best != i) { CASHCLS t = g_cashcls[i]; g_cashcls[i] = g_cashcls[best]; g_cashcls[best] = t; }
            out("  %-40s %3d  %s\n", g_cashcls[i].name, g_cashcls[i].count,
                g_cashcls[i].strong ? "strong" : "weak");
        }
    }
    if (g_cashfind_bad)
        out("[cashfind] WARNING: %ld batches returned no data\n", g_cashfind_bad);
    return hits ? 0 : 6;
}

/* --xfprobe samples both character transform fields and counts observed
 * changes. Comparing their cadence helps separate replicated updates from
 * rendered interpolation. The observed rate depends on the current session.
 */
static int run_xfprobe(int ms) {
    static RR_PLAYER players[RR_MAX_PLAYERS];
    RR_CAMERA cam;
    uint64_t addr = 0, t58 = 0, t60 = 0;
    float pa[3], pb[3];
    int have = 0, ca = 0, cb = 0, differ = 0, samples = 0;
    DWORD last_a = 0, last_b = 0;
    long sum_a = 0, sum_b = 0;

    if (!rr_attach(g_exe)) { out("[xfprobe] '%s' is not running\n", g_exe); return 2; }
    if (!rr_drv_open()) { out("[xfprobe] kernel backend unavailable\n"); return 3; }
    if (!game_init()) { out("[xfprobe] no world - get into a match first\n"); return 4; }

    int n = game_snapshot(players, RR_MAX_PLAYERS, &cam);
    float best = 1e30f;
    int best_i = -1;
    for (int i = 0; i < n; ++i) {
        if (!players[i].valid || players[i].local || players[i].is_loot ||
            players[i].is_vehicle || players[i].dead) continue;
        if (players[i].dist > 0.5f && players[i].dist < best) {
            best = players[i].dist;
            best_i = i;
        }
    }
    if (best_i < 0) { out("[xfprobe] no remote player in view (%d entries)\n", n); return 5; }

    addr = players[best_i].addr;
    t58 = rr_u64(addr + RR_OFF_CHAR_TRANSFORM);
    t60 = rr_u64(addr + RR_OFF_CHAR_REPL_TRANSFORM);
    out("[xfprobe] %d entries, target %016llX at %.1f m\n",
        n, (unsigned long long)addr, (double)best);
    out("[xfprobe] Transform          0x58 -> %016llX\n", (unsigned long long)t58);
    out("[xfprobe] ReplicatedTransform 0x60 -> %016llX\n", (unsigned long long)t60);
    if (!PL(t58) && !PL(t60)) {
        out("[xfprobe] neither offset resolved to a model - offsets are stale\n");
        return 6;
    }
    if (PL(t58) && rr_read(t58 + 0x10, pa, sizeof(pa)) == 0) memset(pa, 0, sizeof(pa));
    if (PL(t60) && rr_read(t60 + 0x10, pb, sizeof(pb)) == 0) memset(pb, 0, sizeof(pb));
    have = 1;

    if (ms < 500) ms = 500;
    if (ms > 5000) ms = 5000;
    out("[xfprobe] sampling for %d ms - keep the target moving\n", ms);
    DWORD t0 = timeGetTime();
    for (;;) {
        DWORD now = timeGetTime();
        if ((int)(now - t0) >= ms) break;
        if (PL(t58)) {
            float v[3];
            if (rr_read(t58 + 0x10, v, sizeof(v)) && memcmp(v, pa, sizeof(v)) != 0) {
                if (have && last_a) sum_a += (long)(now - last_a);
                ++ca;
                last_a = now;
                memcpy(pa, v, sizeof(pa));
            }
        }
        if (PL(t60)) {
            float v[3];
            if (rr_read(t60 + 0x10, v, sizeof(v)) && memcmp(v, pb, sizeof(v)) != 0) {
                if (have && last_b) sum_b += (long)(now - last_b);
                ++cb;
                last_b = now;
                memcpy(pb, v, sizeof(pb));
            }
        }
        if (PL(t58) && PL(t60) && memcmp(pa, pb, sizeof(pa)) != 0) ++differ;
        ++samples;
        Sleep(1);
    }

    out("[xfprobe] %d samples over %d ms\n", samples, ms);
    out("[xfprobe] 0x58 Transform          : %d changes, mean interval %.1f ms\n",
        ca, ca > 1 ? (double)sum_a / (double)(ca - 1) : 0.0);
    out("[xfprobe] 0x60 ReplicatedTransform: %d changes, mean interval %.1f ms\n",
        cb, cb > 1 ? (double)sum_b / (double)(cb - 1) : 0.0);
    out("[xfprobe] samples where the two disagree: %d of %d\n", differ, samples);
    out("[xfprobe] --- read this ---\n");
    out("[xfprobe] an interval near the simulated tick is the network transform;\n"
        "[xfprobe] one changing far more often is interpolated and is what the\n"
        "[xfprobe] overlay should be reading. If they never disagree, 0x60 is not\n"
        "[xfprobe] a separate transform on this build and the fix has to be\n"
        "[xfprobe] extrapolation by time-since-last-change instead.\n");
    return 0;
}

/* --aimtest samples the camera around a known SendInput movement to
 * estimate the current counts-to-angle ratio. No observed rotation can have
 * several causes, including focus, input filtering or a stale camera sample.
 */
static float aimtest_yaw(const RR_CAMERA* c) {
    return atan2f(c->fwd.x, c->fwd.z) * 57.29577951f;
}

static int run_aimtest(void) {
    static RR_PLAYER players[RR_MAX_PLAYERS];
    RR_CAMERA cam;
    float before, after;
    int n;

    if (!rr_attach(g_exe)) {
        out("[aimtest] '%s' is not running\n", g_exe);
        return 2;
    }
    if (!rr_drv_open()) {
        out("[aimtest] kernel backend unavailable\n");
        return 3;
    }
    if (!game_init()) {
        out("[aimtest] no world - get into a match first\n");
        return 4;
    }

    n = game_snapshot(players, RR_MAX_PLAYERS, &cam);
    if (!cam.valid) {
        out("[aimtest] camera invalid (players=%d) - cannot measure\n", n);
        return 5;
    }
    before = aimtest_yaw(&cam);
    out("[aimtest] players=%d  yaw before = %.3f deg\n", n, before);
    out("[aimtest] click into the game now - injecting in 5 s\n");
    Sleep(5000);

    out("[aimtest] sending 20 x +8 px horizontal\n");
    for (int i = 0; i < 20; i++) {
        aa_move_mouse(8, 0);
        Sleep(15);
    }
    Sleep(250);

    n = game_snapshot(players, RR_MAX_PLAYERS, &cam);
    after = cam.valid ? aimtest_yaw(&cam) : before;
    out("[aimtest] players=%d  yaw after  = %.3f deg  (delta %.3f)\n", n, after,
        after - before);

    /* Estimate mouse counts per degree from the observed yaw change. This
     * calibration depends on the current game sensitivity and valid camera reads.
     */
    float counts_sent = 20.0f * 8.0f;
    if (fabsf(after - before) > 0.05f) {
        float delta = fabsf(after - before);
        float deg_per_count = delta / counts_sent;
        float rad_per_count = deg_per_count * (3.14159265f / 180.0f);
        /* aa_aim_cal is counts per REFERENCE pixel (1080p, 60 deg vertical),
         * not counts per screen pixel. The old aimtest used fov/height, which
         * over- or under-aimed by up to 80% depending on the current FOV. */
        float rad_per_ref_px = (2.0f * 0.57735027f) / 1080.0f;
        int cal = (int)(rad_per_ref_px / rad_per_count * 100.0f + 0.5f);
        if (cal < 10) cal = 10;
        if (cal > 2000) cal = 2000;
        out("[aimtest] PASS: injected input moves the view (delta %.3f deg for %.0f counts)\n",
            after - before, (double)counts_sent);
        out("[aimtest] CALIBRATION %.2f mouse counts per degree   (%.4f deg per count)\n",
            (double)(counts_sent / delta), (double)deg_per_count);
        out("[aimtest] counts per reference pixel (1080p / 60 deg): %.4f\n",
            (double)((float)cal / 100.0f));
        out("[aimtest] set aa_aim_cal=%d  (saved to CoreRR.cfg)\n", cal);
        br_config_set(br_get(), "aa_aim_cal", cal);
        br_config_save();
    } else
        out("[aimtest] FAIL: the view did not move. The game is not accepting\n"
            "           injected mouse input, so no aim tuning can help.\n");
    return 0;
}

/* --ctxread requests a thread context and logs the returned status.
 * It requests no suspension or register modification. The result tests this
 * driver operation only; it does not establish thread execution behavior.
 */
static int find_game_threads(uint32_t pid, uint32_t* out, int max);

static int run_ctxread(void) {
    uint32_t tids[64];
    int n, got = 0, denied = 0;
    long first_fail = 0;

    if (!rr_attach(g_exe)) {
        out("[ctx] '%s' is not running\n", g_exe);
        return 2;
    }
    if (!rr_drv_open()) {
        out("[ctx] kernel backend unavailable (map the new kernel-mode.sys)\n");
        return 3;
    }

    n = find_game_threads(g_rr_pid, tids, 64);
    out("[ctx] pid %u, %d thread(s)\n", g_rr_pid, n);
    if (!n) return 4;

    for (int i = 0; i < n && i < 16; i++) {
        RR_THREAD_CTX ctx;
        long st = rr_drv_get_context(tids[i], &ctx);

        if (st == 0 && ctx.ok) {
            got++;
            out("[ctx] tid %-6u rip=%016llX rsp=%016llX rbp=%016llX flags=%08llX\n",
                tids[i], (unsigned long long)ctx.rip, (unsigned long long)ctx.rsp,
                (unsigned long long)ctx.rbp, (unsigned long long)ctx.rflags);
        } else {
            denied++;
            if (!first_fail) first_fail = st;
        }
    }

    out("[ctx] %d context(s) readable, %d not", got, denied);
    if (denied && first_fail)
        out(" (first status %08lX)\n", (unsigned long)first_fail);
    else
        out("\n");

    if (!got) {
        out("[ctx] no context obtainable - a context hijack is not available\n"
            "      on this system, and the write-only feature set stands.\n");
        return 5;
    }
    out("[ctx] contexts are readable; the next step is a stub that restores\n"
        "      the saved registers before resuming.\n");
    return 0;
}

/* Enumerate up to max thread IDs belonging to pid. Return the stored count,
 * or zero if the process has no matching threads or enumeration fails.
 */
static int find_game_threads(uint32_t pid, uint32_t* out, int max) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    int n = 0;

    if (snap == INVALID_HANDLE_VALUE) return 0;
    memset(&te, 0, sizeof(te));
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID != pid) continue;
            if (n < max) out[n++] = te.th32ThreadID;
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return n;
}

/* Driver write self-test. */

/* --writetest checks driver reads and writes against a buffer owned by
 * this process, including rejection of an invalid address and split-batch
 * behavior. It requires the driver; it is separate from --selftest.
 */
static int run_writetest(void) {
    const size_t N = 64;
    uint8_t pattern[64], back[64];
    uint8_t* buf;
    int pass = 0, fail = 0;

    out("driver write test\n");

    if (!rr_drv_open()) {
        out("FAIL: driver not available (mapped? elevated? session key?)\n");
        return 1;
    }

    buf = (uint8_t*)VirtualAlloc(NULL, N, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!buf) {
        out("FAIL: could not allocate the test buffer\n");
        rr_drv_close();
        return 1;
    }

    /* Address requests to this process so the test uses its own allocation. */
    g_rr_pid = GetCurrentProcessId();
    out("target pid %u (this process)\n", (unsigned)g_rr_pid);
    out("buffer %p, %u bytes\n", (void*)buf, (unsigned)N);

    for (size_t i = 0; i < N; i++) pattern[i] = (uint8_t)(0xA5u ^ (unsigned)(i * 7u));
    memset(buf, 0, N);

    if (rr_write((uint64_t)(uintptr_t)buf, pattern, N)) {
        pass++;
        out("write: accepted\n");
    } else {
        fail++;
        out("FAIL: rr_write rejected\n");
    }

    memset(back, 0, sizeof(back));
    if (!rr_read((uint64_t)(uintptr_t)buf, back, N)) {
        fail++;
        out("FAIL: read back rejected\n");
    } else if (memcmp(back, pattern, N) != 0) {
        fail++;
        out("FAIL: memory does not hold what was written\n");
    } else {
        pass++;
        out("read back: %u bytes match\n", (unsigned)N);
    }

    /* A write to an address no process maps must be refused, not "succeed":
     * reporting a failed write as done is the failure mode that would make a
     * feature look like it worked while changing nothing. */
    if (rr_write(0x10, pattern, 8)) {
        fail++;
        out("FAIL: write to 0x10 reported success\n");
    } else {
        pass++;
        out("write to 0x10 correctly refused\n");
    }

    /* Check a 64-page request (256 KiB) to exercise client-side splitting
     * across the driver reply limit. Verify item statuses and returned contents.
     */
    {
        enum { PAGES = 64, PSIZE = 0x1000 };
        const size_t BIG = (size_t)PAGES * PSIZE;
        static uint8_t back2[PAGES * PSIZE];
        uint8_t* big = (uint8_t*)VirtualAlloc(NULL, BIG, MEM_COMMIT | MEM_RESERVE,
                                              PAGE_READWRITE);
        if (!big) {
            fail++;
            out("FAIL: could not allocate the batch buffer\n");
        } else {
            RR_RD_REQ req[PAGES];
            int i, got, match = 1;
            size_t k;
            for (k = 0; k < BIG; k++) big[k] = (uint8_t)(k * 13u + 7u);
            memset(back2, 0, sizeof(back2));
            for (i = 0; i < PAGES; i++) {
                req[i].addr = (uint64_t)(uintptr_t)(big + (size_t)i * PSIZE);
                req[i].size = PSIZE;
                req[i].dst = back2 + (size_t)i * PSIZE;
            }
            got = rr_read_batch(req, PAGES);
            for (k = 0; k < BIG && match; k++) if (back2[k] != big[k]) match = 0;
            if (got == PAGES && match) {
                pass++;
                out("batch read: %d x 4 KB copied and matched (%u KB)\n",
                    PAGES, (unsigned)(BIG >> 10));
            } else {
                fail++;
                out("FAIL: batch read returned %d of %d want, content %s\n",
                    got, PAGES, match ? "ok" : "MISMATCH");
            }
            VirtualFree(big, 0, MEM_RELEASE);
        }
    }

    VirtualFree(buf, 0, MEM_RELEASE);
    g_rr_pid = 0;
    rr_drv_close();

    out("result: %d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}

/* Main. */

/* Scanner entry points live in their own translation units (rr_nodescan.c,
 * rr_classscan.c) because they own a whole-address-space read loop and have
 * nothing to do with the overlay. */
int run_nodescan(const char* text);
int run_classscan(const char* text);

/* `--no-pause`: the diagnostic modes normally wait for a key so a double-clicked
 * window does not vanish, but a .bat driving them would block forever. */
static int g_cli_no_pause;

static void cli_pause(void) {
    if (g_cli_no_pause) return;
    cli_pause();
}

/* Read-only, headless sample of the same pose filter used by the renderer. */
static int run_chamdiag(int trace) {
    if (!rr_attach(g_exe) || !rr_drv_open()) { out("attach or driver unavailable\n"); return 2; }
    BR_Config* cfg=br_get();
    cfg->enabled=1; cfg->cham_on=1; cfg->show_self=0;
    cfg->vehicle_chams=0; cfg->show_loot=0; cfg->show_loot_nodes=0; cfg->aa_on=0;
    out("initializing live reader\n");
    uint64_t world_hint=0;
    FILE* status=fopen("..\\1_run\\status.log","r");
    if (status) {
        char line[512];
        while (fgets(line,sizeof(line),status)) {
            char* found=strstr(line,"world=");
            if (found) world_hint=_strtoui64(found+6,NULL,16);
        }
        fclose(status);
    }
    if (!game_pose_diag_init(world_hint)) { out("live roster unavailable\n"); return 3; }
    game_pose_diag_enable(); cham_diag_enable();
    FILE* trace_file=trace?fopen("chamtrace.csv","w"):NULL;
    uint64_t trace_target=0;
    if (trace && !trace_file) { out("could not open trace file\n"); return 4; }
    if (trace_file) {
        fprintf(trace_file,"utc_ms,tick_ms,frame,id,player_x,player_y,player_z");
        const char* labels[4]={"head","neck","left","right"};
        for(int b=0;b<4;++b) for(int k=0;k<12;++k) fprintf(trace_file,",%s_%d",labels[b],k);
        fputc('\n',trace_file);
    }
    static RR_PLAYER players[RR_MAX_PLAYERS]; RR_CAMERA camera;
    DWORD start=timeGetTime(), report=start;
    unsigned ticks=0, players_seen=0;
    while (timeGetTime()-start < (trace?90000u:30000u)) {
        int n=game_snapshot(players,RR_MAX_PLAYERS,&camera);
        if (trace_file && !trace_target) {
            int chosen=-1;
            for (int i=0;i<n;++i) if (players[i].valid && !players[i].local && !players[i].is_loot &&
                !players[i].is_vehicle && players[i].cham_valid) {
                if (!_stricmp(players[i].name,"Ranzar")) { chosen=i; break; }
            }
            if (chosen>=0) { trace_target=players[chosen].addr; out("trace target name=%s id=%d\n",players[chosen].name,players[chosen].id); }
        }
        for (int i=0;i<n;++i) {
            if (players[i].valid && !players[i].local && !players[i].is_vehicle && !players[i].is_loot) ++players_seen;
            cham_diag_sample(&players[i]);
            if (trace_file && trace_target && players[i].addr==trace_target && players[i].cham_valid) {
                FILETIME ft; ULARGE_INTEGER utc;
                GetSystemTimeAsFileTime(&ft); utc.LowPart=ft.dwLowDateTime; utc.HighPart=ft.dwHighDateTime;
                unsigned long long utc_ms=(utc.QuadPart-116444736000000000ULL)/10000ULL;
                RR_PLAYER* x=&players[i];
                fprintf(trace_file,"%llu,%lu,%u,%d,%.6f,%.6f,%.6f",utc_ms,(unsigned long)timeGetTime(),ticks,x->id,x->pos.x,x->pos.y,x->pos.z);
                const int bones[4]={4,3,6,17};
                for(int b=0;b<4;++b) for(int k=0;k<12;++k) fprintf(trace_file,",%.7g",x->cham_skin[bones[b]][k]);
                fputc('\n',trace_file);
            }
        }
        ++ticks;
        DWORD now=timeGetTime();
        if (now-report >= 10000) {
            RR_CHAM_DIAG c=cham_diag_results(); RR_POSE_DIAG p=game_pose_diag_results();
            out("elapsed=%lu ticks=%u observed=%u fresh=%u repeated=%u initial=%u state=%u gap=%u jump=%u max_gap_ms=%u max_jump_m=%.3f attempts=%u success=%u failed=%u mesh_reused=%u cham_reused=%u no_mesh=%u\n",
                (unsigned long)(now-start),ticks,players_seen,c.fresh,c.repeated,c.initial,c.state,c.gap,c.jump,c.max_gap_ms,c.max_jump_m,
                p.attempts,p.success,p.failed,p.reused_mesh,p.reused_cham,p.missing_rig);
            out("motion moving=%u reversals=%u bone_jumps=%u max_bone_delta_m=%.3f head_spikes=%u left_spikes=%u right_spikes=%u\n",c.moving_samples,c.reversals,c.bone_jumps,c.max_bone_delta_m,c.head_spikes,c.left_spikes,c.right_spikes);
            out("local_quaternions samples=%u neck_reversals=%u left_reversals=%u right_reversals=%u paired_reads=%u paired_changes=%u\n",p.quat_samples,p.neck_reversals,p.left_reversals,p.right_reversals,p.pair_samples,p.pair_changes);
            out("asset_rest both_arms=%u rest_then_return=%u\n",p.both_arms_rest,p.rest_reversions);
            out("rotation_return_run_lengths 1=%u 2=%u 3=%u 4=%u 5=%u 6=%u\n",p.rotation_run_return[0],p.rotation_run_return[1],p.rotation_run_return[2],p.rotation_run_return[3],p.rotation_run_return[4],p.rotation_run_return[5]);
            out("coordinated_pose_holds=%u\n",p.held_spikes);
            out("standing_samples=%u seated_samples=%u seated_holds=%u seated_root_bypass=%u\n",p.standing_samples,p.seated_samples,p.seated_holds,p.seated_root_bypass);
            out("rotation_masks none=%u head=%u left=%u head_left=%u right=%u head_right=%u arms=%u all=%u\n",p.change_mask[0],p.change_mask[1],p.change_mask[2],p.change_mask[3],p.change_mask[4],p.change_mask[5],p.change_mask[6],p.change_mask[7]);
            out("rig_mapping_joints=%u close_alternatives=%u\n",p.mapping_joints,p.mapping_ambiguous);
            out("rig_named_joints=%u name_mismatches=%u\n",p.named_joints,p.mismatched_joints);
            for (int b=0;b<RR_CHAM_BONES;++b) if (p.ambiguous_by_bone[b]) out("rig_ambiguous bone=%d count=%u\n",b,p.ambiguous_by_bone[b]);
            for (int b=0;b<RR_CHAM_BONES;++b) if (p.mismatch_by_bone[b]) out("rig_mismatch bone=%d count=%u\n",b,p.mismatch_by_bone[b]);
            report=now;
        }
        Sleep(8);
    }
    if (trace_file) fclose(trace_file);
    return 0;
}
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)nShow;
    SetUnhandledExceptionFilter(rr_crash_filter);
    hklogf_truncate_if_large();
    int mode_menu = lpCmd && strstr(lpCmd, "--menu");
    int mode_probe = lpCmd && strstr(lpCmd, "--probe");
    int mode_chamdiag = lpCmd && strstr(lpCmd, "--chamdiag");
    int mode_chamtrace = lpCmd && strstr(lpCmd, "--chamtrace");
    int mode_test = lpCmd && strstr(lpCmd, "--selftest");
    int mode_input = lpCmd && strstr(lpCmd, "--inputtest");
    int mode_write = lpCmd && strstr(lpCmd, "--writetest");
    int mode_nodescan = lpCmd && strstr(lpCmd, "--nodescan");
    int mode_classscan = lpCmd && strstr(lpCmd, "--classscan");
    int mode_lootdump = lpCmd && strstr(lpCmd, "--lootdump");
    int mode_lootset = lpCmd && strstr(lpCmd, "--lootset");
    int mode_itemset = lpCmd && strstr(lpCmd, "--itemset");
    int mode_cashscan = lpCmd && strstr(lpCmd, "--cashscan");
    int mode_cashfind = lpCmd && strstr(lpCmd, "--cashfind");
    int mode_ctx = lpCmd && strstr(lpCmd, "--ctxread");
    int mode_aimtest = lpCmd && strstr(lpCmd, "--aimtest");
    int mode_xfprobe = lpCmd && strstr(lpCmd, "--xfprobe");
    int mode_demo = lpCmd && strstr(lpCmd, "--demo");
    /* Kernel DKOM process hiding (SMX_IO_HIDE) unlinks ActiveProcessLinks and
     * triggers PatchGuard 0x109 (0x04/0x1a). Keep process hiding disabled here
     * regardless of command-line flags; overlay/menu windows already use
     * WS_EX_TOOLWINDOW so they stay hidden from the taskbar and Alt-Tab.
     */
    (void)(lpCmd && strstr(lpCmd, "--nohide"));
    /* Scripted runs must not stop at the end-of-mode prompt. */
    g_cli_no_pause = (lpCmd && strstr(lpCmd, "--no-pause")) ? 1 : 0;
    g_demo = mode_demo;
    {
        const char* e = lpCmd ? strstr(lpCmd, "--exe ") : NULL;
        if (e) {
            e += 6;
            size_t i = 0;
            while (*e && *e != ' ' && i + 1 < sizeof(g_exe)) g_exe[i++] = *e++;
            g_exe[i] = 0;
        }
    }

    if (mode_test) {
        out_open("selftest.log");
        out("RobRunESP selftest\n");
        int rc = run_selftest();
        if (getenv("RR_PAUSE")) { out("press enter..."); (void)getchar(); }
        out_close();
        return rc;
    }
    if (mode_chamdiag || mode_chamtrace) {
        out_open("chamdiag.log");
        int rc=run_chamdiag(mode_chamtrace);
        out_close();
        return rc;
    }
    if (mode_input) {
        out_open("inputtest.log");
        int secs = 30;
        const char* s = lpCmd ? strstr(lpCmd, "--inputtest") : NULL;
        if (s) { s += 11; while (*s == ' ') s++; if (*s >= '0' && *s <= '9') secs = atoi(s); }
        int rc = run_inputtest(secs);
        out_close();
        return rc;
    }
    if (mode_probe) {
        out_open("probe.log");
        out("RobRunESP probe\n");
        int rc = run_probe();
        cli_pause();
        out_close();
        return rc;
    }
    if (mode_write) {
        out_open("writetest.log");
        int rc = run_writetest();
        cli_pause();
        out_close();
        return rc;
    }
    if (mode_xfprobe) {
        int ms = 2000;
        const char* a = lpCmd ? strstr(lpCmd, "--xfprobe ") : NULL;
        if (a) { int v = atoi(a + 10); if (v > 0) ms = v; }
        out_open("xfprobe.log");
        out("RobRunESP transform probe\n");
        int rc = run_xfprobe(ms);
        cli_pause();
        out_close();
        return rc;
    }
    if (mode_aimtest) {
        out_open("aimtest.log");
        out("RobRunESP injected input test\n");
        int rc = run_aimtest();
        cli_pause();
        out_close();
        return rc;
    }
    if (mode_nodescan) {
        out_open("nodescan.log");
        out("RobRunESP node scan\n");
        const char* a = strstr(lpCmd, "--nodescan ");
        int rc = run_nodescan(a ? a + 11 : "node_cash_1");
        cli_pause();
        out_close();
        return rc;
    }
    if (mode_cashfind) {
        const char* a = lpCmd ? strstr(lpCmd, "--cashfind ") : NULL;
        long long amount = 0;
        if (a) (void)sscanf(a + 11, "%lld", &amount);
        out_open("cashfind.log");
        out("RobRunESP whole-heap value search");
        int rc = run_cashfind(amount);
        out_close();
        return rc;
    }
    if (mode_cashscan) {
        const char* a = lpCmd ? strstr(lpCmd, "--cashscan ") : NULL;
        long long amount = 0;
        int depth = 3;
        if (a) (void)sscanf(a + 11, "%lld %d", &amount, &depth);
        if (depth < 1) depth = 1;
        if (depth > 5) depth = 5;
        out_open("cashscan.log");
        out("RobRunESP cash field scan");
        int rc = run_cashscan(amount, depth);
        out_close();
        return rc;
    }
    if (mode_itemset) {
        const char* a = lpCmd ? strstr(lpCmd, "--itemset ") : NULL;
        int value = 0;
        char filt[64];
        memset(filt, 0, sizeof filt);
        strcpy(filt, "cash");
        if (a) (void)sscanf(a + 10, "%d %63s", &value, filt);
        out_open("itemset.log");
        out("RobRunESP item value write");
        int rc = run_itemset(filt, value);
        out_close();
        return rc;
    }
    if (mode_lootset) {
        const char* a = lpCmd ? strstr(lpCmd, "--lootset ") : NULL;
        int vmin = 0, vmax = 0;
        char filt[64];
        memset(filt, 0, sizeof filt);
        strcpy(filt, "cash");
        if (a) (void)sscanf(a + 10, "%d %d %63s", &vmin, &vmax, filt);
        out_open("lootset.log");
        out("RobRunESP loot table write\n");
        int rc = run_lootset(filt, vmin, vmax);
        out_close();
        return rc;
    }
    if (mode_lootdump) {
        const char* a = lpCmd ? strstr(lpCmd, "--lootdump ") : NULL;
        const char* f = a ? a + 11 : "";
        out_open("lootdump.log");
        out("RobRunESP loot object dump\n");
        int rc = run_lootdump(f);
        out_close();
        return rc;
    }
    if (mode_classscan) {
        /* run_classscan owns its own log and console; it must not share the
         * out() file handle or the two would truncate each other's log. */
        const char* a = strstr(lpCmd, "--classscan ");
        int rc = run_classscan(a ? a + 12 : "LootNodeModel,InventoryItemDescription");
        return rc;
    }
    if (mode_ctx) {
        out_open("ctxread.log");
        out("RobRunESP thread context probe\n");
        int rc = run_ctxread();
        cli_pause();
        out_close();
        return rc;
    }

    g_sw = GetSystemMetrics(SM_CXSCREEN);
    g_sh = GetSystemMetrics(SM_CYSCREEN);

    InitializeCriticalSection(&g_cs);
    InterlockedExchange(&g_cs_ready, 1);
    br_get();                       /* allocates the shared config + defaults */
    br_config_load();

    int mode_open = lpCmd && strstr(lpCmd, "--open");
    if (!mode_menu && !mode_demo) {
        if (!rr_drv_open()) {
            MessageBoxA(NULL, "Kernel backend unavailable - load the driver in SUPPLY Loader first",
                        "SUPPLY Menu", 0);
            return 2;
        }
        (void)rr_attach(GAME_EXE);
        br_get()->telem_game_pid = (int)g_rr_pid;
        /* Run discovery on ReadThread because scanning can take seconds. This
         * keeps the window, menu and hotkeys responsive while the footer shows progress.
         */
        g_show_footer = 1;
        snprintf(g_status, sizeof(g_status),
                 g_rr_pid ? "starting - discovering world..." : "waiting for ROB RUN.exe...");
    }
    if (mode_demo) {
        snprintf(g_status, sizeof(g_status), "DEMO - synthetic players");
        g_show_footer = 1;
    }
    /* Standalone UI or --open opens immediately; toggle anytime with Right Shift. */
    br_set_standalone_menu((mode_menu || mode_demo) ? 1 : 0);
    br_set_menu_visible((mode_menu || mode_open) ? 1 : 0);
    br_start_menu();

    WNDCLASSA wc;
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = OverlayProc;
    wc.hInstance = hInst;
    wc.lpszClassName = "RR_Overlay";
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    g_hwnd = CreateWindowExA(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        "RR_Overlay",
        (!mode_demo && br_get()->nv_overlay_hook) ? "NVIDIA GeForce Overlay Host" : "RobRunESP",
        WS_POPUP | WS_VISIBLE, 0, 0, g_sw, g_sh,
        NULL, NULL, hInst, NULL);
    if (!g_hwnd) return 4;

    SetLayeredWindowAttributes(g_hwnd, 0, 255, LWA_ALPHA);
    if (!mode_menu && !mode_demo) sync_overlay_host_hook(1);
    sync_overlay_streamproof();

    /* Real system hotkeys: delivered as WM_HOTKEY to the overlay thread even
     * while the game (or the menu) has the foreground. MOD_NOREPEAT so holding
     * the key does not flap the menu. The polled path in the render thread
     * covers the keys another application already registered. */
    g_hk_menu = 0;
    g_hk_esp  = 0;
    g_hk_quit = 0;
    g_kb_hook = SetWindowsHookExW(WH_KEYBOARD_LL, kb_hook_proc, GetModuleHandleW(NULL), 0);
    if (!mode_menu && !mode_demo) { sync_game_window(); SetTimer(g_hwnd, 18, 33, NULL); }
    int raw_ok = raw_input_on();
    hklogf("init RSHIFT=%d INSERT=%d END=%d llhook=%d rawinput=%d",
           g_hk_menu, g_hk_esp, g_hk_quit, g_kb_hook ? 1 : 0, raw_ok);

    if (!mode_menu && !mode_demo) rr_los_start();
    HANDLE hRead = NULL, hRender = NULL;
    if (!mode_menu) hRead = CreateThread(NULL, 0, ReadThread, NULL, 0, NULL);
    if (!mode_menu) hRender = CreateThread(NULL, 0, RenderThread, NULL, 0, NULL);

    if (!mode_menu && !mode_demo && g_hwnd) {
        RECT rc;
        GetClientRect(g_hwnd, &rc);
        int vw = rc.right - rc.left, vh = rc.bottom - rc.top;
        if (vw > 0 && vh > 0 && !gpu_ready()) gpu_init(g_hwnd, vw, vh);
    }

    MSG msg;
    while (!InterlockedCompareExchange(&g_quit, 0, 0)) {
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                InterlockedExchange(&g_quit, 1);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        if (InterlockedCompareExchange(&g_quit, 0, 0)) break;

        if (!mode_menu && !mode_demo && g_hwnd) {
            sync_overlay_host_hook(0);
            sync_overlay_streamproof();
            render_overlay_frame(g_hwnd, 0);
        }

        int wait_vblank = !mode_menu && !mode_demo && gpu_frame_pending();
        int active_ov = !mode_menu && !mode_demo && overlay_should_render();
        int notify_fading = active_ov ? notifies_animating_now(timeGetTime()) : 0;
        int rem_ms = active_ov ? gpu_ms_until_frame_ready() : 25;
        DWORD wait_ms = wait_vblank ? 20 : ((mode_menu || mode_demo) ? 32 : (notify_fading ? (DWORD)(rem_ms > 0 && rem_ms < 16 ? rem_ms : 12) : (active_ov ? (DWORD)(rem_ms > 0 ? rem_ms : 1) : 25)));
        gpu_pump_wait(wait_vblank, wait_ms);
    }

    InterlockedExchange(&g_quit, 1);
    br_stop_menu();
    if (hRender) { WaitForSingleObject(hRender, 3000); CloseHandle(hRender); hRender = NULL; }
    triggerbot_release_held();
    if (hRead) { WaitForSingleObject(hRead, 3000); CloseHandle(hRead); hRead = NULL; }
    rr_game_stop();
    rr_los_stop();
    br_config_save();
    gpu_shutdown();
    if (g_kb_hook) { UnhookWindowsHookEx(g_kb_hook); g_kb_hook = NULL; }
    if (g_hwnd && g_hk_quit) { UnregisterHotKey(g_hwnd, 3); g_hk_quit = 0; }
    if (g_hwnd && IsWindow(g_hwnd)) {
        if (g_nv_hooked) SetWindowLongPtrA(g_hwnd, GWLP_HWNDPARENT, 0);
        KillTimer(g_hwnd, 18);
        DestroyWindow(g_hwnd);
        g_hwnd = NULL;
    }
    /* After all worker threads and GPU state exit, close this client device
     * handle. The mapped kernel image remains resident. */
    rr_drv_close();
    return 0;
}

















































