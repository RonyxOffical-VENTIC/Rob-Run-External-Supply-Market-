#include <windows.h>

#include "settings/functions.h"
#include "data/fonts.h"
#include "data/images.h"
#include "data/banner.h"
#include "settings/session.h"
#include "backend/loader_backend.h"

#include <d3d11.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>

#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "windowscodecs.lib")

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

using Microsoft::WRL::ComPtr;

namespace
{
    ID3D11Device* g_device = nullptr;
    ID3D11DeviceContext* g_ctx = nullptr;
    IDXGISwapChain* g_swapchain = nullptr;
    ID3D11RenderTargetView* g_rtv = nullptr;

    std::vector<ID3D11ShaderResourceView*> g_textures;

    UINT g_resize_w = 0;
    UINT g_resize_h = 0;

    void create_render_target()
    {
        ID3D11Texture2D* back = nullptr;

        if (FAILED(g_swapchain->GetBuffer(0, IID_PPV_ARGS(&back))) || !back)
            return;

        g_device->CreateRenderTargetView(back, nullptr, &g_rtv);
        back->Release();
    }

    void cleanup_render_target()
    {
        if (g_rtv)
        {
            g_rtv->Release();
            g_rtv = nullptr;
        }
    }

    bool create_device(HWND hwnd)
    {
        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 2;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate.Numerator = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
        D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_11_0;

        HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &sd, &g_swapchain, &g_device, &got, &g_ctx);

        if (hr == DXGI_ERROR_UNSUPPORTED)
            hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
                levels, 2, D3D11_SDK_VERSION, &sd, &g_swapchain, &g_device, &got, &g_ctx);

        if (FAILED(hr))
            return false;

        create_render_target();
        return true;
    }

    void cleanup_device()
    {
        cleanup_render_target();

        if (g_swapchain) { g_swapchain->Release(); g_swapchain = nullptr; }
        if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
        if (g_device) { g_device->Release(); g_device = nullptr; }
    }

    // The embedded images are PNGs in data/images.h. WIC decodes them, so no stb and
    // no legacy D3DX11 runtime is needed.
    ID3D11ShaderResourceView* texture_from_png(const unsigned char* bytes, size_t len)
    {
        static ComPtr<IWICImagingFactory> factory;

        if (!factory)
        {
            if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))))
                return nullptr;
        }

        ComPtr<IWICStream> stream;
        if (FAILED(factory->CreateStream(&stream)))
            return nullptr;

        if (FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes), (DWORD)len)))
            return nullptr;

        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)))
            return nullptr;

        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, &frame)))
            return nullptr;

        ComPtr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateFormatConverter(&converter)))
            return nullptr;

        if (FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return nullptr;

        UINT w = 0, h = 0;
        if (FAILED(converter->GetSize(&w, &h)) || !w || !h)
            return nullptr;

        std::vector<unsigned char> pixels((size_t)w * h * 4);
        if (FAILED(converter->CopyPixels(nullptr, w * 4, (UINT)pixels.size(), pixels.data())))
            return nullptr;

        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = pixels.data();
        init.SysMemPitch = w * 4;

        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(g_device->CreateTexture2D(&desc, &init, &tex)) || !tex)
            return nullptr;

        D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc{};
        srv_desc.Format = desc.Format;
        srv_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv_desc.Texture2D.MipLevels = 1;

        ID3D11ShaderResourceView* srv = nullptr;
        if (FAILED(g_device->CreateShaderResourceView(tex.Get(), &srv_desc, &srv)))
            return nullptr;

        g_textures.push_back(srv);
        return srv;
    }

    void load_textures()
    {
        var->window.glow_texture[0] = texture_from_png(upper_glow_hex, sizeof(upper_glow_hex));
        var->window.glow_texture[1] = texture_from_png(lower_glow_hex, sizeof(lower_glow_hex));
        var->window.logo_texture = texture_from_png(supplyware_logo_hex, sizeof(supplyware_logo_hex));

        // One decode, shared by every card and thumbnail that shows the capsule.
        ID3D11ShaderResourceView* banner = texture_from_png(robrun_banner_hex, sizeof(robrun_banner_hex));

        for (int i = 0; i < IM_ARRAYSIZE(var->gui.product_banner_texture); i++)
            var->gui.product_banner_texture[i] = banner;
    }

    void release_textures()
    {
        for (auto* srv : g_textures)
            if (srv)
                srv->Release();

        g_textures.clear();
    }

    // Index layout is fixed by the UI: see var->font in settings/variables.h.
    void load_fonts()
    {
        ImGuiIO& io = ImGui::GetIO();

        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;

        auto add = [&](unsigned char* data, int len, float size) -> ImFont*
        {
            return io.Fonts->AddFontFromMemoryTTF(data, len, size, &cfg, io.Fonts->GetGlyphRangesDefault());
        };

        var->font.inter[0] = add(inter_semibold_hex, sizeof(inter_semibold_hex), 16.f); // title label
        var->font.inter[1] = add(inter_bold_hex,     sizeof(inter_bold_hex),     28.f); // stage heading
        var->font.inter[2] = add(inter_medium_hex,   sizeof(inter_medium_hex),   14.f); // description
        var->font.inter[3] = add(inter_semibold_hex, sizeof(inter_semibold_hex), 15.f); // button label
        var->font.inter[4] = add(inter_semibold_hex, sizeof(inter_semibold_hex), 14.f); // link
        var->font.inter[5] = add(inter_bold_hex,     sizeof(inter_bold_hex),     26.f); // game name
        var->font.inter[6] = add(inter_semibold_hex, sizeof(inter_semibold_hex), 13.f); // card title, row label
        var->font.inter[7] = add(inter_bold_hex,     sizeof(inter_bold_hex),     20.f); // product name
        var->font.inter[8] = add(inter_semibold_hex, sizeof(inter_semibold_hex), 11.f); // caption
        var->font.inter[9] = add(inter_medium_hex,   sizeof(inter_medium_hex),   12.f); // row value

        var->font.icons[0] = add(icons_hex, sizeof(icons_hex), 20.f); // logo, socials
        var->font.icons[1] = add(icons_hex, sizeof(icons_hex), 14.f); // close cross
        var->font.icons[2] = add(icons_hex, sizeof(icons_hex), 16.f); // text field hint
        var->font.icons[3] = add(icons_hex, sizeof(icons_hex), 64.f); // injected checkmark
        var->font.icons[4] = add(icons_hex, sizeof(icons_hex), 12.f); // arrows
        var->font.icons[5] = add(icons_hex, sizeof(icons_hex), 15.f); // card and page arrows
        var->font.icons[6] = add(icons_hex, sizeof(icons_hex), 11.f); // caption icon

        io.FontDefault = var->font.inter[2];
        io.Fonts->Build();
    }

    LRESULT WINAPI wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam)
    {
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam))
            return true;

        switch (msg)
        {
        case WM_SIZE:
            if (wparam == SIZE_MINIMIZED)
                return 0;

            g_resize_w = (UINT)LOWORD(lparam);
            g_resize_h = (UINT)HIWORD(lparam);
            return 0;

        case WM_SYSCOMMAND:
            if ((wparam & 0xfff0) == SC_KEYMENU)
                return 0;
            break;

        case WM_CLOSE:
            PostQuitMessage(0);
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }

        return DefWindowProcW(hwnd, msg, wparam, lparam);
    }
}

