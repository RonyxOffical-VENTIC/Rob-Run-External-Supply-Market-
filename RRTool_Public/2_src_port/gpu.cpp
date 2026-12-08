/* gpu.cpp - GPU drawing backend for the ROB RUN overlay.
 *
 * D3D11 owns the swap chain, DirectComposition presents its transparent surface,
 * and Direct2D/DirectWrite draw shapes and text. The CPU-rasterized character
 * mesh is uploaded as a texture below the 2D overlay; a shader expands its
 * silhouette to draw an outline.
 */
#define _CRT_SECURE_NO_WARNINGS
#include "gpu.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <vector>

#include <d3d11.h>
#include <dxgi1_3.h>
#include <d2d1_1.h>
#include <d2d1helper.h>
#include <dwrite_3.h>
#include <dcomp.h>
#include <d3dcompiler.h>
#include <wincodec.h>
#include "weapon_icons_embedded.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib")

/* State. */

static HWND                     g_hwnd;
static int                      g_w, g_h, g_ready;

static ID3D11Device*            g_dev;
static ID3D11DeviceContext*     g_ctx;
static IDXGISwapChain1*         g_swap;
static HANDLE                  g_frame_event;
static UINT                    g_swap_flags;
static volatile LONG           g_frame_granted;
static IDCompositionDevice*     g_dcomp;
static IDCompositionTarget*     g_dtarget;
static IDCompositionVisual*     g_dvisual;

static ID2D1Factory1*           g_d2df;
static ID2D1Device*             g_d2ddev;
static ID2D1DeviceContext*      g_d2dc;
static ID2D1Bitmap1*            g_target;
static ID3D11RenderTargetView*  g_rtv;

static IDWriteFactory5*         g_dwf;
static IDWriteFontCollection1*  g_fontcoll;
static IDWriteTextFormat*       g_fmt;          /* rebuilt when the size changes */
static float                    g_fmt_px = 13.0f;
static IDWriteRenderingParams1*  g_rparams;      /* custom rendering params for clean text */

static ID2D1SolidColorBrush*    g_brush;
static ID2D1StrokeStyle*        g_round_stroke;
static RGBA                     g_brush_col;
static int                      g_brush_valid;

static RGBA                     g_pen_col = 0xFFFFFFFFu;
static float                    g_pen_w   = 1.0f;
static int                      g_batch;        /* inside BeginDraw */

/* chams layer */
static ID3D11Texture2D*         g_chtex;
static ID3D11ShaderResourceView* g_chsrv;
static ID3D11SamplerState*      g_chsmp;
static ID3D11VertexShader*      g_vs;
static ID3D11PixelShader*       g_ps;
static ID3D11Buffer*            g_cb;
static ID3D11BlendState*        g_blend;
static ID3D11RasterizerState*   g_rast;
static ID3D11DepthStencilState* g_nodepth;
static int                      g_chw, g_chh;
static int                      g_ch_ok;
struct CHAM_VERTEX { float x,y,r,g,b,a; };
static std::vector<CHAM_VERTEX> g_mesh_vertices;
static ID3D11VertexShader* g_mesh_vs;
static ID3D11PixelShader* g_mesh_ps;
static ID3D11InputLayout* g_mesh_layout;
static ID3D11Buffer* g_mesh_buffer;
static unsigned g_mesh_buffer_bytes;

typedef struct { float texel[2]; float radius; float opacity; float col[4]; } CH_PARAMS;

/* Shaders. */

static const char* VS_SRC =
"struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
"VSOut main(uint id : SV_VertexID) {\n"
"    VSOut o;\n"
"    float2 p = float2((id == 2) ? 3.0 : -1.0, (id == 1) ? 3.0 : -1.0);\n"
"    o.pos = float4(p, 0.0, 1.0);\n"
"    o.uv  = float2((p.x + 1.0) * 0.5, 1.0 - (p.y + 1.0) * 0.5);\n"
"    return o;\n"
"}\n";

/* Draw the fill over an outline expanded by radius pixels. Twelve sample
 * directions approximate the border for small outline widths.
 */
static const char* PS_SRC =
"Texture2D tex : register(t0);\n"
"SamplerState smp : register(s0);\n"
"cbuffer P : register(b0) { float2 texel; float radius; float opacity; float4 col; };\n"
"float4 main(float4 pos : SV_POSITION, float2 uv : TEXCOORD0) : SV_TARGET {\n"
"    float4 s = tex.Sample(smp, uv);\n"
"    if (s.a > 0.004) return float4(s.rgb, s.a * opacity);\n"
"    if (radius <= 0.0) return float4(0,0,0,0);\n"
"    float m = 0.0;\n"
"    float2 d = float2(texel.x * radius, texel.y * radius);\n"
"    [unroll] for (int i = 0; i < 12; i++) {\n"
"        float a = (float)i * 0.5235988;\n"
"        float2 o = float2(cos(a), sin(a)) * d;\n"
"        m = max(m, tex.Sample(smp, uv + o).a);\n"
"        m = max(m, tex.Sample(smp, uv + o * 0.5).a);\n"
"    }\n"
"    if (m > 0.004) return float4(col.rgb * col.a, col.a);\n"
"    return float4(0,0,0,0);\n"
"}\n";

/* Helpers. */

static void release_target(void) {
    if (g_target) { g_target->Release(); g_target = NULL; }
    if (g_rtv) { g_rtv->Release(); g_rtv = NULL; }
}

static void ensure_batch(void) {
    if (g_batch || !g_d2dc) return;
    g_d2dc->BeginDraw();
    g_d2dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    g_d2dc->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (g_rparams) g_d2dc->SetTextRenderingParams(g_rparams);
    g_d2dc->SetTransform(D2D1::Matrix3x2F::Identity());
    g_batch = 1;
}

static ID2D1SolidColorBrush* brush_for(RGBA c) {
    if (g_brush && g_brush_valid && g_brush_col == c) return g_brush;
    float r = ((c >> 16) & 0xFF) / 255.0f;
    float g = ((c >> 8) & 0xFF) / 255.0f;
    float b = (c & 0xFF) / 255.0f;
    float a = ((c >> 24) & 0xFF) / 255.0f;
    if (!g_brush) {
        if (FAILED(g_d2dc->CreateSolidColorBrush(D2D1::ColorF(r, g, b, a), &g_brush)) || !g_brush) {
            g_brush = NULL; g_brush_valid = 0; return NULL;
        }
    } else {
        g_brush->SetColor(D2D1::ColorF(r, g, b, a));
    }
    g_brush_col = c; g_brush_valid = 1;
    return g_brush;
}

/* Text. */

static IDWriteTextFormat* g_fmt_cache[193];

typedef struct {
    IDWriteTextLayout* lay;
    float width;
    int ipx;
    int len;
    wchar_t text[64];
} TEXT_CACHE_SLOT;
static TEXT_CACHE_SLOT g_text_cache[256];

