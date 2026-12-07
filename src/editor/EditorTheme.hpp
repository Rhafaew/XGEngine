#pragma once
#include "imgui.h"
namespace editor {
// Shared by the executable and widget integration tests.
inline void applyEditorTheme() {
    auto &s = ImGui::GetStyle();
    s.WindowRounding = 0;
    s.FrameRounding = 3;
    s.FramePadding = {6, 3};
    s.WindowPadding = {8, 6};
    s.ItemSpacing = {6, 4};
    s.ChildRounding = 3;
    s.TabRounding = 3;
    s.Colors[ImGuiCol_WindowBg] = {.135f, .14f, .15f, 1};
    s.Colors[ImGuiCol_ChildBg] = {.115f, .12f, .13f, 1};
    s.Colors[ImGuiCol_TitleBg] = {.10f, .105f, .115f, 1};
    s.Colors[ImGuiCol_TitleBgActive] = {.17f, .18f, .20f, 1};
    s.Colors[ImGuiCol_FrameBg] = {.19f, .20f, .22f, 1};
    s.Colors[ImGuiCol_Button] = {.23f, .24f, .26f, 1};
    s.Colors[ImGuiCol_ButtonHovered] = {.31f, .34f, .39f, 1};
    s.Colors[ImGuiCol_ButtonActive] = {.29f, .40f, .54f, 1};
    s.Colors[ImGuiCol_Header] = {.22f, .27f, .34f, 1};
    s.Colors[ImGuiCol_HeaderHovered] = {.29f, .37f, .48f, 1};
    s.Colors[ImGuiCol_Tab] = {.17f, .18f, .20f, 1};
    s.Colors[ImGuiCol_TabSelected] = {.26f, .35f, .47f, 1};
    s.Colors[ImGuiCol_CheckMark] = {.52f, .72f, .95f, 1};
}
} // namespace editor
