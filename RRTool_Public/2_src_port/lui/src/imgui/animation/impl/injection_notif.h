//
// Created by SystemX on 29.09.2024.
//

#include <tchar.h>
#include <dwmapi.h>
#include <string>
#include <Windows.h>

#include "imgui.h"
#include <imgui_internal.h>


inline namespace notifications
{

    const char* notif_name;
    static int notif_state = 5;
    static float notif_rotate;

    static float notif_offset;

    static float notif_timer;

    static float notif_width;

    static int notif_replays;

    static ImVec4 status_color[2];

    static float icon_offset[2];

    static bool wrong_inject;

    static bool pause;

    void Message(const char* name)
    {
        notif_name = name;
        notif_state = 0;
        notif_rotate = 0;
        notif_offset = -150;
        notif_timer = 0;
        notif_replays = 0;
    }

     void Loading_Circle(ImVec2 pos, float thickness, float radius, float alpha) {
            // Setup
            auto front = ImGui::GetForegroundDrawList(); // also you can use GetWindowDrawList() or GetBackgroundDrawList()
            static float arc_size = 0.45f; // 0.f < x < 2.f

            const auto linear_hash = ani_gui::calculate_animation_hash("inject_loading"_sh, ImGui::GetID("inject_circle"));
            if (!ani_gui::is_animation_exists(linear_hash)) { add_animation( linear_hash, std::make_unique<ani_gui::animations::cubic_bezier>(std::make_unique<ani_gui::animations::linear>(0.6f, false), ImVec4{.65, 0, .35, 1}));}

            auto& linear_anim = ani_gui::get_animation<ani_gui::animations::cubic_bezier>(linear_hash);

            float current_linear = linear_anim.get_progress();

            if(linear_anim.is_finished())
                linear_anim.reset();

            static float position = 0.f;
            position = (IM_PI * 2.f) * (current_linear * 2);

            front->AddCircle(pos, radius, GetColorWithAlpha(ImGui::GetColorU32(ImGuiCol_ButtonActive), alpha / 3), 360, thickness);

            float initialAngle = IM_PI * (1.2f + arc_size) + position;
            ImVec2 initialPos = ImVec2(pos.x + ImCos(initialAngle) * radius, pos.y + ImSin(initialAngle) * radius);

            float spaceBetweenCircles = 3.f;
            float circleRadius = 1.f + thickness / 5;
            ImVec2 currentPos = initialPos;

            for (int i = 0; i < 30; i++)
            {
                front->AddCircleFilled(currentPos, circleRadius, GetColorWithAlpha(ImGui::GetColorU32(ImGuiCol_ButtonActive), (i / 30.f) - (1.f - alpha) ));
                front->AddShadowCircle(currentPos, circleRadius, GetColorWithAlpha(ImGui::GetColorU32(ImGuiCol_ButtonActive), (i / 30.f) - (1.f - alpha)), thickness, ImVec2(0,0));

                float nextAngle = initialAngle + i * (spaceBetweenCircles / radius); // ������ ���� ��� ���������� ����� � ������ ������������ ����������
                currentPos = ImVec2(pos.x + ImCos(nextAngle) * radius, pos.y + ImSin(nextAngle) * radius); // ������������ ������� ��� ���������� �����
            }
        }

    void NotifyUpdate(ImVec2 p, bool succes)
    {
        if (ImGui::CalcTextSize(notif_name).x < 1.f)
            return;

        ImVec2 window_size = ImGui::GetWindowSize();

        if (!pause) {
            notif_offset = ImLerp(notif_offset, notif_state == 0 ? 30.f : -90.f, ImGui::GetIO().DeltaTime * 6.f);
            notif_rotate = ImLerp(notif_rotate, notif_state == 0 ? IM_PI / 2 : notif_state == 1 ? IM_PI / 2 - 0.6f : IM_PI / 2 + 0.6f, ImGui::GetIO().DeltaTime * 6.f);

            notif_timer += ImGui::GetIO().DeltaTime * 6.f;
        }

        notif_width = ImGui::CalcTextSize(notif_name).x + 20;

        if (notif_timer > 200.f)
            notif_state = 1;

        ImRect notif_bb(p + ImVec2(window_size.x / 2 - 35, window_size.y - 70 - notif_offset), p + ImVec2(window_size.x / 2 + 35, window_size.y - notif_offset));

        ImRect button_bb(notif_bb.Min + ImVec2(200, 10), notif_bb.Min + ImVec2(250, 60));

        ImRect loading_bb(notif_bb.Min + ImVec2(10, 54), notif_bb.Min + ImVec2(191, 60));

        static ImVec2 line_pos[2] = { ImVec2(loading_bb.Min.x, loading_bb.Min.y),  ImVec2(loading_bb.Min.x, loading_bb.Max.y) };

        if (!pause) {
            line_pos[0].x += ImGui::GetIO().DeltaTime * 425;
            line_pos[1].x += ImGui::GetIO().DeltaTime * 425;
        }

        line_pos[0].y = loading_bb.Min.y;
        line_pos[1].y = loading_bb.Max.y;

        if (line_pos[0].x >= loading_bb.Max.x + 50.f) {
            line_pos[0].x = loading_bb.Min.x - 80;
            line_pos[1].x = loading_bb.Min.x - 40;
            notif_replays++;
        }


        ImGui::GetForegroundDrawList()->AddRectFilledMultiColor(notif_bb.Min, notif_bb.Max, ImColor(0.094f, 0.094f, 0.094f, ImGui::GetStyle().Alpha), ImColor(0.094f, 0.094f, 0.094f, ImGui::GetStyle().Alpha / 2),  ImColor(0.094f, 0.094f, 0.094f, ImGui::GetStyle().Alpha), ImColor(0.094f, 0.094f, 0.094f, ImGui::GetStyle().Alpha), ImGui::GetStyle().FrameRounding);

        float radius = 25.f;

        float anim_delta = 1.f;

        const auto linear_hash = ani_gui::calculate_animation_hash("injection_linear"_sh, ImGui::GetID("injecting"));
        if (!ani_gui::is_animation_exists(linear_hash)) { add_animation( linear_hash, std::make_unique<ani_gui::animations::cubic_bezier>(std::make_unique<ani_gui::animations::linear>(0.6f, false), ImVec4{.65, 0, .35, 1}));}

        auto& linear_anim = ani_gui::get_animation<ani_gui::animations::cubic_bezier>(linear_hash);

        float current_linear = linear_anim.get_progress() - (1.f - anim_delta);

        if(linear_anim.is_finished())
            linear_anim.set_inverted(!linear_anim.is_inverted());

        float default_value = 12.f;
        float static_icon_offset = radius / 3;

        static bool ending = false;

        static DWORD dwTickStart = GetTickCount();
        if (GetTickCount() - dwTickStart > 5000 && current_linear < 0.1f)
        {
            ending = true;
            dwTickStart = GetTickCount();
        }

        float radius_offset =  !ending ? (linear_anim.is_inverted() ? default_value : (default_value * current_linear)) : 0.f;
        float thinkess_offset = !ending ? ( linear_anim.is_inverted() ? ( (default_value - 6.f) * current_linear) : default_value - 6.f) : 0.f;

        static float status_progress = 0.f;;

        status_progress = ImLerp(status_progress, ending ? 1.f : 0.f, ImGui::GetIO().DeltaTime * 10.f);

        //ImGui::GetForegroundDrawList()->AddCircle(center, radius / 2 + radius_offset, GetColorWithAlpha(ImGui::GetColorU32(ImGuiCol_ButtonActive), current_linear), 360, thinkess_offset);

        notifications::Loading_Circle(notif_bb.GetCenter(), thinkess_offset, radius / 5 + radius_offset, !ending ? current_linear : 0.f);

        ImGui::GetForegroundDrawList()->AddCircleFilled(notif_bb.GetCenter(), (radius) * status_progress, GetColorWithAlpha( ImGui::GetColorU32(ImGuiCol_ButtonActive), status_progress) );

        /*ImGui::PushFont();
        ImGui::GetWindowDrawList()->AddText(notif_bb.Min + ImVec2(10, 10), text_color[0], notif_name);
        ImGui::PopFont();*/



    }
}
