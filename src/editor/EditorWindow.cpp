#include "engine/JsonNumbers.hpp"
#include "editor/EditorWindow.hpp"
#include "engine/SceneDocument.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define CloseWindow Win32CloseWindow
#define ShowCursor Win32ShowCursor
#include <windows.h>
#endif
namespace editor {
namespace {
using Json = nlohmann::json;
void validate(const EditorWindowState &s) {
    if (s.width < 320 || s.height < 240 || s.width > 32768 || s.height > 32768 ||
        s.x < -100000 || s.y < -100000 || s.x > 100000 || s.y > 100000)
        throw std::runtime_error("Dimensoes da janela invalidas.");
}
}
WindowStateLoad loadEditorWindow(const std::filesystem::path &file) {
    WindowStateLoad result;
    if (file.empty()) return result;
    try {
        if (!std::filesystem::exists(file)) return result;
        if (!std::filesystem::is_regular_file(file) || std::filesystem::file_size(file) > 4096)
            throw std::runtime_error("Arquivo do estado da janela invalido.");
        Json j;
        std::ifstream(file) >> j;
        if (j.at("type") != "first-engine-editor-window" || engine::jsonInteger(j.at("version"),1,1,"Versao da janela invalida.")!=1)
            throw std::runtime_error("Formato do estado da janela invalido.");
        EditorWindowState s;
        s.x = int(engine::jsonInteger(j.at("x"),-100000,100000,"Geometria da janela invalida.")); s.y = int(engine::jsonInteger(j.at("y"),-100000,100000,"Geometria da janela invalida.")); s.width = int(engine::jsonInteger(j.at("width"),-100000,100000,"Geometria da janela invalida.")); s.height = int(engine::jsonInteger(j.at("height"),-100000,100000,"Geometria da janela invalida."));
        s.maximized = j.at("maximized");
        validate(s);
        result.state = s; result.found = true;
    } catch (const std::exception &e) { result.warning = e.what(); }
    return result;
}
void saveEditorWindow(const std::filesystem::path &file, const EditorWindowState &s) {
    validate(s);
    if (file.empty()) return;
    const auto target = std::filesystem::absolute(file);
    std::filesystem::create_directories(target.parent_path());
    const auto staged = target.parent_path() / (".window-" + engine::newSceneId() + ".tmp");
    try {
        std::ofstream out(staged, std::ios::binary);
        out << Json{{"type", "first-engine-editor-window"}, {"version", 1},
                    {"x", s.x}, {"y", s.y}, {"width", s.width}, {"height", s.height},
                    {"maximized", s.maximized}}.dump(2) << '\n';
        out.close();
        if (!out) throw std::runtime_error("Falha ao salvar o estado da janela.");
#ifdef _WIN32
        if (!MoveFileExW(staged.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Nao foi possivel publicar o estado da janela.");
#else
        std::filesystem::rename(staged, target);
#endif
    } catch (...) { std::error_code ignored; std::filesystem::remove(staged, ignored); throw; }
}
EditorWindowState fitEditorWindow(EditorWindowState s, int x, int y, int width, int height) {
    width = std::max(320, width); height = std::max(240, height);
    s.width = std::clamp(s.width, std::min(1100, width), width);
    s.height = std::clamp(s.height, std::min(700, height), height);
    s.x = std::clamp(s.x, x, x + width - s.width);
    s.y = std::clamp(s.y, y, y + height - s.height);
    return s;
}
bool restoreEditorWindow(void *handle, EditorWindowState s) {
#ifdef _WIN32
    if (!handle) return false;
    RECT rect{s.x, s.y, s.x + s.width, s.y + s.height};
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
    const auto &work = monitor.rcWork;
    s = fitEditorWindow(s, work.left, work.top, work.right-work.left, work.bottom-work.top);
    WINDOWPLACEMENT p{};
    p.length = sizeof(p);
    p.showCmd = s.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNORMAL;
    p.rcNormalPosition = {s.x, s.y, s.x+s.width, s.y+s.height};
    return SetWindowPlacement(static_cast<HWND>(handle), &p) != 0;
#else
    (void)handle; (void)s; return false;
#endif
}
bool captureEditorWindow(void *handle, EditorWindowState &s) {
#ifdef _WIN32
    WINDOWPLACEMENT p{};
    p.length = sizeof(p);
    if (!handle || !GetWindowPlacement(static_cast<HWND>(handle), &p)) return false;
    const auto &r = p.rcNormalPosition;
    s = {int(r.left), int(r.top), int(r.right-r.left), int(r.bottom-r.top),
         p.showCmd == SW_SHOWMAXIMIZED || (p.flags & WPF_RESTORETOMAXIMIZED) != 0};
    return s.width >= 320 && s.height >= 240;
#else
    (void)handle; (void)s; return false;
#endif
}
} // namespace editor
