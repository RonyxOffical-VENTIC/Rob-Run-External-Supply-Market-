/* menu_webview.cpp - WebView2 host for the embedded HTML settings menu.
 *
 * A dedicated window thread hosts the page compiled into app.rc. BR_Config
 * provides settings shared with the overlay. Messages are strings:
 *   HTML -> host: set:<key>:<int>, col:<index>:r,g,b, act:save|load,
 *                 drag:<x>,<y>,<dx>,<dy>, dragend:, close:, hello:
 *   host -> HTML: state:<json>, telem:<json>, toast:<text>
 * See msg_cb() for commands and build_state_json() for the returned fields.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cstdlib>

#include "menu_bridge.h"
#include "app_resources.h"
#include "wv2_cb.h"
#include "rr_game.h"
#include "rr_mem.h"
#include "rr_unity.h"

/* Include the COM declarations before the WebView2 SDK header. */
#include <objbase.h>
#include <rpc.h>
#include <rpcndr.h>
#include <combaseapi.h>
#include "WebView2.h"
#include "wv2_cb_impl.h"
#pragma comment(lib, "WebView2Loader.dll.lib")

/* Menu window state. */
static HWND              g_hwnd   = NULL;
static ICoreWebView2Environment*         g_env  = nullptr;
static ICoreWebView2*                   g_wv   = nullptr;
static ICoreWebView2Controller*          g_ctl  = nullptr;

static HANDLE  g_thread     = NULL;
static DWORD   g_thread_id  = 0;
static volatile LONG g_quit = 0;
static volatile LONG g_unload = 0;
static volatile LONG g_visible = 1;
static bool    g_dragging   = false;
static bool    g_page_ready = false;
static volatile LONG g_page_ready_flag = 0;
static HRESULT g_start_error = S_OK;
static HWND    g_prev_fg = NULL;
static DWORD   g_hide_start = 0;       /* tick when the fade-out began, 0 = not fading */
static const DWORD FADE_OUT_MS = 170;  /* keep in sync with .app.off transition in menu.html */
static POINT   g_drag_origin= {0,0};   /* Window position at the start of a drag. */

static const int WIN_W = 1080;
static const int WIN_H = 690;

static PVOID         g_game_hwnd       = NULL;
static volatile LONG g_game_active     = 0;
static volatile LONG g_standalone_menu = 0;
static bool          g_user_positioned = false;
static int           g_win_w           = WIN_W;
static int           g_win_h           = WIN_H;

static DWORD WINAPI inject_beep_thread(LPVOID) {
    Beep(880, 75);
    Sleep(15);
    Beep(1320, 110);
    return 0;
}

static bool game_client_screen_rect(RECT* out, HWND* out_gw) {
    if (!out) return false;
    HWND gw = (HWND)InterlockedCompareExchangePointer(&g_game_hwnd, NULL, NULL);
    if (!gw || !IsWindow(gw) || !IsWindowVisible(gw) || IsIconic(gw)) return false;
    RECT rc;
    POINT org = { 0, 0 };
    if (!GetClientRect(gw, &rc) || !ClientToScreen(gw, &org)) return false;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 16 || h <= 16) return false;
    out->left = org.x;
    out->top = org.y;
    out->right = org.x + w;
    out->bottom = org.y + h;
    if (out_gw) *out_gw = gw;
    return true;
}

static void clamp_menu_to_rect(const RECT& bounds, int w, int h, int* x, int* y) {
    int bw = bounds.right - bounds.left;
    int bh = bounds.bottom - bounds.top;
    if (bw <= w) *x = bounds.left + (bw - w) / 2;
    else {
        if (*x < bounds.left) *x = bounds.left;
        if (*x + w > bounds.right) *x = bounds.right - w;
    }
    if (bh <= h) *y = bounds.top + (bh - h) / 2;
    else {
        if (*y < bounds.top) *y = bounds.top;
        if (*y + h > bounds.bottom) *y = bounds.bottom - h;
    }
}

static void menu_log(const char* stage, HRESULT hr) {
    if (FILE* f = fopen("wv2_error.log", "a")) {
        fprintf(f, "%lu Port menu: %s (0x%08lX)\n",
                GetTickCount(), stage, static_cast<unsigned long>(hr));
        fclose(f);
    }
}

static void menu_failed(const char* stage, HRESULT hr) {
    g_start_error = FAILED(hr) ? hr : E_FAIL;
    menu_log(stage, g_start_error);
    InvalidateRect(g_hwnd, NULL, TRUE);
}

