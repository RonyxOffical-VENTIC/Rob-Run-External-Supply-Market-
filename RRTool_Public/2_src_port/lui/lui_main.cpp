/* lui_main.cpp - ImGui loader shell: D3D11 device, borderless window, frame loop.
 *
 * This is the loader's presentation layer only. It authenticates nothing and
 * extracts no payload: the existing WebView2 loader still owns that, and this
 * replaces its front end once the design is settled. Everything the screens
 * report comes back as an AuthAction for the host to act on, so the point
 * where real auth gets wired is one switch statement.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <stdio.h>
#include <string.h>

#include "imgui/imgui.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
#include "lui_theme.h"
#include "lui_auth.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dwmapi.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static ID3D11Device*           g_device = NULL;
static ID3D11DeviceContext*    g_context = NULL;
static IDXGISwapChain*         g_swap = NULL;
static ID3D11RenderTargetView* g_rtv = NULL;
static UINT                    g_resize_w = 0, g_resize_h = 0;
static bool                    g_running = true;
static HWND                    g_hwnd = NULL;

static void create_rtv(void) {
    ID3D11Texture2D* back = NULL;
    if (FAILED(g_swap->GetBuffer(0, IID_PPV_ARGS(&back))) || !back) return;
    g_device->CreateRenderTargetView(back, NULL, &g_rtv);
    back->Release();
}

static void release_rtv(void) {
    if (g_rtv) { g_rtv->Release(); g_rtv = NULL; }
}

static bool create_device(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, levels, 2, D3D11_SDK_VERSION,
        &sd, &g_swap, &g_device, &got, &g_context);
    if (hr == DXGI_ERROR_UNSUPPORTED) {
        hr = D3D11CreateDeviceAndSwapChain(
            NULL, D3D_DRIVER_TYPE_WARP, NULL, 0, levels, 2, D3D11_SDK_VERSION,
            &sd, &g_swap, &g_device, &got, &g_context);
    }
    if (FAILED(hr)) return false;
    create_rtv();
    return true;
}

static void destroy_device(void) {
    release_rtv();
    if (g_swap)    { g_swap->Release();    g_swap = NULL; }
    if (g_context) { g_context->Release(); g_context = NULL; }
    if (g_device)  { g_device->Release();  g_device = NULL; }
}

static LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return 1;
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) {
            g_resize_w = (UINT)LOWORD(lp);
            g_resize_h = (UINT)HIWORD(lp);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wp & 0xfff0) == SC_KEYMENU) return 0;   /* no alt menu on a popup */
        break;
    case WM_DESTROY:
        g_running = false;
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* The shell is borderless, so dragging is ours to implement. The rail and the
 * top strip drag; anything ImGui wants the mouse for does not. */
static void drag_window(HWND hwnd) {
    static bool dragging = false;
    static POINT grab = {0, 0};
    ImGuiIO& io = ImGui::GetIO();

    if (!dragging) {
        bool in_strip = io.MousePos.y < 54.0f;
        bool in_rail = io.MousePos.x < LUI_RAIL_W && io.MousePos.y < 90.0f;
        if ((in_strip || in_rail) && io.MouseClicked[0] &&
            !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive()) {
            POINT cur;
            RECT rc;
            GetCursorPos(&cur);
            GetWindowRect(hwnd, &rc);
            grab.x = cur.x - rc.left;
            grab.y = cur.y - rc.top;
            dragging = true;
        }
    }
    if (dragging) {
        if (!io.MouseDown[0]) {
            dragging = false;
        } else {
            POINT cur;
            GetCursorPos(&cur);
            SetWindowPos(hwnd, NULL, cur.x - grab.x, cur.y - grab.y, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

static void draw_rail(lui::AuthState* st) {
    const lui::Palette& p = lui::palette();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 win = ImGui::GetWindowPos();
    ImVec2 size = ImGui::GetWindowSize();

    dl->AddRectFilled(ImVec2(win.x, win.y), ImVec2(win.x + LUI_RAIL_W, win.y + size.y),
                      p.rail, LUI_WIN_ROUND, ImDrawFlags_RoundCornersLeft);
    dl->AddLine(ImVec2(win.x + LUI_RAIL_W, win.y + 1.0f),
                ImVec2(win.x + LUI_RAIL_W, win.y + size.y - 1.0f), p.line_soft, 1.0f);

    ImGui::SetCursorPos(ImVec2(20.0f, 24.0f));
    ImGui::BeginGroup();
    {
        ImVec2 m = ImGui::GetCursorScreenPos();
        dl->AddRectFilledMultiColor(m, ImVec2(m.x + 30.0f, m.y + 30.0f),
                                    p.highlight, p.highlight, p.primary, p.primary);
        dl->AddShadowCircle(ImVec2(m.x + 15.0f, m.y + 18.0f), 13.0f, p.primary,
                            26.0f, ImVec2(0, 0), 0, 16);
        ImGui::Dummy(ImVec2(30.0f, 30.0f));
        ImGui::SameLine(0.0f, 11.0f);
        ImGui::BeginGroup();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text));
        ImGui::TextUnformatted("SUPPLY");
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_mute));
        ImGui::TextUnformatted("ROB RUN");
        ImGui::PopStyleColor();
        ImGui::EndGroup();
    }
    ImGui::EndGroup();

    ImGui::SetCursorPos(ImVec2(14.0f, 96.0f));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 4.0f));
    lui::rail_item("Account", true, false);
    lui::rail_item("Products", false, true);
    lui::rail_item("Launch", false, true);
    lui::rail_item("Settings", false, true);
    ImGui::PopStyleVar();
    ImGui::EndGroup();

    ImGui::SetCursorPos(ImVec2(14.0f, ImGui::GetWindowHeight() - 86.0f));
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 6.0f));
    lui::rail_status("Auth server", st->status_kind == 3 ? 0 : 1);
    lui::rail_status("Driver idle", 2);
    ImGui::PopStyleVar();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_mute));
    ImGui::TextUnformatted("v0.7.2 - 4072");
    ImGui::PopStyleColor();
    ImGui::EndGroup();
}

