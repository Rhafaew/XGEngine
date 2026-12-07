#pragma once
#include "imgui.h"
#include "raylib.h"

namespace editor {
inline bool editorKey(int rayKey, ImGuiKey key) {
    return IsKeyPressed(rayKey) || ImGui::IsKeyPressed(key, false);
}
} // namespace editor
