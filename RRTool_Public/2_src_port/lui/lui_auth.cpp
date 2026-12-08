/* lui_auth.cpp - see lui_auth.h */
#include "lui_auth.h"
#include "lui_theme.h"
#include "imgui/imgui_internal.h"

#include <string.h>
#include <stdio.h>

namespace lui {

void auth_init(AuthState* st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->screen = AUTH_SIGN_IN;
    st->remember = true;
}

static void checkbox_row(const char* id, const char* label, bool* value,
                         const char* right_label) {
    const Palette& p = palette();
    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(p.field));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, ImGui::ColorConvertU32ToFloat4(p.bg));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImGui::ColorConvertU32ToFloat4(p.field_hot));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImGui::ColorConvertU32ToFloat4(p.primary));
    if (*value) ImGui::PushStyleColor(ImGuiCol_FrameBg, ImGui::ColorConvertU32ToFloat4(p.primary));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::Checkbox("##cb", value);
    ImGui::PopStyleVar();
    if (*value) ImGui::PopStyleColor();
    ImGui::PopStyleColor(4);
    ImGui::SameLine(0.0f, 9.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_dim));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    if (right_label && right_label[0]) {
        float rw = ImGui::CalcTextSize(right_label).x;
        ImGui::SameLine(LUI_FIELD_W - rw, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_mute));
        ImGui::TextUnformatted(right_label);
        ImGui::PopStyleColor();
    }
    ImGui::PopID();
}

static void status_line(const AuthState* st) {
    if (!st->status_kind || !st->status[0]) return;
    const Palette& p = palette();
    ImU32 col = p.text_mute;
    if (st->status_kind == 1) col = p.ok;
    else if (st->status_kind == 2) col = p.highlight;
    else if (st->status_kind == 3) col = p.err;
    ImGui::Dummy(ImVec2(0.0f, 2.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(col));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + LUI_FIELD_W);
    ImGui::TextUnformatted(st->status);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

/* The headline doubles as the screen switch, the way AVETRA's does. */
static void headline(AuthState* st) {
    const Palette& p = palette();
    bool sign_up = st->screen == AUTH_SIGN_UP;
    const char* lead = sign_up ? "Register to continue or " : "Login to continue or ";
    const char* swap = sign_up ? "sign in" : "sign up";

    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text));
    ImGui::TextUnformatted(lead);
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 0.0f);

    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImVec2 sz = ImGui::CalcTextSize(swap);
    ImGui::PushID("swap");
    bool clicked = ImGui::InvisibleButton("##swap", sz);
    bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImDrawList* dl = ImGui::GetCurrentWindow()->DrawList;
    ImU32 col = hovered ? p.highlight : p.accent;
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), pos, col, swap);
    if (hovered) {
        dl->AddLine(ImVec2(pos.x, pos.y + sz.y), ImVec2(pos.x + sz.x, pos.y + sz.y), col, 1.0f);
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    if (clicked) {
        st->screen = sign_up ? AUTH_SIGN_IN : AUTH_SIGN_UP;
        st->status_kind = 0;
        st->status[0] = '\0';
    }
}

static void aside_sign_in(float w, float h) {
    float gap = ImGui::GetStyle().ItemSpacing.y;
    float card = (h - gap) * 0.5f;
    if (card < 90.0f) card = 90.0f;

    note_begin("##note_hw", "SESSION", ImVec2(w, card));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted("Bound to this machine. One seat, one HWID.");
    ImGui::PopTextWrapPos();
    note_end();

    note_begin("##note_plan", "SUBSCRIPTION", ImVec2(w, card));
    static const char* const k_rows[3] = { "Plan", "Expires", "Seats" };
    for (int i = 0; i < 3; ++i) {
        ImGui::TextUnformatted(k_rows[i]);
        float rw = ImGui::CalcTextSize("--").x;
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - rw, 0.0f);
        ImGui::TextUnformatted("--");
    }
    note_end();
}

