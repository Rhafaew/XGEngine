#pragma once
#include <filesystem>
#include <string>
namespace editor {
struct EditorWindowState {
    int x = 80, y = 60, width = 1440, height = 900;
    bool maximized = false;
};
struct WindowStateLoad {
    EditorWindowState state;
    bool found = false;
    std::string warning;
};
WindowStateLoad loadEditorWindow(const std::filesystem::path &file);
void saveEditorWindow(const std::filesystem::path &file, const EditorWindowState &state);
EditorWindowState fitEditorWindow(EditorWindowState state, int x, int y, int width, int height);
bool restoreEditorWindow(void *handle, EditorWindowState state);
bool captureEditorWindow(void *handle, EditorWindowState &state);
} // namespace editor