static void draw_titlebar(HWND hwnd) {
    const lui::Palette& p = lui::palette();
    float w = ImGui::GetWindowWidth();
    ImGui::SetCursorPos(ImVec2(w - 86.0f, 18.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.0f);
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::ColorConvertU32ToFloat4(p.field));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::ColorConvertU32ToFloat4(p.field_hot));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::ColorConvertU32ToFloat4(p.field_hot));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_dim));
    if (ImGui::Button("-", ImVec2(30.0f, 30.0f))) ShowWindow(hwnd, SW_MINIMIZE);
    ImGui::SameLine(0.0f, 6.0f);
    ImGui::PopStyleColor();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.err));
    if (ImGui::Button("X", ImVec2(30.0f, 30.0f))) g_running = false;
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    (void)prev; (void)cmd; (void)show;

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    wc.lpszClassName = L"SupplyLoaderUI";
    RegisterClassExW(&wc);

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    g_hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"SUPPLY",
                             WS_POPUP, (sw - LUI_WIN_W) / 2, (sh - LUI_WIN_H) / 2,
                             LUI_WIN_W, LUI_WIN_H, NULL, NULL, inst, NULL);
    if (!g_hwnd) {
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }

    /* Round the OS frame too, so the corners the shell draws are not squared
     * off by the compositor on Windows 11. */
    DWORD corner = 2; /* DWMWCP_ROUND */
    DwmSetWindowAttribute(g_hwnd, 33, &corner, sizeof(corner));

    if (!create_device(g_hwnd)) {
        destroy_device();
        DestroyWindow(g_hwnd);
        UnregisterClassW(wc.lpszClassName, inst);
        return 2;
    }
    ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    UpdateWindow(g_hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = NULL;      /* a loader has no layout worth persisting */
    io.LogFilename = NULL;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    lui::apply_style();
    lui::load_font(17.0f);

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    lui::AuthState auth;
    lui::auth_init(&auth);

    const float clear[4] = { 0.027f, 0.031f, 0.039f, 1.0f };
    while (g_running) {
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) g_running = false;
        }
        if (!g_running) break;

        if (g_resize_w != 0 && g_resize_h != 0) {
            release_rtv();
            g_swap->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
            g_resize_w = g_resize_h = 0;
            create_rtv();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                                 ImGuiWindowFlags_NoScrollWithMouse |
                                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                                 ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::Begin("##shell", NULL, flags);
        {
            ImVec2 wp = ImGui::GetWindowPos();
            ImVec2 ws = ImGui::GetWindowSize();
            lui::draw_corner_glow(ImGui::GetForegroundDrawList(), wp, ws);
            draw_rail(&auth);
            draw_titlebar(g_hwnd);

            float pane_x = LUI_RAIL_W;
            float pane_w = ws.x - LUI_RAIL_W;
            float pane_h = ws.y - 70.0f;
            ImGui::SetCursorPos(ImVec2(pane_x, 60.0f));
            lui::AuthAction act = lui::auth_draw(&auth, pane_x, pane_w, pane_h);
            switch (act) {
            case lui::AUTH_SUBMIT_SIGN_IN:
                /* No backend is wired yet, so the screen reports exactly that
                 * instead of pretending a session exists. */
                auth.status_kind = 3;
                snprintf(auth.status, sizeof(auth.status),
                         "No auth backend wired yet - sign in is not connected.");
                break;
            case lui::AUTH_SUBMIT_SIGN_UP:
                auth.status_kind = 3;
                snprintf(auth.status, sizeof(auth.status),
                         "No auth backend wired yet - registration is not connected.");
                break;
            case lui::AUTH_NONE:
            default:
                break;
            }
            drag_window(g_hwnd);
        }
        ImGui::End();

        ImGui::Render();
        g_context->OMSetRenderTargets(1, &g_rtv, NULL);
        g_context->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    destroy_device();
    DestroyWindow(g_hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return 0;
}