static void release_text_caches(void) {
    for (int i = 0; i < 256; ++i) {
        if (g_text_cache[i].lay) {
            g_text_cache[i].lay->Release();
            g_text_cache[i].lay = NULL;
        }
        g_text_cache[i].len = 0;
    }
    for (int i = 0; i < 193; ++i) {
        if (g_fmt_cache[i]) {
            g_fmt_cache[i]->Release();
            g_fmt_cache[i] = NULL;
        }
    }
    g_fmt = NULL;
}

static IDWriteTextLayout* get_cached_layout(const wchar_t* s, int n, float* out_w) {
    if (out_w) *out_w = 0.0f;
    if (!g_dwf || !g_fmt || n <= 0) return NULL;
    int ipx = (int)(g_fmt_px * 2.0f + 0.5f);
    if (n < 64) {
        uint32_t h = (uint32_t)ipx * 2654435761u ^ (uint32_t)n;
        for (int i = 0; i < n; ++i) h = (h ^ (uint32_t)s[i]) * 16777619u;
        TEXT_CACHE_SLOT* slot = &g_text_cache[h & 255u];
        if (slot->lay && slot->ipx == ipx && slot->len == n && wmemcmp(slot->text, s, (size_t)n) == 0) {
            slot->lay->AddRef();
            if (out_w) *out_w = slot->width;
            return slot->lay;
        }
        IDWriteTextLayout* lay = NULL;
        if (SUCCEEDED(g_dwf->CreateTextLayout(s, (UINT32)n, g_fmt, 4096.0f, 4096.0f, &lay)) && lay) {
            float w = 0.0f;
            DWRITE_TEXT_METRICS m;
            if (SUCCEEDED(lay->GetMetrics(&m))) w = m.width;
            if (slot->lay) slot->lay->Release();
            slot->lay = lay;
            slot->lay->AddRef();
            slot->width = w;
            slot->ipx = ipx;
            slot->len = n;
            wmemcpy(slot->text, s, (size_t)n);
            if (out_w) *out_w = w;
            return lay;
        }
        return NULL;
    }
    IDWriteTextLayout* lay = NULL;
    if (SUCCEEDED(g_dwf->CreateTextLayout(s, (UINT32)n, g_fmt, 4096.0f, 4096.0f, &lay)) && lay) {
        DWRITE_TEXT_METRICS m;
        if (out_w && SUCCEEDED(lay->GetMetrics(&m))) *out_w = m.width;
    }
    return lay;
}

static void font_from_file(void) {
    char exe[MAX_PATH] = {0}, path[MAX_PATH * 2];
    GetModuleFileNameA(NULL, exe, sizeof(exe) - 1);
    char* slash = strrchr(exe, '\\');
    if (slash) *(slash + 1) = 0;
    snprintf(path, sizeof(path), "%sTTNormsTrlCnd-Medium.otf", exe);

    wchar_t wpath[MAX_PATH * 2];
    MultiByteToWideChar(CP_UTF8, 0, path, -1, wpath, MAX_PATH * 2);
    if (GetFileAttributesW(wpath) == INVALID_FILE_ATTRIBUTES) return;

    IDWriteFontFile* file = NULL;
    if (FAILED(g_dwf->CreateFontFileReference(wpath, NULL, &file))) return;

    IDWriteFontSetBuilder1* b = NULL;
    IDWriteFontSet* set = NULL;
    if (SUCCEEDED(g_dwf->CreateFontSetBuilder(&b)) && b) {
        if (SUCCEEDED(b->AddFontFile(file)) && SUCCEEDED(b->CreateFontSet(&set)) && set)
            g_dwf->CreateFontCollectionFromFontSet(set, &g_fontcoll);
    }
    if (set) set->Release();
    if (b) b->Release();
    file->Release();
}

static int sys_font_exists(const wchar_t* name) {
    if (!g_dwf || !name) return 0;
    IDWriteFontCollection* sys = NULL;
    if (FAILED(g_dwf->GetSystemFontCollection(&sys, FALSE)) || !sys) return 0;
    UINT32 idx = 0;
    BOOL exists = FALSE;
    sys->FindFamilyName(name, &idx, &exists);
    sys->Release();
    return exists ? 1 : 0;
}

static int make_format(float px) {
    int slot_idx = (int)(px * 2.0f + 0.5f);
    if (slot_idx < 12) slot_idx = 12;
    if (slot_idx > 192) slot_idx = 192;
    float exact_px = (float)slot_idx * 0.5f;
    if (g_fmt_cache[slot_idx]) {
        g_fmt = g_fmt_cache[slot_idx];
        g_fmt_px = exact_px;
        return 1;
    }
    IDWriteTextFormat* fmt = NULL;
    const wchar_t* fam = L"TT Norms Std Trl Cnd";
    HRESULT hr = E_FAIL;
    if (g_fontcoll) {
        hr = g_dwf->CreateTextFormat(fam, g_fontcoll, DWRITE_FONT_WEIGHT_MEDIUM,
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     exact_px, L"en-us", &fmt);
    }
    if ((FAILED(hr) || !fmt) && sys_font_exists(L"Segoe UI Variable Text")) {
        hr = g_dwf->CreateTextFormat(L"Segoe UI Variable Text", NULL, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     exact_px, L"en-us", &fmt);
    }
    if (FAILED(hr) || !fmt) {
        hr = g_dwf->CreateTextFormat(L"Segoe UI", NULL, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                     DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                     exact_px, L"en-us", &fmt);
    }
    if (FAILED(hr) || !fmt) return 0;
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    g_fmt_cache[slot_idx] = fmt;
    g_fmt = fmt;
    g_fmt_px = exact_px;
    return 1;
}

void gpu_font(float px) {
    if (px < 6.0f) px = 6.0f;
    if (px > 96.0f) px = 96.0f;
    if (g_fmt && fabsf(px - g_fmt_px) < 0.25f) return;
    make_format(px);
}

static void text_run(float x, float y, const wchar_t* s, int n, RGBA c, int flags) {
    if (!g_d2dc || !g_fmt || n <= 0) return;
    ensure_batch();

    float w = 0.0f;
    IDWriteTextLayout* lay = get_cached_layout(s, n, &w);
    if (!lay) return;
    float dx = 0.0f;
    if (flags & RT_CENTER) dx = -w * 0.5f;
    else if (flags & RT_RIGHT) dx = -w;

    float tx = x + dx;
    float ty = y;
    if (flags & RT_OUTLINE) {
        /* Smooth anti-aliased radial shadow (zero chunky 1px stair-step corners) */
        RGBA soft_halo = 0x70000000u;
        ID2D1SolidColorBrush* hb = brush_for(soft_halo);
        if (hb) {
            static const float ox[4] = { -0.65f, 0.65f, -0.65f, 0.65f };
            static const float oy[4] = { -0.55f, -0.55f, 0.85f, 0.85f };
            for (int i = 0; i < 4; i++) {
                g_d2dc->DrawTextLayout(D2D1::Point2F(tx + ox[i], ty + oy[i]), lay, hb,
                                       D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
            }
        }
    }
    ID2D1SolidColorBrush* fb = brush_for(c);
    if (fb) g_d2dc->DrawTextLayout(D2D1_POINT_2F{tx, ty}, lay, fb,
                                   D2D1_DRAW_TEXT_OPTIONS_NO_SNAP);
    lay->Release();
}

void r_text_w(float x, float y, const wchar_t* s, int len, RGBA c, int flags) {
    text_run(x, y, s, len, c, flags);
}

void r_text(float x, float y, const char* utf8, RGBA c, int flags) {
    if (!utf8 || !*utf8) return;
    wchar_t buf[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, 512);
    if (n <= 0) return;
    text_run(x, y, buf, n - 1, c, flags);
}

float r_text_height(void) { return g_fmt_px * 1.30f; }

float r_text_width(const char* utf8) {
    if (!utf8 || !*utf8 || !g_dwf || !g_fmt) return 0.0f;
    wchar_t buf[512];
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, buf, 512);
    if (n <= 0) return 0.0f;
    float w = 0.0f;
    IDWriteTextLayout* lay = get_cached_layout(buf, n - 1, &w);
    if (lay) lay->Release();
    return w;
}

