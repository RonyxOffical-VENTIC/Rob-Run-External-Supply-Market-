#include "../settings/functions.h"

namespace
{
    // The icon font carries A..I only, so the small outline glyphs are drawn.
    void shield_glyph(ImDrawList* drawlist, const ImVec2& center, float radius, ImU32 col)
    {
        const ImVec2 top(center.x, center.y - radius);
        const ImVec2 left(center.x - radius * 0.78f, center.y - radius * 0.5f);
        const ImVec2 right(center.x + radius * 0.78f, center.y - radius * 0.5f);
        const ImVec2 bottom(center.x, center.y + radius);
        const float waist = center.y + radius * 0.15f;

        draw->line(drawlist, left, top, col, 1.3f);
        draw->line(drawlist, top, right, col, 1.3f);
        draw->line(drawlist, left, ImVec2(left.x, waist), col, 1.3f);
        draw->line(drawlist, right, ImVec2(right.x, waist), col, 1.3f);
        draw->line(drawlist, ImVec2(left.x, waist), bottom, col, 1.3f);
        draw->line(drawlist, ImVec2(right.x, waist), bottom, col, 1.3f);
    }

    void calendar_glyph(ImDrawList* drawlist, const ImVec2& center, float radius, ImU32 col)
    {
        const ImVec2 box_min(center.x - radius * 0.85f, center.y - radius * 0.7f);
        const ImVec2 box_max(center.x + radius * 0.85f, center.y + radius * 0.9f);

        draw->rect(drawlist, box_min, box_max, col, 1.5f, 0, 1.3f);
        draw->line(drawlist, ImVec2(box_min.x, box_min.y + radius * 0.6f), ImVec2(box_max.x, box_min.y + radius * 0.6f), col, 1.3f);
        draw->line(drawlist, ImVec2(box_min.x + radius * 0.35f, box_min.y - radius * 0.4f), ImVec2(box_min.x + radius * 0.35f, box_min.y + radius * 0.15f), col, 1.3f);
        draw->line(drawlist, ImVec2(box_max.x - radius * 0.35f, box_min.y - radius * 0.4f), ImVec2(box_max.x - radius * 0.35f, box_min.y + radius * 0.15f), col, 1.3f);
    }

    void clock_glyph(ImDrawList* drawlist, const ImVec2& center, float radius, ImU32 col)
    {
        draw->circle(drawlist, center, radius, col, 18, 1.3f);
        draw->line(drawlist, center, center + ImVec2(0, -radius * 0.55f), col, 1.3f);
        draw->line(drawlist, center, center + ImVec2(radius * 0.45f, 0), col, 1.3f);
    }

    void cover_uv(const ImVec2& box, float source_w, float source_h, ImVec2& uv_min, ImVec2& uv_max)
    {
        uv_min = ImVec2(0.f, 0.f);
        uv_max = ImVec2(1.f, 1.f);

        if (box.x <= 0.f || box.y <= 0.f || source_w <= 0.f || source_h <= 0.f)
            return;

        const float box_aspect = box.x / box.y;
        const float src_aspect = source_w / source_h;

        if (src_aspect > box_aspect)
        {
            const float keep = box_aspect / src_aspect;
            uv_min.x = (1.f - keep) * 0.5f;
            uv_max.x = 1.f - uv_min.x;
        }
        else
        {
            const float keep = src_aspect / box_aspect;
            uv_min.y = (1.f - keep) * 0.5f;
            uv_max.y = 1.f - uv_min.y;
        }
    }
}

void c_gui::panel(const ImVec2& pos_min, const ImVec2& pos_max, bool stroke)
{
    ImDrawList* drawlist = GetWindowDrawList();

    draw->rect_filled(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.background), elements->radius);

    if (stroke)
        draw->rect(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.stroke), elements->radius, 0, elements->stroke);
}

void c_gui::inset_panel(ImDrawList* drawlist, const ImVec2& pos_min, const ImVec2& pos_max)
{
    draw->rect_filled(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.inset), elements->radius);
    draw->rect(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.stroke), elements->radius, 0, elements->stroke);
}

void c_gui::stat_tile(ImDrawList* drawlist, const ImVec2& pos_min, const ImVec2& pos_max, int icon, std::string_view label, std::string_view value, const ImColor& value_col)
{
    gui->inset_panel(drawlist, pos_min, pos_max);

    const ImVec2 glyph(pos_min.x + 16.f, pos_min.y + 18.f);

    if (icon == 0)
        shield_glyph(drawlist, glyph, 6.f, draw->get_clr(clr->content.dim));
    else if (icon == 1)
        calendar_glyph(drawlist, glyph, 6.f, draw->get_clr(clr->content.dim));
    else
        clock_glyph(drawlist, glyph, 6.f, draw->get_clr(clr->content.dim));

    draw->text_clipped(drawlist, var->font.inter[8], ImVec2(pos_min.x + 28.f, pos_min.y + 10.f), ImVec2(pos_max.x - 10.f, pos_min.y + 26.f), draw->get_clr(clr->content.description), label.data(), NULL, NULL, ImVec2(0.f, 0.5f));
    draw->text_clipped(drawlist, var->font.inter[6], ImVec2(pos_min.x + 16.f, pos_min.y + 28.f), ImVec2(pos_max.x - 10.f, pos_max.y - 8.f), draw->get_clr(value_col), value.data(), NULL, NULL, ImVec2(0.f, 0.5f));
}

