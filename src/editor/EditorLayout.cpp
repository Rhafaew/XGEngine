#include "engine/JsonNumbers.hpp"
#include "editor/EditorLayout.hpp"
#include "engine/SceneDocument.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void validate(const PanelLayout &layout) {
    const auto valid = [](float value, float lo, float hi) {
        return std::isfinite(value) && value >= lo && value <= hi;
    };
    if (!valid(layout.outlinerHeight, 180, 2000) || !valid(layout.inspectorWidth, 250, 2000) ||
        !valid(layout.bottomHeight, 180, 2000) || !valid(layout.infoFraction, .2f, .6f) ||
        layout.inspectorTab < 0 || layout.inspectorTab > 5)
        throw std::runtime_error("Dimensoes de layout invalidas.");
}
PanelLayout readPanels(const Json &j, int version) {
    PanelLayout panels;
    panels.outlinerHeight = j.at(version < 3 ? "scene_width" : "outliner_height");
    panels.inspectorWidth = j.at("inspector_width");
    panels.bottomHeight = j.at("bottom_height");
    panels.infoFraction = j.at("info_fraction");
    panels.messages = j.at("messages");
    if (version >= 2) {
        panels.inspectorTab = int(engine::jsonInteger(j.at("inspector_tab"),0,5,"Aba do inspetor invalida."));
        panels.resourceGrid = j.at("resource_grid");
    }
    validate(panels);
    return panels;
}
Json writePanels(const PanelLayout &p) {
    validate(p);
    return {{"outliner_height",p.outlinerHeight},{"inspector_width",p.inspectorWidth},
            {"bottom_height",p.bottomHeight},{"info_fraction",p.infoFraction},{"messages",p.messages},
            {"inspector_tab",p.inspectorTab},{"resource_grid",p.resourceGrid}};
}
constexpr const char *spaceKeys[]{"scene","materials","test"};
} // namespace
PanelLayout defaultPanels(Workspace space) {
    PanelLayout p;
    if (space==Workspace::Materials) {
        p.inspectorWidth=430;
        p.outlinerHeight=180;
    } else if (space==Workspace::Test) {
        p.bottomHeight=180;
        p.inspectorWidth=280;
        p.inspectorTab=3;
        p.messages=true;
    }
    return p;
}
void EditorLayout::switchTo(Workspace space) {
    if (active==space) return;
    spaces.at(size_t(active))=*this;
    static_cast<PanelLayout&>(*this)=spaces.at(size_t(space));
    active=space;
}
LayoutGeometry arrangeEditor(Vector2 size, const EditorLayout &layout) {
    const float w = std::max(240.f, size.x), h = std::max(220.f, size.y), gap = 6;
    constexpr float header = 44, footer = 30;
    const float work = h - header - footer;
    const float right = std::clamp(layout.inspectorWidth, std::min(250.f,w*.35f), w-gap-std::min(300.f,w*.45f));
    const float main = w-right-gap;
    const float outliner = std::clamp(layout.outlinerHeight, std::min(180.f,work*.35f),
                                      work-gap-std::min(260.f,work*.48f));
    const float bottom = std::clamp(layout.bottomHeight, std::min(180.f,work*.3f),
                                    work-gap-std::min(300.f,work*.55f));
    const float view = work-bottom-gap;
    LayoutGeometry g;
    g.header = {0,0,w,header};
    g.footer = {0,h-footer,w,footer};
    g.viewport = {0,header,main,view};
    g.scene = {main+gap,header,right,outliner};
    g.inspector = {main+gap,header+outliner+gap,right,work-outliner-gap};
    g.bottom = {0,header+view+gap,main,bottom};
    g.outlinerGrip = {main+gap,header+outliner,right,gap};
    g.rightGrip = {main,header,gap,work};
    g.bottomGrip = {0,header+view,main,gap};
    return g;
}
fs::path userLayoutFile() {
#ifdef _WIN32
    if (const auto *folder = _wgetenv(L"LOCALAPPDATA"))
        return fs::path(folder) / "FirstEngine/editor-layout.json";
#else
    if (const auto *folder = std::getenv("XDG_CONFIG_HOME"))
        return fs::u8path(folder) / "FirstEngine/editor-layout.json";
    if (const auto *folder = std::getenv("HOME"))
        return fs::u8path(folder) / ".config/FirstEngine/editor-layout.json";
#endif
    return {};
}
LayoutLoad loadEditorLayout(const fs::path &file) {
    LayoutLoad result;
    if (file.empty())
        return result;
    try {
        if (!fs::exists(file))
            return result;
        if (!fs::is_regular_file(file) || fs::file_size(file) > 16384)
            throw std::runtime_error("Arquivo de layout ausente ou grande demais.");
        std::ifstream input(file);
        Json j;
        input >> j;
        const auto version=engine::jsonInteger(j.at("version"),1,4,"Versao do layout invalida.");
        if (j.at("type") != "first-engine-editor-layout")
            throw std::runtime_error("Formato ou versao de layout invalida.");
        EditorLayout next;
        static_cast<PanelLayout&>(next)=readPanels(j,version);
        if (version==4) {
            next.active=Workspace(engine::jsonInteger(j.at("active_space"),0,2,"Espaco de trabalho invalido."));
            for (size_t i=0;i<next.spaces.size();++i)
                if (Workspace(i)!=next.active) next.spaces[i]=readPanels(j.at("spaces").at(spaceKeys[i]),version);
        }
        result.layout = next;
    } catch (const std::exception &e) {
        result.warning = "Layout padrao carregado: " + std::string(e.what());
    }
    return result;
}
void saveEditorLayout(const fs::path &file, const EditorLayout &layout) {
    validate(layout);
    if (file.empty())
        return;
    const auto target = fs::absolute(file);
    fs::create_directories(target.parent_path());
    const auto staged = target.parent_path() / fs::u8path(".layout-" + engine::newSceneId() + ".tmp");
    try {
        std::ofstream out(staged, std::ios::binary);
        auto data=writePanels(layout);
        data["type"]="first-engine-editor-layout";
        data["version"]=4;
        data["active_space"]=int(layout.active);
        for (size_t i=0;i<layout.spaces.size();++i)
            if (Workspace(i)!=layout.active) data["spaces"][spaceKeys[i]]=writePanels(layout.spaces[i]);
        out << data.dump(2) << '\n';
        out.close();
        if (!out)
            throw std::runtime_error("Falha ao escrever o layout.");
#ifdef _WIN32
        if (!MoveFileExW(staged.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Nao foi possivel salvar o layout. Verifique as permissoes.");
#else
        fs::rename(staged, target);
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(staged, ignored);
        throw;
    }
}
bool allowEditorShortcut(EditorShortcut shortcut, EditorFocus focus, bool text, bool active, bool popup,
                         bool gesture) {
    if (text || active || popup || gesture || focus == EditorFocus::None || focus == EditorFocus::Messages)
        return false;
    if (shortcut == EditorShortcut::Tool)
        return focus == EditorFocus::Viewport;
    if (shortcut == EditorShortcut::Objects)
        return focus == EditorFocus::Viewport || focus == EditorFocus::Scene;
    if (shortcut == EditorShortcut::Undo)
        return focus == EditorFocus::Scene || focus == EditorFocus::Viewport ||
               focus == EditorFocus::Inspector;
    return true;
}
} // namespace editor
