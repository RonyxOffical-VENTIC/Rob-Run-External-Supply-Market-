#include "../settings/functions.h"

bool c_gui::button(std::string_view label, const ImVec2& size)
{
    struct button_state
    {
        bool clicked{ false };
        float alpha{ 0 };
        ImVec2 mouse_pos{ 0, 0 };
    };

    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID(label.data());

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + size);
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    button_state* state = gui->anim_container(&state, id);

    if (pressed || held)
    {
        if (rect.Contains(GetMousePos()))
            state->mouse_pos = GetMousePos();

        state->clicked = true;
    }

    state->alpha = ImClamp(state->alpha + (gui->fixed_speed(8.f) * (state->clicked ? 1.f : -1.f)), 0.f, 1.f);

    if (state->alpha >= 0.9f)
        state->clicked = false;

    draw->fade_rect_filled(window->DrawList, rect.Min, rect.Max, draw->get_clr(clr->accent), draw->get_clr({ clr->accent.Value.x - 0.2f, clr->accent.Value.y - 0.2f, clr->accent.Value.z - 0.2f, 1.f }), fade_direction::horizontally);
    draw->text_clipped(window->DrawList, var->font.inter[3], rect.Min, rect.Max, draw->get_clr(clr->button.text), label.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

    draw->fade_rect_filled(window->DrawList, rect.Min, ImVec2(state->mouse_pos.x, rect.Max.y), draw->get_clr(clr->button.glow, 0.f), draw->get_clr(clr->button.glow, 0.5f * state->alpha), fade_direction::horizontally);
    draw->fade_rect_filled(window->DrawList, ImVec2(state->mouse_pos.x, rect.Min.y), rect.Max, draw->get_clr(clr->button.glow, 0.5f * state->alpha), draw->get_clr(clr->button.glow, 0.f), fade_direction::horizontally);

    IMGUI_TEST_ENGINE_ITEM_INFO(id, label.data(), g.LastItemData.StatusFlags);
    return pressed;
}

bool c_gui::outline_button(std::string_view label, const ImVec2& size)
{
    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID(label.data());

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + size);
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    float* state = gui->anim_container(&state, id);
    *state = ImClamp(*state + (gui->fixed_speed(10.f) * (hovered ? 1.f : -1.f)), 0.f, 1.f);

    ImDrawList* drawlist = window->DrawList;
    const float radius = elements->radius;

    draw->rect_filled(drawlist, rect.Min, rect.Max, draw->get_clr(clr->accent, 0.08f + 0.10f * *state), radius);
    draw->rect(drawlist, rect.Min, rect.Max, draw->get_clr(clr->accent, 0.40f + 0.45f * *state), radius, 0, elements->stroke);

    draw->text_clipped(drawlist, var->font.inter[3], ImVec2(rect.Min.x + 8.f, rect.Min.y), ImVec2(rect.Max.x - 8.f, rect.Max.y), draw->get_clr(clr->content.text), label.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

    IMGUI_TEST_ENGINE_ITEM_INFO(id, label.data(), g.LastItemData.StatusFlags);
    return pressed;
}

bool c_gui::checkbox(std::string_view label, bool* value)
{
    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID(label.data());

    const float box = 14.f;
    const float label_w = var->font.inter[9]->CalcTextSizeA(var->font.inter[9]->FontSize, FLT_MAX, -1.f, label.data()).x;

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + ImVec2(box + 9.f + label_w, box + 4.f));
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    if (pressed && value)
        *value = !*value;

    float* state = gui->anim_container(&state, id);
    *state = ImClamp(*state + (gui->fixed_speed(14.f) * ((value && *value) ? 1.f : -1.f)), 0.f, 1.f);

    ImDrawList* drawlist = window->DrawList;

    const ImVec2 box_min(rect.Min.x, rect.Min.y + 2.f);
    const ImVec2 box_max(box_min.x + box, box_min.y + box);

    // Empty box is just a hairline; ticking fills it with the accent.
    draw->rect_filled(drawlist, box_min, box_max, draw->get_clr(clr->accent, *state), elements->radius);
    draw->rect(drawlist, box_min, box_max, draw->get_clr(ImLerp(ImVec4(hovered ? clr->panel.stroke_strong : clr->panel.stroke), ImVec4(clr->accent), *state)), elements->radius, 0, elements->stroke);

    if (*state > 0.05f)
    {
        const ImVec2 a(box_min.x + box * 0.25f, box_min.y + box * 0.52f);
        const ImVec2 b(box_min.x + box * 0.43f, box_min.y + box * 0.70f);
        const ImVec2 c(box_min.x + box * 0.76f, box_min.y + box * 0.31f);

        draw->line(drawlist, a, b, draw->get_clr(clr->button.text, *state), 1.5f);
        draw->line(drawlist, b, c, draw->get_clr(clr->button.text, *state), 1.5f);
    }

    draw->text_clipped(drawlist, var->font.inter[9], ImVec2(box_max.x + 9.f, rect.Min.y), rect.Max, draw->get_clr(hovered ? clr->content.text : clr->content.description), label.data(), NULL, NULL, ImVec2(0.f, 0.5f));

    IMGUI_TEST_ENGINE_ITEM_INFO(id, label.data(), g.LastItemData.StatusFlags);
    return pressed;
}

bool c_gui::icon_button(std::string_view icon, const ImVec2& size)
{
    struct button_state
    {
        bool clicked{ false };
        float alpha{ 0 };
        ImVec4 col{ clr->content.description };
    };

    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID(icon.data());

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + size);
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    button_state* state = gui->anim_container(&state, id);

    if (pressed)
        state->clicked = true;

    state->alpha = ImClamp(state->alpha + (gui->fixed_speed(8.f) * (state->clicked ? 1.f : -1.f)), 0.f, 1.f);
    state->col = ImLerp(state->col, state->clicked ? ImVec4(clr->accent) : ImVec4(clr->content.description), gui->fixed_speed(12.f));

    if (state->alpha >= 0.9f)
        state->clicked = false;

    draw->text_clipped(window->DrawList, var->font.icons[4], rect.Min, rect.Max, draw->get_clr(state->col), icon.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

    IMGUI_TEST_ENGINE_ITEM_INFO(id, icon.data(), g.LastItemData.StatusFlags);
    return pressed;
}

bool c_gui::social_button(std::string_view icon)
{
    ImGuiWindow* window = GetCurrentWindow();
    if (window->SkipItems)
        return false;

    ImGuiContext& g = *GImGui;
    const ImGuiStyle& style = g.Style;
    const ImGuiID id = window->GetID((std::stringstream{} << window->Name << icon).str().c_str());

    const ImVec2 pos = window->DC.CursorPos;
    const ImRect rect(pos, pos + ImVec2(20, 20));
    ItemSize(rect, style.FramePadding.y);
    if (!ItemAdd(rect, id))
        return false;

    bool hovered, held;
    const bool pressed = ButtonBehavior(rect, id, &hovered, &held, 0);

    ImVec4* state = gui->anim_container(&state, id);
    *state = ImLerp(*state, hovered ? ImVec4(clr->accent) : ImVec4(clr->content.description), gui->fixed_speed(8.f));

    draw->text_clipped(window->DrawList, var->font.icons[0], rect.Min, rect.Max, draw->get_clr(*state), icon.data(), NULL, NULL, ImVec2(0.5f, 0.5f));

    IMGUI_TEST_ENGINE_ITEM_INFO(id, icon.data(), g.LastItemData.StatusFlags);
    return pressed;
}
