/* lui_theme.cpp - see lui_theme.h */
#include "lui_theme.h"
#include "imgui/imgui_internal.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace lui {

static Palette g_pal;
static bool    g_pal_ready = false;

static ImU32 rgba(int r, int g, int b, int a) {
    return IM_COL32(r, g, b, a);
}

const Palette& palette() {
    if (!g_pal_ready) {
        g_pal.bg         = rgba(0x0e, 0x0f, 0x11, 255);
        g_pal.bg_top     = rgba(0x12, 0x13, 0x18, 255);
        g_pal.rail       = rgba(255, 255, 255, 4);
        g_pal.line       = rgba(255, 255, 255, 30);
        g_pal.line_soft  = rgba(255, 255, 255, 15);
        g_pal.text       = rgba(255, 255, 255, 255);
        g_pal.text_dim   = rgba(255, 255, 255, 184);
        g_pal.text_mute  = rgba(0x72, 0x72, 0x87, 255);
        g_pal.primary    = rgba(0x89, 0x6c, 0xff, 255);
        g_pal.secondary  = rgba(0xa7, 0x92, 0xff, 255);
        g_pal.highlight  = rgba(0xc1, 0xb2, 0xff, 255);
        g_pal.accent     = rgba(0x7e, 0x7e, 0xc1, 255);
        g_pal.glow       = rgba(163, 163, 255, 255);
        g_pal.ok         = rgba(0x93, 0xff, 0x6c, 255);
        g_pal.err        = rgba(0xff, 0x6c, 0x6e, 255);
        g_pal.field      = rgba(255, 255, 255, 8);
        g_pal.field_hot  = rgba(0x7e, 0x7e, 0xc1, 22);
        g_pal_ready = true;
    }
    return g_pal;
}

static ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

void apply_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark();
    const Palette& p = palette();

    s.WindowRounding    = LUI_WIN_ROUND;
    s.ChildRounding     = 14.0f;
    s.FrameRounding     = 12.0f;
    s.PopupRounding     = 12.0f;
    s.GrabRounding      = 8.0f;
    s.ScrollbarRounding = 8.0f;
    s.TabRounding       = 8.0f;

    s.WindowBorderSize  = 1.0f;
    s.ChildBorderSize   = 1.0f;
    s.FrameBorderSize   = 1.0f;
    s.PopupBorderSize   = 1.0f;

    s.WindowPadding     = ImVec2(0.0f, 0.0f);
    s.FramePadding      = ImVec2(16.0f, 10.0f);
    s.ItemSpacing       = ImVec2(14.0f, 14.0f);
    s.ItemInnerSpacing  = ImVec2(10.0f, 8.0f);
    s.ScrollbarSize     = 8.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]            = v4(p.bg);
    c[ImGuiCol_ChildBg]             = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]             = v4(p.bg_top);
    c[ImGuiCol_Border]              = v4(p.line_soft);
    c[ImGuiCol_BorderShadow]        = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_Text]                = v4(p.text);
    c[ImGuiCol_TextDisabled]        = v4(p.text_mute);
    c[ImGuiCol_FrameBg]             = v4(p.field);
    c[ImGuiCol_FrameBgHovered]      = v4(p.field_hot);
    c[ImGuiCol_FrameBgActive]       = v4(p.field_hot);
    c[ImGuiCol_Button]              = v4(p.field);
    c[ImGuiCol_ButtonHovered]       = v4(p.field_hot);
    c[ImGuiCol_ButtonActive]        = v4(p.primary);
    c[ImGuiCol_CheckMark]           = v4(p.bg);
    c[ImGuiCol_SliderGrab]          = v4(p.primary);
    c[ImGuiCol_SliderGrabActive]    = v4(p.highlight);
    c[ImGuiCol_Separator]           = v4(p.line_soft);
    c[ImGuiCol_ScrollbarBg]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]       = v4(p.line);
    c[ImGuiCol_ScrollbarGrabHovered]= v4(p.accent);
    c[ImGuiCol_ScrollbarGrabActive] = v4(p.primary);
}