/* Primitives. */

void gpu_pen(RGBA c, float width) { g_pen_col = c; g_pen_w = width < 1.0f ? 1.0f : width; }

void r_line(float x1, float y1, float x2, float y2) {
    if (!g_d2dc) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(g_pen_col);
    if (b) g_d2dc->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), b, g_pen_w, g_round_stroke);
}

void r_line_c(float x1, float y1, float x2, float y2, RGBA c, float w) {
    if (!g_d2dc) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (b) g_d2dc->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), b, w < 1.0f ? 1.0f : w, g_round_stroke);
}

void r_rect(float x, float y, float w, float h, RGBA c, float stroke) {
    if (!g_d2dc || w <= 0.0f || h <= 0.0f) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (b) g_d2dc->DrawRectangle(D2D1::RectF(x, y, x + w, y + h), b,
                                 stroke < 1.0f ? 1.0f : stroke);
}

void r_fill(float x, float y, float w, float h, RGBA c) {
    if (!g_d2dc || w <= 0.0f || h <= 0.0f) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (b) g_d2dc->FillRectangle(D2D1::RectF(x, y, x + w, y + h), b);
}

static D2D1_COLOR_F d2d_col(RGBA c) {
    return D2D1::ColorF(
        ((c >> 16) & 0xFF) / 255.0f,
        ((c >>  8) & 0xFF) / 255.0f,
        ((c >>  0) & 0xFF) / 255.0f,
        ((c >> 24) & 0xFF) / 255.0f);
}

void r_gradient_rect(float x, float y, float w, float h, RGBA top_col, RGBA mid_col, float mid_stop, RGBA bot_col) {
    if (!g_d2dc || w <= 0.0f || h <= 0.0f) return;
    ensure_batch();
    if (mid_stop < 0.02f) mid_stop = 0.02f;
    if (mid_stop > 0.98f) mid_stop = 0.98f;
    D2D1_GRADIENT_STOP stops[3];
    stops[0].position = 0.0f;
    stops[0].color = d2d_col(top_col);
    stops[1].position = mid_stop;
    stops[1].color = d2d_col(mid_col);
    stops[2].position = 1.0f;
    stops[2].color = d2d_col(bot_col);
    ID2D1GradientStopCollection* sc = NULL;
    if (FAILED(g_d2dc->CreateGradientStopCollection(stops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &sc)) || !sc)
        return;
    ID2D1LinearGradientBrush* lg = NULL;
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES props = D2D1::LinearGradientBrushProperties(
        D2D1::Point2F(x, y), D2D1::Point2F(x, y + h));
    if (SUCCEEDED(g_d2dc->CreateLinearGradientBrush(props, sc, &lg)) && lg) {
        g_d2dc->FillRectangle(D2D1::RectF(x, y, x + w, y + h), lg);
        lg->Release();
    }
    sc->Release();
}

void r_ellipse(float cx, float cy, float rx, float ry, RGBA c, float stroke) {
    if (!g_d2dc || rx <= 0.0f) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (b) g_d2dc->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), b,
                               stroke < 1.0f ? 1.0f : stroke);
}

void r_fill_ellipse(float cx, float cy, float rx, float ry, RGBA c) {
    if (!g_d2dc || rx <= 0.0f) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (b) g_d2dc->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), b);
}

static int mesh_resources(void) {
    if (g_mesh_vs && g_mesh_ps && g_mesh_layout) return 1;
    if (!g_dev) return 0;
    static const char* vs="struct I{float2 p:POSITION;float4 c:COLOR;};struct O{float4 p:SV_POSITION;float4 c:COLOR;};O main(I i){O o;o.p=float4(i.p,0,1);o.c=i.c;return o;}";
    static const char* ps="float4 main(float4 p:SV_POSITION,float4 c:COLOR):SV_TARGET{return c;}";
    ID3DBlob *vb=NULL,*pb=NULL,*error=NULL;
    if (FAILED(D3DCompile(vs,strlen(vs),NULL,NULL,NULL,"main","vs_5_0",0,0,&vb,&error))) { if(error)error->Release(); return 0; }
    if (FAILED(D3DCompile(ps,strlen(ps),NULL,NULL,NULL,"main","ps_5_0",0,0,&pb,&error))) { if(error)error->Release(); vb->Release(); return 0; }
    D3D11_INPUT_ELEMENT_DESC layout[2]={{"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
                                        {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,8,D3D11_INPUT_PER_VERTEX_DATA,0}};
    HRESULT a=g_dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),NULL,&g_mesh_vs);
    HRESULT b=g_dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),NULL,&g_mesh_ps);
    HRESULT c=g_dev->CreateInputLayout(layout,2,vb->GetBufferPointer(),vb->GetBufferSize(),&g_mesh_layout);
    vb->Release(); pb->Release();
    if (SUCCEEDED(a)&&SUCCEEDED(b)&&SUCCEEDED(c)) return 1;
    if(g_mesh_vs){g_mesh_vs->Release();g_mesh_vs=NULL;}
    if(g_mesh_ps){g_mesh_ps->Release();g_mesh_ps=NULL;}
    if(g_mesh_layout){g_mesh_layout->Release();g_mesh_layout=NULL;}
    return 0;
}

