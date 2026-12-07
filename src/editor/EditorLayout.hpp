#pragma once
#include "raylib.h"
#include <filesystem>
#include <array>
#include <string>
namespace editor {
enum class Workspace { Scene, Materials, Test };
struct PanelLayout {
    float outlinerHeight = 250, inspectorWidth = 330, bottomHeight = 280, infoFraction = .32f;
    bool messages = false;
    int inspectorTab = 0;
    bool resourceGrid = true;
};
PanelLayout defaultPanels(Workspace space);
struct EditorLayout : PanelLayout {
    Workspace active = Workspace::Scene;
    std::array<PanelLayout,3> spaces{defaultPanels(Workspace::Scene), defaultPanels(Workspace::Materials), defaultPanels(Workspace::Test)};
    void switchTo(Workspace space);
};
struct LayoutGeometry {
    Rectangle header{}, scene{}, inspector{}, viewport{}, bottom{}, footer{};
    Rectangle outlinerGrip{}, rightGrip{}, bottomGrip{};
};
struct LayoutLoad {
    EditorLayout layout;
    std::string warning;
};
LayoutGeometry arrangeEditor(Vector2 size, const EditorLayout &layout);
std::filesystem::path userLayoutFile();
LayoutLoad loadEditorLayout(const std::filesystem::path &file);
void saveEditorLayout(const std::filesystem::path &file, const EditorLayout &layout);
enum class EditorFocus { None, Toolbar, Scene, Viewport, Inspector, Resources, Messages };
enum class EditorShortcut { Save, Undo, Play, Tool, Objects };
bool allowEditorShortcut(EditorShortcut shortcut, EditorFocus focus, bool text, bool active, bool popup,
                         bool gesture);
} // namespace editor