ImFont* load_font(float px) {
    ImGuiIO& io = ImGui::GetIO();
    /* Prefer a real UI face over the built-in bitmap font. These ship with
     * every supported Windows build; if none reads, the default font keeps
     * the loader usable rather than failing to start. */
    static const char* const k_faces[] = {
        "C:\\Windows\\Fonts\\segoeuivf.ttf",
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf",
        "C:\\Windows\\Fonts\\arial.ttf"
    };
    for (int i = 0; i < (int)(sizeof(k_faces) / sizeof(k_faces[0])); ++i) {
        if (GetFileAttributesA(k_faces[i]) == INVALID_FILE_ATTRIBUTES) continue;
        ImFontConfig cfg;
        cfg.OversampleH = 3;
        cfg.OversampleV = 2;
        cfg.PixelSnapH = false;
        ImFont* f = io.Fonts->AddFontFromFileTTF(k_faces[i], px, &cfg);
        if (f) return f;
    }
    return io.Fonts->AddFontDefault();
}

void draw_corner_glow(ImDrawList* dl, ImVec2 win_pos, ImVec2 win_size) {
    const Palette& p = palette();
    /* AddShadowCircle with a large blur is how AVETRA produces the two soft
     * lights at the top of the shell. Radius and thickness are in pixels. */
    dl->AddShadowCircle(ImVec2(win_pos.x, win_pos.y - 70.0f), 70.0f,
                        p.glow, 320.0f, ImVec2(0, 0), 0, 48);
    dl->AddShadowCircle(ImVec2(win_pos.x + win_size.x, win_pos.y - 70.0f), 70.0f,
                        p.glow, 320.0f, ImVec2(0, 0), 0, 48);
}

bool field(const char* id, const char* label, char* buf, size_t buf_len,
           bool password, bool* reveal) {
    const Palette& p = palette();
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImDrawList* dl = win->DrawList;

    const float w = LUI_FIELD_W;
    const float h = LUI_FRAME_H;
    ImVec2 pos = ImGui::GetCursorScreenPos();

    ImGui::PushID(id);
    /* The frame is drawn here rather than by InputText so the floating label
     * can live inside it; the input itself is transparent and inset. */
    ImGui::InvisibleButton("##hit", ImVec2(w, h));
    bool hovered = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) ImGui::SetKeyboardFocusHere();

    ImGui::SetCursorScreenPos(ImVec2(pos.x + 16.0f, pos.y + 24.0f));
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_AutoSelectAll;
    bool hide = password && !(reveal && *reveal);
    if (hide) flags |= ImGuiInputTextFlags_Password;

    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::SetNextItemWidth(w - 32.0f - (password ? 52.0f : 0.0f));
    ImGui::InputText("##in", buf, buf_len, flags);
    bool active = ImGui::IsItemActive();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    bool filled = buf[0] != '\0';
    ImU32 border = active ? p.accent : (hovered ? p.line : p.line_soft);
    ImU32 fill   = (active || hovered) ? p.field_hot : p.field;
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), fill, 12.0f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), border, 12.0f, 0, 1.0f);

    /* Label rides up once the field is focused or holds text. */
    ImFont* font = ImGui::GetFont();
    float big_px = ImGui::GetFontSize();
    float small_px = big_px * 0.72f;
    bool up = active || filled;
    dl->AddText(font, up ? small_px : big_px,
                ImVec2(pos.x + 17.0f, up ? pos.y + 9.0f : pos.y + (h - big_px) * 0.5f),
                up ? p.accent : p.text_mute, label);

    if (password && reveal) {
        ImVec2 rp = ImVec2(pos.x + w - 48.0f, pos.y + (h - 26.0f) * 0.5f);
        ImGui::SetCursorScreenPos(rp);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(p.field_hot));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(p.field_hot));
        ImGui::PushStyleColor(ImGuiCol_Text, v4(*reveal ? p.accent : p.text_mute));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
        if (ImGui::Button(*reveal ? "HIDE" : "SHOW", ImVec2(40.0f, 26.0f))) *reveal = !*reveal;
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(4);
    }

    ImGui::SetCursorScreenPos(ImVec2(pos.x, pos.y + h));
    ImGui::Dummy(ImVec2(w, 0.0f));
    ImGui::PopID();
    return active;
}