static HRESULT navigate_menu(ICoreWebView2* webview) {
    HMODULE module = GetModuleHandleW(NULL);
    HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_MENU_HTML), MAKEINTRESOURCEW(10));
    if (!resource) return E_FAIL;
    HGLOBAL data = LoadResource(module, resource);
    const char* bytes = static_cast<const char*>(LockResource(data));
    int size = (int)SizeofResource(module, resource);
    if (!bytes || size <= 0) return E_FAIL;
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, NULL, 0);
    if (!count) return E_FAIL;
    std::wstring html((size_t)count, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes, size, &html[0], count))
        return E_FAIL;
    return webview->NavigateToString(html.c_str());
}

/* JSON serialization helpers. */
static void jcat_int(std::string& s, const char* k, int v, bool first=false){
    char b[96]; snprintf(b,sizeof(b),"%s\"%s\":%d", first?"":",",k,v); s+=b;
}
static std::string build_state_json(BR_Config* b) {
    std::string s("{");
#define BR_JSON(field, initial, minimum, maximum) jcat_int(s, #field, b->field, s.size() == 1);
    BR_SETTINGS(BR_JSON)
#undef BR_JSON
    s += ",\"colors\":{";
    for (int i = 0; i < BR_COLOR_COUNT; ++i) {
        char rgb[40];
        snprintf(rgb, sizeof(rgb), "%s\"%d\":[%u,%u,%u]", i ? "," : "", i,
                 (unsigned)b->color[i].rgb[0], (unsigned)b->color[i].rgb[1], (unsigned)b->color[i].rgb[2]);
        s += rgb;
    }
    s += "}}";
    return s;
}

static void json_cat_str(std::string& s, const char* txt);

static std::string build_telem_json(BR_Config* b) {
    static char s_user[64] = {0};
    if (!s_user[0]) {
        DWORD n = GetEnvironmentVariableA("PRESTIGE_USER", s_user, sizeof(s_user));
        if (n == 0 || n >= sizeof(s_user)) strcpy_s(s_user, sizeof(s_user), "supply");
    }
    std::string s("{");
    jcat_int(s,"pid",b->telem_game_pid,1);
    jcat_int(s,"targets",b->telem_targets);
    jcat_int(s,"los",b->telem_los_state);
    s += ",\"user\":";
    json_cat_str(s, s_user);
    s += "}";
    return s;
}

static void json_cat_str(std::string& s, const char* txt) {
    s += '"';
    if (txt) {
        for (const unsigned char* p = (const unsigned char*)txt; *p; ++p) {
            if (*p == '"') s += "\\\"";
            else if (*p == '\\') s += "\\\\";
            else if (*p >= 0x20) s += (char)*p;
        }
    }
    s += '"';
}

static std::string build_players_json(void) {
    BR_Friend flist[BR_MAX_FRIENDS];
    int nf = br_friends_snapshot(flist, BR_MAX_FRIENDS);
    std::vector<BR_PlayerSummary> live(RR_MAX_PLAYERS);
    int nl = br_live_players(live.data(), RR_MAX_PLAYERS);
    std::string s("{\"friends\":[");
    char buf[224];
    for (int i = 0; i < nf; ++i) {
        if (i) s += ',';
        s += "{\"name\":";
        json_cat_str(s, flist[i].name);
        snprintf(buf, sizeof(buf), ",\"useColor\":%d,\"rgb\":[%u,%u,%u]}",
                 flist[i].use_color ? 1 : 0,
                 (unsigned)flist[i].rgb[0], (unsigned)flist[i].rgb[1], (unsigned)flist[i].rgb[2]);
        s += buf;
    }
    s += "],\"live\":[";
    for (int i = 0; i < nl; ++i) {
        if (i) s += ',';
        s += "{\"name\":";
        json_cat_str(s, live[i].name);
        s += ",\"role\":";
        json_cat_str(s, live[i].role);
        snprintf(buf, sizeof(buf),
                 ",\"dist\":%.1f,\"dead\":%d,\"rel\":%d,\"friend\":%d,\"useColor\":%d,\"rgb\":[%u,%u,%u]}",
                 live[i].dist, live[i].dead, live[i].relationships,
                 live[i].is_friend, live[i].use_color ? 1 : 0,
                 (unsigned)live[i].rgb[0], (unsigned)live[i].rgb[1], (unsigned)live[i].rgb[2]);
        s += buf;
    }
    s += "]}";
    return s;
}

static void wv_send(const std::string& msg){
    if(!g_wv || msg.empty()) return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, msg.data(), (int)msg.size(), NULL, 0);
    if (wlen <= 0) return;
    std::wstring w((size_t)wlen, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, msg.data(), (int)msg.size(), &w[0], wlen);
    g_wv->PostWebMessageAsString(w.c_str());
}