int r_fill_triangles(const float* xy, int vertex_count, const unsigned short* indices, int triangle_count, RGBA color) {
    if (!xy || !indices || vertex_count<=0 || triangle_count<=0 || g_w<=0 || g_h<=0 || !mesh_resources()) return 0;
    float alpha=((color>>24)&255)/255.0f;
    float r=((color>>16)&255)/255.0f*alpha, g=((color>>8)&255)/255.0f*alpha, b=(color&255)/255.0f*alpha;
    int drawn=0;
    for (int i=0;i<triangle_count;++i) {
        int ia=indices[i*3],ib=indices[i*3+1],ic=indices[i*3+2];
        if (ia>=vertex_count || ib>=vertex_count || ic>=vertex_count) continue;
        float ax=xy[ia*2],ay=xy[ia*2+1], bx=xy[ib*2],by=xy[ib*2+1], cx=xy[ic*2],cy=xy[ic*2+1];
        if (!isfinite(ax)||!isfinite(ay)||!isfinite(bx)||!isfinite(by)||!isfinite(cx)||!isfinite(cy)) continue;
        if (fabsf(ax)>g_w*4.0f || fabsf(bx)>g_w*4.0f || fabsf(cx)>g_w*4.0f ||
            fabsf(ay)>g_h*4.0f || fabsf(by)>g_h*4.0f || fabsf(cy)>g_h*4.0f) continue;
        if (g_mesh_vertices.size()+3>400000) break;
        g_mesh_vertices.push_back({ax*2/g_w-1,1-ay*2/g_h,r,g,b,alpha});
        g_mesh_vertices.push_back({bx*2/g_w-1,1-by*2/g_h,r,g,b,alpha});
        g_mesh_vertices.push_back({cx*2/g_w-1,1-cy*2/g_h,r,g,b,alpha}); ++drawn;
    }
    return drawn;
}

void gpu_mesh_flush(void) {
    if (g_mesh_vertices.empty() || !g_ctx || !g_dev || g_batch || !g_rast || !g_nodepth || !g_blend) return;
    unsigned bytes=(unsigned)(g_mesh_vertices.size()*sizeof(CHAM_VERTEX));
    if (!g_mesh_buffer || bytes>g_mesh_buffer_bytes) {
        if (g_mesh_buffer) { g_mesh_buffer->Release(); g_mesh_buffer=NULL; }
        g_mesh_buffer_bytes=(bytes+65535u)&~65535u;
        D3D11_BUFFER_DESC desc={}; desc.ByteWidth=g_mesh_buffer_bytes; desc.Usage=D3D11_USAGE_DYNAMIC;
        desc.BindFlags=D3D11_BIND_VERTEX_BUFFER; desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g_dev->CreateBuffer(&desc,NULL,&g_mesh_buffer))) { g_mesh_buffer_bytes=0; return; }
    }
    D3D11_MAPPED_SUBRESOURCE mapped={};
    if (FAILED(g_ctx->Map(g_mesh_buffer,0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) return;
    memcpy(mapped.pData,g_mesh_vertices.data(),bytes); g_ctx->Unmap(g_mesh_buffer,0);
    UINT stride=sizeof(CHAM_VERTEX),offset=0; float factor[4]={0,0,0,0};
    g_ctx->IASetInputLayout(g_mesh_layout); g_ctx->IASetVertexBuffers(0,1,&g_mesh_buffer,&stride,&offset);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_mesh_vs,NULL,0); g_ctx->PSSetShader(g_mesh_ps,NULL,0);
    /* Premultiplied alpha blending: cleanly composites the translucent chams
       over the game surface without pixel overwrite or dark border artifacts. */
    g_ctx->RSSetState(g_rast); g_ctx->OMSetBlendState(g_blend,factor,0xFFFFFFFF);
    g_ctx->OMSetDepthStencilState(g_nodepth,0); g_ctx->Draw((UINT)g_mesh_vertices.size(),0);
    g_mesh_vertices.clear();
}

void r_polyline(const float* xy, int n, RGBA c, float w) {
    if (!g_d2dc || !xy || n < 2) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (!b) return;
    /* Direct2D draws the polyline as consecutive line segments with round caps. */
    for (int i = 0; i + 1 < n; i++)
        g_d2dc->DrawLine(D2D1::Point2F(xy[i * 2], xy[i * 2 + 1]),
                         D2D1::Point2F(xy[i * 2 + 2], xy[i * 2 + 3]), b, w < 1.0f ? 1.0f : w);
}

void r_closed_triangle(float x0, float y0, float x1, float y1, float x2, float y2, RGBA c, float w) {
    if (!g_d2dc || !g_d2df) return;
    ensure_batch();
    ID2D1SolidColorBrush* b = brush_for(c);
    if (!b) return;
    ID2D1PathGeometry* geo = NULL;
    if (FAILED(g_d2df->CreatePathGeometry(&geo)) || !geo) return;
    ID2D1GeometrySink* sink = NULL;
    if (SUCCEEDED(geo->Open(&sink)) && sink) {
        sink->BeginFigure(D2D1::Point2F(x0, y0), D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddLine(D2D1::Point2F(x1, y1));
        sink->AddLine(D2D1::Point2F(x2, y2));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(sink->Close())) {
            /* Default NULL stroke uses mitered joins (miterLimit 10), keeping 60 deg tips razor sharp. */
            g_d2dc->DrawGeometry(geo, b, w < 1.0f ? 1.0f : w, NULL);
        }
        sink->Release();
    }
    geo->Release();
}

void r_fill_polygon(const float* xy, int n, RGBA fill_col, RGBA stroke_col, float stroke_w) {
    if (!g_d2dc || !g_d2df || !xy || n < 3) return;
    ensure_batch();
    ID2D1PathGeometry* geo = NULL;
    if (FAILED(g_d2df->CreatePathGeometry(&geo)) || !geo) return;
    ID2D1GeometrySink* sink = NULL;
    if (SUCCEEDED(geo->Open(&sink)) && sink) {
        sink->BeginFigure(D2D1::Point2F(xy[0], xy[1]), D2D1_FIGURE_BEGIN_FILLED);
        for (int i = 1; i < n; ++i) {
            sink->AddLine(D2D1::Point2F(xy[i * 2], xy[i * 2 + 1]));
        }
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        if (SUCCEEDED(sink->Close())) {
            if ((fill_col >> 24) > 0) {
                ID2D1SolidColorBrush* fb = brush_for(fill_col);
                if (fb) g_d2dc->FillGeometry(geo, fb);
            }
            if ((stroke_col >> 24) > 0 && stroke_w > 0.0f) {
                ID2D1SolidColorBrush* sb = brush_for(stroke_col);
                if (sb) g_d2dc->DrawGeometry(geo, sb, stroke_w, NULL);
            }
        }
        sink->Release();
    }
    geo->Release();
}

/* Chams. */