void c_gui::hero(ImDrawList* drawlist, const ImVec2& pos_min, const ImVec2& pos_max, ImTextureID texture, std::string_view name, std::string_view subtitle)
{
    ImVec2 uv_min, uv_max;
    cover_uv(pos_max - pos_min, k_banner_width, k_banner_height, uv_min, uv_max);

    draw->image_rounded(drawlist, texture, pos_min, pos_max, uv_min, uv_max, draw->get_clr({ 1.f, 1.f, 1.f, 1.f }), elements->radius);

    // Only the lower part is shaded, just enough for the text. The upper art keeps
    // its own colours instead of getting a grey wash.
    const float fade_top = pos_min.y + (pos_max.y - pos_min.y) * 0.45f;

    draw->fade_rect_filled(drawlist, ImVec2(pos_min.x, fade_top), pos_max, draw->get_clr(clr->panel.shade, 0.f), draw->get_clr(clr->panel.shade, 0.92f), fade_direction::vertically, elements->radius, ImDrawFlags_RoundCornersBottom);
    draw->rect(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.stroke), elements->radius, 0, elements->stroke);

    draw->text_clipped(drawlist, var->font.inter[7], ImVec2(pos_min.x + 20.f, pos_max.y - 54.f), ImVec2(pos_max.x - 20.f, pos_max.y - 30.f), draw->get_clr(clr->content.text), name.data(), NULL, NULL, ImVec2(0.f, 0.5f));
    draw->text_clipped(drawlist, var->font.inter[9], ImVec2(pos_min.x + 20.f, pos_max.y - 30.f), ImVec2(pos_max.x - 20.f, pos_max.y - 14.f), draw->get_clr(clr->content.description), subtitle.data(), NULL, NULL, ImVec2(0.f, 0.5f));
}

void c_gui::progress(ImDrawList* drawlist, const ImVec2& pos_min, const ImVec2& pos_max, float fraction)
{
    const float t = ImClamp(fraction, 0.f, 1.f);

    draw->rect_filled(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.inset), 2.f);
    draw->rect(drawlist, pos_min, pos_max, draw->get_clr(clr->panel.stroke), 2.f, 0, elements->stroke);

    if (t <= 0.f)
        return;

    const ImVec2 fill_max(pos_min.x + (pos_max.x - pos_min.x) * t, pos_max.y);

    draw->fade_rect_filled(drawlist, pos_min, fill_max, draw->get_clr(clr->accent_deep), draw->get_clr(clr->accent_light), fade_direction::horizontally, 2.f);
}

bool c_gui::product_row(std::string_view name, std::string_view subtitle, bool online, int index, int* selected, const ImVec2& size)
{
    struct row_state
    {
        float hover{ 0 };
        float select{ 0 };
    };

    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID((std::stringstream{} << "##row" << index).str().c_str());

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + size);
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    if (pressed && selected)
        *selected = index;

    const bool active = selected && *selected == index;

    row_state* state = gui->anim_container(&state, id);
    state->hover = ImClamp(state->hover + (gui->fixed_speed(10.f) * (hovered ? 1.f : -1.f)), 0.f, 1.f);
    state->select = ImClamp(state->select + (gui->fixed_speed(10.f) * (active ? 1.f : -1.f)), 0.f, 1.f);

    ImDrawList* drawlist = window->DrawList;
    const float cy = (rect.Min.y + rect.Max.y) * 0.5f;
    const float lift = ImMax(state->hover, state->select);

    draw->rect_filled(drawlist, rect.Min, rect.Max, draw->get_clr(ImLerp(ImVec4(clr->panel.inset), ImVec4(clr->panel.background_hovered), lift)), elements->radius);
    draw->rect(drawlist, rect.Min, rect.Max, draw->get_clr(ImLerp(ImVec4(clr->panel.stroke), ImVec4(clr->accent), state->select * 0.75f)), elements->radius, 0, elements->stroke);

    const float text_x = rect.Min.x + 16.f;
    const float dot_x = rect.Max.x - 14.f;

    draw->text_clipped(drawlist, var->font.inter[6], ImVec2(text_x, cy - 16.f), ImVec2(dot_x - 8.f, cy - 1.f), draw->get_clr(ImLerp(ImVec4(clr->content.description), ImVec4(clr->content.text), ImMax(lift, 0.35f))), name.data(), NULL, NULL, ImVec2(0.f, 0.5f));
    draw->text_clipped(drawlist, var->font.inter[9], ImVec2(text_x, cy + 2.f), ImVec2(dot_x - 8.f, cy + 17.f), draw->get_clr(clr->content.dim), subtitle.data(), NULL, NULL, ImVec2(0.f, 0.5f));

    draw->circle_filled(drawlist, ImVec2(dot_x, cy), 3.f, draw->get_clr(online ? clr->notify.success : clr->notify.error), 10);

    IMGUI_TEST_ENGINE_ITEM_INFO(id, name.data(), g.LastItemData.StatusFlags);
    return pressed;
}
