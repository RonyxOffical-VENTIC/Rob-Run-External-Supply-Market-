//
// Created by SystemX on 29.09.2024.
//

#include <tchar.h>
#include <dwmapi.h>
#include <string>
#include <Windows.h>
#include "dynamic_size/dyn_im_vec2.h"

#include "imgui.h"
#include <imgui_internal.h>

#ifndef INJECTION_NOTIF_H
#define INJECTION_NOTIF_H

class c_msgboxes {

private:

    float popup_alpha;

public:

    inline void update() {

    }

    inline bool msg_begin(const char* name) {

        static bool popup_active = false;

        popup_alpha = ImLerp(popup_alpha,popup_active ? 1.f : 0.f, ImGui::GetIO().DeltaTime * 10.f);

        ImGuiWindow *window = ImGui::GetCurrentWindow();

        ImGui::SetNextWindowSize(DynImVec2{312, 0});
        popup_active = ImGui::BeginPopup(name, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_AlwaysUseWindowPadding);

        if (popup_active) {
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(16, 8));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(5, 5));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5, 5));
            ImGui::Dummy(ImVec2(ImGui::GetWindowSize().x, 40.f));
            ImGui::GetWindowDrawList()->AddRectFilledMultiColor(ImGui::GetWindowPos(), ImGui::GetWindowPos() + ImVec2(ImGui::GetWindowSize().x, 40.f), ImGui::GetColorU32(ImGuiCol_ButtonActive), ImGui::GetColorU32(ImGuiCol_ButtonActive), ImGui::GetColorU32(ImGuiCol_ButtonHovered), ImGui::GetColorU32(ImGuiCol_ButtonHovered), ImGui::GetStyle().PopupRounding, ImDrawFlags_RoundCornersTop);
            ImGui::GetWindowDrawList()->AddText(ImGui::GetWindowPos() + ImVec2(ImGui::GetWindowSize().x / 2, 20.f) - ImGui::CalcTextSize(name) / 2, ImGui::GetColorU32(ImGuiCol_TextDisabled), name);

        }

        ImGuiWindow *msg_window = ImGui::FindWindowByName(name);

        return popup_active;
    }

    inline void msg_end() {
        ImGui::SetWindowPos(DynImVec2{860, 560} / 2 - ImGui::GetWindowSize() / 2);
        ImGui::PopStyleVar(3);
        ImGui::EndPopup();
    }

};


#endif //INJECTION_NOTIF_H