static int chams_resources(void) {
    ID3DBlob* vsb = NULL, *psb = NULL, *err = NULL;
    if (FAILED(D3DCompile(VS_SRC, strlen(VS_SRC), NULL, NULL, NULL, "main", "vs_5_0", 0, 0, &vsb, &err))) {
        if (err) err->Release();
        return 0;
    }
    if (FAILED(D3DCompile(PS_SRC, strlen(PS_SRC), NULL, NULL, NULL, "main", "ps_5_0", 0, 0, &psb, &err))) {
        if (err) err->Release();
        vsb->Release();
        return 0;
    }
    g_dev->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), NULL, &g_vs);
    g_dev->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), NULL, &g_ps);
    vsb->Release(); psb->Release();

    D3D11_BUFFER_DESC cbd = {0};
    cbd.ByteWidth = sizeof(CH_PARAMS);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    g_dev->CreateBuffer(&cbd, NULL, &g_cb);

    D3D11_SAMPLER_DESC sd = {0};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    g_dev->CreateSamplerState(&sd, &g_chsmp);

    D3D11_BLEND_DESC bd = {0};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;             /* premultiplied */
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    g_dev->CreateBlendState(&bd, &g_blend);

    D3D11_RASTERIZER_DESC rd = {0};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.ScissorEnable = FALSE;
    rd.DepthClipEnable = TRUE;
    g_dev->CreateRasterizerState(&rd, &g_rast);

    D3D11_DEPTH_STENCIL_DESC dd = {0};
    dd.DepthEnable = FALSE;
    g_dev->CreateDepthStencilState(&dd, &g_nodepth);

    return g_vs && g_ps && g_cb && g_chsmp && g_blend && g_rast && g_nodepth;
}

void gpu_chams_alloc(int w, int h) {
    if (!g_dev) return;
    if (g_chtex && g_chw == w && g_chh == h) return;
    if (g_chsrv) { g_chsrv->Release(); g_chsrv = NULL; }
    if (g_chtex) { g_chtex->Release(); g_chtex = NULL; }
    if (w <= 0 || h <= 0) return;

    D3D11_TEXTURE2D_DESC td = {0};
    td.Width = w; td.Height = h;
    td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(g_dev->CreateTexture2D(&td, NULL, &g_chtex))) { g_chtex = NULL; return; }
    g_dev->CreateShaderResourceView(g_chtex, NULL, &g_chsrv);
    g_chw = w; g_chh = h;

    if (!g_ch_ok) g_ch_ok = chams_resources();
}

void gpu_chams_upload(const uint32_t* px, int w, int h, int stride,
                      int x0, int y0, int x1, int y1) {
    if (!g_chtex || !px || !g_ctx) return;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    if (x1 <= x0 || y1 <= y0) return;
    if (x1 > g_chw) x1 = g_chw;
    if (y1 > g_chh) y1 = g_chh;

    D3D11_BOX box = { (UINT)x0, (UINT)y0, 0, (UINT)x1, (UINT)y1, 1 };
    const uint8_t* src = (const uint8_t*)px + (size_t)y0 * stride + (size_t)x0 * 4;
    g_ctx->UpdateSubresource(g_chtex, 0, &box, src, (UINT)stride, 0);
}

void gpu_chams_draw(int outline_px, RGBA outline_col, float opacity) {
    if (!g_chtex || !g_chsrv || !g_ch_ok || g_batch) return;
    if (opacity <= 0.0f) return;

    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(g_ctx->Map(g_cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) {
        CH_PARAMS* p = (CH_PARAMS*)m.pData;
        p->texel[0] = 1.0f / (float)g_chw;
        p->texel[1] = 1.0f / (float)g_chh;
        p->radius = (float)(outline_px < 0 ? 0 : outline_px);
        p->opacity = opacity;
        p->col[0] = ((outline_col >> 16) & 0xFF) / 255.0f;
        p->col[1] = ((outline_col >> 8) & 0xFF) / 255.0f;
        p->col[2] = (outline_col & 0xFF) / 255.0f;
        p->col[3] = ((outline_col >> 24) & 0xFF) / 255.0f;
        g_ctx->Unmap(g_cb, 0);
    }

    ID3D11ShaderResourceView* srv = g_chsrv;
    ID3D11Buffer* cb = g_cb;
    ID3D11SamplerState* smp = g_chsmp;
    ID3D11BlendState* bl = g_blend;
    ID3D11RasterizerState* rs = g_rast;
    ID3D11DepthStencilState* ds = g_nodepth;

    g_ctx->IASetInputLayout(NULL);
    g_ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g_ctx->VSSetShader(g_vs, NULL, 0);
    g_ctx->PSSetShader(g_ps, NULL, 0);
    g_ctx->PSSetShaderResources(0, 1, &srv);
    g_ctx->PSSetSamplers(0, 1, &smp);
    g_ctx->PSSetConstantBuffers(0, 1, &cb);
    g_ctx->OMSetBlendState(bl, NULL, 0xFFFFFFFF);
    g_ctx->OMSetDepthStencilState(ds, 0);
    g_ctx->RSSetState(rs);
    g_ctx->Draw(3, 0);

    g_ctx->OMSetBlendState(NULL, NULL, 0xFFFFFFFF);
    g_ctx->OMSetDepthStencilState(NULL, 0);
    g_ctx->RSSetState(NULL);
}

/* Init. */

static int create_swap(void) {
    IDXGIDevice* dxdev = NULL;
    if (FAILED(g_dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxdev)) || !dxdev) return 0;
    IDXGIAdapter* adapter = NULL;
    if (FAILED(dxdev->GetAdapter(&adapter)) || !adapter) {
        dxdev->Release();
        return 0;
    }
    IDXGIFactory2* fac = NULL;
    if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), (void**)&fac)) || !fac) {
        adapter->Release();
        dxdev->Release();
        return 0;
    }

    DXGI_SWAP_CHAIN_DESC1 sd = {0};
    sd.Width = g_w;
    sd.Height = g_h;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    /* Triple-buffered FLIP_DISCARD with SyncInterval=0 avoids 1-2 frame
     * VBlank phase lag behind the game's composition timing: DWM always picks
     * the latest submitted frame without WaitableObject / FIFO queue stall. */
    sd.BufferCount = 3;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    sd.Scaling = DXGI_SCALING_STRETCH;
    sd.Flags = 0;

    HRESULT hr = fac->CreateSwapChainForComposition(g_dev, &sd, NULL, &g_swap);
    if (FAILED(hr)) {
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        sd.Flags = 0;
        hr = fac->CreateSwapChainForComposition(g_dev, &sd, NULL, &g_swap);
    }
    g_swap_flags = sd.Flags;
    g_frame_event = NULL;
    InterlockedExchange(&g_frame_granted, 0);
    fac->Release();
    adapter->Release();
    dxdev->Release();
    return SUCCEEDED(hr) && g_swap;
}

