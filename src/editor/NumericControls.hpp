#pragma once
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace editor::numeric {
// Keep the native drag/slider (including keyboard navigation and Ctrl+click).
// Each component has its own ID, text editor, and pair of step buttons.
template<class T, class Draw>
bool controls(const char *label, T *values, int count, T step, T lo, T hi, bool bounded, Draw draw) {
    const auto spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    const float cell = (ImGui::CalcItemWidth() - (count - 1) * spacing) / count;
    const float button = std::clamp(cell * .19f, 12.f, ImGui::GetFrameHeight());
    bool changed = false;
    ImGui::PushID(label);
    ImGui::BeginGroup();
    for (int i = 0; i < count; ++i) {
        if (i) ImGui::SameLine(0, spacing);
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(std::max(12.f, cell - 2 * (button + 1)));
        auto &value = values[i];
        const T before = value;
        draw(&value);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("Digitar");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Ctrl + clique para digitar. Botao direito abre o campo numerico.");
        if (ImGui::BeginPopup("Digitar")) {
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            T input = value;
            ImGui::SetNextItemWidth(130);
            constexpr auto type = std::is_same_v<T,int> ? ImGuiDataType_S32 : ImGuiDataType_Float;
            if (ImGui::InputScalar("##valor", type, &input, nullptr, nullptr, nullptr,
                                   ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll)) {
                value = input;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        for (int sign : {-1, 1}) {
            ImGui::SameLine(0, 1);
            ImGui::BeginDisabled(bounded && (sign < 0 ? value <= lo : value >= hi));
            if (ImGui::Button(sign < 0 ? "-" : "+", {button, 0}))
                value += sign * step;
            ImGui::EndDisabled();
        }
        if (!std::isfinite(value)) value = before;
        if (bounded && value != before) value = std::clamp(value, lo, hi);
        changed |= value != before;
        ImGui::PopID();
    }
    const char *end = std::strstr(label, "##");
    if (*label && label != end) {
        ImGui::SameLine(0, spacing);
        ImGui::TextUnformatted(label, end);
    }
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

template<int count = 1>
inline bool drag(const char *id, float *v, float speed, float lo = 0, float hi = 0,
                 const char *fmt = "%.3f", ImGuiSliderFlags flags = 0) {
    return controls(id, v, count, speed, lo, hi, lo < hi, [&](float *p) {
        ImGui::DragFloat("##value", p, speed, lo, hi, fmt, flags);
    });
}
inline bool SliderFloat(const char *id, float *v, float lo, float hi, const char *fmt) {
    const float step = std::strstr(fmt, "%.0f") ? 1.f : .01f;
    return controls(id,v,1,step,lo,hi,true,[&](float *p) {
        ImGui::SliderFloat("##value",p,lo,hi,fmt,ImGuiSliderFlags_AlwaysClamp);
    });
}
inline bool SliderInt(const char *id, int *v, int lo, int hi, const char *fmt) {
    return controls(id,v,1,1,lo,hi,true,[&](int *p) {
        ImGui::SliderInt("##value",p,lo,hi,fmt,ImGuiSliderFlags_AlwaysClamp);
    });
}
} // namespace editor::numeric