bool action_button(const char* label, ImVec2 size) {
    const Palette& p = palette();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetCurrentWindow()->DrawList;

    ImGui::PushID(label);
    bool pressed = ImGui::InvisibleButton("##btn", size);
    bool hovered = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();
    ImGui::PopID();

    ImU32 top = hovered ? p.highlight : p.secondary;
    ImU32 bot = held ? p.secondary : p.primary;
    dl->AddRectFilledMultiColor(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                                top, top, bot, bot);
    /* AddRectFilledMultiColor does not round, so the corners are carved back
     * by drawing the rounded outline over a clipped fill. */
    dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), top, 12.0f, 0, 1.0f);

    ImFont* font = ImGui::GetFont();
    float fs = ImGui::GetFontSize();
    ImVec2 ts = font->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    dl->AddText(font, fs,
                ImVec2(pos.x + (size.x - ts.x) * 0.5f, pos.y + (size.y - fs) * 0.5f),
                IM_COL32(11, 11, 18, 255), label);
    return pressed;
}

bool rail_item(const char* label, bool selected, bool locked) {
    const Palette& p = palette();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetCurrentWindow()->DrawList;
    const float w = LUI_RAIL_W - 28.0f;
    const float h = 38.0f;

    ImGui::PushID(label);
    bool pressed = false;
    if (locked) {
        ImGui::Dummy(ImVec2(w, h));
    } else {
        pressed = ImGui::InvisibleButton("##nav", ImVec2(w, h));
    }
    bool hovered = !locked && ImGui::IsItemHovered();
    ImGui::PopID();

    if (selected) dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), p.field, 10.0f);
    ImU32 fg = locked ? IM_COL32(255, 255, 255, 60)
                      : (selected ? p.text : (hovered ? p.text_dim : p.text_mute));
    dl->AddCircleFilled(ImVec2(pos.x + 16.0f, pos.y + h * 0.5f), 3.5f,
                        selected ? p.accent : fg, 12);
    ImFont* font = ImGui::GetFont();
    float fs = ImGui::GetFontSize() * 0.92f;
    dl->AddText(font, fs, ImVec2(pos.x + 30.0f, pos.y + (h - fs) * 0.5f), fg, label);
    return pressed;
}

void rail_status(const char* label, int state) {
    const Palette& p = palette();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetCurrentWindow()->DrawList;
    ImU32 dot = (state == 1) ? p.ok : (state == 2 ? p.highlight : p.text_mute);
    float fs = ImGui::GetFontSize() * 0.78f;
    dl->AddCircleFilled(ImVec2(pos.x + 9.0f, pos.y + fs * 0.5f + 1.0f), 3.0f, dot, 10);
    if (state != 0)
        dl->AddShadowCircle(ImVec2(pos.x + 9.0f, pos.y + fs * 0.5f + 1.0f), 3.0f,
                            dot, 14.0f, ImVec2(0, 0), 0, 10);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(pos.x + 20.0f, pos.y), p.text_mute, label);
    ImGui::Dummy(ImVec2(LUI_RAIL_W - 28.0f, fs + 4.0f));
}

void accent_line(const char* prefix, const char* accent, const char* suffix) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_Text, v4(p.text));
    ImGui::TextUnformatted(prefix);
    ImGui::PopStyleColor();
    if (accent && accent[0]) {
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, v4(p.accent));
        ImGui::TextUnformatted(accent);
        ImGui::PopStyleColor();
    }
    if (suffix && suffix[0]) {
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, v4(p.text));
        ImGui::TextUnformatted(suffix);
        ImGui::PopStyleColor();
    }
}

void note_begin(const char* id, const char* heading, ImVec2 size) {
    const Palette& p = palette();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, v4(p.field));
    ImGui::PushStyleColor(ImGuiCol_Border, v4(p.line_soft));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(15.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 14.0f);
    ImGui::BeginChild(id, size, ImGuiChildFlags_Border | ImGuiChildFlags_AlwaysUseWindowPadding,
                      ImGuiWindowFlags_NoScrollbar);
    if (heading && heading[0]) {
        ImGui::PushStyleColor(ImGuiCol_Text, v4(p.text_dim));
        ImGui::TextUnformatted(heading);
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }
    ImGui::PushStyleColor(ImGuiCol_Text, v4(p.text_mute));
}

void note_end() {
    ImGui::PopStyleColor();   /* text */
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(2);
}

} /* namespace lui */