int gpu_init(HWND hwnd, int w, int h) {
    g_hwnd = hwnd; g_w = w; g_h = h;

    D3D_FEATURE_LEVEL lv[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                               D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, flags,
                                   lv, ARRAYSIZE(lv), D3D11_SDK_VERSION,
                                   &g_dev, NULL, &g_ctx);
    if (FAILED(hr)) return 0;

    if (!create_swap()) { gpu_shutdown(); return 0; }

    IDXGIDevice* dxdev = NULL;
    if (FAILED(g_dev->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxdev)) || !dxdev) {
        gpu_shutdown();
        return 0;
    }

    D2D1_FACTORY_OPTIONS fo = { D2D1_DEBUG_LEVEL_NONE };
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 __uuidof(ID2D1Factory1), &fo, (void**)&g_d2df))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    if (FAILED(g_d2df->CreateDevice(dxdev, &g_d2ddev))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    if (FAILED(g_d2ddev->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &g_d2dc))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    g_d2dc->SetDpi(96.0f, 96.0f);
    {
        D2D1_STROKE_STYLE_PROPERTIES sp = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
            D2D1_LINE_JOIN_ROUND, 4.0f, D2D1_DASH_STYLE_SOLID, 0.0f);
        g_d2df->CreateStrokeStyle(sp, NULL, 0, &g_round_stroke);
    }

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5),
                                   (IUnknown**)&g_dwf))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    /* Create custom rendering params for clean overlay text. */
    {
        IDWriteRenderingParams* def = NULL;
        g_dwf->CreateRenderingParams(&def);
        if (def) {
            IDWriteFactory1* dwf1 = NULL;
            if (SUCCEEDED(g_dwf->QueryInterface(__uuidof(IDWriteFactory1), (void**)&dwf1)) && dwf1) {
                dwf1->CreateCustomRenderingParams(
                    def->GetGamma(),            /* gamma              */
                    0.0f,                       /* smooth anti-aliased strokes */
                    0.25f,                      /* gentle grayscale contrast   */
                    def->GetClearTypeLevel(),
                    def->GetPixelGeometry(),
                    DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
                    &g_rparams);
                dwf1->Release();
            }
            def->Release();
        }
    }
    font_from_file();
    make_format(13.0f);

    if (FAILED(DCompositionCreateDevice(dxdev, __uuidof(IDCompositionDevice), (void**)&g_dcomp))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    if (FAILED(g_dcomp->CreateTargetForHwnd(hwnd, TRUE, &g_dtarget))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    if (FAILED(g_dcomp->CreateVisual(&g_dvisual))) {
        dxdev->Release(); gpu_shutdown(); return 0;
    }
    g_dvisual->SetContent(g_swap);
    g_dtarget->SetRoot(g_dvisual);
    g_dcomp->Commit();

    if (dxdev) dxdev->Release();

    gpu_chams_alloc(w, h);
    g_ready = 1;
    return 1;
}

int gpu_ready(void) { return g_ready; }

static HANDLE g_pace_timer = NULL;

void gpu_shutdown(void) {
    {
        extern void weapon_icons_shutdown(void);
        weapon_icons_shutdown();
    }
    if (g_pace_timer) { CloseHandle(g_pace_timer); g_pace_timer = NULL; }
    if (g_frame_event) { CloseHandle(g_frame_event); g_frame_event = NULL; }
    InterlockedExchange(&g_frame_granted, 0);
    release_target();
    g_batch = 0;
    if (g_chsrv) { g_chsrv->Release(); g_chsrv = NULL; }
    if (g_chtex) { g_chtex->Release(); g_chtex = NULL; }
    if (g_chsmp) { g_chsmp->Release(); g_chsmp = NULL; }
    if (g_vs) { g_vs->Release(); g_vs = NULL; }
    if (g_ps) { g_ps->Release(); g_ps = NULL; }
    if (g_cb) { g_cb->Release(); g_cb = NULL; }
    if (g_blend) { g_blend->Release(); g_blend = NULL; }
    if (g_rast) { g_rast->Release(); g_rast = NULL; }
    if (g_nodepth) { g_nodepth->Release(); g_nodepth = NULL; }
    g_chw = g_chh = g_ch_ok = 0;
    if (g_mesh_buffer) { g_mesh_buffer->Release(); g_mesh_buffer=NULL; g_mesh_buffer_bytes=0; }
    if (g_mesh_layout) { g_mesh_layout->Release(); g_mesh_layout=NULL; }
    if (g_mesh_vs) { g_mesh_vs->Release(); g_mesh_vs=NULL; }
    if (g_mesh_ps) { g_mesh_ps->Release(); g_mesh_ps=NULL; }
    g_mesh_vertices.clear();
    if (g_brush) { g_brush->Release(); g_brush = NULL; }
    if (g_round_stroke) { g_round_stroke->Release(); g_round_stroke = NULL; }
    release_text_caches();
    if (g_fontcoll) { g_fontcoll->Release(); g_fontcoll = NULL; }
    if (g_rparams) { g_rparams->Release(); g_rparams = NULL; }
    if (g_dwf) { g_dwf->Release(); g_dwf = NULL; }
    if (g_dvisual) { g_dvisual->Release(); g_dvisual = NULL; }
    if (g_dtarget) { g_dtarget->Release(); g_dtarget = NULL; }
    if (g_dcomp) { g_dcomp->Release(); g_dcomp = NULL; }
    if (g_d2dc) { g_d2dc->Release(); g_d2dc = NULL; }
    if (g_d2ddev) { g_d2ddev->Release(); g_d2ddev = NULL; }
    if (g_d2df) { g_d2df->Release(); g_d2df = NULL; }
    if (g_swap) { g_swap->Release(); g_swap = NULL; }
    if (g_ctx) { g_ctx->Release(); g_ctx = NULL; }
    if (g_dev) { g_dev->Release(); g_dev = NULL; }
    g_ready = 0;
}

void gpu_size(int w, int h) {
    if (!g_swap || w <= 0 || h <= 0) return;
    if (w == g_w && h == g_h) return;
    release_target();
    g_batch = 0;
    g_ctx->OMSetRenderTargets(0, NULL, NULL);
    if (FAILED(g_swap->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, g_swap_flags))) return;
    g_w = w; g_h = h;
    gpu_chams_alloc(w, h);
}

/* Frame. */

void gpu_begin(void) {
    if (!g_ready || !g_swap) return;
    if (g_batch) return;   /* a frame was never presented; do not nest */
    g_mesh_vertices.clear();

    /* The swap-chain back buffer and its D2D target are recreated only on
     * resize. Re-creating both on every frame was a large per-frame cost. */
    if (!g_rtv) {
        ID3D11Texture2D* back = NULL;
        if (FAILED(g_swap->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&back)) || !back) return;
        g_dev->CreateRenderTargetView(back, NULL, &g_rtv);

        if (!g_target) {
            IDXGISurface* surf = NULL;
            if (SUCCEEDED(back->QueryInterface(__uuidof(IDXGISurface), (void**)&surf)) && surf) {
                D2D1_BITMAP_PROPERTIES1 bp = {};
                bp.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
                bp.pixelFormat.alphaMode = D2D1_ALPHA_MODE_PREMULTIPLIED;
                bp.bitmapOptions = D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
                g_d2dc->CreateBitmapFromDxgiSurface(surf, &bp, &g_target);
                surf->Release();
            }
        }
        back->Release();
    }

    /* Clear the composition surface to transparent so uncovered pixels show
     * the windows beneath the overlay. */
    if (g_rtv) {
        const float clear[4] = { 0, 0, 0, 0 };
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        g_ctx->OMSetRenderTargets(1, &g_rtv, NULL);
        D3D11_VIEWPORT vp = { 0, 0, (float)g_w, (float)g_h, 0, 1 };
        g_ctx->RSSetViewports(1, &vp);
    }
    if (g_target) g_d2dc->SetTarget(g_target);
}