static void aside_sign_up(float w, float h) {
    float gap = ImGui::GetStyle().ItemSpacing.y;
    float card = (h - gap) * 0.5f;
    if (card < 90.0f) card = 90.0f;

    note_begin("##note_key", "YOUR KEY", ImVec2(w, card));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted("The key from your order mail. It is consumed once and "
                           "binds the account to this machine.");
    ImGui::PopTextWrapPos();
    note_end();

    note_begin("##note_buy", "NEED ONE", ImVec2(w, card));
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted("Keys are issued on purchase.");
    ImGui::PopTextWrapPos();
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(palette().accent));
    ImGui::TextUnformatted("discord.gg/prestigemenu");
    ImGui::PopStyleColor();
    note_end();
}

AuthAction auth_draw(AuthState* st, float pane_x, float pane_w, float pane_h) {
    if (!st) return AUTH_NONE;
    const Palette& p = palette();
    AuthAction action = AUTH_NONE;
    bool sign_up = st->screen == AUTH_SIGN_UP;

    const float aside_w = 236.0f;
    const float gutter = 44.0f;
    const float left_w = LUI_FIELD_W;
    float content_w = left_w + gutter + aside_w;
    float left_x = pane_x + (pane_w - content_w) * 0.5f;
    if (left_x < pane_x + 24.0f) left_x = pane_x + 24.0f;

    /* Form height, so the block can be centred vertically without guessing. */
    float sp = ImGui::GetStyle().ItemSpacing.y;
    int fields = sign_up ? 3 : 2;
    float form_h = ImGui::GetFontSize() + sp               /* headline */
                 + fields * (LUI_FRAME_H + sp)
                 + ImGui::GetFrameHeight() + sp            /* checkbox row */
                 + LUI_FRAME_H;                            /* action button */
    float top = ImGui::GetCursorPosY() + (pane_h - form_h) * 0.5f;
    if (top < ImGui::GetCursorPosY()) top = ImGui::GetCursorPosY();

    ImGui::SetCursorPos(ImVec2(left_x, top));
    ImGui::BeginGroup();
    headline(st);
    ImGui::Dummy(ImVec2(0.0f, 2.0f));

    field("user", "Login", st->user, sizeof(st->user), false, NULL);
    field("pass", sign_up ? "Enter password" : "Password",
          st->pass, sizeof(st->pass), true, &st->reveal_pass);
    if (sign_up)
        field("key", "Key", st->key, sizeof(st->key), true, &st->reveal_key);

    if (sign_up) checkbox_row("terms", "I accept the terms", &st->accept_terms, "Where is my key?");
    else         checkbox_row("remember", "Remember me", &st->remember, "Lost access?");

    bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                 ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    if (action_button(sign_up ? "Create account" : "Continue",
                      ImVec2(LUI_FIELD_W, LUI_FRAME_H)) || enter) {
        action = sign_up ? AUTH_SUBMIT_SIGN_UP : AUTH_SUBMIT_SIGN_IN;
    }
    status_line(st);
    ImGui::EndGroup();

    ImGui::SetCursorPos(ImVec2(left_x + left_w + gutter, top));
    ImGui::BeginGroup();
    float aside_h = form_h;
    if (aside_h < 200.0f) aside_h = 200.0f;
    if (sign_up) aside_sign_up(aside_w, aside_h);
    else         aside_sign_in(aside_w, aside_h);
    ImGui::EndGroup();

    /* AVETRA's footnote, centred under the whole block. */
    const char* a = "Disable ";
    const char* b = "Firewall";
    const char* c = " before continuing";
    float fw = ImGui::CalcTextSize(a).x + ImGui::CalcTextSize(b).x + ImGui::CalcTextSize(c).x;
    ImGui::SetCursorPos(ImVec2(pane_x + (pane_w - fw) * 0.5f, top + form_h + 46.0f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_mute));
    ImGui::TextUnformatted(a);
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.accent));
    ImGui::TextUnformatted(b);
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(p.text_mute));
    ImGui::TextUnformatted(c);
    ImGui::PopStyleColor();

    return action;
}

} /* namespace lui */