static const char* setting_notify_name(const char* key) {
    struct Map { const char* k; const char* lbl; };
    static const Map map[] = {
        { "enabled", "Overlay" }, { "show_box", "2D Box" }, { "show_skeleton", "Skeleton" },
        { "show_head", "Head Dot" }, { "show_healthbar", "Healthbar" }, { "cham_on", "Player Chams" },
        { "show_name", "Names" }, { "show_role", "Role Tags" }, { "show_weapon", "Held Items" },
        { "show_weapon_icon", "Weapon Icons" }, { "show_distance", "Distance" }, { "show_health", "Health Text" },
        { "show_armor", "Armor Badge" }, { "show_crouch", "Crouch State" }, { "show_clan", "Clan Filter" },
        { "show_police", "Police Filter" }, { "show_self", "Local Player" },
        { "radar_on", "Radar" }, { "radar_world", "Radar World" },
        { "fov_arrows_on", "FOV Arrows" }, { "fov_arrows_weapons", "Arrow Weapons" },
        { "aa_on", "Aimbot" }, { "aa_show_fov", "FOV Circle" }, { "aa_los_on", "Aimbot LOS" },
        { "aa_closest_first", "Closest Target" }, { "aa_target_clan", "Target Clan" },
        { "aa_target_police", "Target Police" }, { "aa_target_dead", "Target Dead" },
        { "trig_on", "Triggerbot" }, { "trig_always_on", "Trigger Always On" }, { "trig_los_on", "Trigger LOS" },
        { "rcs_on", "Recoil Control" }, { "rcs_ads_only", "Recoil ADS Only" },
        { "norecoil_on", "No Recoil" }, { "show_loot", "Loose Loot" }, { "show_loot_nodes", "Loot Nodes" },
        { "show_containers", "Containers" }, { "show_doors", "Doors" },
        { "show_dropped_loot", "Dropped Loot" }, { "show_vehicle_loot", "Vehicle Loot" },
        { "vehicle_chams", "Vehicle Chams" }, { "show_vehicle_markers", "Vehicle Markers" },
        { "show_vehicle_occupants", "Vehicle Occupants" }, { "sky_changer_on", "Sky Changer" },
        { "sky_no_fog", "No Fog" }, { "fov_changer_on", "FOV Changer" }, { "freecam_on", "Freecam" },
        { "no_spread_on", "No Spread" }, { "trig_reload_hold", "Trigger Reload Hold" },
        { "fps_boost_on", "FPS Boost" }, { "show_fps", "FPS Counter" }, { "instant_loot", "Instant Loot" },
        { "streamproof", "Streamproof" }, { "nv_overlay_hook", "NVIDIA Overlay Hook" },
        { "crosshair_on", "Crosshair" },
        { "crosshair_outline", "Crosshair Outline" }, { "crosshair_spin", "Spin Crosshair" },
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        if (strcmp(key, map[i].k) == 0) return map[i].lbl;
    }
    return nullptr;
}