static LARGE_INTEGER g_qpc_freq;
static LARGE_INTEGER g_last_present_qpc;
static int g_target_hz = 165;
static DWORD g_target_hz_at = 0;

static int gpu_target_hz(void) {
    DWORD now = GetTickCount();
    if (!g_target_hz_at || now - g_target_hz_at >= 5000u) {
        g_target_hz_at = now;
        int hz = 165;
        MONITORINFOEXW mi = {};
        mi.cbSize = sizeof(mi);
        HMONITOR mon = g_hwnd ? MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTONEAREST) : NULL;
        DEVMODEW dm = {};
        dm.dmSize = sizeof(dm);
        if (mon && GetMonitorInfoW(mon, &mi) &&
            EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) &&
            dm.dmDisplayFrequency >= 30 && dm.dmDisplayFrequency <= 540) {
            hz = (int)dm.dmDisplayFrequency;
        } else if (EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &dm) &&
                   dm.dmDisplayFrequency >= 30 && dm.dmDisplayFrequency <= 540) {
            hz = (int)dm.dmDisplayFrequency;
        }
        /* Match the active monitor refresh rate cleanly so we never burn GPU/D2D/IOCTLs at 2x refresh. */
        int cap = hz;
        if (cap < 60) cap = 60;
        if (cap > 240) cap = 240;
        g_target_hz = cap;
    }
    return g_target_hz;
}

int gpu_frame_pending(void) {
    return 0;
}

int gpu_pump_wait(int wait_for_vblank, DWORD timeout_ms) {
    (void)wait_for_vblank;
    if (timeout_ms == 0) {
        MsgWaitForMultipleObjectsEx(0, NULL, 0, QS_ALLINPUT, 0);
        return 0;
    }
    if (!g_pace_timer) {
        g_pace_timer = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
        if (!g_pace_timer) g_pace_timer = CreateWaitableTimerW(NULL, TRUE, NULL);
    }
    if (g_pace_timer) {
        LONGLONG wait_100ns = -((LONGLONG)timeout_ms * 10000LL);
        LARGE_INTEGER due;
        due.QuadPart = wait_100ns;
        if (SetWaitableTimer(g_pace_timer, &due, 0, NULL, NULL, FALSE)) {
            HANDLE hs[1] = { g_pace_timer };
            MsgWaitForMultipleObjectsEx(1, hs, timeout_ms + 2, QS_ALLINPUT, 0);
            return 0;
        }
    }
    MsgWaitForMultipleObjectsEx(0, NULL, timeout_ms, QS_ALLINPUT, 0);
    return 0;
}

int gpu_frame_ready(void) {
    if (!g_ready) return 0;
    if (!g_qpc_freq.QuadPart) QueryPerformanceFrequency(&g_qpc_freq);
    if (g_qpc_freq.QuadPart > 0 && g_last_present_qpc.QuadPart > 0) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        int hz = gpu_target_hz();
        LONGLONG min_ticks = g_qpc_freq.QuadPart / hz;
        if (now.QuadPart - g_last_present_qpc.QuadPart < min_ticks) return 0;
    }
    return 1;
}

int gpu_ms_until_frame_ready(void) {
    if (!g_ready) return 16;
    if (!g_qpc_freq.QuadPart) QueryPerformanceFrequency(&g_qpc_freq);
    if (g_qpc_freq.QuadPart > 0 && g_last_present_qpc.QuadPart > 0) {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        int hz = gpu_target_hz();
        if (hz <= 0) hz = 144;
        LONGLONG min_ticks = g_qpc_freq.QuadPart / hz;
        LONGLONG elapsed = now.QuadPart - g_last_present_qpc.QuadPart;
        if (elapsed < min_ticks) {
            LONGLONG rem = min_ticks - elapsed;
            int ms = (int)((rem * 1000LL) / g_qpc_freq.QuadPart);
            return ms > 1 ? (ms - 1) : 0;
        }
    }
    return 0;
}

int gpu_present(void) {
    if (!g_ready || !g_swap) return 0;
    if (g_batch) {
        g_d2dc->SetTarget(NULL);
        g_d2dc->EndDraw();
        g_batch = 0;
    }
    g_brush_valid = 0;
    HRESULT hr = g_swap->Present(0, DXGI_PRESENT_DO_NOT_WAIT);
    if (hr == DXGI_ERROR_WAS_STILL_DRAWING) return 0;
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        gpu_shutdown();
        return 0;
    }
    if (FAILED(hr)) return 0;
    QueryPerformanceCounter(&g_last_present_qpc);
    return 1;
}

/* --------------------------------------------------------------------------
 * Weapon Icon Manager (robrungame.com PNG cache + Direct2D/WIC bitmaps)
 * -------------------------------------------------------------------------- */
struct WepIconEntry {
    const char* key;         /* normalized lowercase without '_' e.g. "apscalarm1" */
    const char* displayName;
    const char* filename;
};