int APIENTRY wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int)
{
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"supplyware_loader";
    RegisterClassExW(&wc);

    const int w = (int)var->window.size.x;
    const int h = (int)var->window.size.y;

    const int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    const int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wc.lpszClassName, L"SUPPLYWARE",
        WS_POPUP | WS_MINIMIZEBOX, x, y, w, h, nullptr, nullptr, inst, nullptr);

    if (!hwnd)
    {
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }

    const DWORD corner_round = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner_round, sizeof(corner_round));

    if (!create_device(hwnd))
    {
        cleanup_device();
        DestroyWindow(hwnd);
        UnregisterClassW(wc.lpszClassName, inst);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;

    ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_device, g_ctx);

    var->winapi.hwnd = hwnd;
    GetWindowRect(hwnd, &var->winapi.rc);

    load_fonts();
    load_textures();

    session::load(var->gui.sign_in_login, sizeof(var->gui.sign_in_login), var->gui.sign_in_password, sizeof(var->gui.sign_in_password), var->gui.remember_me);
    session::load_license(var->gui.license_key, sizeof(var->gui.license_key));
    backend::init(hwnd);

    const float clear[4] = {
        clr->window.background.Value.x,
        clr->window.background.Value.y,
        clr->window.background.Value.z,
        1.f
    };

    bool running = true;
    ULONGLONG last_telem_ms = GetTickCount64();

    while (running)
    {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0u, 0u, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);

            if (msg.message == WM_QUIT)
                running = false;
        }

        if (!running)
            break;

        const ULONGLONG now_ms = GetTickCount64();
        if (now_ms - last_telem_ms >= 1000)
        {
            last_telem_ms = now_ms;
            backend::refresh_telemetry();
        }

        if (g_resize_w != 0 && g_resize_h != 0)
        {
            cleanup_render_target();
            g_swapchain->ResizeBuffers(0, g_resize_w, g_resize_h, DXGI_FORMAT_UNKNOWN, 0);
            g_resize_w = g_resize_h = 0;
            create_render_target();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        gui->render();

        ImGui::Render();

        if (g_rtv)
        {
            g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
            g_ctx->ClearRenderTargetView(g_rtv, clear);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        }

        g_swapchain->Present(1, 0);
    }

    backend::shutdown();
    release_textures();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    cleanup_device();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, inst);

    CoUninitialize();
    return 0;
}