/* Integer setting fields are resolved by name through the shared schema. */
/* Messages sent from the HTML page. */
static HRESULT STDMETHODCALLTYPE msg_cb(ICoreWebView2* sender,
    ICoreWebView2WebMessageReceivedEventArgs* args, void* ctx)
{
    (void)sender;(void)ctx;
    if(!args) return S_OK;
    LPWSTR w = nullptr;
    if(FAILED(args->TryGetWebMessageAsString(&w)) || !w) return S_OK;
    std::string msg;
    int ulen = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (ulen > 1) {
        msg.resize((size_t)(ulen - 1));
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &msg[0], ulen, NULL, NULL);
    }
    CoTaskMemFree(w);
    BR_Config* b = br_get();

    /* Split the message at the first colon into command and body. */
    size_t c1 = msg.find(':');
    if(c1==std::string::npos) return S_OK;
    std::string cmd = msg.substr(0,c1), body = msg.substr(c1+1);

    if (cmd == "set") {
        size_t c2 = body.find(':');
        if (c2 != std::string::npos) {
            std::string key = body.substr(0, c2);
            int req = atoi(body.substr(c2 + 1).c_str());
            int is_bool = 0;
            int prev = br_config_get(b, key.c_str(), &is_bool);
            if (br_config_set(b, key.c_str(), req) && is_bool) {
                int now_v = br_config_get(b, key.c_str(), NULL);
                if (now_v != prev) {
                    const char* lbl = setting_notify_name(key.c_str());
                    if (lbl) {
                        char nbuf[72];
                        snprintf(nbuf, sizeof(nbuf), "%s %s", lbl, now_v ? "Enabled" : "Disabled");
                        br_notify_push(nbuf, now_v ? 1 : 2);
                    }
                }
            }
        }
    }
    else if (cmd == "col") {
        int index, red, green, blue;
        if (sscanf(body.c_str(), "%d:%d,%d,%d", &index, &red, &green, &blue) == 4 &&
            index >= 0 && index < BR_COLOR_COUNT &&
            (unsigned)red <= 255 && (unsigned)green <= 255 && (unsigned)blue <= 255) {
            b->color[index].rgb[0] = (unsigned char)red;
            b->color[index].rgb[1] = (unsigned char)green;
            b->color[index].rgb[2] = (unsigned char)blue;
        }
    }
    else if (cmd == "friend_add") {
        size_t p1 = body.find(':');
        size_t p2 = (p1 != std::string::npos) ? body.find(':', p1 + 1) : std::string::npos;
        int uc = 0, red = 57, green = 255, blue = 106;
        if (p1 != std::string::npos && p2 != std::string::npos &&
            sscanf(body.substr(p1 + 1, p2 - p1 - 1).c_str(), "%d,%d,%d", &red, &green, &blue) == 3 &&
            (unsigned)red <= 255 && (unsigned)green <= 255 && (unsigned)blue <= 255) {
            uc = atoi(body.substr(0, p1).c_str()) ? 1 : 0;
            unsigned char rgb[3] = { (unsigned char)red, (unsigned char)green, (unsigned char)blue };
            std::string target = body.substr(p2 + 1);
            int32_t eid = 0;
            int64_t pid = 0;
            uint64_t eos = 0;
            std::vector<BR_PlayerSummary> live(RR_MAX_PLAYERS);
            int nl = br_live_players(live.data(), RR_MAX_PLAYERS);
            for (int i = 0; i < nl; ++i) {
                if (_stricmp(live[i].name, target.c_str()) == 0) {
                    eid = live[i].id;
                    pid = live[i].public_id;
                    eos = live[i].eos_hash;
                    break;
                }
            }
            br_friend_upsert_ex(target.c_str(), eid, pid, eos, uc, rgb);
        }
    }
    else if (cmd == "friend_del") {
        int32_t eid = 0;
        int64_t pid = 0;
        uint64_t eos = 0;
        std::vector<BR_PlayerSummary> live(RR_MAX_PLAYERS);
        int nl = br_live_players(live.data(), RR_MAX_PLAYERS);
        for (int i = 0; i < nl; ++i) {
            if (_stricmp(live[i].name, body.c_str()) == 0) {
                eid = live[i].id;
                pid = live[i].public_id;
                eos = live[i].eos_hash;
                break;
            }
        }
        br_friend_remove_ex(body.c_str(), eid, pid, eos);
    }
    else if (cmd == "friend_clear") {
        br_friend_clear();
    }
    else if (cmd == "act") {
        if (body == "save") {
            int ok = br_config_save();
            if (ok) br_notify_push("Config Saved", 1);
            wv_send(ok ? "toast:Settings saved" : "toast:Could not save CoreRR.cfg");
        } else if (body == "load") {
            if (br_config_load()) {
                br_notify_push("Config Loaded", 0);
                wv_send("state:" + build_state_json(b));
                wv_send("players:" + build_players_json());
                wv_send("toast:Settings loaded");
            } else {
                wv_send("toast:Could not load CoreRR.cfg");
            }
        } else if (body == "players") {
            wv_send("players:" + build_players_json());
        } else if (body == "unload") {
            br_config_save();
            InterlockedExchange(&g_unload, 1);
            InterlockedExchange(&g_quit, 1);
            if (g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
        }
    }
    else if (cmd == "unload") {
        br_config_save();
        InterlockedExchange(&g_unload, 1);
        InterlockedExchange(&g_quit, 1);
        if (g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
    }
    else if(cmd=="drag"){
        /* The page sends total displacement from the start of the drag. Apply it
         * to the original window position; adding it to the current position would
         * count earlier movement again.
         */
        int sx=0, sy=0, dx=0, dy=0;
        if(sscanf(body.c_str(),"%d,%d,%d,%d",&sx,&sy,&dx,&dy)==4){
            if(!g_dragging){
                g_dragging=true;
                /* Remember the window position once, when the drag begins. */
                RECT wr; GetWindowRect(g_hwnd,&wr);
                g_drag_origin.x=wr.left; g_drag_origin.y=wr.top;
            }
            int nx = g_drag_origin.x + dx;
            int ny = g_drag_origin.y + dy;
            RECT grc;
            if (!InterlockedCompareExchange(&g_standalone_menu, 0, 0) &&
                game_client_screen_rect(&grc, NULL)) {
                clamp_menu_to_rect(grc, g_win_w, g_win_h, &nx, &ny);
            }
            g_user_positioned = true;
            SetWindowPos(g_hwnd,NULL,
                         nx, ny,
                         0,0, SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            (void)sx; (void)sy;
        }
    }
    else if(cmd=="dragend"){
        g_dragging=false;
        g_drag_origin.x=g_drag_origin.y=0;
    }
    else if(cmd=="close"){
        br_set_menu_visible(0);
    }
    else if (cmd == "hello") {
        if (!g_page_ready) {
            menu_log("embedded menu ready", S_OK);
            HANDLE hBeep = CreateThread(NULL, 0, inject_beep_thread, NULL, 0, NULL);
            if (hBeep) CloseHandle(hBeep);
        }
        g_page_ready = true;
        InterlockedExchange(&g_page_ready_flag, 1);
        g_start_error = S_OK;
        if (g_ctl && IsWindowVisible(g_hwnd)) g_ctl->put_IsVisible(TRUE);
        InvalidateRect(g_hwnd, NULL, FALSE);
        if (g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
        wv_send("state:" + build_state_json(b));
        wv_send("telem:" + build_telem_json(b));
        wv_send("players:" + build_players_json());
    }
    return S_OK;
}

/* The WebView2 event handler above applies page commands to shared settings. */

/* Window messages and dragging. */
static LRESULT WINAPI wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l){
    switch(m){
    case WM_ERASEBKGND:
        if (g_page_ready) return 1;
        break;
    case WM_DESTROY: PostQuitMessage(0); break;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(h, &paint);
        if (!g_page_ready) {
            RECT rect;
            GetClientRect(h, &rect);
            HBRUSH bgBrush = CreateSolidBrush(RGB(8, 12, 25));
            FillRect(dc, &rect, bgBrush);
            DeleteObject(bgBrush);
        }
        EndPaint(h, &paint);
        return 0;
    }
    }
    return DefWindowProcW(h,m,w,l);
}

static HRESULT controller_ready(HRESULT hr, ICoreWebView2Controller* controller) {
    if (FAILED(hr) || !controller) {
        menu_failed("create browser controller", hr);
        return S_OK;
    }
    g_ctl = controller;
    g_ctl->AddRef();
    {
        ICoreWebView2Controller2* ctl2 = nullptr;
        if (SUCCEEDED(g_ctl->QueryInterface(IID_ICoreWebView2Controller2, (void**)&ctl2)) && ctl2) {
            COREWEBVIEW2_COLOR transparent_bg = { 0, 0, 0, 0 };
            ctl2->put_DefaultBackgroundColor(transparent_bg);
            ctl2->Release();
        }
    }
    RECT bounds;
    GetClientRect(g_hwnd, &bounds);
    g_ctl->put_Bounds(bounds);
    g_ctl->put_IsVisible(g_page_ready && IsWindowVisible(g_hwnd));

    hr = g_ctl->get_CoreWebView2(&g_wv);
    if (SUCCEEDED(hr) && g_wv) {
        ICoreWebView2Settings* settings = nullptr;
        if (SUCCEEDED(g_wv->get_Settings(&settings)) && settings) {
            settings->put_AreDefaultContextMenusEnabled(FALSE);
            ICoreWebView2Settings3* settings3 = nullptr;
            if (SUCCEEDED(settings->QueryInterface(IID_ICoreWebView2Settings3, (void**)&settings3)) && settings3) {
                settings3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
                settings3->Release();
            }
            settings->Release();
        }
        auto handler = MakeMsgCb([](ICoreWebView2* sender, ICoreWebView2WebMessageReceivedEventArgs* args) {
            return msg_cb(sender, args, nullptr);
        });
        EventRegistrationToken token{};
        hr = g_wv->add_WebMessageReceived(handler, &token);
        handler->Release();
        if (SUCCEEDED(hr)) hr = navigate_menu(g_wv);
    } else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    if (FAILED(hr)) {
        g_ctl->put_IsVisible(FALSE);
        menu_failed("open embedded menu", hr);
    }
    return S_OK;
}

static void start_webview(const wchar_t* data_dir, bool allow_retry);

static void browser_start_failed(HRESULT hr, bool allow_retry) {
    wchar_t fallback[MAX_PATH];
    DWORD length = GetTempPathW(_countof(fallback), fallback);
    if (allow_retry && length && length < _countof(fallback) &&
        swprintf_s(fallback + length, _countof(fallback) - length,
                   L"RRToolPortWebView2_%lu", GetCurrentProcessId()) >= 0) {
        menu_log("retry browser with a separate profile", hr);
        start_webview(fallback, false);
        return;
    }
    menu_failed("create browser environment", hr);
}

static void start_webview(const wchar_t* data_dir, bool allow_retry) {
    auto handler = MakeEnvCb([allow_retry](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
        if (FAILED(hr) || !env) {
            browser_start_failed(FAILED(hr) ? hr : E_FAIL, allow_retry);
            return S_OK;
        }
        g_env = env;
        g_env->AddRef();
        auto controller = MakeCtlCb(controller_ready);
        hr = env->CreateCoreWebView2Controller(g_hwnd, controller);
        controller->Release();
        if (FAILED(hr)) menu_failed("request browser controller", hr);
        return S_OK;
    });
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(nullptr, data_dir, nullptr, handler);
    handler->Release();
    if (FAILED(hr)) browser_start_failed(hr, allow_retry);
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

static int g_menu_streamproof = -1;

static void sync_menu_streamproof(int enabled) {
    if (!g_hwnd) return;
    int want = enabled ? 1 : 0;
    if (want == g_menu_streamproof) return;
    DWORD aff = want ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
    if (!SetWindowDisplayAffinity(g_hwnd, aff) && want) {
        SetWindowDisplayAffinity(g_hwnd, WDA_MONITOR);
    }
    g_menu_streamproof = want;
}

/* Menu window thread. */
static DWORD WINAPI menu_thread(LPVOID){
    /* Initialize COM on this thread before creating WebView2. A failed COM
     * initialization can leave the host window visible with no rendered page.
     */
    HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(com)) { menu_log("initialize COM", com); return 1; }
    WNDCLASSEXW wc={0};
    wc.cbSize=sizeof(wc); wc.style=CS_CLASSDC;
    wc.lpfnWndProc=wnd_proc; wc.hInstance=GetModuleHandleW(NULL);
    wc.lpszClassName=L"mrzvCoreWebMenu";
    wc.hCursor=LoadCursorW(NULL,(LPCWSTR)IDC_ARROW);
    RegisterClassExW(&wc);

    int sw=GetSystemMetrics(SM_CXSCREEN), sh=GetSystemMetrics(SM_CYSCREEN);
    int win_w = sw - 48; if (win_w > WIN_W) win_w = WIN_W;
    int win_h = sh - 96; if (win_h > WIN_H) win_h = WIN_H;
    if (win_w < 480) win_w = sw - 8;
    if (win_h < 360) win_h = sh - 8;
    g_win_w = win_w;
    g_win_h = win_h;
    int wy = (sh - win_h) / 2;
    if (wy < 24) wy = 24;
    g_hwnd=CreateWindowExW(
        WS_EX_TOPMOST|WS_EX_TOOLWINDOW,
        wc.lpszClassName, L"mrzvCore",
        WS_POPUP,
        sw/2-win_w/2, wy, win_w, win_h,
        NULL,NULL,wc.hInstance,NULL);
    if(!g_hwnd) {
        menu_log("create menu window", HRESULT_FROM_WIN32(GetLastError()));
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        CoUninitialize();
        return 1;
    }
    if (HMODULE dwm = LoadLibraryW(L"dwmapi.dll")) {
        typedef struct { int l, r, t, b; } DWM_MARGINS;
        typedef HRESULT (WINAPI* PFN_DwmExtendFrameIntoClientArea)(HWND, const DWM_MARGINS*);
        typedef HRESULT (WINAPI* PFN_DwmSetWindowAttribute)(HWND, DWORD, LPCVOID, DWORD);
        if (auto pDwmExtend = reinterpret_cast<PFN_DwmExtendFrameIntoClientArea>(
                GetProcAddress(dwm, "DwmExtendFrameIntoClientArea"))) {
            DWM_MARGINS margins = { -1, -1, -1, -1 };
            pDwmExtend(g_hwnd, &margins);
        }
        if (auto pDwmSet = reinterpret_cast<PFN_DwmSetWindowAttribute>(
                GetProcAddress(dwm, "DwmSetWindowAttribute"))) {
            DWORD corner_pref = 2; /* DWMWCP_ROUND */
            pDwmSet(g_hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner_pref, sizeof(corner_pref));
            DWORD border_none = 0xFFFFFFFEu; /* DWMWA_COLOR_NONE: no 1px frame line around the window */
            pDwmSet(g_hwnd, 34 /* DWMWA_BORDER_COLOR */, &border_none, sizeof(border_none));
            DWORD backdrop_type = 1; /* DWMSBT_NONE: the page fades to transparent instead of onto an acrylic sheet */
            pDwmSet(g_hwnd, 38 /* DWMWA_SYSTEMBACKDROP_TYPE */, &backdrop_type, sizeof(backdrop_type));
        }
        FreeLibrary(dwm);
    }

    wchar_t data_dir[MAX_PATH];
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", data_dir, _countof(data_dir));
    if (!length || length >= _countof(data_dir))
        length = GetTempPathW(_countof(data_dir), data_dir);
    if (!length || length >= _countof(data_dir) ||
        wcscat_s(data_dir, L"\\RRToolPortWebView2") != 0) {
        menu_failed("resolve browser profile directory", E_FAIL);
    } else {
        start_webview(data_dir, true);
    }

    BR_Config* b = br_get();
    sync_menu_streamproof(b->streamproof);
    DWORD last_telem=0;
    DWORD start_tick = GetTickCount();

    MSG msg; ZeroMemory(&msg,sizeof(msg));
    while(msg.message!=WM_QUIT && !g_quit){
        if(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){
            TranslateMessage(&msg); DispatchMessageW(&msg); continue;
        }
        sync_menu_streamproof(b->streamproof);
        DWORD now = GetTickCount();
        if (!g_page_ready && SUCCEEDED(g_start_error) && now - start_tick > 15000) {
            if (g_ctl) g_ctl->put_IsVisible(FALSE);
            menu_failed("wait for embedded menu", HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        }

        bool want_open = InterlockedCompareExchange(&g_visible, 0, 0) != 0;
        bool standalone = InterlockedCompareExchange(&g_standalone_menu, 0, 0) != 0;
        bool in_game_ok = standalone;
        RECT game_rc = { 0, 0, sw, sh };
        HWND gw = NULL;
        if (!standalone) {
            if (InterlockedCompareExchange(&g_game_active, 0, 0) != 0 &&
                game_client_screen_rect(&game_rc, &gw)) {
                HWND fg = GetForegroundWindow();
                if (fg == g_hwnd) {
                    in_game_ok = true;
                } else if (fg && gw) {
                    DWORD fg_pid = 0, gw_pid = 0;
                    GetWindowThreadProcessId(fg, &fg_pid);
                    GetWindowThreadProcessId(gw, &gw_pid);
                    if (gw_pid && fg_pid == gw_pid) in_game_ok = true;
                }
            }
        }

        bool should_show = want_open && g_page_ready && SUCCEEDED(g_start_error) && in_game_ok;
        if (should_show && g_hide_start) { /* reopened while fading out */
            g_hide_start = 0;
            wv_send("vis:1");
        }
        if (!should_show) {
            if (IsWindowVisible(g_hwnd)) {
                if (g_wv && g_page_ready && SUCCEEDED(g_start_error)) {
                    if (!g_hide_start) { g_hide_start = now ? now : 1; wv_send("vis:0"); }
                    if (now - g_hide_start < FADE_OUT_MS) {
                        MsgWaitForMultipleObjects(0, NULL, FALSE, 8, QS_ALLINPUT);
                        continue;
                    }
                }
                g_hide_start = 0;
                bool menu_was_fg = (GetForegroundWindow() == g_hwnd);
                if (g_ctl) g_ctl->put_IsVisible(FALSE);
                ShowWindow(g_hwnd, SW_HIDE);
                if (!want_open && menu_was_fg && g_prev_fg && IsWindow(g_prev_fg)) {
                    SetForegroundWindow(g_prev_fg);
                }
                g_prev_fg = NULL;
            }
            if(g_wv && now-last_telem>500){
                last_telem=now;
                wv_send("telem:"+build_telem_json(b));
                if (g_page_ready) wv_send("players:"+build_players_json());
            }
            MsgWaitForMultipleObjects(0, NULL, FALSE, 32, QS_ALLINPUT);
            continue;
        }

        int desired_w = WIN_W, desired_h = WIN_H;
        if (!standalone) {
            int gw_w = game_rc.right - game_rc.left;
            int gw_h = game_rc.bottom - game_rc.top;
            if (desired_w > gw_w - 16) desired_w = gw_w - 16;
            if (desired_h > gw_h - 16) desired_h = gw_h - 16;
            if (desired_w < 320) desired_w = gw_w;
            if (desired_h < 240) desired_h = gw_h;
        } else {
            if (desired_w > sw - 48) desired_w = sw - 48;
            if (desired_h > sh - 96) desired_h = sh - 96;
        }
        bool size_changed = (desired_w != g_win_w || desired_h != g_win_h);
        if (size_changed) {
            g_win_w = desired_w;
            g_win_h = desired_h;
        }

        if (!IsWindowVisible(g_hwnd)) {
            HWND fg = GetForegroundWindow();
            g_prev_fg = (fg && fg != g_hwnd) ? fg : gw;
            g_menu_streamproof = -1;
            sync_menu_streamproof(b->streamproof);

            int nx, ny;
            if (!g_user_positioned) {
                nx = game_rc.left + ((game_rc.right - game_rc.left) - g_win_w) / 2;
                ny = game_rc.top + ((game_rc.bottom - game_rc.top) - g_win_h) / 2;
            } else {
                RECT cur; GetWindowRect(g_hwnd, &cur);
                nx = cur.left; ny = cur.top;
                clamp_menu_to_rect(game_rc, g_win_w, g_win_h, &nx, &ny);
            }
            SetWindowPos(g_hwnd, HWND_TOPMOST, nx, ny, g_win_w, g_win_h,
                         SWP_SHOWWINDOW | SWP_NOOWNERZORDER);
            if (g_ctl) {
                RECT cb = { 0, 0, g_win_w, g_win_h };
                g_ctl->put_Bounds(cb);
                g_ctl->put_IsVisible(TRUE);
            }
            wv_send("state:"+build_state_json(b));
            wv_send("vis:1");
        } else if (!g_dragging) {
            RECT cur; GetWindowRect(g_hwnd, &cur);
            int nx = cur.left, ny = cur.top;
            if (!standalone) {
                if (!g_user_positioned) {
                    nx = game_rc.left + ((game_rc.right - game_rc.left) - g_win_w) / 2;
                    ny = game_rc.top + ((game_rc.bottom - game_rc.top) - g_win_h) / 2;
                } else {
                    clamp_menu_to_rect(game_rc, g_win_w, g_win_h, &nx, &ny);
                }
            }
            bool pos_changed = (nx != cur.left || ny != cur.top);
            if (size_changed || pos_changed) {
                SetWindowPos(g_hwnd, HWND_TOPMOST, nx, ny, g_win_w, g_win_h,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                if (size_changed && g_ctl) {
                    RECT cb = { 0, 0, g_win_w, g_win_h };
                    g_ctl->put_Bounds(cb);
                }
            }
        }

        if(g_wv && now-last_telem>500){
            last_telem=now;
            wv_send("telem:"+build_telem_json(b));
            if (g_page_ready) wv_send("players:"+build_players_json());
        }
        /* Wake for input immediately instead of leaving messages queued until
           the fixed sleep ends. The timeout still services telemetry. */
        MsgWaitForMultipleObjects(0, NULL, FALSE, 16, QS_ALLINPUT);
    }

    if(g_ctl){ g_ctl->Close(); g_ctl->Release(); g_ctl=nullptr; }
    if(g_wv){ g_wv->Release(); g_wv=nullptr; }
    if(g_env){ g_env->Release(); g_env=nullptr; }
    DestroyWindow(g_hwnd);
    g_hwnd = NULL;
    UnregisterClassW(L"mrzvCoreWebMenu",GetModuleHandleW(NULL));
    CoUninitialize();
    if (InterlockedCompareExchange(&g_unload, 0, 0)) {
        br_request_unload();
    }
    return 0;
}

/* Public menu bridge. */
static BR_Config g_br_inst;
static INIT_ONCE g_br_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK br_init_cb(PINIT_ONCE once, PVOID param, PVOID* ctx) {
    (void)once; (void)param; (void)ctx;
    ZeroMemory(&g_br_inst, sizeof(g_br_inst));
    g_br_inst.magic = BR_MAGIC;
    g_br_inst.version = BR_VERSION;
#define BR_DEFAULT(field, initial, minimum, maximum) g_br_inst.field = initial;
    BR_SETTINGS(BR_DEFAULT)
#undef BR_DEFAULT
    g_br_inst.menu_open = 1;
    static const unsigned char pal[BR_COLOR_COUNT][3] = {
        { 86,168,255},{255, 86, 86},{120,255,140},{ 86,255,246},
        {158,158,158},{255,255,255},{255,255,255},{255,255,255},
        {255,255,255},{255,255,255},{255,255,255},{120,255,140},
        { 20, 88,224},{139, 92,246},{220,220,220},{255,255,255},
    };
    for (int i = 0; i < BR_COLOR_COUNT; i++) {
        g_br_inst.color[i].rgb[0] = pal[i][0];
        g_br_inst.color[i].rgb[1] = pal[i][1];
        g_br_inst.color[i].rgb[2] = pal[i][2];
    }
    return TRUE;
}

BR_Config* br_get(void) {
    InitOnceExecuteOnce(&g_br_once, br_init_cb, NULL, NULL);
    return &g_br_inst;
}

int br_start_menu(void){
    if(g_thread) return 0;
    g_quit=0;
    g_thread=CreateThread(NULL,0,menu_thread,NULL,0,&g_thread_id);
    return g_thread?0:1;
}
void br_stop_menu(void){
    if(!g_thread) return;
    g_quit=1;
    if(g_hwnd) PostMessageW(g_hwnd,WM_NULL,0,0);
    if (WaitForSingleObject(g_thread, 5000) == WAIT_OBJECT_0) {
        CloseHandle(g_thread);
        g_thread = NULL;
    }
}
void br_request_toggle(void){
    br_set_menu_visible(!InterlockedCompareExchange(&g_visible, 0, 0));
}

int br_menu_ready(void) {
    return InterlockedCompareExchange(&g_page_ready_flag, 0, 0) != 0;
}

void br_set_menu_visible(int visible) {
    br_get()->menu_open = visible != 0;
    InterlockedExchange(&g_visible, visible != 0);
    if (g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
}

void br_set_game_state(void* game_hwnd, int game_active) {
    PVOID prev_hw = InterlockedExchangePointer(&g_game_hwnd, game_hwnd);
    LONG want = game_active ? 1L : 0L;
    LONG prev_act = InterlockedExchange(&g_game_active, want);
    if (g_hwnd && (prev_hw != game_hwnd || prev_act != want)) {
        PostMessageW(g_hwnd, WM_NULL, 0, 0);
    }
}

void br_set_standalone_menu(int standalone) {
    InterlockedExchange(&g_standalone_menu, standalone ? 1L : 0L);
    if (g_hwnd) PostMessageW(g_hwnd, WM_NULL, 0, 0);
}