static const WepIconEntry g_wep_db[] = {
    { "apscalarm1",  "AP Scalar Mk1",  "apscalar_m1.332ba65f9c.png" },
    { "apscalarm2",  "AP Scalar Mk2",  "apscalar_m2.5dc35df6e8.png" },
    { "apscalarm3",  "AP Scalar Mk3",  "apscalar_m3.9949535b68.png" },
    { "cb45m1",      "CB45 Mk1",       "cb45_m1.aa85d0cf9d.png" },
    { "cb45m2",      "CB45 Mk2",       "cb45_m2.5cac2e8979.png" },
    { "cb45m3",      "CB45 Mk3",       "cb45_m3.1549640c90.png" },
    { "dp9m1",       "DP-9 Mk1",       "dp9_m1.8746c5d7af.png" },
    { "dp9m2",       "DP-9 Mk2",       "dp9_m2.1bba3c0f61.png" },
    { "drm14m1",     "DRM-14 Mk1",     "drm14_m1.28693b034e.png" },
    { "drm14m2",     "DRM-14 Mk2",     "drm14_m2.010b4d2317.png" },
    { "drm14m3",     "DRM-14 Mk3",     "drm14_m3.8916ddca11.png" },
    { "harris500m1", "Harris 500 Mk1", "harris500_m1.84f6ec5f0e.png" },
    { "harris500m2", "Harris 500 Mk2", "harris500_m2.aa9a8c36fa.png" },
    { "harris500m3", "Harris 500 Mk3", "harris500_m3.e49d7d67f4.png" },
    { "jp7m1",       "JP-7 Mk1",       "jp7_m1.70d05cdaa9.png" },
    { "jp7m2",       "JP-7 Mk2",       "jp7_m2.8e400c0015.png" },
    { "jp7m3",       "JP-7 Mk3",       "jp7_m3.e75f44d813.png" },
    { "kl545m1",     "KL-545 Mk1",     "kl545_m1.73b19497e8.png" },
    { "kl545m2",     "KL-545 Mk2",     "kl545_m2.cba12583f3.png" },
    { "kl545m3",     "KL-545 Mk3",     "kl545_m3.7c50a4b829.png" },
    { "lbr44m1",     "LBR-44 Mk1",     "lbr44_m1.1a9d770a85.png" },
    { "lbr44m2",     "LBR-44 Mk2",     "lbr44_m2.e604afd176.png" },
    { "lmgm2",       "LM 249 Mk2",     "lmg_m2.95bd39fac5.png" },
    { "mc10m1",      "MC-10 Mk1",      "mc10_m1.88046dc9a8.png" },
    { "mc10m2",      "MC-10 Mk2",      "mc10_m2.ac454b02f5.png" },
    { "mc10m3",      "MC-10 Mk3",      "mc10_m3.908ed986df.png" },
    { "ordr12m1",    "ORDR-12 Mk1",    "ordr12_m1.d543081d14.png" },
    { "ordr12m2",    "ORDR-12 Mk2",    "ordr12_m2.16c98d80da.png" },
    { "ordr12m3",    "ORDR-12 Mk3",    "ordr12_m3.70648d3d7e.png" },
    { "pdw90m1",     "PDW90 Mk1",      "pdw90_m1.b38193035c.png" },
    { "pdw90m2",     "PDW90 Mk2",      "pdw90_m2.d6a937e217.png" },
    { "pdw90m3",     "PDW90 Mk3",      "pdw90_m3.e177910ec6.png" },
    { "rc556m1",     "RC 5.56 Mk1",    "rc556_m1.c7b383c0cc.png" },
    { "rc556m2",     "RC 5.56 Mk2",    "rc556_m2.9b903171ad.png" },
    { "rc556m3",     "RC 5.56 Mk3",    "rc556_m3.2769c8cf70.png" },
    { "srreaperm1",  "SR Reaper Mk1",  "srreaper_m1.bb41f1963c.png" },
    { "srreaperm2",  "SR Reaper Mk2",  "srreaper_m2.b89bf5d963.png" },
    { "srreaperm3",  "SR Reaper Mk3",  "srreaper_m3.f5cde89951.png" },
    { "starhm1",     "STAR-H Mk1",     "starh_m1.508cd3e1d0.png" },
    { "starhm2",     "STAR-H Mk2",     "starh_m2.f058ede791.png" },
    { "starhm3",     "STAR-H Mk3",     "starh_m3.d888b75f15.png" },
    { "tag12km1",    "TAG-12K Mk1",    "tag12k_m1.6e9925ea92.png" },
    { "tag12km2",    "TAG-12K Mk2",    "tag12k_m2.0867a5ca07.png" },
    { "tag12km3",    "TAG-12K Mk3",    "tag12k_m3.d01008edda.png" },
    { "vulture50m1", "Vulture 50 Mk1", "vulture50_m1.1ea5588f0d.png" },
    { "vulture50m2", "Vulture 50 Mk2", "vulture50_m2.3400beb232.png" }
};
static const int g_wep_count = (int)(sizeof(g_wep_db) / sizeof(g_wep_db[0]));

static ID2D1Bitmap*         g_wep_bmps[64];
static uint8_t              g_wep_tried[64];
static IWICImagingFactory*  g_wic = NULL;

static int wep_find_index(const char* raw) {
    if (!raw || !raw[0]) return -1;
    char norm[48];
    size_t n = 0;
    for (const char* s = raw; *s && n < sizeof(norm) - 1; ++s) {
        char ch = *s;
        if (ch == '_' || ch == '-' || ch == ' ') continue;
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch + ('a' - 'A'));
        norm[n++] = ch;
    }
    norm[n] = 0;
    if (!n) return -1;
    for (int i = 0; i < g_wep_count; ++i) {
        if (strcmp(norm, g_wep_db[i].key) == 0) return i;
    }
    for (int i = 0; i < g_wep_count; ++i) {
        if (strncmp(norm, g_wep_db[i].key, strlen(g_wep_db[i].key)) == 0) return i;
    }
    return -1;
}

void weapon_icons_shutdown(void) {
    for (int i = 0; i < 64; ++i) {
        if (g_wep_bmps[i]) { g_wep_bmps[i]->Release(); g_wep_bmps[i] = NULL; }
        g_wep_tried[i] = 0;
    }
    if (g_wic) { g_wic->Release(); g_wic = NULL; }
}

static ID2D1Bitmap* wep_get_bitmap(int idx) {
    if (idx < 0 || idx >= g_wep_count || !g_d2dc) return NULL;
    if (g_wep_bmps[idx]) return g_wep_bmps[idx];
    if (g_wep_tried[idx]) return NULL;

    g_wep_tried[idx] = 1;
    if (!g_wic) {
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&g_wic))))
            return NULL;
    }

    IWICStream* stream = NULL;
    IWICBitmapDecoder* dec = NULL;
    IWICBitmapFrameDecode* frame = NULL;
    IWICFormatConverter* conv = NULL;
    ID2D1Bitmap* bmp = NULL;

    if (SUCCEEDED(g_wic->CreateStream(&stream)) && stream) {
        if (SUCCEEDED(stream->InitializeFromMemory((WICInProcPointer)g_wep_blobs[idx].data,
                                                   g_wep_blobs[idx].size))) {
            if (SUCCEEDED(g_wic->CreateDecoderFromStream(stream, NULL,
                                                         WICDecodeMetadataCacheOnLoad, &dec)) && dec) {
                if (SUCCEEDED(dec->GetFrame(0, &frame)) && frame) {
                    if (SUCCEEDED(g_wic->CreateFormatConverter(&conv)) && conv) {
                        if (SUCCEEDED(conv->Initialize(frame, GUID_WICPixelFormat32bppPBGRA,
                                                       WICBitmapDitherTypeNone, NULL, 0.0,
                                                       WICBitmapPaletteTypeCustom))) {
                            g_d2dc->CreateBitmapFromWicBitmap(conv, NULL, &bmp);
                        }
                        conv->Release();
                    }
                    frame->Release();
                }
                dec->Release();
            }
        }
        stream->Release();
    }
    g_wep_bmps[idx] = bmp;
    return bmp;
}

extern "C" int r_weapon_icon(const char* weapon_id, float x, float y, float w, float h, int align_flag, float alpha) {
    if (!g_ready || !g_d2dc || !weapon_id || !weapon_id[0]) return 0;
    int idx = wep_find_index(weapon_id);
    if (idx < 0) return 0;
    ID2D1Bitmap* bmp = wep_get_bitmap(idx);
    if (!bmp) return 0;
    ensure_batch();
    float dx = x;
    if (align_flag & RT_CENTER) dx = x - w * 0.5f;
    else if (align_flag & RT_RIGHT) dx = x - w;
    D2D1_RECT_F rc = D2D1::RectF(dx, y, dx + w, y + h);
    g_d2dc->DrawBitmap(bmp, rc, alpha, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    return 1;
}

extern "C" const char* r_weapon_display_name(const char* weapon_id) {
    int idx = wep_find_index(weapon_id);
    return (idx >= 0) ? g_wep_db[idx].displayName : NULL;
}
