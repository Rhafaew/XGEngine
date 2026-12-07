#include "engine/DocumentIO.hpp"
#include "engine/SceneResources.hpp"
#include "engine/NativeFiles.hpp"
#include "RuntimeFixture.hpp"
#include "editor/EditorApp.hpp"
#include "editor/EditorTheme.hpp"
#include "editor/NativeFileDialog.hpp"
#include "editor/SceneFiles.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/Prefab.hpp"
#include "engine/TransformComparison.hpp"
#include "editor/PrefabFiles.hpp"
#include "LargeSceneFixture.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "ImGuizmo.h"
#include "raymath.h"
#include "rlImGui.h"
#include "CharacterFixture.hpp"
#include "AudioFixture.hpp"
#include "TravelFixture.hpp"
#include "CollectibleFixture.hpp"
#include "IntegrationFixture.hpp"
#include "engine/SceneRenderValidation.hpp"
#include "game/SceneGame.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <functional>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <thread>
namespace fs = std::filesystem;
namespace {
std::deque<fs::path> destinations;
std::vector<fs::path> suggestions;
std::vector<editor::FileKind> chooserKinds;
std::vector<bool> chooserSaving;
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
} // namespace
namespace editor {
// Replace only the native file chooser. Everything else uses the real editor,
// its ImGui widgets, scene renderer, persistence and project operations.
fs::path chooseFile(bool saving, const fs::path &initial, FileKind kind) {
    chooserKinds.push_back(kind);
    chooserSaving.push_back(saving);
    suggestions.push_back(initial);
    require(!destinations.empty(), "Seletor de destino sem resposta de teste.");
    auto result = destinations.front();
    destinations.pop_front();
    return result;
}
struct EditorWorkflowTest {
    static void frame(EditorApp &app, ImVec2 mouse = {-100, -100}, bool down = false) {
        auto &io = ImGui::GetIO();
        io.DisplaySize = {float(GetScreenWidth()), float(GetScreenHeight())};
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        const auto frameStart=GetTime();
        BeginDrawing();
        ClearBackground({24, 28, 31, 255});
        ImGui::NewFrame();
        app.frame(1.f / 60);
        const auto editorEnd=GetTime();
        rlImGuiEnd();const auto drawEnd=GetTime();
        EndDrawing();const auto frameEnd=GetTime();
        app.frameMeasured((frameEnd-frameStart)*1000,(editorEnd-frameStart)*1000,(drawEnd-editorEnd)*1000,(frameEnd-drawEnd)*1000);
    }
    static void finishTravel(EditorApp &app) {
        const auto deadline = GetTime() + 10;
        do { frame(app); } while (app.simulation_.travel.loading() && GetTime() < deadline);
        require(!app.simulation_.travel.loading(), "Tempo esgotado na viagem.");
    }
    static void name(EditorApp &app, const char *value) {
        ImGui::ClearActiveID();
        app.sceneNameInput_.fill(0);
        std::strncpy(app.sceneNameInput_.data(), value, app.sceneNameInput_.size() - 1);
        frame(app);
    }
    static void dialogButton(EditorApp &app, bool confirm) {
        const bool creating = app.sceneDialog_ == EditorApp::SceneDialog::New;
        auto *window = ImGui::FindWindowByName(creating ? "Nova cena" : "Renomear cena");
        require(window && window->Active, "Dialogo de nome nao abriu.");
        const auto &style = ImGui::GetStyle();
        const char *label = creating ? "Criar cena" : "Renomear";
        const float firstWidth = ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x;
        const float buttonHeight = ImGui::GetFontSize() + 2 * style.FramePadding.y;
        const ImVec2 point{window->Pos.x + style.WindowPadding.x +
                               (confirm ? firstWidth * .5f
                                        : firstWidth + style.ItemSpacing.x +
                                              ImGui::CalcTextSize("Cancelar").x * .5f + style.FramePadding.x),
                           window->Pos.y + window->Size.y - style.WindowPadding.y - buttonHeight * .5f};
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        frame(app);
    }
    static ImGuiWindow *child(const char *name) {
        for (auto *window : ImGui::GetCurrentContext()->Windows)
            if (window->Active && std::string(window->Name).find(name) != std::string::npos)
                return window;
        throw std::runtime_error(std::string("Painel nao desenhado: ")+name);
    }
    static void search(EditorApp &app, const char *text) {
        app.layout_.resourceGrid = false;
        app.layout_.messages = false;
        app.revealMessages_ = false;
        ImGui::ClearActiveID();
        app.browserSearch_.fill(0);
        std::strncpy(app.browserSearch_.data(), text, app.browserSearch_.size() - 1);
        frame(app);
    }
    static void clickResource(EditorApp &app, bool twice) {
        // Separate gestures so previous test clicks cannot become a triple click.
        for (int n = 0; n < int(ImGui::GetIO().MouseDoubleClickTime / ImGui::GetIO().DeltaTime) + 2; ++n)
            frame(app);
        auto *window = child("ArquivosProjeto");
        const auto &style = ImGui::GetStyle();
        const ImVec2 point{window->Pos.x + style.WindowPadding.x + 30,
                           window->Pos.y + style.WindowPadding.y + ImGui::GetTextLineHeight() +
                               2 * style.CellPadding.y + style.CellPadding.y +
                               ImGui::GetTextLineHeight() * .5f};
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        if (twice) {
            frame(app, point, true);
            frame(app, point, false);
        }
        frame(app);
    }
    static void pendingButton(EditorApp &app, int index) {
        frame(app);
        frame(app);
        auto *window = ImGui::FindWindowByName("Alteracoes nao salvas");
        require(window && window->Active, "Protecao de alteracoes nao apareceu.");
        const auto &style = ImGui::GetStyle();
        const char *labels[]{"Salvar e continuar", "Descartar", "Cancelar"};
        float x = window->Pos.x + style.WindowPadding.x;
        for (int i = 0; i < index; ++i)
            x += ImGui::CalcTextSize(labels[i]).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        x += ImGui::CalcTextSize(labels[index]).x * .5f + style.FramePadding.x;
        const ImVec2 point{x, window->Pos.y + window->Size.y - style.WindowPadding.y -
                                  ImGui::GetFrameHeight() * .5f};
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        frame(app);
    }
    static void importButton(EditorApp &app) {
        app.layout_.messages = false;
        app.revealMessages_ = false;
        frame(app);
        auto *window = ImGui::FindWindowByName("Projeto | Recursos");
        require(window && window->Active, "Biblioteca nao desenhada.");
        const auto &style = ImGui::GetStyle();
        float x = window->DC.CursorStartPos.x;
        for (const char *label : {"Raiz", "Subir", "Atualizar"})
            x += ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        x += ImGui::CalcTextSize("Importar GLB").x * .5f + style.FramePadding.x;
        const ImVec2 point{x, window->DC.CursorStartPos.y + ImGui::GetFrameHeightWithSpacing() +
                                  ImGui::GetFrameHeight() * .5f};
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        frame(app);
    }
    static void addModelButton(EditorApp &app) {
        auto *window = child("InformacoesProjeto");
        const auto &style = ImGui::GetStyle();
        const ImVec2 point{window->Pos.x + window->WindowPadding.x +
                               ImGui::CalcTextSize("Verificar modelo").x + 2 * style.FramePadding.x +
                               style.ItemSpacing.x + ImGui::CalcTextSize("Adicionar a cena").x * .5f +
                               style.FramePadding.x,
                           window->Pos.y + window->WindowPadding.y +
                               4 * ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeight() * .5f};
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        frame(app);
    }
    static ImVec2 resourcePoint() {
        const auto *window = child("ArquivosProjeto");
        const auto &style = ImGui::GetStyle();
        return {window->Pos.x + window->WindowPadding.x + 30,
                window->Pos.y + window->WindowPadding.y + ImGui::GetTextLineHeight() +
                    3 * style.CellPadding.y + ImGui::GetTextLineHeight() * .5f};
    }
    static void dragStart(EditorApp &app, const char *query) {
        search(app, query);
        for (int n = 0; n < 25; ++n)
            frame(app);
        const auto p = resourcePoint();
        frame(app, p, false);
        frame(app, p, true);
        frame(app, {p.x + 25, p.y}, true);
        frame(app, {p.x + 25, p.y}, true);
        require(app.modelDrag_ && ImGui::GetDragDropPayload(), "Arrasto real da biblioteca nao iniciou.");
    }
    static ImVec2 viewportPoint(EditorApp &app, Vector3 world) {
        auto *window = child("Visao 3D |");
        const auto point =
            GetWorldToScreenEx(world, app.camera_, app.viewport_.texture.width, app.viewport_.texture.height);
        return {window->WorkRect.Max.x - app.viewport_.texture.width + point.x,
                window->WorkRect.Max.y - app.viewport_.texture.height + point.y};
    }
    static void dragOver(EditorApp &app, Vector3 world) {
        const auto p = viewportPoint(app, world);
        frame(app, p, true);
        frame(app, p, true);
    }
    static void releaseAt(EditorApp &app, Vector3 world) {
        const auto p = viewportPoint(app, world);
        frame(app, p, false);
        frame(app);
    }
    static ImVec2 waterLast(EditorApp &app) {
        app.layout_.inspectorTab = 2;
        frame(app);auto *w=ImGui::FindWindowByName("Propriedades");w->StateStorage.SetInt(w->GetID("Agua e margem"),1);
        return inspectorPoint(app,[&]{const auto *c=child("AguaCena");return ImVec2{c->DC.CursorStartPos.x+45,c->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f};});
    }
    static void waterCreate(EditorApp &app) {click(app,waterLast(app));require(app.document_.water.has_value(),"Adicionar agua falhou.");}
    static void createTerrainUi(EditorApp &app) {
        app.layout_.inspectorTab = 2;
        app.document_.objects.clear();app.selection_.clear();app.resetHistory();
        frame(app);
        auto *w=ImGui::FindWindowByName("Propriedades");
        w->StateStorage.SetInt(w->GetID("Terreno editavel"),1);
        const auto p=inspectorPoint(app,[&]{const auto *c=child("FerramentasTerreno");return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f};});
        click(app,p);
        require(app.document_.terrain&&app.terrainMode_,"Criar terreno pela interface falhou.");
        app.camera_={{0,22,.001f},{0,0,0},{0,0,-1},55,CAMERA_PERSPECTIVE};
        app.navigation_=ViewportNavigation{};
        frame(app);
    }
    static void terrainStroke(EditorApp &app,int frames=8) {
        const auto p=viewportPoint(app,{0,0,0});
        frame(app,p);frame(app,p,true);
        require(app.terrainBefore_.has_value(),"Arrasto no terreno nao iniciou.");
        const auto first=app.document_.terrain->signature();
        for(int n=0;n<frames;++n)frame(app,p,true);
        require(frames==0||app.document_.terrain->signature()!=first,"Pincel parou enquanto o mouse estava pressionado.");
    }
    static void click(EditorApp &app, ImVec2 p) {
        frame(app, p, false);
        frame(app, p, true);
        frame(app, p, false);
        frame(app);
    }
    static void healthButton(EditorApp &app,int index) {
        frame(app);auto *w=ImGui::FindWindowByName("Verificar projeto");require(w&&w->Active,"Verificacao nao abriu.");
        const auto &style=ImGui::GetStyle();const float width=w->WorkRect.GetWidth();
        const auto title=std::string("Compatibilidade e integridade | First Engine ")+FIRST_ENGINE_VERSION;
        float y=w->DC.CursorStartPos.y+ImGui::CalcTextSize(title.c_str(),nullptr,false,width).y+style.ItemSpacing.y;
        y+=ImGui::CalcTextSize("Verifica arquivos em disco, referencias, recursos e contrato/licencas do runtime. Nao altera a cena aberta.",nullptr,false,width).y+style.ItemSpacing.y;
        if(app.dirty_)y+=ImGui::GetTextLineHeightWithSpacing();
        const char *labels[]{"Verificar agora","Salvar relatorio","Criar copia atualizada"};float x=w->DC.CursorStartPos.x;
        for(int n=0;n<index;++n)x+=ImGui::CalcTextSize(labels[n]).x+2*style.FramePadding.x+style.ItemSpacing.x;
        x+=ImGui::CalcTextSize(labels[index]).x*.5f+style.FramePadding.x;
        click(app,{x,y+ImGui::GetFrameHeight()*.5f});
    }
    static void finishHealth(EditorApp &app) {
        const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(60);
        while(app.healthBusy()&&std::chrono::steady_clock::now()<end){frame(app);std::this_thread::sleep_for(std::chrono::milliseconds(3));}
        frame(app);require(!app.healthBusy(),"Verificacao/copia nao terminou.");
    }
    static void performanceControl(EditorApp &app,int index) {
        frame(app);auto *w=ImGui::FindWindowByName("Desempenho e inspecao");require(w&&w->Active,"Inspecao nao abriu.");
        const auto &style=ImGui::GetStyle();const auto height=ImGui::GetFrameHeight();
        float x=w->DC.CursorStartPos.x;
        const auto pauseWidth=height+style.ItemInnerSpacing.x+ImGui::CalcTextSize("Pausar captura").x;
        if(index==0)x+=height*.5f;
        else {x+=pauseWidth+style.ItemSpacing.x;const auto clearWidth=ImGui::CalcTextSize("Limpar amostras").x+style.FramePadding.x*2;
            if(index==1)x+=clearWidth*.5f;else x+=clearWidth+style.ItemSpacing.x+ImGui::CalcTextSize("Salvar CSV").x*.5f+style.FramePadding.x;}
        click(app,{x,w->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()+height*.5f});
    }
    static void performanceTab(EditorApp &app,int index) {
        frame(app);auto *w=ImGui::FindWindowByName("Desempenho e inspecao");
        auto *bar=ImGui::GetCurrentContext()->TabBars.GetByKey(w->GetID("Diagnosticos"));require(bar&&bar->Tabs.Size==4,"Abas de inspecao ausentes.");
        const auto &tab=bar->Tabs[index];click(app,{bar->BarRect.Min.x+tab.Offset+tab.Width*.5f,bar->BarRect.GetCenter().y});
    }
    static void distributionButton(EditorApp &app, int index) {
        frame(app);
        auto *w = ImGui::FindWindowByName("Compilar e distribuir");
        require(w && w->Active, "Painel de distribuicao nao abriu.");
        const char *labels[]{"Compilar runtime", "Compilar e gerar jogo", "Gerar com runtime atual"};
        float x = w->DC.CursorStartPos.x;
        for (int n=0;n<index;++n) x += ImGui::CalcTextSize(labels[n]).x + ImGui::GetStyle().FramePadding.x*2 + ImGui::GetStyle().ItemSpacing.x;
        x += ImGui::CalcTextSize(labels[index]).x*.5f + ImGui::GetStyle().FramePadding.x;
        const float y = w->DC.CursorPosPrevLine.y + ImGui::GetFrameHeight() * .5f - ImGui::GetFrameHeightWithSpacing();
        click(app, {x, y});
    }
    static void finishDistribution(EditorApp &app) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(90);
        while (app.distribution_.running() && std::chrono::steady_clock::now() < end) {
            frame(app); std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        frame(app); require(!app.distribution_.running(), "Distribuicao nao terminou.");
    }
    static void inspectorTab(EditorApp &app, int index) {
        for (int n=0;n<4;++n) frame(app);
        auto *w=ImGui::FindWindowByName("Categorias");
        require(w&&w->Active,"Categorias fixas nao apareceram.");
        auto *bar=ImGui::GetCurrentContext()->TabBars.GetByKey(w->GetID("CategoriasPropriedades"));
        require(bar&&bar->Tabs.Size==6,"Categorias incompletas.");
        const auto &tab=bar->Tabs[index];
        click(app,{bar->BarRect.Min.x+tab.Offset-bar->ScrollingAnim+tab.Width*.5f,
                   bar->BarRect.GetCenter().y});
        for(int n=0;n<3;++n)frame(app);
        require(app.layout_.inspectorTab==index,"Clique nao trocou categoria.");
    }
    static engine::ProjectDocument multiFixture(const fs::path &folder) {
        const auto project = engine::createProject(folder, "T07 selecao");
        auto scene = engine::SceneDocument::load(project.startScene);
        scene.objects[0].editorLocked = true;
        for (int n = 0; n < 3; ++n) {
            engine::addBox(scene, project.file.parent_path() / "Assets/Primitives", false);
            scene.objects.back().name = "Caixa " + std::to_string(n);
            scene.objects.back().position = {float(n) * 4 - 4, .5f, 0};
        }
        scene.save(project.startScene);
        return project;
    }
    static void objectRow(EditorApp &app, int index, bool control = false, bool shift = false) {
        frame(app);
        frame(app);
        auto *w = child("ListaObjetos");
        const ImVec2 point{w->DC.CursorStartPos.x + 35, w->DC.CursorStartPos.y +
                                                            index * ImGui::GetTextLineHeightWithSpacing() +
                                                            ImGui::GetTextLineHeight() * .5f};
        auto &io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, control);
        io.AddKeyEvent(ImGuiMod_Shift, shift);
        click(app, point);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        io.AddKeyEvent(ImGuiMod_Shift, false);
        frame(app);
    }
    static void objectViewport(EditorApp &app, Vector3 position, bool control = false) {
        auto &io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, control);
        click(app, viewportPoint(app, position));
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        frame(app);
    }
    static void objectButton(EditorApp &app, int row, bool second = false) {
        frame(app); frame(app);
        const auto *list = child("ListaObjetos");
        const auto *w = ImGui::FindWindowByName("Cena");
        const auto &style = ImGui::GetStyle();
        const float y = list->Pos.y + list->Size.y + style.ItemSpacing.y +
                        ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeight()*.5f;
        float x = w->DC.CursorStartPos.x;
        if (!row) {
            if (second) x += ImGui::CalcTextSize("Duplicar").x + 2*style.FramePadding.x + style.ItemSpacing.x;
            click(app,{x+20,y});
            return;
        }
        x += ImGui::CalcTextSize("Duplicar").x + ImGui::CalcTextSize("Excluir").x +
             4*style.FramePadding.x + 2*style.ItemSpacing.x;
        click(app,{x+20,y});
        const auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window,"Menu da selecao nao abriu.");
        const auto *popup = stack.back().Window;
        int index = row==1 ? (second?1:0) : row==2 ? (second?3:2) : row==3 ? 4 : 5;
        float offset = index*ImGui::GetTextLineHeightWithSpacing();
        if (index>=4) offset += style.ItemSpacing.y;
        click(app,{popup->DC.CursorStartPos.x+45,popup->DC.CursorStartPos.y+offset+ImGui::GetTextLineHeight()*.5f});
    }
    static ImVec2 moveHandle(EditorApp &app) {
        frame(app);
        frame(app);
        const auto p = viewportPoint(app, {0, .5f, 0});
        for (int x = 12; x < 90; x += 2) {
            const ImVec2 point{p.x + x, p.y};
            frame(app, point);
            if (ImGuizmo::GetHoveredHandleType() == ImGuizmo::MT_MOVE_X)
                return point;
        }
        throw std::runtime_error("Alca X do conjunto nao respondeu na visao real.");
    }
    static void hierarchyButton(EditorApp &app, int action) {
        app.layout_.inspectorTab=0;
        const auto point=inspectorPoint(app,[&]{
            const auto *w=child("HierarquiaObjetos");
            const auto &style=ImGui::GetStyle();
            float x=w->DC.CursorStartPos.x+30;
            float y=w->DC.CursorStartPos.y+ImGui::GetFrameHeightWithSpacing()+ImGui::GetFrameHeight()*.5f;
            if(action==1)x+=ImGui::CalcTextSize("Agrupar selecao").x+2*style.FramePadding.x+style.ItemSpacing.x;
            if(action==2)y=w->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f;
            return ImVec2{x,y};
        });
        click(app,point);
    }
    // Real widget geometry, with scrolling through the inspector's public view.
    // Component child windows let these checks follow text wrapping/resizing.
    enum class ComponentWidget {
        Add,
        ModelEnabled,
        RemoveModel,
        CollisionEnabled,
        FitModel,
        Shape,
        CenterX,
        SizeX,
        RemoveCollision,
        Resource
    };
    static ImVec2 componentPoint(EditorApp &app, ComponentWidget item) {
        app.layout_.inspectorTab = 0;
        for (int n = 0; n < 4; ++n)
            frame(app);
        const auto location = [&]() {
            const auto &style = ImGui::GetStyle();
            const float line = ImGui::GetTextLineHeightWithSpacing(),
                        frameStep = ImGui::GetFrameHeightWithSpacing();
            const float half = ImGui::GetFrameHeight() * .5f;
            if (item == ComponentWidget::Add) {
                const auto *w = child("ComponentesObjeto");
                const auto description =
                    ImGui::CalcTextSize("Transformacao obrigatoria. Modelo, colisao e luz pontual sao opcionais.", nullptr,
                                        false, w->WorkRect.GetWidth());
                return ImVec2{w->DC.CursorStartPos.x + 60,
                              w->DC.CursorStartPos.y + frameStep + line + description.y + style.ItemSpacing.y + half};
            }
            const bool model = item == ComponentWidget::ModelEnabled ||
                               item == ComponentWidget::RemoveModel || item == ComponentWidget::Resource;
            const auto *w = child(model ? "ModeloObjeto" : "CaixaObjeto");
            float y = w->DC.CursorStartPos.y + ImGui::GetFontSize() + style.SeparatorTextPadding.y * 2 +
                      style.ItemSpacing.y + half;
            if(item==ComponentWidget::Shape)y += frameStep+line;
            if(item==ComponentWidget::FitModel || item==ComponentWidget::CenterX || item==ComponentWidget::SizeX)
                y += line + frameStep; // T14 shape label/selector precedes box fitting.
            if (item == ComponentWidget::FitModel)
                y += frameStep;
            if (item == ComponentWidget::CenterX)
                y += frameStep * 2 + line;
            if (item == ComponentWidget::SizeX)
                y += frameStep * 3 + line * 2;
            if (item == ComponentWidget::Resource)
                y += frameStep + line;
            if (item == ComponentWidget::RemoveModel || item == ComponentWidget::RemoveCollision)
                y = w->DC.CursorMaxPos.y - half;
            return ImVec2{
                w->DC.CursorStartPos.x +
                    (item == ComponentWidget::CenterX || item == ComponentWidget::SizeX ? 25.f : 40.f),
                y};
        };
        auto point = location();
        auto *inspector = ImGui::FindWindowByName("Propriedades");
        const float target = inspector->InnerRect.Min.y + inspector->InnerRect.GetHeight() * .5f;
        ImGui::SetScrollY(inspector, inspector->Scroll.y + point.y - target);
        for (int n = 0; n < 4; ++n)
            frame(app);
        point = location();
        require(inspector->InnerRect.Contains(point), "Controle do componente fora da area rolavel.");
        return point;
    }
    static void componentClick(EditorApp &app, ComponentWidget item) {
        click(app, componentPoint(app, item));
    }
    static void collisionShape(EditorApp &app,int row){
        componentClick(app,ComponentWidget::Shape);
        const auto &stack=ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window,"Seletor da forma nao abriu.");
        const auto *w=stack.back().Window;
        click(app,{w->DC.CursorStartPos.x+80,w->DC.CursorStartPos.y+row*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
    }
    static void componentAdd(EditorApp &app, int row) {
        componentClick(app, ComponentWidget::Add);
        const auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window, "Menu de componentes nao abriu.");
        const auto *w = stack.back().Window;
        click(app, {w->DC.CursorStartPos.x + 40, w->DC.CursorStartPos.y +
                                                     row * ImGui::GetTextLineHeightWithSpacing() +
                                                     ImGui::GetTextLineHeight() * .5f});
    }
    static void componentNumber(EditorApp &app, ComponentWidget item, const char *text) {
        const auto point = componentPoint(app, item);
        auto &io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        frame(app, point, false);
        frame(app, point, true);
        frame(app, point, false);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        frame(app, point);
        require(io.WantTextInput, "Campo numerico do componente nao recebeu foco.");
        io.AddInputCharactersUTF8(text);
        frame(app, point);
        pressKey(app, ImGuiKey_Enter, false, false, point);
        frame(app);
    }
    enum class PhysicsWidget{Sensor,Layer,Mask,Enabled,Mass,Gravity,Friction,Restitution,Linear,Angular,Velocity,Lock,Remove};
    static ImVec2 physicsPoint(EditorApp &app,PhysicsWidget item){
        app.layout_.inspectorTab = 0;
        for(int n=0;n<4;++n)frame(app);
        const auto location=[&]{
            const bool filter=item==PhysicsWidget::Sensor || item==PhysicsWidget::Layer || item==PhysicsWidget::Mask;
            const auto *w=child(filter?"FiltroColisaoObjeto":"CorpoFisicoObjeto");const auto &style=ImGui::GetStyle();
            const float step=ImGui::GetFrameHeightWithSpacing(),line=ImGui::GetTextLineHeightWithSpacing(),half=ImGui::GetFrameHeight()*.5f;
            float y=w->DC.CursorStartPos.y+ImGui::GetFontSize()+style.SeparatorTextPadding.y*2+style.ItemSpacing.y+half;
            const auto &o=app.document_.objects[engine::SceneGraph(app.document_).index(app.selection_.active())];
            if(item==PhysicsWidget::Sensor || item==PhysicsWidget::Enabled)return ImVec2{w->DC.CursorStartPos.x+55,y};
            const char *description=filter?(o.boxCollider.sensor?"Registra entrada e saida, sem bloquear movimento. Use F3 durante o teste para ver os eventos.":"Gatilhos exigem caixa sem Corpo fisico. A forma solida permanece no painel acima."):"Durante o teste o objeto cai e pode ser empurrado. Parar ou reiniciar restaura a pose de edicao.";
            y+=step+ImGui::CalcTextSize(description,nullptr,false,w->WorkRect.GetWidth()).y+style.ItemSpacing.y+line;
            if(filter){if(item==PhysicsWidget::Mask)y+=step+line;}
            else{
                const int index=item==PhysicsWidget::Mass?0:item==PhysicsWidget::Gravity?1:item==PhysicsWidget::Friction?2:item==PhysicsWidget::Restitution?3:item==PhysicsWidget::Linear?4:item==PhysicsWidget::Angular?5:6;
                y+=index*(line+step);
                if(item==PhysicsWidget::Lock)y+=step;
                if(item==PhysicsWidget::Remove)y=w->DC.CursorMaxPos.y-half;
            }
            return ImVec2{w->DC.CursorStartPos.x+(filter?60:30),y};
        };
        auto point=location();auto *inspector=ImGui::FindWindowByName("Propriedades");
        ImGui::SetScrollY(inspector,inspector->Scroll.y+point.y-(inspector->InnerRect.Min.y+inspector->InnerRect.GetHeight()*.5f));
        for(int n=0;n<4;++n)frame(app);point=location();require(inspector->InnerRect.Contains(point),"Controle de fisica fora do inspetor.");return point;
    }
    static void physicsClick(EditorApp &app,PhysicsWidget item){click(app,physicsPoint(app,item));}
    static void physicsNumber(EditorApp &app,PhysicsWidget item,const char *value){
        const auto point=physicsPoint(app,item);auto &io=ImGui::GetIO();io.AddKeyEvent(ImGuiMod_Ctrl,true);frame(app,point,false);frame(app,point,true);frame(app,point,false);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame(app,point);require(io.WantTextInput,"Campo fisico sem foco.");io.AddInputCharactersUTF8(value);frame(app,point);pressKey(app,ImGuiKey_Enter,false,false,point);frame(app);
    }
    static void physicsChoice(EditorApp &app,PhysicsWidget item,int row){
        physicsClick(app,item);const auto &stack=ImGui::GetCurrentContext()->OpenPopupStack;require(!stack.empty()&&stack.back().Window,"Menu de camada/mascara nao abriu.");const auto *w=stack.back().Window;click(app,{w->DC.CursorStartPos.x+50,w->DC.CursorStartPos.y+row*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
        if(item==PhysicsWidget::Mask)pressKey(app,ImGuiKey_Escape);
    }
    static ImVec2 prefabPoint(EditorApp &app, int action) {
        app.layout_.inspectorTab = 0;
        for (int n = 0; n < 4; ++n)
            frame(app);
        const auto location = [&] {
            const auto *w = child("PrefabsObjeto");
            const float line = ImGui::GetTextLineHeightWithSpacing(),
                        step = ImGui::GetFrameHeightWithSpacing();
            float y = w->DC.CursorStartPos.y + line + 2 * step + ImGui::GetFrameHeight() * .5f;
            if (action > 0) {
                const auto *link = engine::prefabFor(app.document_, app.selection_.active());
                require(link != nullptr, "Nenhuma instancia selecionada para o botao.");
                const auto text = "Origem: " + link->file.filename().u8string();
                y += step + ImGui::CalcTextSize(text.c_str(), nullptr, false, w->WorkRect.GetWidth()).y +
                     ImGui::GetStyle().ItemSpacing.y + (action - 1) * step;
            }
            return ImVec2{w->DC.CursorStartPos.x + 60, y};
        };
        auto point = location();
        auto *inspector = ImGui::FindWindowByName("Propriedades");
        ImGui::SetScrollY(inspector, inspector->Scroll.y + point.y - inspector->InnerRect.Min.y -
                                         inspector->InnerRect.GetHeight() * .5f);
        for (int n = 0; n < 4; ++n)
            frame(app);
        point = location();
        require(inspector->InnerRect.Contains(point), "Botao de prefab fora da area rolavel.");
        return point;
    }
    static void prefabClick(EditorApp &app, int action) { click(app, prefabPoint(app, action)); }
    static ImVec2 inspectorPoint(EditorApp &app, const std::function<ImVec2()> &location) {
        for (int n = 0; n < 4; ++n)
            frame(app);
        auto *inspector = ImGui::FindWindowByName("Propriedades");
        ImGui::SetScrollY(inspector, inspector->Scroll.y + location().y - inspector->InnerRect.Min.y -
                                         inspector->InnerRect.GetHeight() * .5f);
        for (int n = 0; n < 4; ++n)
            frame(app);
        const auto point = location();
        require(inspector->InnerRect.Contains(point), "Controle fora do inspetor.");
        return point;
    }
    static void checkPrefabSource(EditorApp &app) {
        app.layout_.inspectorTab = 0;
        const auto point = inspectorPoint(app, [&] {
            const auto *w = child("EstadoPrefab");
            return ImVec2{w->DC.CursorStartPos.x + 55,
                          w->DC.CursorStartPos.y + ImGui::GetTextLineHeightWithSpacing() +
                              ImGui::GetFrameHeight() * .5f};
        });
        click(app, point);
    }
    static fs::path createUiPrefab(EditorApp &app) {
        app.selectObject(app.document_.objects[1].id);
        app.selectObject(app.document_.objects[3].id, true);
        app.prefabName_.fill(0);
        std::strcpy(app.prefabName_.data(), "Pedras");
        prefabClick(app, 0);
        const auto file = app.browser_.root() / app.browserSelection_;
        if (!fs::is_regular_file(file) || engine::loadPrefab(file).objects.size() != 3)
            throw std::runtime_error("Botao de criar prefab falhou: " + app.status_);
        return file;
    }
    static void prefabLibraryButton(EditorApp &app) {
        for (int n = 0; n < 4; ++n)
            frame(app);
        const auto *w = child("InformacoesProjeto");
        const auto *entry = app.browser_.find(app.browserSelection_);
        require(entry && entry->kind == ResourceKind::Prefab, "Nenhum prefab na biblioteca.");
        const float spacing = ImGui::GetStyle().ItemSpacing.y;
        const auto wrapped = [&](const std::string &text) {
            return ImGui::CalcTextSize(text.c_str(), nullptr, false, w->WorkRect.GetWidth()).y + spacing;
        };
        float y = w->DC.CursorStartPos.y + wrapped(entry->relative.filename().u8string()) +
                  ImGui::GetTextLineHeightWithSpacing();
        y += wrapped(entry->relative.generic_u8string()) + ImGui::GetTextLineHeightWithSpacing();
        y += wrapped("Nome: " + app.browserDetails_.name) + ImGui::GetTextLineHeightWithSpacing();
        const float targetY = y + ImGui::GetFrameHeight() * .5f;
        if (targetY > w->InnerRect.Max.y || targetY < w->InnerRect.Min.y) {
            ImGui::SetScrollY(const_cast<ImGuiWindow *>(w), w->Scroll.y + targetY - w->InnerRect.GetCenter().y);
            for(int n=0;n<4;++n)frame(app);
            prefabLibraryButton(app);
            return;
        }
        click(app, {w->DC.CursorStartPos.x + 50, targetY});
    }
    enum class MaterialWidget { Create, Assign, Duplicate, Shared, Restore, ColorR, Roughness, Metallic, TilingU, Import, RemoveTexture };
    static ImVec2 materialPoint(EditorApp &app, MaterialWidget item) {
        app.layout_.inspectorTab = 0;
        return inspectorPoint(app, [&] {
            const float step = ImGui::GetFrameHeightWithSpacing(), line = ImGui::GetTextLineHeightWithSpacing();
            const float half = ImGui::GetFrameHeight() * .5f;
            const ImGuiWindow *w = nullptr;
            float y = 0;
            if (item == MaterialWidget::Create || item == MaterialWidget::Assign || item == MaterialWidget::Duplicate) {
                w = child("MateriaisObjeto");
                y = w->DC.CursorStartPos.y + (item == MaterialWidget::Assign ? 2 : item == MaterialWidget::Duplicate ? 4 : 3) * step + 2 * line + half;
            } else if (item == MaterialWidget::Shared || item == MaterialWidget::Restore) {
                w = child("EscopoMaterial");
                y = item == MaterialWidget::Shared ? w->DC.CursorStartPos.y + half : w->DC.CursorMaxPos.y - half;
            } else if (item == MaterialWidget::Import || item == MaterialWidget::RemoveTexture) {
                w = child("TexturaMaterial");
                if (item == MaterialWidget::RemoveTexture) y = w->DC.CursorMaxPos.y - half;
                else {
                    const auto &o = app.document_.objects[engine::SceneGraph(app.document_).index(app.selection_.active())];
                    const auto *b = engine::materialBinding(o,app.materialSlot_);
                    const auto v = app.editSharedMaterial_ ? app.document_.material(b->material)->values : engine::effectiveMaterial(app.document_,*b);
                    const auto &file = v.*engine::materialChannels[app.materialChannel_].path;
                    const std::string text = "Textura: " + (file.empty() ? std::string("Sem textura") : file.filename().u8string());
                    y = w->DC.CursorStartPos.y + ImGui::CalcTextSize(text.c_str(),nullptr,false,w->WorkRect.GetWidth()).y + ImGui::GetStyle().ItemSpacing.y + line + half;
                }
            } else {
                w = child("ValoresMaterial");
                y = w->DC.CursorStartPos.y + (app.editSharedMaterial_ ? step : 0) + half;
                if (item == MaterialWidget::TilingU) y += step + line;
                if (item == MaterialWidget::Roughness) y += step * 2 + line;
                if (item == MaterialWidget::Metallic) y += step * 3 + line;
            }
            return ImVec2{w->DC.CursorStartPos.x + (item == MaterialWidget::ColorR || item == MaterialWidget::TilingU ? 18.f : 55.f), y};
        });
    }
    static void materialClick(EditorApp &app, MaterialWidget item) { click(app,materialPoint(app,item)); }
    static void materialNumber(EditorApp &app, MaterialWidget item, const char *value) {
        const auto p = materialPoint(app,item);
        auto &io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl,true); frame(app,p); frame(app,p,true); frame(app,p);
        io.AddKeyEvent(ImGuiMod_Ctrl,false); frame(app,p);
        require(io.WantTextInput,"Campo numerico do material nao ativou.");
        io.AddInputCharactersUTF8(value); frame(app,p);
        pressKey(app,ImGuiKey_Enter,false,false,p); frame(app);
    }
    static ImVec2 lightPoint(EditorApp &app,int row,bool point=false) {
        app.layout_.inspectorTab = point ? 0 : 2;
        return inspectorPoint(app,[&]{
            const auto *w=child(point?"LuzPontualObjeto":"IluminacaoCena");
            const auto &style=ImGui::GetStyle();const float step=ImGui::GetFrameHeightWithSpacing(),half=ImGui::GetFrameHeight()*.5f;
            float y=w->DC.CursorStartPos.y;
            if(point) {
                y+=ImGui::GetFontSize()+style.SeparatorTextPadding.y*2+style.ItemSpacing.y+half+row*step;
                if(row==4)y=w->DC.CursorMaxPos.y-half;
            } else if(!app.document_.lighting) {
                const auto text=ImGui::CalcTextSize("Iluminacao legada, sem sombras. Ative os controles para configurar o ambiente.",nullptr,false,w->WorkRect.GetWidth());
                y+=step+text.y+style.ItemSpacing.y+half;
            } else {
                y+=step+half+row*step;
                if(row>=5)y+=ImGui::GetTextLineHeightWithSpacing();
            }
            return ImVec2{w->DC.CursorStartPos.x+55,y};
        });
    }
    static void lightClick(EditorApp &app,int row,bool point=false) {click(app,lightPoint(app,row,point));}
    static void lightNumber(EditorApp &app,int row,const char *text,bool point=false) {
        auto p=lightPoint(app,row,point);auto &io=ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl,true);frame(app,p);frame(app,p,true);frame(app,p);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame(app,p);
        require(io.WantTextInput,"Controle de luz nao recebeu foco.");io.AddInputCharactersUTF8(text);frame(app,p);pressKey(app,ImGuiKey_Enter,false,false,p);frame(app);
    }
    static void shadowQuality(EditorApp &app,int row) {
        lightClick(app,5);const auto &stack=ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty()&&stack.back().Window,"Qualidade de sombras nao abriu.");const auto *w=stack.back().Window;
        click(app,{w->DC.CursorStartPos.x+60,w->DC.CursorStartPos.y+row*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
    }
    static ImVec2 characterPoint(EditorApp &app,int panel,int row) {
        app.layout_.inspectorTab = 3;
        return inspectorPoint(app,[&]{
            const char *names[]{"RecursoPersonagem","ConfiguracaoPersonagem","EstadosPersonagem","PreviaPersonagem"};const auto *w=child(names[panel]);
            const auto &style=ImGui::GetStyle();const float step=ImGui::GetFrameHeightWithSpacing(),line=ImGui::GetTextLineHeightWithSpacing(),half=ImGui::GetFrameHeight()*.5f;
            float y=w->DC.CursorStartPos.y+half;
            if(panel==0){const auto text=ImGui::CalcTextSize("GLB humanoide com esqueleto e clipes embutidos. FBX deve passar pelo Blender.",nullptr,false,w->WorkRect.GetWidth());y+=text.y+style.ItemSpacing.y+row*step;if(row==2)y=w->DC.CursorMaxPos.y-half-step;}
            else if(panel==1)y+=line+row*step;
            else if(panel==2){require(app.characterInfo_.has_value(),"Metadados do personagem ausentes.");const auto &i=*app.characterInfo_;const auto label=std::to_string(i.bones.size())+" ossos | "+std::to_string(i.vertices)+" vertices | "+std::to_string(i.clips.size())+" clipes";y+=ImGui::CalcTextSize(label.c_str(),nullptr,false,w->WorkRect.GetWidth()).y+style.ItemSpacing.y+(row/2)*(line+step*2)+line+(row%2)*step;}
            else {y+=row*step;if(row==5)y+=line;}
            return ImVec2{w->DC.CursorStartPos.x+60,y};
        });
    }
    static void characterClick(EditorApp &app,int panel,int row){click(app,characterPoint(app,panel,row));}
    static void characterNumber(EditorApp &app,int panel,int row,const char *text){
        const auto p=characterPoint(app,panel,row);auto &io=ImGui::GetIO();io.AddKeyEvent(ImGuiMod_Ctrl,true);frame(app,p);frame(app,p,true);frame(app,p);io.AddKeyEvent(ImGuiMod_Ctrl,false);frame(app,p);
        require(io.WantTextInput,"Campo de personagem nao recebeu foco.");io.AddInputCharactersUTF8(text);frame(app,p);pressKey(app,ImGuiKey_Enter,false,false,p);frame(app);
    }
    static void characterCombo(EditorApp &app,int panel,int row,int choice){
        characterClick(app,panel,row);const auto &stack=ImGui::GetCurrentContext()->OpenPopupStack;require(!stack.empty()&&stack.back().Window,"Lista de personagem nao abriu.");const auto *w=stack.back().Window;
        click(app,{w->DC.CursorStartPos.x+60,w->DC.CursorStartPos.y+choice*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
    }
    static std::string createUiMaterial(EditorApp &app) {
        materialClick(app,MaterialWidget::Create);
        const auto &o = app.document_.objects[engine::SceneGraph(app.document_).index(app.selection_.active())];
        const auto *binding = engine::materialBinding(o,0);
        require(binding != nullptr,"Criar material pelo inspetor falhou.");
        return binding->material;
    }
    static void assignUiMaterial(EditorApp &app, int row = 1) {
        materialClick(app,MaterialWidget::Assign);
        const auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window,"Lista de materiais nao abriu.");
        const auto *w = stack.back().Window;
        click(app,{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+row*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
    }
    static engine::MaterialValues objectMaterial(EditorApp &app,const std::string &id) {
        const auto &o=app.document_.objects[engine::SceneGraph(app.document_).index(id)];
        const auto *b=engine::materialBinding(o,0);
        require(b!=nullptr,"Objeto sem material.");
        return engine::effectiveMaterial(app.document_,*b);
    }
    static fs::path textureFixture(const fs::path &folder) {
        fs::create_directories(folder);
        const auto file=folder/"Textura.png";
        auto image=GenImageChecked(32,32,8,8,Color{185,130,75,255},Color{65,105,125,255});
        require(ExportImage(image,file.u8string().c_str()),"Textura de teste nao exportada."); UnloadImage(image);
        return file;
    }
    static void parentChoice(EditorApp &app, int row) {
        app.layout_.inspectorTab=0;
        click(app, inspectorPoint(app,[&]{
            const auto *w = child("HierarquiaObjetos");
            return ImVec2{w->DC.CursorStartPos.x + 50,
                    w->DC.CursorStartPos.y + ImGui::GetTextLineHeightWithSpacing() +
                        2 * ImGui::GetFrameHeightWithSpacing() + ImGui::GetFrameHeight() * .5f};
        }));
        const auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window, "Seletor de pai nao abriu.");
        const auto *popup = stack.back().Window;
        click(app, {popup->DC.CursorStartPos.x + 45, popup->DC.CursorStartPos.y +
                                                         row * ImGui::GetTextLineHeightWithSpacing() +
                                                         ImGui::GetTextLineHeight() * .5f});
    }
    static void pressKey(EditorApp &app, ImGuiKey key, bool ctrl = false, bool shift = false,
                         ImVec2 mouse = {-100, -100}) {
        auto &io = ImGui::GetIO();
        if (ctrl)
            io.AddKeyEvent(ImGuiMod_Ctrl, true);
        if (shift)
            io.AddKeyEvent(ImGuiMod_Shift, true);
        io.AddKeyEvent(key, true);
        frame(app, mouse);
        io.AddKeyEvent(key, false);
        if (ctrl)
            io.AddKeyEvent(ImGuiMod_Ctrl, false);
        if (shift)
            io.AddKeyEvent(ImGuiMod_Shift, false);
        frame(app, mouse);
    }
    static void resizeGrip(EditorApp &app, const char *name, ImVec2 delta) {
        frame(app);
        const auto *w = ImGui::FindWindowByName(name);
        require(w && w->Active, "Divisoria nao desenhada.");
        const ImVec2 p{w->Pos.x + w->Size.x * .5f, w->Pos.y + w->Size.y * .5f};
        frame(app, p, false);
        frame(app, p, true);
        frame(app, {p.x + delta.x, p.y + delta.y}, true);
        frame(app, {p.x + delta.x, p.y + delta.y}, false);
        frame(app);
    }
    static ImVec2 messagesSearchPoint() {
        const auto *w = ImGui::FindWindowByName("Projeto | Recursos");
        const auto &style = ImGui::GetStyle();
        float x = w->DC.CursorStartPos.x;
        for (const char *label : {"Info", "Avisos", "Erros"})
            x += ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(label).x +
                 style.ItemSpacing.x;
        return {x + 100,
                w->DC.CursorStartPos.y + ImGui::GetFrameHeightWithSpacing() + ImGui::GetFrameHeight() * .5f};
    }
    static void restoreByMenu(EditorApp &app) {
        const auto *header = ImGui::FindWindowByName("First Engine | Editor");
        const auto &style = ImGui::GetStyle();
        float x = header->DC.CursorStartPos.x;
        for (const char *label : {"Projeto", "Cena", "Editar", "Adicionar"})
            x += ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        click(app, {x + 25, header->DC.CursorStartPos.y + ImGui::GetFrameHeight() * .5f});
        auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window, "Menu Interface nao abriu.");
        const auto *popup = stack.back().Window;
        click(app, {popup->DC.CursorStartPos.x + 60, popup->DC.CursorStartPos.y +
                                                         ImGui::GetTextLineHeightWithSpacing() +
                                                         ImGui::GetTextLineHeight() * .5f});
    }
    static void homeAction(EditorApp &app, int index) {
        frame(app);
        frame(app);
        const auto *w = child("AcoesInicio");
        float y = w->DC.CursorStartPos.y;
        const char *descriptions[]{"Escolha o nome e o local. Uma nova pasta sera criada com a cena inicial.",
                                   "Selecione o arquivo .engine.json de um projeto existente.",
                                   "Experimente a clareira criada no Blender."};
        for (int n = 0; n < index; ++n)
            y += 38 + ImGui::GetStyle().ItemSpacing.y * 3 +
                 ImGui::CalcTextSize(descriptions[n], nullptr, false, w->WorkRect.GetWidth()).y;
        click(app, {w->DC.CursorStartPos.x + 70, y + 19});
    }
    static void recentButton(EditorApp &app, bool remove) {
        frame(app);
        frame(app);
        const auto *w = child("ListaRecentes");
        require(!app.recents_.entries.empty(), "Nenhuma entrada recente.");
        const auto &entry = app.recents_.entries.front();
        const float pathHeight =
            ImGui::CalcTextSize(entry.file.u8string().c_str(), nullptr, false, w->WorkRect.GetWidth()).y;
        const float y = w->DC.CursorStartPos.y + 2 * ImGui::GetTextLineHeightWithSpacing() + pathHeight +
                        ImGui::GetStyle().ItemSpacing.y + ImGui::GetFrameHeight() * .5f;
        const float x = w->DC.CursorStartPos.x +
                        (remove ? ImGui::CalcTextSize("Abrir").x + 2 * ImGui::GetStyle().FramePadding.x +
                                      ImGui::GetStyle().ItemSpacing.x + 50
                                : 20);
        click(app, {x, y});
    }
    static void openHomeByMenu(EditorApp &app) {
        frame(app);
        const auto *header = ImGui::FindWindowByName("First Engine | Editor");
        click(app, {header->DC.CursorStartPos.x + 25,
                    header->DC.CursorStartPos.y + ImGui::GetFrameHeight() * .5f});
        auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window, "Menu Projeto nao abriu.");
        const auto *popup = stack.back().Window;
        click(app, {popup->DC.CursorStartPos.x + 80,
                    popup->DC.CursorStartPos.y + ImGui::GetTextLineHeight() * .5f});
    }
    static void homeBottomButton(EditorApp &app, bool quit) {
        frame(app);
        frame(app);
        const auto *w = child("AcoesInicio");
        const float text =
            ImGui::CalcTextSize(("Em edicao: " + app.document_.name + (app.dirty_ ? " *" : "")).c_str(),
                                nullptr, false, w->Size.x)
                .y;
        const auto &style = ImGui::GetStyle();
        float y = w->Pos.y + w->Size.y + style.ItemSpacing.y * 2 + 1 + text + style.ItemSpacing.y;
        if (quit)
            y += 38 + style.ItemSpacing.y * 2;
        click(app, {w->Pos.x + 70, y + (quit ? 16 : 19)});
    }
    static std::string fileText(const fs::path &path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), {}};
    }
    static void recoveryButton(EditorApp &app, int index) {
        frame(app);
        frame(app);
        const auto *window = [&]() -> ImGuiWindow * {
            try {
                return child("CopiasRecuperacao");
            } catch (const std::exception &) {
                throw std::runtime_error(
                    "Dialogo de recuperacao ausente: open=" + std::to_string(app.recoveryOpen_) +
                    " pending=" + std::to_string(int(app.pending_)) + " rows=" +
                    std::to_string(app.recoveryList_.entries.size()) + " error=" + app.recoveryError_);
            }
        }();
        const auto &style = ImGui::GetStyle();
        const char *labels[]{"Restaurar copia", "Ignorar copia", "Agora nao"};
        float x = window->Pos.x;
        for (int n = 0; n < index; ++n)
            x += ImGui::CalcTextSize(labels[n]).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        x += ImGui::CalcTextSize(labels[index]).x * .5f + style.FramePadding.x;
        const float y = window->Pos.y + window->Size.y + style.ItemSpacing.y +
                        ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFrameHeight() * .5f;
        click(app, {x, y});
    }
    static void checkpointByMenu(EditorApp &app) {
        frame(app);
        const auto *header = ImGui::FindWindowByName("First Engine | Editor");
        const auto &style = ImGui::GetStyle();
        float x = header->DC.CursorStartPos.x;
        for (const char *label : {"Projeto", "Cena", "Editar", "Adicionar"})
            x += ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
        click(app, {x + 25, header->DC.CursorStartPos.y + ImGui::GetFrameHeight() * .5f});
        auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
        require(!stack.empty() && stack.back().Window, "Menu Interface nao abriu.");
        const auto *popup = stack.back().Window;
        click(app, {popup->DC.CursorStartPos.x + 80, popup->DC.CursorMaxPos.y -
                                                         ImGui::GetTextLineHeightWithSpacing() -
                                                         ImGui::GetTextLineHeight() * .5f});
    }
    static void openAudioPanel(EditorApp &app) {
        app.layout_.inspectorTab = 4;
        app.selection_.clear();frame(app);
        auto *w=ImGui::FindWindowByName("Propriedades");w->StateStorage.SetInt(w->GetID("Audio"),1);
        for(int i=0;i<4;++i)frame(app);
    }
    static ImVec2 audioConfigurePoint(EditorApp &app) {
        return inspectorPoint(app,[&]{const auto *c=child("AudioCena");
            const float h=ImGui::CalcTextSize("WAV PCM16, mono/estereo, 8-96 kHz, ate 30 s e 16 MiB. Sons sao copiados para o projeto; a previa so toca ao clicar em Ouvir.",nullptr,false,c->WorkRect.GetWidth()).y;
            return ImVec2{c->DC.CursorStartPos.x+70,c->DC.CursorStartPos.y+h+ImGui::GetStyle().ItemSpacing.y+ImGui::GetFrameHeight()*.5f};});
    }
    static ImVec2 audioCreatePoint(EditorApp &app) {
        return inspectorPoint(app,[&]{const auto *c=child("AudioCena");
            const float h=ImGui::CalcTextSize("Selecione a fonte para escolher o WAV e ajustar posicao/alcance. O ouvinte acompanha a camera do jogo. F4 abre volume no jogo exportado.",nullptr,false,c->WorkRect.GetWidth()).y;
            return ImVec2{c->DC.CursorStartPos.x+70,c->DC.CursorMaxPos.y-h-ImGui::GetStyle().ItemSpacing.y-ImGui::GetFrameHeight()*.5f};});
    }
    static ImVec2 audioImportPoint(EditorApp &app, int button=0) {
        app.layout_.inspectorTab = 0;
        return inspectorPoint(app,[&]{const auto *c=child("FonteSonoraObjeto");const auto &st=ImGui::GetStyle();
            const float h=ImGui::GetFontSize()+st.SeparatorTextPadding.y*2+ImGui::GetFrameHeight()*2+ImGui::GetTextLineHeight()+st.ItemSpacing.y*4;
            const float x=button==0?40:button==1?ImGui::CalcTextSize("Importar WAV").x+2*st.FramePadding.x+st.ItemSpacing.x+20:ImGui::CalcTextSize("Importar WAV").x+ImGui::CalcTextSize("Ouvir").x+4*st.FramePadding.x+2*st.ItemSpacing.x+20;
            return ImVec2{c->DC.CursorStartPos.x+x,c->DC.CursorStartPos.y+h+ImGui::GetFrameHeight()*.5f};});
    }
    static int run(const fs::path &folder, const fs::path &qa) {
        auto project = engine::createProject(folder / "Projeto", "Integracao");
        EditorApp app(project.file, folder / "editor-layout.json");
        frame(app);
        std::optional<engine::LibraryModel> importedUI;
        const auto sourceUI = folder / "Origem/Pedra.GLB";
        const std::vector<std::pair<std::string, std::function<void()>>> cases{
            {"F3-T07 previa Blender cancelar aplicar e desfazer", [&] {
                const auto fixture = engine::createProject(folder / "PreviaBlender", "Previa");
                EditorApp current(fixture.file, folder / "previa-layout.json");
                auto incoming = current.document_;
                auto duplicate = incoming.objects.back();
                duplicate.id = engine::newSceneId();
                incoming.objects.push_back(duplicate);
                const auto source = fixture.file.parent_path() / "origem.scene.json";
                incoming.save(source);
                current.document_.source = source;
                const auto initial = current.document_.objects.size();
                const auto open = [&] {
                    frame(current);
                    BeginDrawing();
                    ImGui::NewFrame();
                    ImGui::Begin("First Engine | Editor");
                    current.blenderPreview(true);
                    ImGui::End();
                    rlImGuiEnd();
                    EndDrawing();
                    frame(current);
                    auto *modal = ImGui::FindWindowByName("Previa de reimportacao Blender");
                    require(modal && modal->Active && current.document_.objects.size()==initial &&
                            !current.blenderDifferences_.empty(), "Previa modificou a cena ou nao abriu.");
                    return modal;
                };
                auto *modal = open();
                const float y = modal->DC.CursorMaxPos.y - ImGui::GetFrameHeight()*.5f;
                click(current, {modal->DC.CursorStartPos.x + ImGui::CalcTextSize("Aplicar").x +
                     2*ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x + 12, y});
                require(current.edits_.undoCount()==0 && current.document_.objects.size()==initial,
                        "Cancelar alterou cena ou historico.");
                modal = open();
                click(current, {modal->DC.CursorStartPos.x+12, modal->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f});
                require(current.document_.objects.size()==initial+1 && current.edits_.undoCount()==1,
                        "Aplicar nao confirmou a duplicata.");
                current.undo(false);
                require(current.document_.objects.size()==initial, "Desfazer perdeu a cena anterior.");
            }},
            {"F3-T05 ensaio de autoria", [&] {
                 const auto fixture = engine::createProject(folder / "Autoria", "Autoria");
                 EditorApp current(fixture.file, folder / "autoria-layout.json");
                 frame(current);
                 const auto source = folder / "Amostra.glb";
                 fs::copy_file(current.document_.assets.at(0).file, source);
                 const double begin = GetTime();
                 destinations.push_back(source);
                 importButton(current);
                 const double imported = GetTime();
                 current.camera_ = {{0,15,0},{0,0,0},{0,0,-1},16,CAMERA_ORTHOGRAPHIC};
                 frame(current);
                 const Vector3 ground{3,0,0};
                 const auto count = current.document_.objects.size();
                 dragStart(current, "Amostra-");
                 dragOver(current, ground);
                 releaseAt(current, ground);
                 require(current.document_.objects.size() == count + 1, "Drop nao criou instancia.");
                 const double placed = GetTime();
                 current.layout_.switchTo(Workspace::Materials);
                 frame(current);
                 createUiMaterial(current);
                 const double edited = GetTime();
                 current.layout_.switchTo(Workspace::Test);
                 frame(current);
                 current.play();
                 require(current.simulation_.active(), "Teste da cena nao iniciou.");
                 frame(current);
                 current.stop();
                 std::cout << "F3-T05 autoria (ms): importar=" << (imported-begin)*1000
                           << " posicionar=" << (placed-imported)*1000 << " editar=" << (edited-placed)*1000
                           << " testar=" << (GetTime()-edited)*1000 << std::endl;
             }},
            {"cancelar Nova cena preserva a cena aberta",
             [&] {
                 const auto path = app.path_;
                 const auto name = app.document_.name;
                 app.execute(EditorApp::Action::New);
                 frame(app);
                 frame(app);
                 dialogButton(app, false);
                 require(app.path_ == path && app.document_.name == name && !app.dirty_ &&
                             app.sceneDialog_ == EditorApp::SceneDialog::None,
                         "Cancelar trocou a cena.");
             }},
            {"confirmar Nova cena usa nome legivel e permanece sem arquivo",
             [&] {
                 app.execute(EditorApp::Action::New);
                 frame(app);
                 frame(app);
                 name(app, "Floresta");
                 dialogButton(app, true);
                 require(app.document_.name == "Floresta" && app.path_.filename() == "Floresta.scene.json" &&
                             app.sceneNeedsLocation_ && app.dirty_ && !fs::exists(app.path_) &&
                             app.sceneDialog_ == EditorApp::SceneDialog::None,
                         "Criacao ignorou nome ou gravou antes do primeiro Salvar.");
             }},
            {"primeiro Salvar cancelado pede destino novamente sem perder edicoes",
             [&] {
                 const auto path = app.path_;
                 app.document_.spawn.x = 3;
                 destinations.push_back({});
                 require(!app.save(false) && app.sceneNeedsLocation_ && app.dirty_ && app.path_ == path &&
                             !fs::exists(path) && app.document_.spawn.x == 3,
                         "Cancelar primeiro Salvar gravou ou perdeu cena.");
                 require(suggestions.back().filename() == "Floresta.scene.json",
                         "Sugestao nao usa nome da cena.");
                 const auto chosen = project.file.parent_path() / "Scenes/Floresta.scene.json";
                 destinations.push_back(chosen);
                 require(app.save(false) && !app.sceneNeedsLocation_ && !app.dirty_ && app.path_ == chosen,
                         "Segundo Salvar nao concluiu.");
                 require(engine::SceneDocument::load(chosen).spawn.x == 3, "Edicao pendente nao foi salva.");
                 const auto count = suggestions.size();
                 require(app.save(false) && suggestions.size() == count, "Salvar novamente pediu destino.");
             }},
            {"Renomear pela interface atualiza arquivo nome e cena inicial",
             [&] {
                 app.project_->startScene = app.path_;
                 app.project_->save();
                 app.projectRevision_ = fileRevision(app.project_->file);
                 const auto old = app.path_;
                 app.beginSceneDialog(EditorApp::SceneDialog::Rename);
                 frame(app);
                 frame(app);
                 name(app, "Bosque");
                 dialogButton(app, true);
                 const auto reopened = engine::ProjectDocument::load(project.file);
                 require(app.path_.filename() == "Bosque.scene.json" && app.document_.name == "Bosque" &&
                             !fs::exists(old) && reopened.startScene == app.path_ && !app.dirty_ &&
                             engine::SceneDocument::load(app.path_).name == "Bosque",
                         "Renomeacao da interface nao persistiu.");
                 require(app.browser_.find("Scenes/Bosque.scene.json") &&
                             !app.browser_.find("Scenes/Floresta.scene.json"),
                         "Biblioteca nao atualizou a renomeacao.");
             }},
            {"T06 renomear acima do limite pela interface preserva cena projeto e recuperacao", [&] {
                 const auto p = engine::createProject(folder / "RenameLimit", "Limite");
                 EditorApp current(p.file, folder / "rename-limit/layout.json");
                 frame(current);
                 current.document_.spawn.x = 12;
                 current.dirty_ = true;
                 current.checkpointRecovery();
                 require(current.recovery_ && fs::exists(current.recovery_->file()),
                         "Fixture nao preparou recuperacao.");
                 const auto recovery = fileRevision(current.recovery_->file());
                 const auto oldScene = fileRevision(p.startScene), oldProject = fileRevision(p.file);
                 current.document_ = test::largePrefabScene(p.file.parent_path() / "Assets/Prefabs/Limite");
                 current.selection_.clear();
                 current.renderer_.load(current.document_);
                 current.beginSceneDialog(EditorApp::SceneDialog::Rename);
                 frame(current);
                 frame(current);
                 name(current, "Destino");
                 dialogButton(current, true);
                 require(current.sceneDialog_ == EditorApp::SceneDialog::Rename && current.dirty_ &&
                             current.path_ == p.startScene && current.project_->startScene == p.startScene &&
                             fileRevision(p.startScene) == oldScene && fileRevision(p.file) == oldProject &&
                             fileRevision(current.recovery_->file()) == recovery &&
                             current.document_.objects.size() == 8500 &&
                             current.status_.find("16 MiB") != std::string::npos &&
                             !fs::exists(p.startScene.parent_path() / "Destino.scene.json"),
                         "Renomeacao ilegivel alterou estado, originais ou copia anterior.");
             }},
            {"T06 instanciar prefab acima do limite recusa sem alterar cena ou historico", [&] {
                 const auto p = engine::createProject(folder / "InstanceLimit", "Limite");
                 const auto oversized = test::largePrefabScene(p.file.parent_path() / "Assets/Prefabs/Limite");
                 EditorApp current(p.file, folder / "instance-limit/layout.json");
                 frame(current);
                 const auto count = current.document_.objects.size(), history = current.edits_.undoCount();
                 current.addPrefabToScene(oversized.prefabs.front().file);
                 require(current.document_.objects.size() == count && current.edits_.undoCount() == history &&
                             current.document_.prefabs.empty() && !current.dirty_ &&
                             current.status_.find("16 MiB") != std::string::npos,
                         "Insercao acima do limite deixou uma edicao impossivel de salvar.");
             }},
            {"nome ocupado desativa confirmacao e permite cancelar",
             [&] {
                 const auto old = app.path_;
                 app.beginSceneDialog(EditorApp::SceneDialog::Rename);
                 frame(app);
                 frame(app);
                 name(app, "Inicial");
                 dialogButton(app, true);
                 require(app.sceneDialog_ == EditorApp::SceneDialog::Rename && app.path_ == old &&
                             !app.sceneNameError_.empty(),
                         "Nome ocupado confirmou a renomeacao.");
                 dialogButton(app, false);
                 require(app.sceneDialog_ == EditorApp::SceneDialog::None && fs::exists(old),
                         "Cancelar conflito alterou a cena.");
             }},
            {"duplo clique na biblioteca abre cena em subpasta",
             [&] {
                 auto scene = app.document_;
                 scene.name = "Lago";
                 const auto file = project.file.parent_path() / "Scenes/Areas/Lago.json";
                 scene.save(file);
                 app.browserRefresh_ = true;
                 frame(app);
                 search(app, "Lago");
                 require(app.browser_.visible("Lago", ResourceFilter::All).size() == 1,
                         "Busca nao isolou a cena.");
                 clickResource(app, true);
                 require(app.path_ == file && app.document_.name == "Lago" && !app.dirty_,
                         "Duplo clique nao abriu a cena.");
             }},
            {"cancelar abertura pela biblioteca preserva edicoes pendentes",
             [&] {
                 const auto old = app.path_;
                 app.document_.spawn.x = 41;
                 app.dirty_ = true;
                 search(app, "Bosque");
                 clickResource(app, true);
                 require(app.pending_ == EditorApp::Action::OpenSelected && app.path_ == old,
                         "Biblioteca descartou alteracoes sem perguntar.");
                 pendingButton(app, 2);
                 require(app.pending_ == EditorApp::Action::None && app.path_ == old &&
                             app.document_.spawn.x == 41 && app.dirty_,
                         "Cancelar perdeu edicoes.");
             }},
            {"salvar e continuar abre destino e persiste a cena anterior",
             [&] {
                 const auto old = app.path_;
                 clickResource(app, true);
                 require(app.pending_ == EditorApp::Action::OpenSelected, "Abertura nao pediu salvamento.");
                 pendingButton(app, 0);
                 require(app.document_.name == "Bosque" && !app.dirty_ &&
                             app.pending_ == EditorApp::Action::None &&
                             engine::SceneDocument::load(old).spawn.x == 41,
                         "Salvar e continuar perdeu dados ou destino.");
             }},
            {"descartar na abertura nao grava as edicoes da cena anterior",
             [&] {
                 const auto old = app.path_;
                 app.document_.spawn.x = 66;
                 app.dirty_ = true;
                 search(app, "Lago");
                 clickResource(app, true);
                 require(app.pending_ == EditorApp::Action::OpenSelected, "Abertura nao pediu decisao.");
                 pendingButton(app, 1);
                 require(app.document_.name == "Lago" && !app.dirty_ &&
                             engine::SceneDocument::load(old).spawn.x != 66,
                         "Descartar gravou as edicoes anteriores.");
             }},
            {"selecionar e verificar modelo da biblioteca nao altera a cena",
             [&] {
                 const auto file = project.file.parent_path() / "Assets/Reserva/Granito.glb";
                 fs::create_directories(file.parent_path());
                 fs::copy_file(app.document_.assets[0].file, file);
                 const auto old = app.path_;
                 const auto count = app.document_.objects.size();
                 app.browserRefresh_ = true;
                 frame(app);
                 search(app, "Granito");
                 clickResource(app, false);
                 require(app.browserSelection_ == "Assets/Reserva/Granito.glb" && app.path_ == old &&
                             app.document_.objects.size() == count && !app.dirty_,
                         "Selecionar modelo o inseriu na cena.");
                 auto *window = child("InformacoesProjeto");
                 const ImVec2 point{window->Pos.x + window->WindowPadding.x + 50,
                                    window->Pos.y + window->WindowPadding.y +
                                        4 * ImGui::GetTextLineHeightWithSpacing() +
                                        ImGui::GetFrameHeight() * .5f};
                 frame(app, point, false);
                 frame(app, point, true);
                 frame(app, point, false);
                 frame(app);
                 require(app.browserBounds_.has_value() && app.browserDetails_.error.empty(),
                         "Modelo nao foi verificado.");
                 require(app.document_.objects.size() == count && !app.dirty_,
                         "Verificar modelo alterou a cena.");
             }},
            {"cancelar Importar GLB nao altera biblioteca nem cena",
             [&] {
                 const auto old = app.path_;
                 const auto objects = app.document_.objects.size();
                 destinations.push_back({});
                 importButton(app);
                 require(!chooserKinds.empty() && chooserKinds.back() == FileKind::Model &&
                             !chooserSaving.back(),
                         "Importar nao abriu seletor de modelo.");
                 require(app.path_ == old && app.document_.objects.size() == objects && !app.dirty_ &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().empty(),
                         "Cancelar importacao alterou dados.");
             }},
            {"Importar GLB registra modelo na biblioteca sem criar objeto",
             [&] {
                 fs::create_directories(sourceUI.parent_path());
                 fs::copy_file(app.document_.assets[0].file, sourceUI);
                 const auto objects = app.document_.objects.size(), assets = app.document_.assets.size();
                 destinations.push_back(sourceUI);
                 importButton(app);
                 const auto library = engine::AssetLibrary::open(project.file.parent_path());
                 require(library.models().size() == 1, "Botao nao registrou modelo.");
                 importedUI = library.models()[0];
                 require(app.document_.objects.size() == objects && app.document_.assets.size() == assets &&
                             !app.dirty_ && app.browserModel_ && app.browserModel_->id == importedUI->id &&
                             fs::exists(importedUI->file),
                         "Importar criou objeto ou nao selecionou o recurso registrado.");
             }},
            {"Adicionar a cena reutiliza recurso e permite desfazer refazer",
             [&] {
                 require(importedUI.has_value(), "Importacao anterior falhou.");
                 const auto objects = app.document_.objects.size(), assets = app.document_.assets.size();
                 addModelButton(app);
                 addModelButton(app);
                 require(app.document_.objects.size() == objects + 2 &&
                             app.document_.assets.size() == assets + 1 && app.dirty_,
                         "Adicionar duplicou recurso ou nao criou instancias.");
                 require(app.document_.objects.back().asset == importedUI->id,
                         "Objeto nao usa ID registrado.");
                 app.undo(false);
                 app.undo(false);
                 require(app.document_.objects.size() == objects && app.document_.assets.size() == assets,
                         "Desfazer nao restaurou cena.");
                 app.undo(true);
                 app.undo(true);
                 require(app.document_.objects.size() == objects + 2 &&
                             app.document_.assets.size() == assets + 1,
                         "Refazer perdeu referencias.");
             }},
            {"reabrir projeto reutiliza modelo sem origem externa ou seletor",
             [&] {
                 require(app.save(false), "Cena com instancias nao salvou.");
                 fs::remove(sourceUI);
                 const auto prompts = suggestions.size();
                 app.openProject(project.file);
                 frame(app);
                 app.selectProjectEntry(importedUI->file.lexically_relative(app.browser_.root()));
                 frame(app);
                 const auto count = app.document_.objects.size();
                 addModelButton(app);
                 require(app.document_.objects.size() == count + 1 &&
                             app.document_.objects.back().asset == importedUI->id &&
                             suggestions.size() == prompts &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().size() == 1,
                         "Reabrir exigiu reimportacao ou mudou identidade.");
                 require(app.save(false), "Reutilizacao nao salvou.");
             }},
            {"importador anterior de projeto usa o mesmo registro",
             [&] {
                 const auto alias = folder / "OutraOrigem/Pedra.glb";
                 fs::create_directories(alias.parent_path());
                 fs::copy_file(importedUI->file, alias);
                 const auto count = app.document_.objects.size();
                 app.open(alias);
                 require(app.document_.objects.size() == count + 1 &&
                             app.document_.objects.back().asset == importedUI->id &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().size() == 1,
                         "Importacao anterior duplicou registro.");
                 require(app.save(false), "Importacao anterior nao salvou.");
             }},
            {"modelo invalido pelo seletor preserva biblioteca e cena",
             [&] {
                 const auto bad = folder / "ruim.glb";
                 {
                     std::ofstream out(bad);
                     out << "invalido";
                 }
                 const auto count = app.document_.objects.size(), assets = app.document_.assets.size();
                 destinations.push_back(bad);
                 importButton(app);
                 require(app.document_.objects.size() == count && app.document_.assets.size() == assets &&
                             !app.dirty_ &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().size() == 1 &&
                             app.status_.find("Importacao nao concluida") != std::string::npos,
                         "Falha publicou dados ou nao exibiu erro.");
             }},
            {"arrasto cancelado por Esc nao modifica cena biblioteca ou historico",
             [&] {
                 const auto objects = app.document_.objects.size(), history = app.edits_.undoCount();
                 const auto modelCount =
                     engine::AssetLibrary::open(project.file.parent_path()).models().size();
                 dragStart(app, "Granito");
                 dragOver(app, {0, 0, 0});
                 require(app.modelDrag_->placement && app.document_.objects.size() == objects && !app.dirty_,
                         "Previa modifica a cena ou nao encontra apoio.");
                 ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, true);
                 frame(app);
                 ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape, false);
                 frame(app);
                 require(!app.modelDrag_ && app.document_.objects.size() == objects && !app.dirty_ &&
                             app.edits_.undoCount() == history &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().size() ==
                                 modelCount,
                         "Esc publicou recurso ou criou historico.");
             }},
            {"soltar modelo fora da visao cancela sem alteracoes",
             [&] {
                 const auto objects = app.document_.objects.size();
                 dragStart(app, "Granito");
                 frame(app, {20, 120}, true);
                 frame(app, {20, 120}, false);
                 frame(app);
                 require(!app.modelDrag_ && app.document_.objects.size() == objects && !app.dirty_,
                         "Soltar fora inseriu modelo.");
             }},
            {"perda de foco cancela previa e nao insere ao voltar",
             [&] {
                 const auto objects = app.document_.objects.size();
                 dragStart(app, "Granito");
                 dragOver(app, {0, 0, 0});
                 ImGui::GetIO().AddFocusEvent(false);
                 frame(app);
                 ImGui::GetIO().AddFocusEvent(true);
                 frame(app);
                 require(!app.modelDrag_ && app.document_.objects.size() == objects && !app.dirty_,
                         "Voltar do foco perdido inseriu modelo.");
             }},
            {"apoio usa triangulos transformados e ignora decoracao sem colisao",
             [&] {
                 auto support = app.document_;
                 support.objects.resize(1);
                 auto &ramp = support.objects[0];
                 ramp.position = {0, 0, 0};
                 ramp.scale = {4, .5f, 4};
                 ramp.rotation = QuaternionFromEuler(0, 0, 30 * DEG2RAD);
                 ramp.collision = true;
                 app.renderer_.load(support);
                 const auto hit = app.renderer_.raycast(support, {{0, 10, 0}, {0, -1, 0}});
                 require(hit.hit && std::abs(hit.point.y - .25f / std::cos(30 * DEG2RAD)) < .001f &&
                             hit.normal.y > .8f,
                         "Apoio seguiu caixa envolvente em vez da malha.");
                 ramp.collision = false;
                 require(!app.renderer_.raycast(support, {{0, 10, 0}, {0, -1, 0}}).hit,
                         "Decoracao virou apoio.");
                 app.renderer_.load(app.document_);
             }},
            {"arrastar tres instancias confirma posicoes apoio e recurso compartilhado",
             [&] {
                 // Start with a clean scene and one platform. Use top orthographic
                 // view so projection and placement can be checked independently.
                 app.document_ = engine::SceneDocument::load(project.startScene);
                 app.document_.objects.resize(1);
                 app.document_.assets.resize(1);
                 auto platform = app.document_.objects[0];
                 platform.id = engine::newSceneId();
                 platform.position = {0, 1, 0};
                 platform.scale = {2, 2, 2};
                 app.document_.objects.push_back(platform);
                 app.renderer_.load(app.document_);
                 app.resetHistory();
                 app.camera_ = {{0, 15, 0}, {0, 0, 0}, {0, 0, -1}, 16, CAMERA_ORTHOGRAPHIC};
                 frame(app);
                 const auto objects = app.document_.objects.size(), assets = app.document_.assets.size();
                 for (const auto p : {Vector3{-3, 0, 0}, Vector3{0, 2, 0}, Vector3{3, 0, 0}}) {
                     dragStart(app, "Pedra-");
                     dragOver(app, p);
                     require(app.modelDrag_->placement.has_value(), "Nao ha previa valida sobre apoio.");
                     const auto preview = app.modelDrag_->placement->position;
                     if (!qa.empty())
                         TakeScreenshot((qa / fs::u8path("preview-" + std::to_string(int(p.x)) + ".png"))
                                            .u8string()
                                            .c_str());
                     releaseAt(app, p);
                     require(!app.modelDrag_ && app.document_.objects.back().asset == importedUI->id &&
                                 Vector3Distance(app.document_.objects.back().position, preview) < .001f &&
                                 Vector3Distance(preview, {p.x, p.y + .5f, p.z}) <
                                     2 * app.camera_.fovy / app.viewport_.texture.height,
                             "Drop diverge da previa ou do apoio.");
                 }
                 require(app.document_.objects.size() == objects + 3 &&
                             app.document_.assets.size() == assets + 1 && app.edits_.undoCount() == 3 && app.dirty_,
                         "Arrastos nao compartilham recurso/historico.");
             }},
            {"instancias arrastadas desfazem refazem salvam reabrem e exportam",
             [&] {
                 const auto objects = app.document_.objects;
                 for (int i = 0; i < 3; ++i)
                     app.undo(false);
                 require(app.document_.objects.size() + 3 == objects.size(),
                         "Desfazer nao remove tres insercoes.");
                 for (int i = 0; i < 3; ++i)
                     app.undo(true);
                 require(app.document_.objects.size() == objects.size(), "Refazer nao recuperou insercoes.");
                 for (std::size_t i = 0; i < objects.size(); ++i)
                     require(app.document_.objects[i].id == objects[i].id &&
                                 Vector3Distance(app.document_.objects[i].position, objects[i].position) <
                                     .001f,
                             "Refazer mudou identidade/posicao.");
                 require(app.save(false), "Salvar arrastos falhou.");
                 app.project_->startScene = app.path_;
                 app.project_->save();
                 app.projectRevision_ = fileRevision(app.project_->file);
                 app.openProject(project.file);
                 if (!qa.empty()) {
                     const auto example =
                         engine::createProject(qa / "Projeto", "T03 - Insercoes verificadas");
                     engine::savePortableScene(app.document_, example.startScene);
                 }
                 require(app.document_.objects.size() == objects.size(), "Reabrir perdeu instancias.");
                 const auto runtime = folder / "Runtime.exe";
                 {
                     std::ofstream out(runtime);
                     out << "runtime fixture";
                 }
                 prepareRuntimeFixture(runtime);
                 engine::exportProject(*app.project_, runtime, folder / "ExportadoDrag");
                 const auto exported = engine::ProjectDocument::load(folder / "ExportadoDrag/game.json");
                 const auto scene = engine::SceneDocument::load(exported.startScene);
                 require(scene.objects.size() == objects.size() && scene.asset(importedUI->id),
                         "Exportacao perdeu instancias ou recurso.");
                 for (std::size_t i = 0; i < objects.size(); ++i)
                     require(Vector3Distance(scene.objects[i].position, objects[i].position) < .001f,
                             "Exportacao mudou posicoes.");
                 frame(app);
             }},
            {"perspectiva insere no plano virtual e rejeita soltar no ceu",
             [&] {
                 const auto before = app.document_;
                 for (auto &object : app.document_.objects)
                     object.collision = false;
                 app.renderer_.load(app.document_);
                 app.camera_ = {{9, 7, 12}, {0, .8f, 0}, {0, 1, 0}, 55, CAMERA_PERSPECTIVE};
                 frame(app);
                 const auto count = app.document_.objects.size();
                 dragStart(app, "Pedra-");
                 dragOver(app, {5, 0, 0});
                 require(app.modelDrag_->placement && !app.modelDrag_->placement->surface,
                         "Perspectiva nao encontra plano virtual.");
                 const auto preview = app.modelDrag_->placement->position;
                 if (!qa.empty())
                     TakeScreenshot((qa / "preview-perspectiva.png").u8string().c_str());
                 releaseAt(app, {5, 0, 0});
                 require(app.document_.objects.size() == count + 1 &&
                             Vector3Distance(app.document_.objects.back().position, preview) < .001f,
                         "Insercao em perspectiva diverge da previa.");
                 app.document_ = before;
                 app.renderer_.load(app.document_);
                 app.resetHistory();
                 frame(app);
                 dragStart(app, "Pedra-");
                 const auto *window = child("Visao 3D |");
                 const ImVec2 sky{window->Pos.x + window->Size.x * .5f,
                                  window->WorkRect.Max.y - app.viewport_.texture.height + 2};
                 frame(app, sky, true);
                 frame(app, sky, true);
                 require(!app.modelDrag_->placement, "Ceu virou apoio.");
                 frame(app, sky, false);
                 frame(app);
                 require(app.document_.objects.size() == count && !app.dirty_, "Drop no ceu alterou a cena.");
             }},
            {"modelo invalido arrastado mostra erro e preserva cena",
             [&] {
                 const auto bad = project.file.parent_path() / "Assets/Invalido.glb";
                 {
                     std::ofstream out(bad);
                     out << "invalido";
                 }
                 app.browserRefresh_ = true;
                 frame(app);
                 const auto objects = app.document_.objects.size();
                 dragStart(app, "Invalido.glb");
                 require(!app.modelDrag_->error.empty() && !app.modelDrag_->renderer,
                         "Modelo invalido nao gerou erro.");
                 dragOver(app, {0, 2, 0});
                 releaseAt(app, {0, 2, 0});
                 require(!app.modelDrag_ && app.document_.objects.size() == objects && !app.dirty_,
                         "Modelo invalido alterou cena.");
             }},
            {"alterar origem durante arrasto rejeita insercao sem perder a cena",
             [&] {
                 const auto file = project.file.parent_path() / "Assets/Reserva/Granito.glb";
                 std::ifstream input(file, std::ios::binary);
                 const std::string original{std::istreambuf_iterator<char>(input), {}};
                 input.close();
                 const auto objects = app.document_.objects.size();
                 dragStart(app, "Granito");
                 dragOver(app, {-3, 0, 0});
                 {
                     std::ofstream out(file, std::ios::binary);
                     out << "alterado";
                 }
                 releaseAt(app, {-3, 0, 0});
                 {
                     std::ofstream out(file, std::ios::binary);
                     out << original;
                 }
                 require(app.document_.objects.size() == objects && !app.dirty_ &&
                             app.status_.find("Insercao nao concluida") != std::string::npos,
                         "Origem alterada foi inserida.");
             }},
            {"GLB maiusculo da biblioteca arrasta e reutiliza o conteudo registrado",
             [&] {
                 const auto file = project.file.parent_path() / "Assets/Maiuscula.GLB";
                 fs::copy_file(importedUI->file, file);
                 app.browserRefresh_ = true;
                 frame(app);
                 const auto count = app.document_.objects.size();
                 dragStart(app, "Maiuscula.GLB");
                 require(app.modelDrag_->renderer && app.modelDrag_->error.empty(),
                         "Extensao GLB maiuscula falhou na previa.");
                 dragOver(app, {-5, 0, 0});
                 releaseAt(app, {-5, 0, 0});
                 require(app.document_.objects.size() == count + 1 &&
                             app.document_.objects.back().asset == importedUI->id &&
                             engine::AssetLibrary::open(project.file.parent_path()).models().size() == 1,
                         "GLB maiusculo duplicou recurso ou nao foi inserido.");
                 app.undo(false);
                 require(app.save(false), "Limpeza de teste nao salvou.");
             }},
            {"divisorias reais redimensionam e persistem sem alterar a cena",
             [&] {
                 app.layout_.messages = false;
                 app.revealMessages_ = false;
                 frame(app);
                 const auto objects = app.document_.objects.size(), history = app.edits_.undoCount();
                 const auto original = app.layout_;
                 resizeGrip(app, "##SceneSplitter", {0, 65});
                 resizeGrip(app, "##InspectorSplitter", {-45, 0});
                 resizeGrip(app, "##BottomSplitter", {0, -55});
                 auto *info = child("InformacoesProjeto");
                 const ImVec2 split{info->Pos.x - 3, info->Pos.y + info->Size.y * .5f};
                 frame(app, split, false);
                 frame(app, split, true);
                 frame(app, {split.x - 35, split.y}, true);
                 frame(app, {split.x - 35, split.y}, false);
                 frame(app);
                 const auto loaded = loadEditorLayout(app.layoutFile_);
                 require(app.layout_.outlinerHeight > original.outlinerHeight + 50 &&
                             app.layout_.inspectorWidth > original.inspectorWidth + 30 &&
                             app.layout_.bottomHeight > original.bottomHeight + 40 &&
                             app.layout_.infoFraction > original.infoFraction && loaded.warning.empty() &&
                             loaded.layout.outlinerHeight == app.layout_.outlinerHeight &&
                             loaded.layout.inspectorWidth == app.layout_.inspectorWidth &&
                             loaded.layout.bottomHeight == app.layout_.bottomHeight,
                         "Divisorias nao persistiram.");
                 require(!app.dirty_ && app.document_.objects.size() == objects &&
                             app.edits_.undoCount() == history,
                         "Redimensionar alterou cena ou historico.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "layout-personalizado.png").u8string().c_str());
             }},
            {"reabrir recupera layout e menu restaura padrao preservando edicoes",
             [&] {
                 {
                     EditorApp reopened(project.file, app.layoutFile_);
                     frame(reopened);
                     require(reopened.layout_.outlinerHeight == app.layout_.outlinerHeight &&
                                 reopened.geometry_.inspector.width == app.geometry_.inspector.width,
                             "Reabrir perdeu layout.");
                 }
                 frame(app);
                 const auto position = app.document_.spawn;
                 app.document_.spawn.x += 1;
                 app.dirty_ = true;
                 const auto edited = app.document_.spawn;
                 const auto history = app.edits_.undoCount();
                 restoreByMenu(app);
                 require(app.layout_.outlinerHeight == 250 && app.layout_.inspectorWidth == 330 &&
                             app.layout_.bottomHeight == 280 && app.dirty_ &&
                             Vector3Distance(app.document_.spawn, edited) < .001f &&
                             app.edits_.undoCount() == history &&
                             loadEditorLayout(app.layoutFile_).layout.outlinerHeight == 250,
                         "Restaurar layout afetou edicoes ou nao salvou.");
                 app.document_.spawn = position;
                 require(app.save(false), "Restauro do teste nao salvou.");
             }},
            {"erro de importacao abre diagnostico com caminho e permanece apos outra acao",
             [&] {
                 const auto bad = folder / "erro-diagnostico.glb";
                 {
                     std::ofstream out(bad);
                     out << "invalido";
                 }
                 destinations.push_back(bad);
                 importButton(app);
                 frame(app);
                 require(app.layout_.messages && app.messages_.errors() > 0 && app.selectedMessage_,
                         "Erro nao revelou mensagens.");
                 const auto id = app.selectedMessage_;
                 bool found = false;
                 for (const auto &e : app.messages_.entries())
                     if (e.id == id)
                         found = e.level == MessageLevel::Error &&
                                 e.context.find("erro-diagnostico.glb") != std::string::npos &&
                                 e.text.find("Importacao nao concluida") != std::string::npos &&
                                 e.text.find("invalido") != std::string::npos;
                 require(found, "Erro sem contexto/caminho.");
                 require(app.save(false), "Salvar apos erro falhou.");
                 frame(app);
                 require(app.selectedMessage_ == id && app.messages_.errors() > 0,
                         "Outra acao apagou diagnostico.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "diagnostico.png").u8string().c_str());
             }},
            {"filtros busca e limpar mensagens funcionam sem alterar a cena",
             [&] {
                 const auto *w = ImGui::FindWindowByName("Projeto | Recursos");
                 const auto start = w->DC.CursorStartPos;
                 click(app, {start.x + 10,
                             start.y + ImGui::GetFrameHeightWithSpacing() + ImGui::GetFrameHeight() * .5f});
                 require(!app.messagesInfo_, "Checkbox Info nao respondeu.");
                 click(app, messagesSearchPoint());
                 ImGui::GetIO().AddInputCharactersUTF8("diagnostico");
                 frame(app);
                 require(std::string(app.messagesSearch_.data()) == "diagnostico",
                         "Busca nao recebeu texto.");
                 ImGui::ClearActiveID();
                 frame(app);
                 const auto search = messagesSearchPoint();
                 const ImVec2 clear{search.x - 100 + 260 + ImGui::GetStyle().ItemSpacing.x +
                                        ImGui::CalcTextSize("Limpar").x * .5f +
                                        ImGui::GetStyle().FramePadding.x,
                                    search.y};
                 const auto objects = app.document_.objects.size();
                 click(app, clear);
                 require(app.messages_.entries().empty() && !app.selectedMessage_ && !app.dirty_ &&
                             app.document_.objects.size() == objects,
                         "Limpar historico afetou a cena ou nao respondeu.");
                 app.messagesInfo_ = true;
                 app.messagesSearch_.fill(0);
                 frame(app);
             }},
            {"campos de texto e foco em mensagens bloqueiam atalhos da cena",
             [&] {
                 app.layout_.messages = true;
                 frame(app);
                 click(app, messagesSearchPoint());
                 require(ImGui::GetIO().WantTextInput, "Busca nao reteve foco de texto.");
                 const auto objects = app.document_.objects.size(), history = app.edits_.undoCount(),
                            prompts = suggestions.size();
                 const auto tool = app.transformMode_;
                 const auto mouse = viewportPoint(app, {0, 0, 0});
                 pressKey(app, ImGuiKey_F5, false, false, mouse);
                 pressKey(app, ImGuiKey_Z, true, false, mouse);
                 pressKey(app, ImGuiKey_S, true, false, mouse);
                 pressKey(app, ImGuiKey_R, false, false, mouse);
                 require(!app.simulation_.active() && app.document_.objects.size() == objects &&
                             app.edits_.undoCount() == history && suggestions.size() == prompts &&
                             app.transformMode_ == tool,
                         "Atalho atravessou texto.");
                 ImGui::ClearActiveID();
                 frame(app);
                 ImGui::SetWindowFocus("Projeto | Recursos");
                 frame(app);
                 pressKey(app, ImGuiKey_F5);
                 pressKey(app, ImGuiKey_Z, true);
                 pressKey(app, ImGuiKey_S, true);
                 require(!app.simulation_.active() && app.edits_.undoCount() == history && suggestions.size() == prompts,
                         "Mensagens executou atalhos da cena.");
                 auto *inspector = ImGui::FindWindowByName("Propriedades");
                 app.layout_.inspectorTab = 1;
                 ImGui::SetScrollY(inspector,0);
                 for(int n=0;n<4;++n)frame(app);
                 const float nameLabelOffset=inspector->WorkRect.GetWidth()<310?ImGui::GetTextLineHeightWithSpacing():0;
                 click(app, {inspector->DC.CursorStartPos.x + 30,
                             inspector->DC.CursorStartPos.y + ImGui::GetFontSize() +
                             ImGui::GetStyle().SeparatorTextPadding.y * 2 + ImGui::GetStyle().ItemSpacing.y +
                             nameLabelOffset + ImGui::GetFrameHeight() * .5f});
                 require(ImGui::GetIO().WantTextInput, "Nome da cena nao ativou texto.");
                 pressKey(app, ImGuiKey_F5);
                 pressKey(app, ImGuiKey_S, true);
                 require(!app.simulation_.active() && suggestions.size() == prompts,
                         "Atalho atravessou texto do inspetor.");
                 ImGui::ClearActiveID();
                 frame(app);
             }},
            {"foco na visao 3D permite ferramentas e historico por teclado",
             [&] {
                 ImGui::ClearActiveID();
                 app.layout_.messages = false;
                 app.revealMessages_ = false;
                 frame(app);
                 auto *canvas = child("Visao 3D |");
                 ImGui::SetWindowFocus(canvas->Name);
                 const auto mouse = viewportPoint(app, {0, 0, 0});
                 frame(app, mouse);
                 pressKey(app, ImGuiKey_R, false, false, mouse);
                 require(app.transformMode_ == TransformMode::Rotate, "R nao girou.");
                 pressKey(app, ImGuiKey_E, false, false, mouse);
                 require(app.transformMode_ == TransformMode::Scale, "E nao escalou.");
                 pressKey(app, ImGuiKey_M, false, false, mouse);
                 require(app.transformMode_ == TransformMode::Move, "M nao moveu.");
                 const auto count = app.document_.objects.size();
                 app.addPrimitive(false);
                 pressKey(app, ImGuiKey_Z, true, false, mouse);
                 require(app.document_.objects.size() == count, "Ctrl+Z nao desfez.");
                 pressKey(app, ImGuiKey_Z, true, true, mouse);
                 require(app.document_.objects.size() == count + 1, "Ctrl+Shift+Z nao refez.");
                 app.undo(false);
                 require(app.save(false), "Historico de teste nao salvou.");
                 frame(app);
             }},
            {"dialogo modal bloqueia atalhos mesmo sem campo ativo",
             [&] {
                 app.beginSceneDialog(EditorApp::SceneDialog::New);
                 frame(app);
                 frame(app);
                 ImGui::ClearActiveID();
                 frame(app);
                 const auto count = app.document_.objects.size(), history = app.edits_.undoCount();
                 pressKey(app, ImGuiKey_F5);
                 pressKey(app, ImGuiKey_Z, true);
                 pressKey(app, ImGuiKey_S, true);
                 require(!app.simulation_.active() && app.sceneDialog_ == EditorApp::SceneDialog::New &&
                             app.document_.objects.size() == count && app.edits_.undoCount() == history,
                         "Atalho atravessou modal.");
                 dialogButton(app, false);
             }},
            {"layout se adapta a janela menor e preserva dimensoes preferidas",
             [&] {
                 app.layout_.messages = false;
                 app.revealMessages_ = false;
                 const auto before = app.layout_;
                 SetWindowSize(1100, 700);
                 frame(app);
                 frame(app);
                 require(app.geometry_.viewport.width >= 300 && app.viewport_.texture.width >= 284 &&
                             app.viewport_.texture.height > 64 &&
                             app.geometry_.inspector.x + app.geometry_.inspector.width <= 1100.01f &&
                             app.layout_.outlinerHeight == before.outlinerHeight,
                         "Layout perdeu viewport ou alterou preferencias.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "layout-1100.png").u8string().c_str());
                 SetWindowSize(1440, 900);
                 frame(app);
                 frame(app);
             }},
            {"arraste continua preciso apos redimensionar os paineis",
             [&] {
                 app.layout_.outlinerHeight = 320;
                 app.layout_.inspectorWidth = 410;
                 app.layout_.bottomHeight = 350;
                 app.layoutDirty_ = true;
                 frame(app);
                 const auto count = app.document_.objects.size();
                 dragStart(app, "Pedra-");
                 dragOver(app, {0, 2, 0});
                 require(app.modelDrag_->placement.has_value(), "Previa perdida no layout personalizado.");
                 const auto preview = app.modelDrag_->placement->position;
                 releaseAt(app, {0, 2, 0});
                 require(app.document_.objects.size() == count + 1 &&
                             Vector3Distance(app.document_.objects.back().position, preview) < .001f,
                         "Drop divergiu apos redimensionar.");
                 app.undo(false);
                 require(app.save(false), "Ultimo teste nao salvou.");
             }},
            {"inicio sem projeto bloqueia salvar/testar e cancelamentos preservam tela",
             [&] {
                 EditorApp start({}, folder / "inicio-a/layout.json");
                 frame(start);
                 frame(start);
                 require(start.home_ && !start.hasDocument_ && !start.dirty_ && !start.project_,
                         "Inicio carregou cena sem escolha.");
                 start.play();
                 require(!start.simulation_.active() && !start.save(false), "Inicio permitiu salvar ou jogar vazio.");
                 destinations.push_back({});
                 homeAction(start, 0);
                 require(start.home_ && !start.hasDocument_ && destinations.empty() && chooserSaving.back() &&
                             chooserKinds.back() == FileKind::Project,
                         "Cancelar criacao alterou inicio.");
                 destinations.push_back({});
                 homeAction(start, 1);
                 require(start.home_ && !start.hasDocument_ && destinations.empty() && !chooserSaving.back(),
                         "Cancelar abertura alterou inicio.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "inicio-vazio.png").u8string().c_str());
             }},
            {"Novo projeto pela tela inicial cria abre e registra pasta",
             [&] {
                 EditorApp start({}, folder / "inicio-b/layout.json");
                 destinations.push_back(folder / "NovoTeste.engine.json");
                 homeAction(start, 0);
                 require(!start.home_ && start.hasDocument_ && start.project_ &&
                             start.project_->title == "NovoTeste" &&
                             fs::exists(folder / "NovoTeste/Projeto.engine.json") &&
                             start.recents_.entries.size() == 1 && destinations.empty(),
                         "Botao Novo projeto falhou.");
                 require(RecentProjects::load(start.recentsFile_).entries[0].file == start.project_->file,
                         "Novo projeto nao persistiu recentes.");
             }},
            {"Abrir projeto pela tela inicial e retomar recente apos reiniciar",
             [&] {
                 const auto prefs = folder / "inicio-c/layout.json";
                 {
                     EditorApp start({}, prefs);
                     destinations.push_back(project.file);
                     homeAction(start, 1);
                     require(!start.home_ && start.project_ && start.project_->file == project.file &&
                                 destinations.empty(),
                             "Abrir projeto nao funcionou.");
                 }
                 EditorApp reopened({}, prefs);
                 frame(reopened);
                 frame(reopened);
                 require(reopened.home_ && reopened.recents_.entries.size() == 1, "Recentes nao voltaram.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "inicio-recentes.png").u8string().c_str());
                 recentButton(reopened, false);
                 require(!reopened.home_ && reopened.project_ &&
                             reopened.path_ == reopened.project_->startScene &&
                             !reopened.document_.objects.empty(),
                         "Recente nao retomou cena inicial.");
             }},
            {"recente ausente avisa e remocao preserva outras entradas e arquivos",
             [&] {
                 const auto prefs = folder / "inicio-d/layout.json";
                 const auto vanished = engine::createProject(folder / "Ausente", "Ausente");
                 EditorApp start(vanished.file, prefs);
                 start.openProject(project.file);
                 start.openProject(vanished.file);
                 const auto moved = vanished.file.parent_path() / "Manifesto-movido.json";
                 fs::rename(vanished.file, moved);
                 start.home_ = true;
                 recentButton(start, false);
                 require(start.home_ && start.statusLevel_ == MessageLevel::Error &&
                             start.recents_.entries.size() == 2,
                         "Caminho ausente falhou sem diagnostico ou sumiu da lista.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "inicio-ausente.png").u8string().c_str());
                 recentButton(start, true);
                 require(start.recents_.entries.size() == 1 &&
                             start.recents_.entries[0].file == project.file && fs::exists(moved) &&
                             fs::exists(vanished.startScene) && fs::exists(project.file) &&
                             RecentProjects::load(start.recentsFile_).entries.size() == 1,
                         "Remocao apagou arquivos ou outro recente.");
             }},
            {"troca por recente protege alteracoes com cancelar salvar e descartar",
             [&] {
                 const auto first = engine::createProject(folder / "ProtegidoA", "A");
                 const auto second = engine::createProject(folder / "ProtegidoB", "B");
                 EditorApp start(first.file, folder / "inicio-e/layout.json");
                 start.openProject(second.file);
                 start.openProject(first.file);
                 start.document_.spawn.x = 7;
                 start.dirty_ = true;
                 start.home_ = true;
                 // Move B to the first row without changing the current document.
                 start.recents_.remember(second.file, second.title);
                 recentButton(start, false);
                 require(start.pending_ == EditorApp::Action::OpenSelectedProject &&
                             start.project_->file == first.file,
                         "Troca ignorou edicoes pendentes.");
                 pendingButton(start, 2);
                 require(start.home_ && start.dirty_ && start.document_.spawn.x == 7 &&
                             start.project_->file == first.file,
                         "Cancelar perdeu edicoes.");
                 recentButton(start, false);
                 pendingButton(start, 0);
                 require(!start.home_ && !start.dirty_ && start.project_->file == second.file &&
                             engine::SceneDocument::load(first.startScene).spawn.x == 7,
                         "Salvar e continuar nao protegeu cena.");
                 start.document_.spawn.x = 13;
                 start.dirty_ = true;
                 start.home_ = true;
                 start.recents_.remember(first.file, first.title);
                 recentButton(start, false);
                 pendingButton(start, 1);
                 require(!start.home_ && !start.dirty_ && start.project_->file == first.file &&
                             engine::SceneDocument::load(second.startScene).spawn.x != 13,
                         "Descartar gravou a cena errada.");
             }},
            {"projeto invalido nao entra em recentes nem substitui cena atual",
             [&] {
                 EditorApp start(project.file, folder / "inicio-f/layout.json");
                 const auto before = start.document_.objects.size();
                 const auto invalid = folder / "Quebrado.engine.json";
                 {
                     std::ofstream output(invalid);
                     output << "{ invalido";
                 }
                 start.home_ = true;
                 destinations.push_back(invalid);
                 homeAction(start, 1);
                 require(start.home_ && start.project_->file == project.file &&
                             start.document_.objects.size() == before &&
                             start.statusLevel_ == MessageLevel::Error && start.recents_.entries.size() == 1,
                         "Falha destruiu contexto anterior.");
                 EditorApp invalidStartup(invalid, folder / "inicio-invalido/layout.json");
                 frame(invalidStartup);
                 frame(invalidStartup);
                 require(invalidStartup.home_ && !invalidStartup.hasDocument_ &&
                             invalidStartup.statusLevel_ == MessageLevel::Error,
                         "Inicializacao invalida nao abriu diagnostico.");
             }},
            {"falha no arquivo de recentes nao impede abrir projeto",
             [&] {
                 const auto blocked = folder / "prefs-bloqueada";
                 {
                     std::ofstream output(blocked);
                     output << "preservado";
                 }
                 EditorApp start(project.file, blocked / "layout.json");
                 frame(start);
                 require(start.hasDocument_ && start.project_ &&
                             start.statusLevel_ == MessageLevel::Warning && fs::file_size(blocked) == 10,
                         "Falha de preferencias impediu edicao.");
             }},
            {"busca filtra recentes e remocao de existente preserva projeto",
             [&] {
                 EditorApp start(project.file, folder / "inicio-g/layout.json");
                 start.home_ = true;
                 std::strcpy(start.recentSearch_.data(), "nao-encontra-este-projeto");
                 frame(start);
                 frame(start);
                 require(start.home_ && start.recents_.entries.size() == 1, "Busca alterou registro.");
                 start.recentSearch_.fill(0);
                 recentButton(start, true);
                 require(start.recents_.entries.empty() && fs::exists(project.file) &&
                             fs::exists(project.startScene),
                         "Remover existente apagou o projeto.");
             }},
            {"menu abre inicio e Voltar preserva contexto e edicoes",
             [&] {
                 EditorApp start(project.file, folder / "inicio-h/layout.json");
                 start.document_.spawn.x = 19;
                 start.dirty_ = true;
                 const auto path = start.path_;
                 openHomeByMenu(start);
                 require(start.home_ && start.dirty_, "Menu Inicio nao abriu ou perdeu edicoes.");
                 homeBottomButton(start, false);
                 require(!start.home_ && start.dirty_ && start.path_ == path && start.document_.spawn.x == 19,
                         "Voltar a edicao perdeu contexto.");
             }},
            {"Sair no inicio protege alteracoes e Cancelar mantem editor aberto",
             [&] {
                 EditorApp start(project.file, folder / "inicio-i/layout.json");
                 start.document_.spawn.x = 21;
                 start.dirty_ = true;
                 start.home_ = true;
                 homeBottomButton(start, true);
                 require(start.pending_ == EditorApp::Action::Quit && !start.quit_,
                         "Sair ignorou alteracoes.");
                 pendingButton(start, 2);
                 require(!start.quit_ && start.dirty_ && start.document_.spawn.x == 21,
                         "Cancelar saida perdeu cena.");
                 homeAction(start, 2);
                 require(start.pending_ == EditorApp::Action::Demo, "Demonstracao ignorou protecao da cena.");
                 pendingButton(start, 2);
             }},
            {"inicio com muitos recentes em janela menor permite rolar e filtrar",
             [&] {
                 EditorApp start({}, folder / "inicio-j/layout.json");
                 for (int n = 0; n < 20; ++n)
                     start.recents_.remember(folder / ("Caminho-" + std::to_string(n) + ".engine.json"),
                                             "Projeto " + std::to_string(n));
                 SetWindowSize(1100, 700);
                 frame(start);
                 // All fixtures share one ImGui context. Home's parent window can
                 // retain a scroll from an earlier fixture; make the search/list
                 // visible before checking content-size changes on the child.
                 auto *home = ImGui::FindWindowByName("Inicio | First Engine");
                 require(home && home->Active, "Tela inicial nao foi desenhada.");
                 ImGui::SetScrollY(home, 0);
                 for (int n = 0; n < 4; ++n)
                     frame(start);
                 const auto *list = child("ListaRecentes");
                 require(!list->SkipItems && list->ScrollMax.y > 0 && list->Pos.x + list->Size.x <= 1100 &&
                             list->Pos.y + list->Size.y < 700,
                         "Lista nao permite rolar ou ultrapassa janela.");
                 ImGui::ClearActiveID();
                 // ImGui treats unquoted terms as AND across title and path. A random
                 // temporary directory can contain "19", matching every title.
                 // Search the literal phrase so this UI assertion is deterministic.
                 std::strcpy(start.recentSearch_.data(), "\"Projeto 19\"");
                 // Native resize and ImGui child layout can settle on different
                 // frames when screenshots stall the GPU. Keep this bounded.
                 for (int n = 0; n < 16 && (n < 4 || child("ListaRecentes")->ScrollMax.y > 0); ++n)
                     frame(start);
                 if (child("ListaRecentes")->ScrollMax.y != 0) {
                     if (!qa.empty())
                         TakeScreenshot((qa / "inicio-diagnostico.png").u8string().c_str());
                     const auto *w = child("ListaRecentes");
                     std::cerr << "RECENT_DIAGNOSTIC skip=" << w->SkipItems << " hidden=" << w->Hidden
                               << " size=" << w->Size.x << "," << w->Size.y << " content=" << w->ContentSize.y
                               << " rootScroll=" << ImGui::FindWindowByName("Inicio | First Engine")->Scroll.y
                               << '\n';
                 }
                 require(child("ListaRecentes")->ScrollMax.y == 0 && start.recents_.entries.size() == 20,
                         ("Busca nao filtrou ou alterou registro: scroll=" +
                          std::to_string(child("ListaRecentes")->ScrollMax.y) +
                          " count=" + std::to_string(start.recents_.entries.size()) +
                          " query=" + start.recentSearch_.data())
                             .c_str());
                 if (!qa.empty())
                     TakeScreenshot((qa / "inicio-1100.png").u8string().c_str());
                 SetWindowSize(1440, 900);
                 frame(start);
                 frame(start);
             }},
            {"erro de malha da cena inicial preserva projeto anterior e recentes",
             [&] {
                 const auto broken = engine::createProject(folder / "MalhaAusente", "Malha ausente");
                 auto doc = engine::SceneDocument::load(broken.startScene);
                 fs::remove(doc.assets.front().file);
                 EditorApp start(project.file, folder / "inicio-k/layout.json");
                 const auto path = start.path_;
                 const auto count = start.document_.objects.size();
                 start.home_ = true;
                 destinations.push_back(broken.file);
                 homeAction(start, 1);
                 require(start.home_ && start.project_->file == project.file && start.path_ == path &&
                             start.document_.objects.size() == count && start.recents_.entries.size() == 1 &&
                             start.statusLevel_ == MessageLevel::Error,
                         "Recurso invalido substituiu projeto anterior.");
                 homeBottomButton(start, false);
                 require(!start.home_, "Falha de recurso impediu voltar a cena preservada.");
             }},
            {"recuperacao automatica aguarda 30 s e preserva originais historico e dirty",
             [&] {
                 const auto fixture = engine::createProject(folder / "AutoA", "Auto A");
                 EditorApp current(fixture.file, folder / "auto-a/layout.json");
                 frame(current);
                 current.updateRecovery(35);
                 require(!current.recovery_, "Cena limpa gerou copia.");
                 const auto original = fileText(current.path_);
                 current.document_.spawn.x = 18;
                 current.dirty_ = true;
                 current.updateRecovery(29);
                 require(!current.recovery_, "Copia criada antes do intervalo.");
                 current.updateRecovery(2);
                 require(current.recovery_ && fs::exists(current.recovery_->file()) && current.dirty_ &&
                             (current.edits_.undoCount() == 0) && fileText(current.path_) == original &&
                             current.recovery_->read().scene.spawn.x == 18,
                         "Copia alterou salvamento ou estado de edicao.");
                 const auto file = current.recovery_->file();
                 current.document_.spawn.x = 19;
                 current.updateRecovery(30);
                 require(current.recovery_->file() == file && current.recovery_->read().scene.spawn.x == 19,
                         "Atualizacao perdeu edicao ou mudou arquivo.");
                 require(current.save(false) && !fs::exists(file), "Salvar nao limpou copia da sessao.");
             }},
            {"checkpoint aguarda gesto modal e simulacao sem gravar estado de teste",
             [&] {
                 EditorApp current(project.file, folder / "auto-b/layout.json");
                 frame(current);
                 current.dirty_ = true;
                 current.gesture_ = true;
                 current.updateRecovery(31);
                 require(!current.recovery_, "Gravou durante gesto.");
                 current.gesture_ = false;
                 current.play();
                 current.updateRecovery(31);
                 require(!current.recovery_, "Gravou durante simulacao.");
                 current.stop();
                 current.beginSceneDialog(EditorApp::SceneDialog::Rename);
                 frame(current);
                 frame(current);
                 current.updateRecovery(31);
                 require(!current.recovery_, "Gravou com modal ativo.");
                 dialogButton(current, false);
                 frame(current);
                 current.updateRecovery(31);
                 require(current.recovery_ &&
                             current.recovery_->read().scene.spawn.x == current.document_.spawn.x,
                         ("Checkpoint nao retomou: popup=" +
                          std::to_string(ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId |
                                                                         ImGuiPopupFlags_AnyPopupLevel)) +
                          " scene=" + std::to_string(int(current.sceneDialog_)) +
                          " gesture=" + std::to_string(current.gesture_) +
                          " text=" + std::to_string(ImGui::GetIO().WantTextInput) +
                          " active=" + std::to_string(ImGui::IsAnyItemActive()) + " playing=" +
                          std::to_string(current.simulation_.active()) + " dirty=" + std::to_string(current.dirty_))
                             .c_str());
                 current.clearRecovery();
             }},
            {"interrupcao oferece copia cancelar preserva e restaurar exige Salvar",
             [&] {
                 const auto fixture =
                     engine::createProject(qa.empty() ? folder / "AutoC" : qa / "Recuperado", "Recuperado");
                 const auto prefs = folder / "auto-c/layout.json";
                 const auto original = fileText(fixture.startScene), manifest = fileText(fixture.file);
                 fs::path copy;
                 {
                     EditorApp writer(fixture.file, prefs);
                     frame(writer);
                     writer.document_.spawn.x = 11;
                     writer.document_.objects[0].scale.x = 22;
                     writer.project_->title = "Titulo recuperado";
                     writer.dirty_ = true;
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     copy = writer.recovery_->file();
                 }
                 EditorApp reopened(fixture.file, prefs);
                 frame(reopened);
                 frame(reopened);
                 require(reopened.recoveryOpen_ && reopened.recoveryList_.entries.size() == 1,
                         "Interrupcao nao oferecida.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "recuperacao-oferta.png").u8string().c_str());
                 }
                 recoveryButton(reopened, 2);
                 require(!reopened.recoveryOpen_ && !reopened.dirty_ && fs::exists(copy) &&
                             fileText(fixture.startScene) == original && fileText(fixture.file) == manifest,
                         "Cancelar alterou dados.");
                 reopened.refreshRecovery(true);
                 recoveryButton(reopened, 0);
                 require(reopened.dirty_ && !reopened.home_ && reopened.document_.spawn.x == 11 &&
                             reopened.document_.objects[0].scale.x == 22 &&
                             reopened.project_->title == "Titulo recuperado" && fs::exists(copy) &&
                             fileText(fixture.startScene) == original && fileText(fixture.file) == manifest,
                         "Restaurar gravou originais ou perdeu edicoes.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "recuperacao-restaurada.png").u8string().c_str());
                 }
                 require(reopened.save(false) && !fs::exists(copy) && !reopened.dirty_ &&
                             engine::SceneDocument::load(fixture.startScene).spawn.x == 11 &&
                             engine::ProjectDocument::load(fixture.file).title == "Titulo recuperado",
                         "Salvar recuperacao falhou.");
             }},
            {"ignorar pela interface preserva originais e outra copia",
             [&] {
                 const auto prefs = folder / "auto-d/layout.json";
                 fs::path first, second;
                 for (int n = 0; n < 2; ++n) {
                     EditorApp writer(project.file, prefs);
                     frame(writer);
                     writer.document_.spawn.x = float(30 + n);
                     writer.dirty_ = true;
                     if (writer.recoveryOpen_)
                         recoveryButton(writer, 2);
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     (n == 0 ? first : second) = writer.recovery_->file();
                 }
                 // The second writer may see the first inactive copy; dismiss its offer before checkpointing.
                 EditorApp reopened(project.file, prefs);
                 frame(reopened);
                 frame(reopened);
                 require(reopened.recoveryList_.entries.size() == 2, "Duas copias nao listadas.");
                 const auto original = fileText(project.startScene);
                 recoveryButton(reopened, 1);
                 require(reopened.recoveryList_.entries.size() == 1 &&
                             (fs::exists(first) != fs::exists(second)) &&
                             fileText(project.startScene) == original,
                         "Ignorar apagou copia extra ou original.");
                 recoveryButton(reopened, 2);
             }},
            {"cena sem primeiro salvamento recupera destino e permite cancelar Salvar",
             [&] {
                 const auto fixture = engine::createProject(folder / "AutoE", "Nova");
                 const auto prefs = folder / "auto-e/layout.json";
                 fs::path copy, suggested;
                 {
                     EditorApp writer(fixture.file, prefs);
                     writer.execute(EditorApp::Action::New);
                     frame(writer);
                     frame(writer);
                     name(writer, "Vale recuperado");
                     dialogButton(writer, true);
                     writer.document_.spawn.x = 8;
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     copy = writer.recovery_->file();
                     suggested = writer.path_;
                 }
                 EditorApp reopened({}, prefs);
                 recoveryButton(reopened, 0);
                 require(reopened.dirty_ && reopened.sceneNeedsLocation_ && reopened.path_ == suggested &&
                             !fs::exists(suggested),
                         "Cena nova perdeu sugestao ou foi gravada automaticamente.");
                 destinations.push_back({});
                 require(!reopened.save(false) && fs::exists(copy) && reopened.dirty_,
                         "Cancelar Save perdeu copia.");
                 const auto target = fixture.file.parent_path() / "Scenes/Vale-final.scene.json";
                 destinations.push_back(target);
                 require(reopened.save(false) && fs::exists(target) && !fs::exists(copy) &&
                             engine::SceneDocument::load(target).spawn.x == 8 && !fs::exists(suggested),
                         "Salvar nova recuperada falhou.");
             }},
            {"copia corrompida tem diagnostico e ignorar nao altera projeto",
             [&] {
                 const auto prefs = folder / "auto-f/layout.json";
                 fs::path copy;
                 {
                     EditorApp writer(project.file, prefs);
                     frame(writer);
                     writer.dirty_ = true;
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     copy = writer.recovery_->file();
                 }
                 {
                     std::ofstream output(copy);
                     output << "{ quebrada";
                 }
                 const auto original = fileText(project.startScene);
                 SetWindowSize(1100, 700);
                 EditorApp reopened(project.file, prefs);
                 frame(reopened);
                 frame(reopened);
                 require(reopened.recoveryList_.entries.size() == 1 &&
                             !reopened.recoveryList_.entries[0].error.empty(),
                         "Copia corrompida sumiu sem diagnostico.");
                 for (int n = 0; n < 4; ++n)
                     frame(reopened);
                 const auto *modal = ImGui::FindWindowByName("Recuperar edicoes");
                 require(modal && !modal->Hidden && modal->Pos.x >= 0 &&
                             modal->Pos.x + modal->Size.x <= 1100 && modal->Pos.y + modal->Size.y <= 700,
                         "Recuperacao nao cabe na janela minima.");
                 if (!qa.empty())
                     TakeScreenshot((qa / "recuperacao-invalida.png").u8string().c_str());
                 recoveryButton(reopened, 0);
                 require(reopened.recoveryOpen_ && !reopened.dirty_,
                         "Restaurar copia invalida deveria ficar desativado.");
                 recoveryButton(reopened, 1);
                 require(!fs::exists(copy) && fileText(project.startScene) == original && !reopened.dirty_,
                         "Ignorar corrompida alterou original.");
                 recoveryButton(reopened, 2);
                 SetWindowSize(1440, 900);
                 frame(reopened);
                 frame(reopened);
             }},
            {"falha de recurso na restauracao preserva cena anterior e copia",
             [&] {
                 const auto fixture = engine::createProject(folder / "AutoG", "Malha removida");
                 const auto prefs = folder / "auto-g/layout.json";
                 fs::path copy, asset;
                 {
                     EditorApp writer(fixture.file, prefs);
                     frame(writer);
                     writer.dirty_ = true;
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     copy = writer.recovery_->file();
                     asset = writer.document_.assets[0].file;
                 }
                 fs::remove(asset);
                 EditorApp reopened(project.file, prefs);
                 frame(reopened);
                 frame(reopened);
                 const auto path = reopened.path_;
                 const auto count = reopened.document_.objects.size();
                 recoveryButton(reopened, 0);
                 frame(reopened);
                 frame(reopened);
                 require(reopened.recoveryOpen_ && !reopened.recoveryError_.empty() && fs::exists(copy) &&
                             reopened.path_ == path && reopened.project_->file == project.file &&
                             reopened.document_.objects.size() == count && !reopened.dirty_,
                         "Falha de recurso destruiu contexto.");
                 recoveryButton(reopened, 2);
             }},
            {"descartar ao trocar ou sair limpa somente copia da edicao atual",
             [&] {
                 const auto fixture = engine::createProject(folder / "AutoH", "Descartar");
                 EditorApp current(fixture.file, folder / "auto-h/layout.json");
                 frame(current);
                 current.dirty_ = true;
                 current.updateRecovery(31);
                 const auto first = current.recovery_->file();
                 current.requestedPath_ = project.file;
                 current.request(EditorApp::Action::OpenSelectedProject);
                 frame(current);
                 frame(current);
                 pendingButton(current, 1);
                 require(!fs::exists(first) && !current.dirty_ && current.project_->file == project.file,
                         "Descartar troca manteve copia obsoleta.");
                 current.dirty_ = true;
                 current.updateRecovery(31);
                 const auto second = current.recovery_->file();
                 current.requestClose();
                 frame(current);
                 frame(current);
                 pendingButton(current, 2);
                 require(fs::exists(second) && !current.quit_ && current.dirty_,
                         "Cancelar saida perdeu copia.");
                 current.requestClose();
                 frame(current);
                 frame(current);
                 pendingButton(current, 1);
                 require(current.quit_ && !fs::exists(second), "Descartar saida nao limpou copia.");
             }},
            {"falha no autosave informa erro sem perder edicao e permite tentar novamente",
             [&] {
                 EditorApp current(project.file, folder / "auto-i/layout.json");
                 frame(current);
                 {
                     std::ofstream output(current.recoveryRoot_);
                     output << "bloqueado";
                 }
                 current.document_.spawn.x = 27;
                 current.dirty_ = true;
                 const auto original = fileText(current.path_);
                 current.updateRecovery(31);
                 require(current.statusLevel_ == MessageLevel::Error && current.dirty_ &&
                             current.document_.spawn.x == 27 && fileText(current.path_) == original,
                         "Falha de gravacao perdeu estado ou ficou silenciosa.");
                 fs::remove(current.recoveryRoot_);
                 current.updateRecovery(31);
                 require(current.recovery_ && fs::exists(current.recovery_->file()) &&
                             current.recovery_->read().scene.spawn.x == 27,
                         "Gravacao nao recuperou apos remover impedimento.");
                 current.clearRecovery();
             }},
            {"comando manual no menu grava copia e preferencia vazia desativa recuperacao",
             [&] {
                 EditorApp current(project.file, folder / "auto-j/layout.json");
                 frame(current);
                 current.dirty_ = true;
                 current.document_.spawn.x = 26;
                 checkpointByMenu(current);
                 frame(current);
                 frame(current);
                 require(current.recovery_ && current.recovery_->read().scene.spawn.x == 26 &&
                             current.statusLevel_ == MessageLevel::Info,
                         "Comando de copia manual nao funcionou.");
                 current.clearRecovery();
                 EditorApp isolated(project.file, {});
                 frame(isolated);
                 isolated.dirty_ = true;
                 isolated.updateRecovery(31);
                 require(isolated.recoveryRoot_.empty() && !isolated.recovery_ &&
                             isolated.recoveryList_.entries.empty(),
                         "Modo de teste tocou recuperacoes pessoais.");
             }},
            {"Salvar como rejeita catalogo e preserva biblioteca projeto e edicao",
             [&] {
                 const auto p = engine::createProject(folder / "GuardCatalog", "Catalogo");
                 auto library = engine::AssetLibrary::open(p.file.parent_path());
                 const auto model = engine::SceneDocument::load(p.startScene).assets.front().file;
                 library.importModel(model,
                                     [](const auto &file) { return engine::SceneRenderer{}.inspect(file); });
                 const auto before = fileText(library.manifest());
                 EditorApp current(p.file, folder / "guard-catalog/layout.json");
                 current.document_.spawn.x = 14;
                 current.dirty_ = true;
                 destinations.push_back(library.manifest());
                 require(!current.save(true) && current.dirty_ && current.path_ == p.startScene &&
                             fileText(library.manifest()) == before &&
                             !engine::AssetLibrary::open(p.file.parent_path()).models().empty(),
                         "Salvar como corrompeu catalogo ou perdeu edicao.");
                 current.clearRecovery();
             }},
            {"descartar com destino invalido ou cancelado preserva cena titulo e recuperacao",
             [&] {
                 const auto p = engine::createProject(folder / "GuardSwitch", "Titulo salvo");
                 EditorApp current(p.file, folder / "guard-switch/layout.json");
                 frame(current);
                 current.document_.spawn.x = 17;
                 current.project_->title = "Titulo pendente";
                 current.dirty_ = true;
                 current.checkpointRecovery();
                 const auto copy = current.recovery_->file();
                 for (const auto action : {EditorApp::Action::OpenSelectedProject,
                                           EditorApp::Action::OpenSelected, EditorApp::Action::Open}) {
                     current.requestedPath_ = folder / "ausente.scene.json";
                     if (action == EditorApp::Action::Open)
                         destinations.push_back({});
                     current.request(action);
                     pendingButton(current, 1);
                     require(current.project_->file == p.file &&
                                 current.project_->title == "Titulo pendente" &&
                                 current.document_.spawn.x == 17 && current.dirty_ && fs::exists(copy),
                             "Falha/cancelamento descartou parte da edicao.");
                 }
                 current.request(EditorApp::Action::New);
                 pendingButton(current, 1);
                 frame(current);
                 frame(current);
                 dialogButton(current, false);
                 require(current.project_->title == "Titulo pendente" && current.document_.spawn.x == 17 &&
                             current.dirty_ && fs::exists(copy),
                         "Cancelar nova cena perdeu metadados.");
                 current.clearRecovery();
             }},
            {"duas janelas impedem sobrescrita obsoleta e permitem Salvar como",
             [&] {
                 const auto p = engine::createProject(folder / "GuardWindows", "Duas janelas");
                 EditorApp first(p.file, folder / "guard-windows-a/layout.json");
                 EditorApp second(p.file, folder / "guard-windows-b/layout.json");
                 first.document_.spawn.x = 25;
                 first.dirty_ = true;
                 second.document_.spawn.x = 35;
                 second.dirty_ = true;
                 require(first.save(false), "Primeira janela nao salvou.");
                 require(!second.save(false) && second.dirty_ && second.document_.spawn.x == 35 &&
                             second.recovery_ && fs::exists(second.recovery_->file()) &&
                             engine::SceneDocument::load(p.startScene).spawn.x == 25,
                         "Segunda janela sobrescreveu edicao mais recente.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(second);
                     TakeScreenshot((qa / "conflito-salvamento.png").u8string().c_str());
                 }
                 const auto target = p.file.parent_path() / "Scenes/Outra-versao.scene.json";
                 destinations.push_back(target);
                 require(second.save(true) && !second.dirty_ && second.path_ == target &&
                             engine::SceneDocument::load(target).spawn.x == 35 &&
                             engine::SceneDocument::load(p.startScene).spawn.x == 25,
                         "Salvar como nao preservou as duas versoes.");
             }},
            {"conflito de configuracao cria copia independente sem descartar pendencias",
             [&] {
                 const auto p = engine::createProject(folder / "GuardProject", "Original");
                 EditorApp first(p.file, folder / "guard-project-a/layout.json");
                 EditorApp second(p.file, folder / "guard-project-b/layout.json");
                 first.project_->title = "Alterado na primeira janela";
                 first.dirty_ = true;
                 require(first.save(false), "Configuracao primeira janela nao salvou.");
                 second.project_->title = "Titulo pendente";
                 second.document_.spawn.x = 45;
                 second.dirty_ = true;
                 require(!second.save(false) && second.dirty_, "Conflito de projeto ignorado.");
                 const auto copy = second.recovery_->file();
                 const auto target = p.file.parent_path() / "Scenes/Resgate.scene.json";
                 destinations.push_back(target);
                 require(!second.save(true) && second.dirty_ && second.path_ == p.startScene &&
                             second.project_->title == "Titulo pendente" && fs::exists(copy) &&
                             second.statusLevel_ == MessageLevel::Warning &&
                             engine::SceneDocument::load(target).spawn.x == 45 &&
                             engine::ProjectDocument::load(p.file).title == "Alterado na primeira janela",
                         "Resgate sobrescreveu manifesto ou descartou configuracoes pendentes.");
                 second.clearRecovery();
             }},
            {"recentes mesclam janelas e remocao usa o registro mais recente",
             [&] {
                 const auto a = engine::createProject(folder / "GuardRecentA", "A");
                 const auto b = engine::createProject(folder / "GuardRecentB", "B");
                 const auto c = engine::createProject(folder / "GuardRecentC", "C");
                 const auto prefs = folder / "guard-recents/layout.json";
                 EditorApp first(a.file, prefs);
                 EditorApp second(b.file, prefs);
                 first.openProject(c.file);
                 require(RecentProjects::load(first.recentsFile_).entries.size() == 3,
                         "Janela perdeu recente criado por outra.");
                 second.removeRecent(a.file);
                 const auto entries = RecentProjects::load(first.recentsFile_).entries;
                 require(entries.size() == 2 && entries[0].file == c.file && entries[1].file == b.file &&
                             fs::exists(a.file),
                         "Remocao usou lista obsoleta ou apagou projeto.");
             }},
            {"restaurar salvar reabrir e exportar conserva cena e configuracoes",
             [&] {
                 const auto p = engine::createProject(folder / "GuardCycle", "Ciclo");
                 const auto prefs = folder / "guard-cycle/layout.json";
                 {
                     EditorApp writer(p.file, prefs);
                     writer.document_.spawn.x = 52;
                     writer.project_->title = "Recuperado e exportado";
                     writer.dirty_ = true;
                     writer.checkpointRecovery();
                 }
                 {
                     EditorApp restored({}, prefs);
                     recoveryButton(restored, 0);
                     require(restored.save(false), "Recuperacao nao salvou.");
                 }
                 EditorApp reopened(p.file, prefs);
                 require(!reopened.dirty_ && reopened.document_.spawn.x == 52 &&
                             reopened.project_->title == "Recuperado e exportado" &&
                             reopened.recoveryList_.entries.empty(),
                         "Reabertura divergiu da recuperacao.");
                 const auto runtime = folder / "cycle-runtime.exe";
                 {
                     std::ofstream out(runtime);
                     out << "runtime fixture";
                 }
                 prepareRuntimeFixture(runtime);
                 const auto target = folder / "ExportRecovered";
                 engine::exportProject(*reopened.project_, runtime, target);
                 const auto exported = engine::SceneDocument::load(target / "Data/Inicial.scene.json");
                 require(exported.spawn.x == 52 && fs::exists(exported.assets.front().file),
                         "Exportacao perdeu estado recuperado.");
                 if (!qa.empty())
                     engine::exportProject(*reopened.project_,
                                           fs::path(GetApplicationDirectory()) / "bin/game_runtime.exe",
                                           qa / "recovered-export");
             }},
            {"recuperacao detecta alteracao posterior no original e preserva ambas as versoes",
             [&] {
                 const auto p = engine::createProject(folder / "GuardRecovery", "Revisao");
                 const auto prefs = folder / "guard-recovery/layout.json";
                 fs::path copy;
                 {
                     EditorApp writer(p.file, prefs);
                     writer.document_.spawn.x = 61;
                     writer.dirty_ = true;
                     writer.checkpointRecovery();
                     copy = writer.recovery_->file();
                 }
                 auto changed = engine::SceneDocument::load(p.startScene);
                 changed.spawn.x = 71;
                 changed.save(p.startScene);
                 EditorApp restored({}, prefs);
                 recoveryButton(restored, 0);
                 require(!restored.save(false) && restored.dirty_ && fs::exists(copy) &&
                             restored.document_.spawn.x == 61 &&
                             engine::SceneDocument::load(p.startScene).spawn.x == 71,
                         "Recuperacao sobrescreveu alteracao externa.");
                 destinations.push_back(p.file.parent_path() / "Scenes/Recuperada.scene.json");
                 require(restored.save(true) && !fs::exists(copy), "Resgate da recuperacao falhou.");
             }},
            {"trava de outro escritor conserva edicao e copia ate nova tentativa",
             [&] {
                 const auto p = engine::createProject(folder / "GuardWriter", "Escritor");
                 EditorApp current(p.file, folder / "guard-writer/layout.json");
                 current.document_.spawn.x = 82;
                 current.dirty_ = true;
                 {
                     FileLock lock(p.file.parent_path() / ".engine/editor-write.lock");
                     require(!current.save(false) && current.dirty_ && current.recovery_ &&
                                 engine::SceneDocument::load(p.startScene).spawn.x != 82,
                             "Escrita simultanea substituiu arquivo.");
                 }
                 require(current.save(false) && engine::SceneDocument::load(p.startScene).spawn.x == 82,
                         "Liberacao da trava nao permitiu salvar.");
             }},
            {"copia antiga sem revisoes restaura e exige resgate sem sobrescrever originais",
             [&] {
                 const auto p = engine::createProject(folder / "GuardLegacy", "Legado");
                 const auto prefs = folder / "guard-legacy/layout.json";
                 fs::path copy;
                 {
                     EditorApp writer(p.file, prefs);
                     writer.document_.spawn.x = 91;
                     writer.sceneRevision_.reset();
                     writer.projectRevision_.reset();
                     writer.dirty_ = true;
                     writer.checkpointRecovery();
                     copy = writer.recovery_->file();
                 }
                 EditorApp restored({}, prefs);
                 recoveryButton(restored, 0);
                 require(!restored.save(false) && restored.dirty_ && fs::exists(copy),
                         "Copia antiga sobrescreveu origem sem revisao.");
                 const auto target = p.file.parent_path() / "Scenes/Legado-resgatado.scene.json";
                 destinations.push_back(target);
                 require(!restored.save(true) && restored.dirty_ && fs::exists(copy) &&
                             engine::SceneDocument::load(target).spawn.x == 91 &&
                             engine::SceneDocument::load(p.startScene).spawn.x != 91,
                         "Resgate legado perdeu edicao ou substituiu original.");
                 restored.clearRecovery();
             }},
            {"T28 selecao entre paineis e equivalencia do menu e atalho", [&] {
                const auto project = multiFixture(folder / "SelectionContract");
                EditorApp current(project.file, folder / "selection-contract/layout.json");
                current.camera_ = {{0, 5, 12}, {0, .5f, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
                objectRow(current, 1);
                objectViewport(current, {4, .5f, 0});
                componentClick(current, ComponentWidget::ModelEnabled);
                require(current.document_.objects[1].modelEnabled && !current.document_.objects[3].modelEnabled &&
                        current.edits_.undoCount() == 1, "Inspetor divergiu da selecao 3D.");
                current.undo(false);
                objectRow(current, 1);
                componentClick(current, ComponentWidget::ModelEnabled);
                require(!current.document_.objects[1].modelEnabled && current.document_.objects[3].modelEnabled,
                        "Inspetor divergiu da hierarquia.");
                current.undo(false);
                const auto original = current.document_.serialize(current.path_);
                objectButton(current, 1);
                const auto viaMenu = current.document_.serialize(current.path_);
                require(current.edits_.undoCount() == 1 && current.document_.objects[1].editorHidden,
                        "Ocultar pelo menu nao criou uma edicao.");
                current.undo(false);
                objectRow(current, 1);
                pressKey(current, ImGuiKey_H);
                require(current.edits_.undoCount() == 1 && current.edits_.redoCount() == 0 &&
                        current.document_.serialize(current.path_) == viaMenu, "Atalho divergiu do menu.");
                pressKey(current, ImGuiKey_Z, true);
                require(current.document_.serialize(current.path_) == original && current.edits_.undoCount() == 0,
                        "Desfazer nao restaurou a cena em um passo.");
            }},
            {"T07 lista combina Ctrl e Shift sem sujar a cena",
             [&] {
                 const auto p = multiFixture(folder / "MultiList");
                 EditorApp current(p.file, folder / "multi-list/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, false, true);
                 require(current.selection_.size() == 3 &&
                             current.selection_.contains(current.document_.objects[2].id) && !current.dirty_,
                         "Intervalo na lista nao selecionou tres.");
                 objectRow(current, 2, true);
                 require(current.selection_.size() == 2 &&
                             !current.selection_.contains(current.document_.objects[2].id),
                         "Ctrl na lista nao removeu membro.");
                 objectRow(current, 2);
                 require(current.selection_.size() == 1 &&
                             current.selection_.active() == current.document_.objects[2].id &&
                             !current.dirty_,
                         "Clique simples nao substituiu selecao.");
             }},
            {"T07 visao 3D adiciona alterna e limpa selecao por clique",
             [&] {
                 const auto p = multiFixture(folder / "MultiView");
                 EditorApp current(p.file, folder / "multi-view/layout.json");
                 current.camera_ = {{0, 5, 12}, {0, .5f, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
                 frame(current);
                 frame(current);
                 objectViewport(current, {-4, .5f, 0});
                 objectViewport(current, {4, .5f, 0}, true);
                 require(current.selection_.size() == 2 &&
                             current.selection_.contains(current.document_.objects[1].id) &&
                             current.selection_.contains(current.document_.objects[3].id),
                         "Ctrl na visao nao somou selecao.");
                 objectViewport(current, {-4, .5f, 0}, true);
                 require(current.selection_.size() == 1 &&
                             current.selection_.active() == current.document_.objects[3].id,
                         "Ctrl na visao nao alternou membro.");
                 const auto *w = child("Visao 3D |");
                 click(current, {w->WorkRect.Max.x - 20, w->WorkRect.Min.y + 120});
                 require(current.selection_.size() == 0 && !current.dirty_,
                         "Clique no vazio nao limpou selecao.");
             }},
            {"T07 duplicar e excluir pelos atalhos geram uma acao por conjunto",
             [&] {
                 const auto p = multiFixture(folder / "MultiDuplicate");
                 EditorApp current(p.file, folder / "multi-duplicate/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 pressKey(current, ImGuiKey_D, true);
                 require(current.document_.objects.size() == 6 && current.selection_.size() == 2 &&
                             current.edits_.undoCount() == 1 &&
                             std::abs(current.document_.objects[5].position.x -
                                      current.document_.objects[4].position.x - 8) < .001f,
                         "Duplicacao via Ctrl+D falhou ou desmontou conjunto.");
                 pressKey(current, ImGuiKey_Delete);
                 require(current.document_.objects.size() == 4 && current.edits_.undoCount() == 2 &&
                             current.selection_.size() == 0,
                         "Delete nao removeu conjunto em uma acao.");
                 current.undo(false);
                 require(current.document_.objects.size() == 6, "Undo nao restaurou conjunto.");
                 current.undo(false);
                 require(current.document_.objects.size() == 4, "Undo nao removeu duplicacao inteira.");
                 current.clearRecovery();
             }},
            {"T07 botoes ocultar mostrar bloquear e desbloquear protegem geometria",
             [&] {
                 const auto p = multiFixture(folder / "MultiFlags");
                 EditorApp current(p.file, folder / "multi-flags/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 objectButton(current, 2);
                 require(current.document_.objects[1].editorLocked &&
                             current.document_.objects[3].editorLocked,
                         "Botao Bloquear nao protegeu conjunto.");
                 current.objectAction(ObjectAction::Delete);
                 current.selectionMove_ = {5, 0, 0};
                 current.transformSelection(TransformMode::Move);
                 require(current.document_.objects.size() == 4 &&
                             current.document_.objects[1].position.x == -4 &&
                             current.document_.objects[3].position.x == 4,
                         "Protecao deixou alterar geometria.");
                 // Errors reveal another panel; reset focus through a row before using the controls.
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 objectButton(current, 2, true);
                 require(!current.document_.objects[1].editorLocked &&
                             !current.document_.objects[3].editorLocked,
                         "Botao Desbloquear nao restaurou edicao.");
                 objectButton(current, 1);
                 require(current.document_.objects[1].editorHidden &&
                             current.document_.objects[3].editorHidden,
                         "Botao Ocultar nao ocultou conjunto.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     TakeScreenshot((qa / "t07-ocultos.png").u8string().c_str());
                 }
                 objectButton(current, 1, true);
                 require(!current.document_.objects[1].editorHidden &&
                             !current.document_.objects[3].editorHidden,
                         "Botao Mostrar nao restaurou conjunto.");
                 current.clearRecovery();
             }},
            {"T07 manipulador da visao transforma dois objetos e Esc cancela todo o gesto",
             [&] {
                 const auto p = multiFixture(folder / "MultiGizmo");
                 EditorApp current(p.file, folder / "multi-gizmo/layout.json");
                 current.camera_ = {{0, 4, 12}, {0, .5f, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 const auto initial = current.document_;
                 current.snap_ = true;
                 const auto handle = moveHandle(current);
                 frame(current, handle, true);
                 require(current.transformDrag_.active(), "Arrasto real do conjunto nao iniciou.");
                 for (int n = 1; n <= 8; ++n)
                     frame(current, {handle.x + n * 5, handle.y}, true);
                 frame(current, {handle.x + 40, handle.y}, false);
                 frame(current);
                 const auto moved = current.document_.objects[1].position.x - initial.objects[1].position.x;
                 require(current.edits_.undoCount() == 1 && moved > .2f &&
                             std::abs(moved / .25f - std::round(moved / .25f)) < .001f &&
                             std::abs(current.document_.objects[3].position.x -
                                      current.document_.objects[1].position.x - 8) < .001f,
                         "Gesto real nao preservou conjunto/snap/undo.");
                 current.undo(false);
                 const auto again = moveHandle(current);
                 frame(current, again, true);
                 frame(current, {again.x + 40, again.y}, true);
                 pressKey(current, ImGuiKey_Escape, false, false, {again.x + 40, again.y});
                 frame(current, {again.x + 40, again.y}, false);
                 frame(current);
                 require(!current.transformDrag_.active() && (current.edits_.undoCount() == 0) &&
                             sameTransform(current.document_.objects[1], initial.objects[1]) &&
                             sameTransform(current.document_.objects[3], initial.objects[3]),
                         "Esc restaurou so parte do conjunto.");
                 current.clearRecovery();
             }},
            {"T07 propriedades transformam conjunto com undo redo e escala uniforme",
             [&] {
                 const auto p = multiFixture(folder / "MultiTransform");
                 EditorApp current(p.file, folder / "multi-transform/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 const auto initial = current.document_;
                 const auto offset =
                     Vector3Subtract(initial.objects[3].position, initial.objects[1].position);
                 current.selectionMove_ = {0, 2, 1};
                 current.transformSelection(TransformMode::Move);
                 require(current.edits_.undoCount() == 1 &&
                             Vector3Distance(Vector3Subtract(current.document_.objects[3].position,
                                                             current.document_.objects[1].position),
                                             offset) < .001f,
                         "Mover conjunto perdeu offset.");
                 current.selectionRotation_ = {0, 90, 0};
                 current.transformSelection(TransformMode::Rotate);
                 current.selectionScale_ = 2;
                 current.transformSelection(TransformMode::Scale);
                 require(current.edits_.undoCount() == 3 &&
                             std::abs(Vector3Distance(current.document_.objects[3].position,
                                                      current.document_.objects[1].position) -
                                      16) < .001f &&
                             current.document_.objects[1].scale.y == 2,
                         "Rotacao/escala do conjunto divergiu.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     TakeScreenshot((qa / "t07-conjunto.png").u8string().c_str());
                     SetWindowSize(1100, 700);
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     TakeScreenshot((qa / "t07-conjunto-1100.png").u8string().c_str());
                     SetWindowSize(1440, 900);
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                 }
                 for (int n = 0; n < 3; ++n)
                     current.undo(false);
                 require(sameTransform(current.document_.objects[1], initial.objects[1]) &&
                             sameTransform(current.document_.objects[3], initial.objects[3]),
                         "Undo nao restaurou ambos.");
                 for (int n = 0; n < 3; ++n)
                     current.undo(true);
                 require(current.document_.objects[1].scale.y == 2, "Redo nao refez conjunto.");
                 current.clearRecovery();
             }},
            {"T07 ocultos e bloqueados salvam recuperam reabrem e continuam no runtime",
             [&] {
                 const auto p = multiFixture(folder / "MultiPersist");
                 const auto prefs = folder / "multi-persist/layout.json";
                 {
                     EditorApp writer(p.file, prefs);
                     writer.selectObject(writer.document_.objects[1].id);
                     writer.objectAction(ObjectAction::Hide);
                     writer.objectAction(ObjectAction::Lock);
                     writer.checkpointRecovery();
                 }
                 {
                     EditorApp restored({}, prefs);
                     recoveryButton(restored, 0);
                     require(restored.document_.objects[1].editorHidden &&
                                 restored.document_.objects[1].editorLocked && restored.save(false),
                             "Recuperacao nao preservou flags.");
                 }
                 EditorApp reopened(p.file, prefs);
                 frame(reopened);
                 require(reopened.document_.objects[1].editorHidden &&
                             reopened.document_.objects[1].editorLocked &&
                             reopened.renderer_.collisions(reopened.document_).solids.size() == 4,
                         "Reabertura/runtime perdeu objetos.");
                 const Ray ray{{-4, 4, 0}, {0, -1, 0}};
                 const auto author = reopened.renderer_.raycast(reopened.document_, ray, true);
                 const auto game = reopened.renderer_.raycast(reopened.document_, ray);
                 require(author.hit && game.hit && author.point.y < .1f && game.point.y > .9f,
                         "Visibilidade de autoria confundida com a do jogo.");
                 reopened.play();
                 require(reopened.simulation_.active(), "Teste nao iniciou com objeto oculto.");
                 reopened.stop();
                 const auto runtime = folder / "multi-runtime.exe";
                 {
                     std::ofstream out(runtime);
                     out << "runtime fixture";
                 }
                 prepareRuntimeFixture(runtime);
                 const auto target = folder / "MultiExport";
                 engine::exportProject(*reopened.project_, runtime, target);
                 const auto exported = engine::SceneDocument::load(target / "Data/Inicial.scene.json");
                 require(exported.objects.size() == 4 && engine::sceneCollisions(exported).solids.size() == 4,
                         "Exportacao excluiu objetos ocultos.");
                 if (!qa.empty())
                     engine::exportProject(*reopened.project_,
                                           fs::path(GetApplicationDirectory()) / "bin/game_runtime.exe",
                                           qa / "t07-export");
             }},
            {"T07 selecionar todos respeita protecoes e atalhos nao escapam de campos",
             [&] {
                 const auto p = multiFixture(folder / "MultiFocus");
                 EditorApp current(p.file, folder / "multi-focus/layout.json");
                 objectRow(current, 1);
                 pressKey(current, ImGuiKey_A, true);
                 require(current.selection_.size() == 3 &&
                             !current.selection_.contains(current.document_.objects[0].id),
                         "Ctrl+A selecionou chao bloqueado.");
                 current.objectAction(ObjectAction::Hide);
                 require(!selectionEditable(current.document_, current.selection_.ids()),
                         "Ocultos continuaram editaveis.");
                 current.objectAction(ObjectAction::ShowAll);
                 current.layout_.messages = false;
                 current.revealMessages_ = false;
                 frame(current);
                 search(current, "Caixa");
                 auto *w = ImGui::FindWindowByName("Projeto | Recursos");
                 // Resources have no object shortcuts, independently of the search field state.
                 click(current, {w->Pos.x + 20, w->Pos.y + 45});
                 const auto count = current.document_.objects.size();
                 pressKey(current, ImGuiKey_Delete);
                 pressKey(current, ImGuiKey_D, true);
                 require(current.document_.objects.size() == count,
                         "Atalho de objeto escapou para Recursos.");
                 current.clearRecovery();
             }},
            {"T08 criar grupo vazio pela lista permite organizar sem malha",
             [&] {
                 const auto p = multiFixture(folder / "TreeEmpty");
                 EditorApp current(p.file, folder / "tree-empty/layout.json");
                 frame(current);
                 frame(current);
                 const auto *w = ImGui::FindWindowByName("Cena");
                 const auto &style = ImGui::GetStyle();
                 float x = w->DC.CursorStartPos.x;
                 for (const char *label : {"+ Bloco", "+ Chao"})
                     x += ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x + style.ItemSpacing.x;
                 click(current, {x + 25, w->DC.CursorStartPos.y + ImGui::GetFrameHeight() * .5f});
                 require(current.document_.objects.size() == 5 && current.document_.objects.back().group &&
                             current.document_.objects.back().asset.empty() &&
                             current.selection_.size() == 1 && current.edits_.undoCount() == 1,
                         "Botao + Grupo nao criou no vazio.");
                 current.undo(false);
                 require(current.document_.objects.size() == 4, "Undo nao removeu grupo vazio.");
                 current.clearRecovery();
             }},
            {"T08 botao agrupa arvore recolhe expande e desfaz sem mover filhos",
             [&] {
                 const auto p = multiFixture(folder / "TreeGroup");
                 EditorApp current(p.file, folder / "tree-group/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 const auto first = current.document_.objects[1].id;
                 const auto second = current.document_.objects[3].id;
                 hierarchyButton(current, 0);
                 require(current.document_.objects.size() == 5 && current.selection_.size() == 1 &&
                             current.document_.objects.back().group && current.edits_.undoCount() == 1,
                         "Botao Agrupar nao criou grupo.");
                 const auto group = current.selection_.active();
                 frame(current);
                 frame(current);
                 require(current.hierarchyRows_.size() == 5 && current.hierarchyRows_[2] == group &&
                             std::abs(engine::SceneGraph(current.document_).world(first).m12 + 4) < .001f,
                         "Arvore ou posicao dos filhos incorreta.");
                 const auto *list = child("ListaObjetos");
                 click(current, {list->DC.CursorStartPos.x + 7,
                                 list->DC.CursorStartPos.y + 2 * ImGui::GetTextLineHeightWithSpacing() +
                                     ImGui::GetTextLineHeight() * .5f});
                 frame(current);
                 frame(current);
                 require(current.hierarchyRows_.size() == 3 && current.edits_.undoCount() == 1,
                         "Recolher modificou cena ou deixou filhos visiveis na lista.");
                 objectRow(current, 1, false, true);
                 require(current.selection_.size() == 2 && !current.selection_.contains(first) &&
                             !current.selection_.contains(second),
                         "Shift incluiu filhos de ramo recolhido.");
                 current.undo(false);
                 require(current.document_.objects.size() == 4 && current.document_.objects[1].parent.empty(),
                         "Undo nao desfez agrupamento.");
                 current.clearRecovery();
             }},
            {"T08 seletor de pai preserva mundo e permite remover parentesco",
             [&] {
                 const auto p = multiFixture(folder / "TreeParent");
                 EditorApp current(p.file, folder / "tree-parent/layout.json");
                 objectRow(current, 1);
                 const auto id = current.selection_.active();
                 parentChoice(current, 3); // Box 1: menu begins with root then the four objects.
                 hierarchyButton(current, 2);
                 require(current.document_.objects[1].parent == current.document_.objects[2].id &&
                             std::abs(engine::SceneGraph(current.document_).world(id).m12 + 4) < .001f &&
                             current.edits_.undoCount() == 1,
                         "Aplicar pai moveu filho ou nao aplicou.");
                 parentChoice(current, 0);
                 hierarchyButton(current, 2);
                 require(current.document_.objects[1].parent.empty() && current.edits_.undoCount() == 2 &&
                             current.document_.objects[1].position.x == -4,
                         "Remover pai perdeu transformacao mundial.");
                 current.clearRecovery();
             }},
            {"T08 gizmo do grupo move descendentes e Ctrl+Z restaura subarvore",
             [&] {
                 const auto p = multiFixture(folder / "TreeGizmo");
                 EditorApp current(p.file, folder / "tree-gizmo/layout.json");
                 current.camera_ = {{0, 4, 12}, {0, .5f, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 hierarchyButton(current, 0);
                 const auto first = current.document_.objects[1].id, second = current.document_.objects[3].id;
                 const auto a = engine::SceneGraph(current.document_).world(first),
                            b = engine::SceneGraph(current.document_).world(second);
                 const auto handle = moveHandle(current);
                 frame(current, handle, true);
                 for (int n = 1; n <= 8; ++n)
                     frame(current, {handle.x + n * 5, handle.y}, true);
                 frame(current, {handle.x + 40, handle.y}, false);
                 frame(current);
                 const auto delta = engine::SceneGraph(current.document_).world(first).m12 - a.m12;
                 require(delta > .2f && current.edits_.undoCount() == 2 &&
                             std::abs(engine::SceneGraph(current.document_).world(second).m12 - b.m12 -
                                      delta) < .001f,
                         "Gizmo nao moveu subarvore como conjunto.");
                 current.undo(false);
                 require(std::abs(engine::SceneGraph(current.document_).world(first).m12 - a.m12) < .001f,
                         "Undo do gesto nao restaurou filho.");
                 current.clearRecovery();
             }},
            {"T08 desagrupar pelo botao preserva filhos e historico",
             [&] {
                 const auto p = multiFixture(folder / "TreeUngroup");
                 EditorApp current(p.file, folder / "tree-ungroup/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 hierarchyButton(current, 0);
                 const auto group = current.selection_.active();
                 hierarchyButton(current, 1);
                 require(current.document_.objects.size() == 4 && current.selection_.size() == 2 &&
                             current.edits_.undoCount() == 2 && current.document_.objects[1].position.x == -4 &&
                             current.document_.objects[3].position.x == 4,
                         "Desagrupar perdeu filhos ou suas posicoes.");
                 current.undo(false);
                 const engine::SceneGraph graph(current.document_);
                 require(current.document_.objects[graph.index(group)].group &&
                             graph.children(graph.index(group)).size() == 2,
                         "Undo nao restaurou grupo.");
                 current.clearRecovery();
             }},
            {"T08 duplicar excluir subarvore e bloquear filho protege grupo",
             [&] {
                 const auto p = multiFixture(folder / "TreeActions");
                 EditorApp current(p.file, folder / "tree-actions/layout.json");
                 objectRow(current, 1);
                 objectRow(current, 3, true);
                 hierarchyButton(current, 0);
                 const auto group = current.selection_.active(), childId = current.document_.objects[1].id;
                 current.objectAction(ObjectAction::Duplicate);
                 require(current.document_.objects.size() == 8, "Duplicacao nao copiou grupo e dois filhos.");
                 current.objectAction(ObjectAction::Delete);
                 require(current.document_.objects.size() == 5, "Exclusao deixou filhos orfaos.");
                 current.selectObject(childId);
                 current.objectAction(ObjectAction::Lock);
                 current.selectObject(group);
                 current.selectionMove_ = {3, 0, 0};
                 current.transformSelection(TransformMode::Move);
                 require(std::abs(engine::SceneGraph(current.document_).world(childId).m12 + 4) < .001f &&
                             !selectionEditable(current.document_, {group}),
                         "Pai moveu filho bloqueado.");
                 current.clearRecovery();
             }},
            {"T08 hierarquia recupera reabre exporta com malha raio e colisao concordando",
             [&] {
                 const auto p = multiFixture(folder / "TreePersistence");
                 const auto prefs = folder / "tree-persistence/layout.json";
                 std::string group, childId;
                 {
                     EditorApp writer(p.file, prefs);
                     objectRow(writer, 1);
                     objectRow(writer, 3, true);
                     hierarchyButton(writer, 0);
                     group = writer.selection_.active();
                     childId = writer.document_.objects[1].id;
                     writer.selectionRotation_ = {0, 30, 0};
                     writer.transformSelection(TransformMode::Rotate);
                     writer.selectionMove_ = {2, 2, 0};
                     writer.transformSelection(TransformMode::Move);
                     writer.checkpointRecovery();
                 }
                 {
                     EditorApp restored({}, prefs);
                     recoveryButton(restored, 0);
                     require(restored.save(false), "Recuperacao da arvore nao salvou.");
                 }
                 EditorApp reopened(p.file, prefs);
                 frame(reopened);
                 reopened.selectObject(group);
                 frame(reopened);
                 const engine::SceneGraph graph(reopened.document_);
                 const auto world = graph.world(childId);
                 const auto index = graph.index(childId);
                 const auto *asset = reopened.document_.asset(reopened.document_.objects[index].asset);
                 const auto box = engine::matrixBounds(world, asset->bounds);
                 const auto hit =
                     reopened.renderer_.raycast(reopened.document_, {{world.m12, 10, world.m14}, {0, -1, 0}});
                 const auto collision = reopened.renderer_.collisions(reopened.document_);
                 require(hit.hit && std::abs(hit.point.y - box.max.y) < .001f &&
                             collision.solids.size() == 4 &&
                             Vector3Distance(collision.solids[1].bounds.min, box.min) < .001f,
                         "Malha e colisao divergem apos reabrir.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "t08-hierarquia.png").u8string().c_str());
                     SetWindowSize(1100, 700);
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "t08-hierarquia-1100.png").u8string().c_str());
                     SetWindowSize(1440, 900);
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     engine::exportProject(*reopened.project_,
                                           fs::path(GetApplicationDirectory()) / "bin/game_runtime.exe",
                                           qa / "t08-export");
                 }
                 const auto runtime = folder / "tree-runtime.exe";
                 {
                     std::ofstream out(runtime);
                     out << "runtime fixture";
                 }
                 prepareRuntimeFixture(runtime);
                 engine::exportProject(*reopened.project_, runtime, folder / "TreeExport");
                 const auto exported =
                     engine::SceneDocument::load(folder / "TreeExport/Data/Inicial.scene.json");
                 require(exported.objects.size() == 5 &&
                             engine::SceneGraph(exported)
                                     .children(engine::SceneGraph(exported).index(group))
                                     .size() == 2 &&
                             std::abs(engine::SceneGraph(exported).world(childId).m12 - world.m12) < .001f,
                         "Exportacao perdeu a hierarquia.");
             }},
            {"T09 adicionar colisao a no vazio usa menu real e historico",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsAdd");
                 EditorApp current(p.file, folder / "components-add/layout.json");
                 frame(current);
                 current.organizeHierarchy(EditorApp::HierarchyAction::EmptyGroup);
                 const auto id = current.selection_.active();
                 const auto index = engine::SceneGraph(current.document_).index(id);
                 const auto history = current.edits_.undoCount();
                 componentAdd(current, 2);
                 require(current.document_.objects[index].collision &&
                             !current.document_.objects[index].boxCollider.fitModel &&
                             !current.document_.objects[index].group && current.edits_.undoCount() == history + 1,
                         "Menu nao adicionou caixa independente ou perdeu historico.");
                 current.undo(false);
                 require(!current.document_.objects[index].collision &&
                             current.document_.objects[index].group,
                         "Desfazer nao removeu componente.");
                 current.undo(true);
                 require(current.document_.objects[index].collision, "Refazer nao restaurou componente.");
             }},
            {"T09 remover componentes no inspetor preserva identidade e desfazer",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsRemove");
                 EditorApp current(p.file, folder / "components-remove/layout.json");
                 frame(current);
                 current.selectObject(current.document_.objects[1].id);
                 const auto id = current.selection_.active();
                 componentClick(current, ComponentWidget::RemoveCollision);
                 require(!current.document_.objects[1].collision && current.edits_.undoCount() == 1,
                         "Botao nao removeu caixa.");
                 componentClick(current, ComponentWidget::RemoveModel);
                 require(current.document_.objects[1].asset.empty() && current.document_.objects[1].group &&
                             current.document_.objects[1].id == id && current.edits_.undoCount() == 2,
                         "Botao nao removeu modelo ou alterou identidade.");
                 current.undo(false);
                 require(!current.document_.objects[1].asset.empty() &&
                             !current.document_.objects[1].collision,
                         "Desfazer modelo falhou.");
                 current.undo(false);
                 require(current.document_.objects[1].collision, "Desfazer caixa falhou.");
             }},
            {"T09 modelo ativo e colisao ativa sao controles independentes",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsEnabled");
                 EditorApp current(p.file, folder / "components-enabled/layout.json");
                 frame(current);
                 current.selectObject(current.document_.objects[1].id);
                 componentClick(current, ComponentWidget::ModelEnabled);
                 require(!current.document_.objects[1].modelEnabled &&
                             current.renderer_.collisions(current.document_).solids.size() == 4,
                         "Modelo ativo alterou colisao.");
                 componentClick(current, ComponentWidget::CollisionEnabled);
                 require(!current.document_.objects[1].boxCollider.enabled &&
                             current.document_.objects[1].collision &&
                             current.renderer_.collisions(current.document_).solids.size() == 3,
                         "Colisao ativa removeu dados ou ignorou estado.");
                 require(current.save(false), "Salvar componentes desativados falhou.");
                 EditorApp reopened(p.file, folder / "components-enabled-2/layout.json");
                 frame(reopened);
                 require(!reopened.document_.objects[1].modelEnabled &&
                             !reopened.document_.objects[1].boxCollider.enabled &&
                             reopened.document_.objects[1].collision,
                         "Reabrir perdeu ativacao independente.");
             }},
            {"T09 dependencia de modelo gera erro claro sem destruir componente",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsDependency");
                 EditorApp current(p.file, folder / "components-dependency/layout.json");
                 frame(current);
                 current.selectObject(current.document_.objects[1].id);
                 const auto asset = current.document_.objects[1].asset;
                 componentClick(current, ComponentWidget::RemoveModel);
                 require(current.document_.objects[1].asset == asset && !current.dirty_ &&
                             (current.edits_.undoCount() == 0) && current.statusLevel_ == MessageLevel::Error &&
                             current.status_.find("depende") != std::string::npos,
                         "Dependencia invalida alterou cena ou nao explicou erro.");
             }},
            {"T09 campos da caixa manual refletem tamanho centro e raio real",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsManual");
                 EditorApp current(p.file, folder / "components-manual/layout.json");
                 frame(current);
                 current.selectObject(current.document_.objects[1].id);
                 componentClick(current, ComponentWidget::FitModel);
                 require(!current.document_.objects[1].boxCollider.fitModel,
                         "Ajustar ao modelo nao desligou.");
                 componentNumber(current, ComponentWidget::CenterX, "2.5");
                 componentNumber(current, ComponentWidget::SizeX, "3");
                 const auto &o = current.document_.objects[1];
                 require(std::abs(o.boxCollider.center.x - 2.5f) < .001f &&
                             std::abs(o.boxCollider.size.x - 3) < .001f,
                         "Campos numericos nao editaram caixa.");
                 componentClick(current, ComponentWidget::RemoveModel);
                 const auto &edited = current.document_.objects[1];
                 const auto box =
                     engine::matrixBounds(engine::SceneGraph(current.document_).world(edited.id),
                                          *engine::localColliderBounds(current.document_, edited));
                 const auto center = Vector3Scale(Vector3Add(box.min, box.max), .5f);
                 const auto hit =
                     current.renderer_.raycast(current.document_, {{center.x, 10, center.z}, {0, -1, 0}});
                 require(edited.asset.empty() && hit.hit && std::abs(hit.point.y - box.max.y) < .001f &&
                             current.renderer_.collisions(current.document_).solids.size() == 4,
                         "Raio ou fisica ignorou caixa sem malha.");
                 current.showBounds_ = true;
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     TakeScreenshot((qa / "t09-caixa-manual.png").u8string().c_str());
                 }
             }},
            {"T09 grupo recebe modelo pelo menu e pode trocar o recurso",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsModel");
                 EditorApp current(p.file, folder / "components-model/layout.json");
                 frame(current);
                 auto asset = current.document_.assets.front();
                 asset.id = "another";
                 current.document_.assets.push_back(asset);
                 current.organizeHierarchy(EditorApp::HierarchyAction::EmptyGroup);
                 const auto index = current.document_.objects.size() - 1;
                 componentAdd(current, 1);
                 require(!current.document_.objects[index].asset.empty() &&
                             !current.document_.objects[index].group,
                         "Adicionar modelo nao converteu no.");
                 componentClick(current, ComponentWidget::Resource);
                 const auto &stack = ImGui::GetCurrentContext()->OpenPopupStack;
                 require(!stack.empty() && stack.back().Window, "Seletor de recurso nao abriu.");
                 const auto *w = stack.back().Window;
                 click(current, {w->DC.CursorStartPos.x + 50, w->DC.CursorStartPos.y +
                                                                  ImGui::GetTextLineHeightWithSpacing() +
                                                                  ImGui::GetTextLineHeight() * .5f});
                 require(current.document_.objects[index].asset == "another" &&
                             current.document_.objects[index].assetOverride,
                         "Troca de recurso nao respondeu.");
             }},
            {"T09 testar bloqueia componentes e movimento nao altera autoria",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsSession");
                 EditorApp current(p.file, folder / "components-session/layout.json");
                 frame(current);
                 current.selectObject(current.document_.objects[1].id);
                 componentClick(current, ComponentWidget::FitModel);
                 require(current.save(false), "Preparar cena de teste falhou.");
                 const auto before = fileText(p.startScene);
                 const auto history = current.edits_.undoCount();
                 const auto point = componentPoint(current, ComponentWidget::CollisionEnabled);
                 current.play();
                 frame(current);
                 click(current, point);
                 require(current.simulation_.active() && current.document_.objects[1].boxCollider.enabled &&
                             current.edits_.undoCount() == history,
                         "Teste permitiu alterar componente.");
                 engine::MovementInput input;
                 input.direction.z = 1;
                 const auto initial = current.simulation_.session.position();
                 for (int n = 0; n < 90; ++n)
                     current.simulation_.session.update(1.f / 60, input);
                 require(Vector3Distance(initial, current.simulation_.session.position()) > .5f,
                         "Sessao nao simulou movimento.");
                 current.stop();
                 require(current.save(false) && fileText(p.startScene) == before && !current.dirty_,
                         "Simulacao alterou dados editaveis.");
             }},
            {"T09 recuperar salvar e exportar preserva componentes e hierarquia",
             [&] {
                 const auto p = multiFixture(folder / "ComponentsRecovery");
                 const auto prefs = folder / "components-recovery/layout.json";
                 std::string id;
                 {
                     EditorApp writer(p.file, prefs);
                     frame(writer);
                     writer.selectObject(writer.document_.objects[1].id);
                     id = writer.selection_.active();
                     componentClick(writer, ComponentWidget::FitModel);
                     componentNumber(writer, ComponentWidget::SizeX, "2.75");
                     componentClick(writer, ComponentWidget::ModelEnabled);
                     writer.selectObject(writer.document_.objects[3].id, true);
                     writer.organizeHierarchy(EditorApp::HierarchyAction::Group);
                     // Include a collider-only object in the runnable package.
                     writer.organizeHierarchy(EditorApp::HierarchyAction::EmptyGroup);
                     componentAdd(writer, 2);
                     auto &volume = writer.document_.objects.back();
                     volume.name = "Colisor independente";
                     volume.position = {7, 1, 0};
                     volume.boxCollider.size = {2, 2, 2};
                     writer.updateRecovery(31);
                     require(writer.recovery_ && fs::exists(writer.recovery_->file()),
                             "Componentes nao geraram recuperacao.");
                 }
                 EditorApp restored({}, prefs);
                 recoveryButton(restored, 0);
                 const engine::SceneGraph graph(restored.document_);
                 const auto index = graph.index(id);
                 require(!restored.document_.objects[index].modelEnabled &&
                             !restored.document_.objects[index].boxCollider.fitModel &&
                             std::abs(restored.document_.objects[index].boxCollider.size.x - 2.75f) < .001f &&
                             !restored.document_.objects[index].parent.empty() && restored.save(false),
                         "Recuperacao perdeu componentes ou hierarquia.");
                 const auto runtime = fs::path(GetApplicationDirectory()) / "bin/game_runtime.exe";
                 const auto target = qa.empty() ? folder / "ComponentsExport" : qa / "t09-export";
                 engine::exportProject(*restored.project_, runtime, target);
                 const auto exported = engine::SceneDocument::load(target / "Data/Inicial.scene.json");
                 const auto &o = exported.objects[engine::SceneGraph(exported).index(id)];
                 require(!o.modelEnabled && !o.boxCollider.fitModel &&
                             std::abs(o.boxCollider.size.x - 2.75f) < .001f &&
                             exported.assets[0].file.parent_path() == target / "Data/Resources" &&
                             engine::sceneCollisions(exported).solids.size() == 5 &&
                             exported.objects.back().asset.empty() && exported.objects.back().collision &&
                             !exported.objects.back().boxCollider.fitModel,
                         "Exportacao perdeu componentes ou caminhos portaveis.");
                 restored.selectObject(id);
                 restored.showBounds_ = true;
                 restored.layout_.inspectorWidth = 390;
                 componentPoint(restored, ComponentWidget::ModelEnabled);
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(restored);
                     TakeScreenshot((qa / "t09-componentes.png").u8string().c_str());
                     SetWindowSize(1100, 700);
                     componentPoint(restored, ComponentWidget::CollisionEnabled);
                     for (int n = 0; n < 4; ++n)
                         frame(restored);
                     TakeScreenshot((qa / "t09-componentes-1100.png").u8string().c_str());
                     SetWindowSize(1440, 900);
                     frame(restored);
                 }
             }},
            {"T10 atualizar pelo inspetor preserva rotacao pequena e nao ocupa historico sem novidades", [&] {
                 const auto p = multiFixture(folder / "PrefabPrecision");
                 EditorApp current(p.file, folder / "prefab-precision/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 const auto root = current.selection_.active();
                 const auto id = current.document_.prefabs[0].bindings[1].object;
                 const auto rotation = QuaternionFromAxisAngle({0, 1, 0}, .1f * DEG2RAD);
                 current.document_.objects[engine::SceneGraph(current.document_).index(id)].rotation = rotation;
                 current.dirty_ = true;
                 require(current.save(false), "Fixture de precisao nao salvou.");
                 current.selectObject(id);
                 const auto history = current.edits_.undoCount();
                 prefabClick(current, 2);
                 require(!current.dirty_ && current.edits_.undoCount() == history,
                         "Atualizar mesma revisao criou alteracao ou historico.");
                 auto source = engine::loadPrefab(file);
                 source.objects[1].name = "Mudou na origem";
                 source.save(file);
                 prefabClick(current, 2);
                 const auto &updated = current.document_.objects[engine::SceneGraph(current.document_).index(id)];
                 require(engine::sameRotation(updated.rotation, rotation) && updated.name == "Mudou na origem" &&
                             current.dirty_ && current.edits_.undoCount() == history + 1,
                         "Atualizar no inspetor apagou rotacao ou criou historico incorreto.");
                 current.undo(false);
                 require(engine::sameRotation(current.document_.objects[engine::SceneGraph(current.document_).index(id)].rotation,
                                              rotation), "Desfazer apagou a rotacao local.");
                 current.selectObject(root);
                 source.objects.erase(source.objects.begin() + 1);
                 source.save(file);
                 prefabClick(current, 2);
                 require(engine::sameRotation(current.document_.objects[engine::SceneGraph(current.document_).index(id)].rotation,
                                              rotation), "Origem removida apagou filho editado.");
             }},
            {"T10 origem alterada ou ausente pode ser conferida sem editar a cena", [&] {
                 const auto p = multiFixture(folder / "PrefabStatus");
                 EditorApp current(p.file, folder / "prefab-status/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 require(current.save(false), "Fixture de status nao salvou.");
                 checkPrefabSource(current);
                 const auto previous = current.document_.prefabs[0].revision;
                 require(current.prefabSourceRevision_ && current.prefabSourceRevision_->hash == previous,
                         "Origem atual nao foi reconhecida.");
                 auto source = engine::loadPrefab(file);
                 source.name = "Outra revisao";
                 source.save(file);
                 checkPrefabSource(current);
                 require(current.prefabSourceRevision_ && current.prefabSourceRevision_->hash != previous &&
                             current.document_.prefabs[0].revision == previous && !current.dirty_,
                         "Conferir origem atualizou instancia ou perdeu revisao.");
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(current); // Let wrapping settle and remove hover tooltips from the capture.
                     TakeScreenshot((qa / "consolidacao-b-origem.png").u8string().c_str());
                     SetWindowSize(1100, 700);
                     checkPrefabSource(current);
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     TakeScreenshot((qa / "consolidacao-b-origem-1100.png").u8string().c_str());
                     SetWindowSize(1440, 900);
                     frame(current);
                 }
                 fs::remove(file);
                 checkPrefabSource(current);
                 require(current.prefabSourceRevision_ && !current.prefabSourceRevision_->exists &&
                             !current.dirty_ && current.document_.prefabs.size() == 1,
                         "Conferir origem ausente alterou a cena.");
             }},
            {"T10 secoes recolhem sem edicoes e comandos incompatíveis da raiz ficam inativos", [&] {
                 const auto p = multiFixture(folder / "PrefabSections");
                 EditorApp current(p.file, folder / "prefab-sections/layout.json");
                 frame(current);
                 createUiPrefab(current);
                 prefabLibraryButton(current);
                 require(current.save(false), "Fixture de secoes nao salvou.");
                 const auto history = current.edits_.undoCount();
                 const auto status = current.status_;
                 componentAdd(current, 1); // Model on linked root must be disabled before invoking a command.
                 require(current.edits_.undoCount() == history && !current.dirty_ && current.status_ == status,
                         "Adicionar componente na raiz executou comando invalido.");
                 pressKey(current, ImGuiKey_Escape);
                 // A disabled combo item can retain navigation focus. Dismiss the
                 // popup by clicking unused header space before testing other sections.
                 click(current,{700,15});
                 require(ImGui::GetCurrentContext()->OpenPopupStack.empty(),"Menu de componente permaneceu aberto.");
                 auto *inspector = ImGui::FindWindowByName("Propriedades");
                 ImGui::SetScrollY(inspector, 0);
                 hierarchyButton(current, 1);
                 require(current.edits_.undoCount() == history && !current.dirty_ && current.status_ == status,
                         "Desagrupar raiz vinculada executou comando invalido.");
                 for (const char *panel : {"HierarquiaObjetos", "PrefabsObjeto", "ComponentesObjeto"}) {
                     const auto header = [&] {
                         const auto *w = child(panel);
                         return ImVec2{w->DC.CursorStartPos.x + 55,
                                       w->DC.CursorStartPos.y + ImGui::GetFrameHeight() * .5f};
                     };
                     const auto headerPoint = inspectorPoint(current, header);
                     const auto expanded = child(panel)->Size.y;
                     click(current, headerPoint);
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     require(child(panel)->Size.y < expanded && current.edits_.undoCount() == history && !current.dirty_,
                             (std::string("Recolher secao: ")+panel+" antes="+std::to_string(expanded)+
                              " depois="+std::to_string(child(panel)->Size.y)+" historico="+
                              std::to_string(current.edits_.undoCount())+" esperado="+std::to_string(history)+
                              " dirty="+std::to_string(current.dirty_)).c_str());
                     click(current, inspectorPoint(current, header));
                     for (int n = 0; n < 4; ++n)
                         frame(current);
                     require(child(panel)->Size.y > ImGui::GetFrameHeightWithSpacing() * 2,
                             "Secao nao voltou a expandir.");
                 }
             }},
            {"T10 criar prefab pelo inspetor mantem cena e instanciar pela biblioteca aceita historico",
             [&] {
                 const auto p = multiFixture(folder / "PrefabCreate");
                 EditorApp current(p.file, folder / "prefab-create/layout.json");
                 frame(current);
                 const auto before = fileText(p.startScene);
                 const auto count = current.document_.objects.size();
                 const auto file = createUiPrefab(current);
                 require(!current.dirty_ && (current.edits_.undoCount() == 0) && fileText(p.startScene) == before,
                         "Criar recurso alterou cena.");
                 search(current, "Pedras.prefab");
                 clickResource(current, true);
                 require(current.document_.prefabs.size() == 1 &&
                             current.document_.objects.size() == count + 3 && current.edits_.undoCount() == 1,
                         "Duplo clique nao instanciou prefab.");
                 const auto id = current.selection_.active();
                 current.undo(false);
                 require(current.document_.prefabs.empty() && fs::exists(file),
                         "Desfazer removeu recurso ou manteve vinculo.");
                 current.undo(true);
                 require(current.document_.prefabs[0].root == id &&
                             current.document_.objects.size() == count + 3,
                         "Refazer perdeu IDs.");
             }},
            {"T10 botao da biblioteca cria tres instancias independentes",
             [&] {
                 const auto p = multiFixture(folder / "PrefabInstances");
                 EditorApp current(p.file, folder / "prefab-instances/layout.json");
                 frame(current);
                 createUiPrefab(current);
                 for (int n = 0; n < 3; ++n)
                     prefabLibraryButton(current);
                 require(current.document_.prefabs.size() == 3 && current.document_.objects.size() == 13,
                         "Biblioteca nao criou tres instancias.");
                 const auto ids = current.document_.prefabs;
                 require(ids[0].root != ids[1].root && ids[1].root != ids[2].root &&
                             current.document_.assets.size() == 1,
                         "Instancias compartilham IDs ou duplicaram recursos.");
                 current.selection_.set({ids[0].root});
                 current.selectionMove_ = {-5, 0, 0};
                 current.transformSelection(TransformMode::Move);
                 require(std::abs(engine::SceneGraph(current.document_).world(ids[1].root).m12) < .001f,
                         "Mover primeira alterou outra instancia.");
             }},
            {"T10 publicar origem e atualizar instancia preserva ajustes locais",
             [&] {
                 const auto p = multiFixture(folder / "PrefabUpdate");
                 EditorApp current(p.file, folder / "prefab-update/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 const auto a = current.selection_.active();
                 current.addPrefabToScene(file);
                 const auto b = current.selection_.active();
                 const auto sourceChild = current.document_.prefabs[0].bindings[1].object,
                            targetChild = current.document_.prefabs[1].bindings[1].object;
                 current.selectObject(sourceChild);
                 componentClick(current, ComponentWidget::FitModel);
                 componentNumber(current, ComponentWidget::SizeX, "2.5");
                 current.selectObject(a);
                 prefabClick(current, 4);
                 require(std::abs(engine::loadPrefab(file).objects[1].boxCollider.size.x - 2.5f) < .001f,
                         "Publicar botao nao atualizou recurso.");
                 auto &local =
                     current.document_.objects[engine::SceneGraph(current.document_).index(targetChild)];
                 local.name = "Minha pedra";
                 local.nameOverride = true;
                 current.selectObject(b);
                 prefabClick(current, 2);
                 const auto &result =
                     current.document_.objects[engine::SceneGraph(current.document_).index(targetChild)];
                 require(result.name == "Minha pedra" && !result.boxCollider.fitModel &&
                             std::abs(result.boxCollider.size.x - 2.5f) < .001f,
                         "Atualizacao nao mesclou origem e ajustes locais.");
                 require(current.save(false), "Salvar instancia atualizada falhou.");
                 EditorApp reopened(p.file, folder / "prefab-update-2/layout.json");
                 frame(reopened);
                 require(
                     reopened.document_.prefabs.size() == 2 &&
                         reopened.document_.objects[engine::SceneGraph(reopened.document_).index(targetChild)]
                                 .name == "Minha pedra",
                     "Reabrir perdeu vinculo ou override.");
             }},
            {"T10 restaurar origem recupera exclusoes e preserva posicionamento com desfazer",
             [&] {
                 const auto p = multiFixture(folder / "PrefabReset");
                 EditorApp current(p.file, folder / "prefab-reset/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 const auto root = current.selection_.active();
                 const auto childId = current.document_.prefabs[0].bindings[1].object;
                 current.selectionMove_ = {5, 2, 1};
                 current.transformSelection(TransformMode::Move);
                 const auto matrix = engine::SceneGraph(current.document_).world(root);
                 current.selectObject(childId);
                 current.objectAction(ObjectAction::Delete);
                 current.selectObject(root);
                 prefabClick(current, 2);
                 require(current.document_.objects.size() == 6, "Atualizar ressuscitou exclusao local.");
                 const auto history = current.edits_.undoCount();
                 prefabClick(current, 3);
                 const auto now = engine::SceneGraph(current.document_).world(root);
                 require(current.document_.objects.size() == 7 && current.edits_.undoCount() == history + 1 &&
                             std::abs(now.m12 - matrix.m12) < .001f && std::abs(now.m13 - matrix.m13) < .001f,
                         "Restaurar perdeu posicionamento ou objetos.");
                 current.undo(false);
                 require(current.document_.objects.size() == 6, "Desfazer restauracao falhou.");
             }},
            {"T10 conflito de publicacao preserva origem e edicao pendente",
             [&] {
                 const auto p = multiFixture(folder / "PrefabConflict");
                 EditorApp current(p.file, folder / "prefab-conflict/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 auto remote = engine::loadPrefab(file);
                 remote.objects[1].name = "Origem externa";
                 publishPrefabFile(p.file.parent_path(), file, remote, fileRevision(file));
                 const auto before = fileText(file);
                 const auto history = current.edits_.undoCount();
                 prefabClick(current, 4);
                 require(fileText(file) == before && current.dirty_ && current.edits_.undoCount() == history &&
                             current.statusLevel_ == MessageLevel::Error &&
                             current.status_.find("Conflito") != std::string::npos,
                         "Publicar sobrescreveu origem externa ou perdeu edicao.");
             }},
            {"T10 desvincular pelo botao conserva objetos e recurso e pode desfazer",
             [&] {
                 const auto p = multiFixture(folder / "PrefabDetach");
                 EditorApp current(p.file, folder / "prefab-detach/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 const auto count = current.document_.objects.size();
                 prefabClick(current, 5);
                 require(current.document_.prefabs.empty() && current.document_.objects.size() == count &&
                             fs::exists(file),
                         "Desvincular perdeu objetos/recurso.");
                 current.undo(false);
                 require(current.document_.prefabs.size() == 1, "Desfazer nao restaurou vinculo.");
             }},
            {"T10 bloqueio e modo de teste impedem editar origem e instancias",
             [&] {
                 const auto p = multiFixture(folder / "PrefabGuards");
                 EditorApp current(p.file, folder / "prefab-guards/layout.json");
                 frame(current);
                 const auto file = createUiPrefab(current);
                 current.addPrefabToScene(file);
                 const auto root = current.selection_.active();
                 const auto childId = current.document_.prefabs[0].bindings[1].object;
                 current.document_.objects[engine::SceneGraph(current.document_).index(childId)]
                     .editorLocked = true;
                 const auto history = current.edits_.undoCount();
                 prefabClick(current, 2);
                 prefabClick(current, 4);
                 require(current.edits_.undoCount() == history, "Botao ignorou descendente bloqueado.");
                 current.document_.objects[engine::SceneGraph(current.document_).index(childId)]
                     .editorLocked = false;
                 current.selectObject(root);
                 const auto point = prefabPoint(current, 4);
                 const auto before = fileText(file);
                 current.play();
                 click(current, point);
                 require(current.simulation_.active() && fileText(file) == before && current.edits_.undoCount() == history,
                         "Teste publicou prefab ou editou cena.");
                 current.stop();
             }},
            {"T10 recuperar reabrir e exportar dispensa arquivos de prefab no runtime",
             [&] {
                 const auto p = multiFixture(folder / "PrefabRecovery");
                 const auto prefs = folder / "prefab-recovery/layout.json";
                 std::string root;
                 {
                     EditorApp writer(p.file, prefs);
                     frame(writer);
                     const auto file = createUiPrefab(writer);
                     writer.addPrefabToScene(file);
                     root = writer.selection_.active();
                     writer.selectionMove_ = {0, 0, -4};
                     writer.transformSelection(TransformMode::Move);
                     writer.updateRecovery(31);
                     require(writer.recovery_ && fs::exists(writer.recovery_->file()),
                             "Prefab nao gerou recuperacao.");
                 }
                 EditorApp restored({}, prefs);
                 recoveryButton(restored, 0);
                 require(restored.document_.prefabs.size() == 1 && restored.save(false),
                         "Recuperar ou salvar perdeu prefab.");
                 EditorApp reopened(p.file, folder / "prefab-reopen/layout.json");
                 frame(reopened);
                 reopened.selectObject(root);
                 reopened.showBounds_ = true;
                 reopened.layout_.inspectorWidth = 390;
                 prefabPoint(reopened, 2);
                 if (!qa.empty()) {
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "t10-prefab.png").u8string().c_str());
                     SetWindowSize(1100, 700);
                     prefabPoint(reopened, 2);
                     for (int n = 0; n < 4; ++n)
                         frame(reopened);
                     TakeScreenshot((qa / "t10-prefab-1100.png").u8string().c_str());
                     SetWindowSize(1440, 900);
                     frame(reopened);
                 }
                 if (!qa.empty())
                     fs::copy(p.file.parent_path(), qa / "t10-project", fs::copy_options::recursive);
                 const auto target = qa.empty() ? folder / "PrefabExport" : qa / "t10-export";
                 engine::exportProject(*reopened.project_,
                                       fs::path(GetApplicationDirectory()) / "bin/game_runtime.exe", target);
                 const auto exported = engine::SceneDocument::load(target / "Data/Inicial.scene.json");
                 require(exported.prefabs.empty() && exported.objects.size() == 7 &&
                             engine::sceneCollisions(exported).solids.size() == 6 &&
                             !fs::exists(target / "Assets/Prefabs"),
                         "Runtime depende de prefab ou perdeu objetos.");
                 fs::remove(reopened.document_.prefabs[0].file);
                 reopened.play();
                 require(reopened.simulation_.active(), "Testar dependeu do arquivo prefab.");
                 reopened.stop();
             }},
            {"T31 digitar valor exato e incrementar metalicidade no inspetor", [&] {
                 const auto project=multiFixture(folder/"NumericSteps");
                 EditorApp app(project.file,folder/"numeric-steps/layout.json");
                 frame(app);
                 const auto id=app.document_.objects[1].id;
                 app.selectObject(id);
                 createUiMaterial(app);
                 const auto point=materialPoint(app,MaterialWidget::Metallic);
                 auto &io=ImGui::GetIO();
                 frame(app,point);
                 io.AddMouseButtonEvent(1,true); frame(app,point);
                 io.AddMouseButtonEvent(1,false); frame(app,point); frame(app,point);
                 for (int n=0; n<4 && !io.WantTextInput; ++n) frame(app,point);
                 require(io.WantTextInput,"Campo numerico nao abriu com botao direito.");
                 io.AddInputCharactersUTF8("1.7"); frame(app,point);
                 pressKey(app,ImGuiKey_Enter,false,false,point);
                 require(objectMaterial(app,id).metallic==1.f,"Digitacao nao respeitou limite superior.");
                 auto step=[&](bool up) {
                     const auto row=materialPoint(app,MaterialWidget::Metallic);
                     const auto *w=child("ValoresMaterial");
                     const float x=w->WorkRect.Max.x-1-ImGui::GetFrameHeight()*(up?.5f:1.5f);
                     click(app,{x,row.y});
                 };
                 step(false);
                 require(std::abs(objectMaterial(app,id).metallic-.99f)<.0001f,"Diminuir nao aplicou passo de 0.01.");
                 step(true);
                 require(objectMaterial(app,id).metallic==1.f,"Aumentar nao aplicou passo.");
                 app.undo(false);
                 require(std::abs(objectMaterial(app,id).metallic-.99f)<.0001f,"Desfazer perdeu o passo.");
             }},
            {"T11 criar atribuir e ajustar material pelo inspetor preserva outras instancias", [&] {
                 const auto p=multiFixture(folder/"MaterialsLocal");
                 EditorApp current(p.file,folder/"materials-local/layout.json"); frame(current);
                 const auto a=current.document_.objects[1].id,b=current.document_.objects[3].id;
                 current.selectObject(a); const auto material=createUiMaterial(current);
                 current.selectObject(b); assignUiMaterial(current);
                 require(current.document_.materials.size()==1 && engine::materialBinding(current.document_.objects[3],0)->material==material,"Atribuir duplicou recurso.");
                 current.selectObject(a); const auto history=current.edits_.undoCount();
                 materialNumber(current,MaterialWidget::ColorR,"45");
                 require(objectMaterial(current,a).color.r==45 && objectMaterial(current,b).color.r==255 &&
                         current.document_.material(material)->values.color.r==255 && current.edits_.undoCount()==history+1,"Cor local vazou ou criou historico incorreto.");
                 materialNumber(current,MaterialWidget::Roughness,"0.25");
                 materialNumber(current,MaterialWidget::Metallic,"0.75");
                 materialNumber(current,MaterialWidget::TilingU,"3");
                 const auto values=objectMaterial(current,a);
                 require(std::abs(values.roughness-.25f)<.001f && std::abs(values.metallic-.75f)<.001f && values.tiling.x==3,"Campos de superficie nao foram aplicados.");
                 current.undo(false); require(objectMaterial(current,a).tiling.x==1,"Desfazer nao restaurou repeticao.");
                 current.undo(true); require(objectMaterial(current,a).tiling.x==3,"Refazer nao restaurou repeticao.");
                 materialClick(current,MaterialWidget::Restore);
                 require(objectMaterial(current,a).color.r==255 && !engine::materialBinding(current.document_.objects[1],0)->overrideValues,"Restaurar ajuste local falhou.");
             }},
            {"T11 edicao compartilhada e duplicacao sao explicitas", [&] {
                 const auto p=multiFixture(folder/"MaterialsShared");
                 EditorApp current(p.file,folder/"materials-shared/layout.json"); frame(current);
                 const auto a=current.document_.objects[1].id,b=current.document_.objects[3].id;
                 current.selectObject(a); const auto material=createUiMaterial(current);
                 current.selectObject(b); assignUiMaterial(current); require(current.save(false),"Fixture nao salvou.");
                 materialClick(current,MaterialWidget::Shared);
                 require(current.editSharedMaterial_ && !current.dirty_,"Mudar escopo alterou documento.");
                 materialNumber(current,MaterialWidget::ColorR,"90");
                 require(objectMaterial(current,a).color.r==90 && objectMaterial(current,b).color.r==90 && current.document_.material(material)->values.color.r==90,"Edicao compartilhada nao afetou usuarios.");
                 materialClick(current,MaterialWidget::Duplicate);
                 const auto *binding=engine::materialBinding(current.document_.objects[3],0);
                 require(binding->material!=material && objectMaterial(current,b).color.r==90,"Duplicar nao criou recurso independente.");
                 materialNumber(current,MaterialWidget::ColorR,"160");
                 require(objectMaterial(current,a).color.r==90 && objectMaterial(current,b).color.r==160,"Copia alterou original.");
             }},
            {"T11 importar PNG reutiliza arquivo e cancelar nao altera cena", [&] {
                 const auto p=multiFixture(folder/"MaterialsTextures");
                 EditorApp current(p.file,folder/"materials-textures/layout.json"); frame(current);
                 const auto id=current.document_.objects[1].id; current.selectObject(id); createUiMaterial(current);
                 const auto png=textureFixture(folder/"TextureSource");
                 destinations.push_back(png); materialClick(current,MaterialWidget::Import);
                 const auto texture=objectMaterial(current,id).texture;
                 require(!texture.empty() && engine::pathInside(texture,p.file.parent_path()/"Assets/Textures") && chooserKinds.back()==FileKind::Texture,"Textura nao importada para projeto.");
                 const auto history=current.edits_.undoCount();
                 destinations.push_back(png); materialClick(current,MaterialWidget::Import);
                 require(objectMaterial(current,id).texture==texture && current.edits_.undoCount()==history,"Importar conteudo repetido criou historico/arquivo.");
                 destinations.push_back({}); materialClick(current,MaterialWidget::Import);
                 require(current.edits_.undoCount()==history && objectMaterial(current,id).texture==texture,"Cancelar importacao alterou a cena.");
                 fs::remove(png); require(fs::is_regular_file(texture) && current.save(false),"Cena depende da textura externa.");
                 current.browserRefresh_=true; frame(current);
                 const auto rows=current.browser_.visible(texture.filename().u8string(),ResourceFilter::Textures);
                 require(rows.size()==1 && rows[0]->kind==ResourceKind::Texture,"Textura nao aparece na biblioteca.");
             }},
            {"T11 PNG invalido ou ausente preserva material historico e GPU", [&] {
                 const auto p=multiFixture(folder/"MaterialsInvalid");
                 EditorApp current(p.file,folder/"materials-invalid/layout.json"); frame(current);
                 const auto id=current.document_.objects[1].id; current.selectObject(id); createUiMaterial(current);
                 const auto before=current.document_.serialize(current.path_); const auto history=current.edits_.undoCount();
                 const auto invalid=folder/"Corrompida.png"; {std::ofstream out(invalid);out<<"not png";}
                 destinations.push_back(invalid); materialClick(current,MaterialWidget::Import);
                 require(current.document_.serialize(current.path_)==before && current.edits_.undoCount()==history && current.statusLevel_==MessageLevel::Error,"PNG invalido alterou documento.");
                 destinations.push_back(folder/"Ausente.png"); materialClick(current,MaterialWidget::Import);
                 require(current.document_.serialize(current.path_)==before && current.edits_.undoCount()==history,"PNG ausente alterou documento.");
                 frame(current);
             }},
            {"T11 materiais recuperam reabrem e exportam com recursos portateis", [&] {
                 const auto p=multiFixture(folder/"MaterialsRecovery"); const auto prefs=folder/"materials-recovery/layout.json";
                 std::string id;
                 {
                     EditorApp writer(p.file,prefs); frame(writer); id=writer.document_.objects[1].id;
                     writer.selectObject(id); createUiMaterial(writer);
                     const auto png=textureFixture(folder/"RecoveryTexture"); destinations.push_back(png); materialClick(writer,MaterialWidget::Import);
                     materialNumber(writer,MaterialWidget::TilingU,"3"); materialNumber(writer,MaterialWidget::Roughness,"0.35");
                     writer.updateRecovery(31); require(writer.recovery_ && fs::exists(writer.recovery_->file()),"Materiais nao geraram recuperacao.");
                 }
                 EditorApp restored({},prefs); recoveryButton(restored,0);
                 require(restored.dirty_ && objectMaterial(restored,id).tiling.x==3 && restored.save(false),"Recuperar/salvar perdeu material.");
                 EditorApp reopened(p.file,folder/"materials-reopened/layout.json"); frame(reopened); reopened.selectObject(id);
                 require(std::abs(objectMaterial(reopened,id).roughness-.35f)<.001f && fs::is_regular_file(objectMaterial(reopened,id).texture),"Reabrir perdeu textura/superficie.");
                 reopened.layout_.inspectorWidth=390; materialPoint(reopened,MaterialWidget::Roughness);
                 if(!qa.empty()) {
                     for(int n=0;n<4;++n) frame(reopened);
                     TakeScreenshot((qa/"t11-materiais.png").u8string().c_str());
                     SetWindowSize(1100,700); materialPoint(reopened,MaterialWidget::Roughness);
                     for(int n=0;n<4;++n) frame(reopened);
                     TakeScreenshot((qa/"t11-materiais-1100.png").u8string().c_str());
                     SetWindowSize(1440,900); frame(reopened);
                     fs::copy(p.file.parent_path(),qa/"t11-project",fs::copy_options::recursive);
                 }
                 const auto target=qa.empty()?folder/"MaterialsExport":qa/"t11-export";
                 engine::exportProject(*reopened.project_,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
                 const auto exported=engine::SceneDocument::load(target/"Data/Inicial.scene.json");
                 const auto values=engine::effectiveMaterial(exported,*engine::materialBinding(exported.objects[1],0));
                 require(values.tiling.x==3 && engine::pathInside(values.texture,target) && fs::is_regular_file(values.texture),"Exportacao perdeu recurso portatil.");
             }},
            {"T11 prefabs preservam ajustes de aparencia ao publicar atualizar e restaurar", [&] {
                 const auto p=multiFixture(folder/"MaterialsPrefabs");
                 EditorApp current(p.file,folder/"materials-prefabs/layout.json"); frame(current);
                 current.selectObject(current.document_.objects[1].id); createUiMaterial(current);
                 const auto file=createUiPrefab(current); current.addPrefabToScene(file); const auto a=current.document_.prefabs.back().root;
                 const auto childA=current.document_.prefabs.back().bindings[1].object;
                 current.addPrefabToScene(file); const auto childB=current.document_.prefabs.back().bindings[1].object;
                 current.selectObject(childA); materialNumber(current,MaterialWidget::ColorR,"42");
                 current.selectObject(childB); materialNumber(current,MaterialWidget::ColorR,"80"); prefabClick(current,4);
                 current.selectObject(a); prefabClick(current,2);
                 require(objectMaterial(current,childA).color.r==42 && objectMaterial(current,childB).color.r==80,"Atualizar perdeu ajuste de material.");
                 prefabClick(current,3); require(objectMaterial(current,childA).color.r==80,"Restaurar nao aplicou material da origem.");
                 current.undo(false); require(objectMaterial(current,childA).color.r==42,"Desfazer perdeu material local.");
             }},
            {"T11 teste e bloqueio impedem alteracoes de material", [&] {
                 const auto p=multiFixture(folder/"MaterialsProtected");
                 EditorApp current(p.file,folder/"materials-protected/layout.json"); frame(current);
                 const auto id=current.document_.objects[1].id; current.selectObject(id); createUiMaterial(current);
                 const auto before=current.document_.serialize(current.path_); const auto history=current.edits_.undoCount();
                 current.play(); materialClick(current,MaterialWidget::Duplicate);
                 require(current.simulation_.active() && current.document_.serialize(current.path_)==before && current.edits_.undoCount()==history,"Teste permitiu editar material.");
                 current.stop(); current.document_.objects[1].editorLocked=true; materialClick(current,MaterialWidget::Duplicate);
                 require(current.document_.materials.size()==1 && current.edits_.undoCount()==history,"Objeto bloqueado recebeu novo material.");
             }},
            {"T12 ativar ambiente editar intensidades qualidade e desfazer pelo inspetor",[&]{
                auto p=multiFixture(folder/"LightsEnvironment");EditorApp current(p.file,folder/"lights-env/layout.json");frame(current);
                lightClick(current,0);require(current.document_.lighting && current.edits_.undoCount()==1,"Ativar luzes nao gerou historico.");
                lightNumber(current,2,"1.25");lightNumber(current,4,"0.18");shadowQuality(current,1);lightNumber(current,6,"32");
                require(current.document_.lighting->sunIntensity==1.25f && current.document_.lighting->ambientIntensity==.18f && current.document_.lighting->shadowQuality==1 && current.document_.lighting->shadowDistance==32,"Controles de ambiente nao aplicaram valores.");
                current.undo(false);require(current.document_.lighting->shadowDistance==60,"Desfazer cobertura falhou.");current.undo(true);
                lightClick(current,0);require(!current.document_.lighting->sunEnabled,"Sol nao desativou.");current.undo(false);
            }},
            {"T12 componente pontual adiciona edita desativa remove e refaz",[&]{
                auto p=multiFixture(folder/"LightsComponent");EditorApp current(p.file,folder/"lights-component/layout.json");frame(current);current.selectObject(current.document_.objects[1].id);
                componentAdd(current,3);require(current.document_.objects[1].pointLight.has_value(),"Menu nao adicionou luz pontual.");
                lightNumber(current,2,"6",true);lightNumber(current,3,"12",true);
                require(current.document_.objects[1].pointLight->intensity==6 && current.document_.objects[1].pointLight->range==12,"Campos de luz nao aplicados.");
                lightClick(current,0,true);require(!current.document_.objects[1].pointLight->enabled,"Luz nao desativou.");
                lightClick(current,4,true);require(!current.document_.objects[1].pointLight,"Remover luz falhou.");current.undo(false);require(current.document_.objects[1].pointLight && !current.document_.objects[1].pointLight->enabled,"Desfazer remocao perdeu valores.");
            }},
            {"T12 salvar recuperar reabrir e exportar mantem luzes e sombra",[&]{
                auto p=multiFixture(folder/"LightsPortable");const auto prefs=folder/"lights-portable/layout.json";
                {
                    EditorApp current(p.file,prefs);frame(current);lightClick(current,0);lightNumber(current,6,"32");
                    current.selectObject(current.document_.objects[2].id);componentAdd(current,3);lightNumber(current,3,"10",true);
                    current.document_.objects[2].position={-2,2,0};current.document_.sun={-.5f,1,.3f};current.camera_={{9,8,11},{0,0,0},{0,1,0},45,CAMERA_PERSPECTIVE};
                    current.dirty_=true;current.updateRecovery(31);require(current.recovery_ && current.recovery_->read().scene.lighting,"Recuperacao perdeu luzes.");
                    require(current.save(false),"Salvar luzes falhou.");
                    if(!qa.empty()) {
                        lightPoint(current,5);for(int n=0;n<4;++n)frame(current);
                        TakeScreenshot((qa/"t12-iluminacao.png").u8string().c_str());
                        SetWindowSize(1100,700);lightPoint(current,5);for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t12-iluminacao-1100.png").u8string().c_str());SetWindowSize(1440,900);frame(current);
                        const auto copy=qa/"t12-project/Scenes/Inicial.scene.json";engine::savePortableScene(current.document_,copy);auto project=p;project.file=copy.parent_path().parent_path()/"Projeto.engine.json";project.startScene=copy;project.save();
                    }
                }
                EditorApp reopened(p.file,prefs);frame(reopened);require(reopened.document_.lighting && reopened.document_.lighting->shadowDistance==32 && reopened.document_.objects[2].pointLight->range==10,"Reabrir perdeu valores.");
                const auto target=qa.empty()?folder/"LightsExport":qa/"t12-export";engine::exportProject(*reopened.project_,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
                auto out=engine::SceneDocument::load(target/"Data/Inicial.scene.json");require(out.lighting && out.objects[2].pointLight,"Exportacao perdeu luzes.");
                reopened.play();frame(reopened);require(reopened.renderer_.lightingStats().resolution==2048 && reopened.renderer_.lightingStats().warning.empty(),"Teste nao preparou sombras.");reopened.stop();
            }},
            {"T12 teste e objeto bloqueado impedem edicao dos controles",[&]{
                auto p=multiFixture(folder/"LightsProtected");EditorApp current(p.file,folder/"lights-protected/layout.json");frame(current);
                current.selectObject(current.document_.objects[1].id);componentAdd(current,3);lightClick(current,0);
                const auto before=current.document_.serialize(current.path_);const auto history=current.edits_.undoCount();
                current.play();lightClick(current,0);lightClick(current,0,true);require(current.document_.serialize(current.path_)==before && current.edits_.undoCount()==history,"Teste permitiu editar luzes.");current.stop();
                current.document_.objects[1].editorLocked=true;lightClick(current,4,true);require(current.document_.objects[1].pointLight.has_value(),"Bloqueio permitiu remover luz.");
            }},
            {"T13 criar recurso do manequim reutiliza e desfazer restaura padrao",[&]{
                auto p=multiFixture(folder/"CharacterFactory");EditorApp current(p.file,folder/"character-factory/layout.json");frame(current);characterClick(current,0,1);
                require(current.document_.character&&current.characterInfo_&&current.characterInfo_->clips.size()==7&&current.edits_.undoCount()==1,"Factory nao criou personagem editavel.");
                const auto model=current.document_.character->model;const auto before=current.document_.serialize(current.path_);const auto count=current.edits_.undoCount();characterClick(current,0,1);
                require(current.document_.character->model==model&&current.document_.serialize(current.path_)==before&&current.edits_.undoCount()==count,"Reutilizar resetou configuracao ou criou historico.");
                current.undo(false);frame(current);require(!current.document_.character,"Desfazer nao restaurou padrao.");current.undo(true);frame(current);require(current.document_.character.has_value(),"Refazer perdeu recurso.");
            }},
            {"T13 importar cancelar ou rejeitar GLB preserva cena e pilha da interface",[&]{
                auto p=multiFixture(folder/"CharacterImport");EditorApp current(p.file,folder/"character-import/layout.json");frame(current);
                const auto before=current.document_.serialize(current.path_);destinations.push_back({});characterClick(current,0,0);require(current.document_.serialize(current.path_)==before&&chooserKinds.back()==FileKind::Character,"Cancelar alterou cena ou usou seletor errado.");
                const auto bad=folder/"InvalidCharacter.glb";{std::ofstream out(bad);out<<"not glb";}destinations.push_back(bad);characterClick(current,0,0);
                require(!current.document_.character&&(current.edits_.undoCount() == 0)&&current.statusLevel_==MessageLevel::Error,"GLB invalido alterou cena.");
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/character/editable-mannequin.character.glb";
                destinations.push_back(source);characterClick(current,0,0);frame(current);require(current.document_.character&&current.characterPreview_,"Importar apos falha nao recuperou interface.");
                const auto previous=current.document_.character->model;const auto variant=folder/"TexturedVariant.character.glb";character_fixture::textured(source,variant);destinations.push_back(variant);characterClick(current,0,0);
                require(current.document_.character->model!=previous&&current.characterInfo_->clips.size()==7,"Segundo modelo nao substituiu o personagem.");fs::remove(variant);current.play();require(current.simulation_.active(),"Personagem texturizado depende da origem externa.");current.stop();
            }},
            {"T13 mapear clipes ajustar ritmo e transicao usa historico real",[&]{
                auto p=multiFixture(folder/"CharacterSettings");EditorApp current(p.file,folder/"character-settings/layout.json");frame(current);characterClick(current,0,1);
                characterNumber(current,1,3,"0.35");characterNumber(current,1,4,"2.1");characterCombo(current,2,2,2);characterNumber(current,2,3,"0.8");
                require(current.document_.character->transition==.35f&&current.document_.character->walkSpeed==2.1f&&current.document_.character->states[1].clip=="Run"&&current.document_.character->states[1].rate==.8f,"Campos nao configuraram personagem.");
                current.undo(false);require(current.document_.character->states[1].rate==1,"Desfazer ritmo falhou.");current.undo(true);
            }},
            {"T13 transporte e enquadramento da previa nao alteram autoria",[&]{
                auto p=multiFixture(folder/"CharacterPreview");EditorApp current(p.file,folder/"character-preview/layout.json");frame(current);characterClick(current,0,1);
                const auto before=current.document_.serialize(current.path_);const auto history=current.edits_.undoCount();characterClick(current,3,1);characterCombo(current,3,2,1);characterNumber(current,3,3,"0.25");characterClick(current,3,4);
                require(!current.playCharacterPreview_&&current.characterPreviewState_==1&&current.characterPreviewTime_==.25f&&current.document_.serialize(current.path_)==before&&current.edits_.undoCount()==history,"Previa alterou autoria ou ignorou transporte.");
                characterCombo(current,3,5,6);require(current.characterPreviewClip_=="CrouchDown"&&current.document_.serialize(current.path_)==before&&current.edits_.undoCount()==history,"Clip livre alterou vinculos de autoria.");characterCombo(current,3,5,0);characterNumber(current,3,3,"0.25");
                if(!qa.empty()){
                    for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t13-previa.png").u8string().c_str());
                    characterPoint(current,2,2);for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t13-estados.png").u8string().c_str());
                    SetWindowSize(1100,700);characterPoint(current,3,2);for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t13-previa-1100.png").u8string().c_str());SetWindowSize(1440,900);frame(current);
                }
            }},
            {"T13 recuperar salvar reabrir e exportar usa GLB portatil",[&]{
                auto p=multiFixture(folder/"CharacterPortable");const auto prefs=folder/"character-portable/layout.json";
                {
                    EditorApp current(p.file,prefs);frame(current);characterClick(current,0,1);characterNumber(current,1,3,"0.25");current.document_.lighting.emplace();current.dirty_=true;current.updateRecovery(31);
                    require(current.recovery_&&current.recovery_->read().scene.character,"Recuperacao perdeu personagem.");require(current.save(false),"Salvar personagem falhou.");
                    if(!qa.empty()){const auto copy=qa/"t13-project/Scenes/Inicial.scene.json";engine::savePortableScene(current.document_,copy);auto project=p;project.file=copy.parent_path().parent_path()/"Projeto.engine.json";project.startScene=copy;project.save();}
                }
                EditorApp reopened(p.file,prefs);frame(reopened);require(reopened.document_.character&&reopened.document_.character->transition==.25f,"Reabrir perdeu configuracao.");reopened.play();frame(reopened);require(reopened.simulation_.active(),"Personagem salvo nao iniciou teste.");reopened.stop();
                const auto target=qa.empty()?folder/"CharacterExport":qa/"t13-export";engine::exportProject(*reopened.project_,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);auto scene=engine::SceneDocument::load(target/"Data/Inicial.scene.json");
                require(scene.character&&engine::pathInside(scene.character->model,target)&&engine::inspectCharacter(scene.character->model).clips.size()==7,"Exportacao depende de arquivo externo.");
            }},
            {"T13 teste bloqueia autoria e arquivo ausente preserva editor",[&]{
                auto p=multiFixture(folder/"CharacterProtected");EditorApp current(p.file,folder/"character-protected/layout.json");frame(current);characterClick(current,0,1);
                const auto before=current.document_.serialize(current.path_);const auto history=current.edits_.undoCount();current.play();characterClick(current,0,2);
                require(current.simulation_.active()&&current.document_.serialize(current.path_)==before&&current.edits_.undoCount()==history,"Teste permitiu trocar personagem.");current.stop();
                const auto model=current.document_.character->model;fs::remove(model);current.play();require(!current.simulation_.active()&&current.document_.serialize(current.path_)==before&&current.statusLevel_==MessageLevel::Error,"Falha ao carregar encerrou editor ou perdeu cena.");
            }},
            {"T13 biblioteca atribui personagem sem inserir modelo estatico",[&]{
                auto p=multiFixture(folder/"CharacterLibrary");EditorApp current(p.file,folder/"character-library/layout.json");frame(current);characterClick(current,0,1);const auto model=current.document_.character->model;const auto objects=current.document_.objects.size();characterClick(current,0,2);
                require(!current.document_.character,"Padrao embutido nao restaurado.");search(current,model.filename().u8string().c_str());clickResource(current,true);require(current.document_.character&&current.document_.objects.size()==objects,"Biblioteca inseriu modelo estatico ou nao atribuiu recurso.");
            }},
            {"restaurar outra copia protege edicoes atuais com cancelar e salvar", [&] {
                 const auto a = engine::createProject(folder / "AutoK1", "K1");
                 const auto b = engine::createProject(folder / "AutoK2", "K2");
                 const auto prefs = folder / "auto-k/layout.json";
                 fs::path copy;
                 {
                     EditorApp writer(a.file, prefs);
                     frame(writer);
                     writer.document_.spawn.x = 42;
                     writer.dirty_ = true;
                     writer.updateRecovery(31);
                     require(writer.recovery_ != nullptr, "Fixture nao criou copia automatica.");
                     copy = writer.recovery_->file();
                 }
                 EditorApp current(b.file, prefs);
                 recoveryButton(current, 2);
                 current.document_.spawn.x = 15;
                 current.dirty_ = true;
                 current.refreshRecovery(true);
                 recoveryButton(current, 0);
                 require(current.pending_ == EditorApp::Action::Recover && current.project_->file == b.file,
                         "Restauracao ignorou edicao pendente.");
                 pendingButton(current, 2);
                 require(current.dirty_ && current.document_.spawn.x == 15 && fs::exists(copy),
                         "Cancelar restauracao perdeu dados.");
                 current.refreshRecovery(true);
                 recoveryButton(current, 0);
                 pendingButton(current, 0);
                 require(current.dirty_ && current.project_->file == a.file &&
                             current.document_.spawn.x == 42 &&
                             engine::SceneDocument::load(b.startScene).spawn.x == 15 && fs::exists(copy),
                         "Salvar antes de restaurar falhou.");
                 current.clearRecovery();
             }},
            {"T14 seletor de forma desfaz refaz e salva",[&]{
                const auto p=multiFixture(folder/"CollisionShape");EditorApp current(p.file,folder/"collision-shape/layout.json");frame(current);
                current.selectObject(current.document_.objects[1].id);const auto n=current.edits_.undoCount();
                collisionShape(current,1);require(current.document_.objects[1].boxCollider.shape==engine::ColliderShape::OrientedBox && current.edits_.undoCount()==n+1,"Forma orientada nao criou historico.");
                current.undo(false);require(current.document_.objects[1].boxCollider.shape==engine::ColliderShape::WorldBox,"Desfazer forma falhou.");current.undo(true);
                collisionShape(current,2);require(current.document_.objects[1].boxCollider.shape==engine::ColliderShape::StaticMesh && current.document_.objects[1].boxCollider.fitModel,"Malha nao selecionada.");
                require(current.save(false),"Salvar formas falhou.");EditorApp reopened(p.file,folder/"collision-shape-reopen/layout.json");frame(reopened);require(reopened.document_.objects[1].boxCollider.shape==engine::ColliderShape::StaticMesh,"Reabrir perdeu forma.");
                if(!qa.empty()){current.showBounds_=true;componentPoint(current,ComponentWidget::Shape);for(int n=0;n<3;++n)frame(current);TakeScreenshot((qa/"t14-colisao.png").u8string().c_str());SetWindowSize(1100,700);componentPoint(current,ComponentWidget::Shape);frame(current);TakeScreenshot((qa/"t14-colisao-1100.png").u8string().c_str());SetWindowSize(1440,900);frame(current);}
            }},
            {"T14 caixa sem modelo nao pode escolher malha",[&]{
                const auto p=multiFixture(folder/"CollisionNoModel");EditorApp current(p.file,folder/"collision-no-model/layout.json");frame(current);auto &o=current.document_.objects[1];o.boxCollider.fitModel=false;o.asset.clear();o.modelEnabled=true;current.selectObject(o.id);frame(current);const auto n=current.edits_.undoCount();collisionShape(current,2);frame(current);require(o.boxCollider.shape==engine::ColliderShape::WorldBox && current.edits_.undoCount()==n,"Malha sem modelo alterou a cena.");ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape,true);frame(current);ImGui::GetIO().AddKeyEvent(ImGuiKey_Escape,false);frame(current);
            }},
            {"T14 cache acompanha transformacoes sem reconstruir a cada previa",[&]{
                const auto p=multiFixture(folder/"CollisionCache");EditorApp current(p.file,folder/"collision-cache/layout.json");frame(current);auto first=current.renderer_.collisions(current.document_);auto again=current.renderer_.collisions(current.document_);require(first.collisionWorld==again.collisionWorld,"Previa recriou mundo imutavel.");current.document_.objects[1].position.x+=3;auto moved=current.renderer_.collisions(current.document_);require(moved.collisionWorld!=first.collisionWorld,"Transformacao manteve colisao antiga.");current.document_.objects[1].boxCollider.enabled=false;auto disabled=current.renderer_.collisions(current.document_);require(disabled.collisionWorld->bodyCount()+1==moved.collisionWorld->bodyCount(),"Desativar manteve corpo ativo.");
            }},
            {"T14 demo funciona em teste e exporta malhas portateis",[&]{
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/physics-demo/Colisoes.scene.json";auto scene=engine::SceneDocument::load(source);const auto p=engine::createProject(folder/"CollisionDemo","Colisoes T14");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"collision-demo/layout.json");frame(current);current.play();require(current.simulation_.active(),"Demo nao iniciou.");for(int i=0;i<20;++i)current.simulation_.session.update(1.f/60,{{0,0,1}});current.stop();const auto target=qa.empty()?folder/"CollisionExport":qa/"t14-export";engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto exported=engine::SceneDocument::load(target/"Data/Inicial.scene.json");require(engine::sceneCollisions(exported).collisionWorld->triangleCount()>100,"Exportacao perdeu triangulos.");if(!qa.empty()){const auto path=qa/"t14-project/Scenes/Inicial.scene.json";engine::savePortableScene(scene,path);auto copy=p;copy.file=path.parent_path().parent_path()/"Projeto.engine.json";copy.startScene=path;copy.save();}
             }},
            {"T15 adicionar corpo editar massa gravidade e desfazer pelo inspetor",[&]{
                const auto p=multiFixture(folder/"RigidControls");EditorApp current(p.file,folder/"rigid-controls/layout.json");frame(current);current.selectObject(current.document_.objects[1].id);componentAdd(current,4);
                require(current.document_.objects[1].rigidBody && current.document_.objects[1].boxCollider.shape==engine::ColliderShape::OrientedBox,"Menu nao adicionou corpo.");const auto count=current.edits_.undoCount();physicsNumber(current,PhysicsWidget::Mass,"7.5");require(current.document_.objects[1].rigidBody->mass==7.5f && current.edits_.undoCount()==count+1,"Massa nao criou historico.");current.undo(false);require(current.document_.objects[1].rigidBody->mass==1,"Desfazer massa falhou.");current.undo(true);physicsNumber(current,PhysicsWidget::Gravity,"0");physicsClick(current,PhysicsWidget::Lock);require(current.document_.objects[1].rigidBody->gravityScale==0 && current.document_.objects[1].rigidBody->lockRotation && current.save(false),"Controles do corpo nao persistiram.");EditorApp loaded(p.file,folder/"rigid-loaded/layout.json");frame(loaded);require(loaded.document_.objects[1].rigidBody->mass==7.5f && loaded.document_.objects[1].rigidBody->gravityScale==0,"Reabrir perdeu corpo.");
                if(!qa.empty()){physicsPoint(current,PhysicsWidget::Mass);for(int n=0;n<3;++n)frame(current);TakeScreenshot((qa/"t15-corpo.png").u8string().c_str());SetWindowSize(1100,700);physicsPoint(current,PhysicsWidget::Gravity);frame(current);TakeScreenshot((qa/"t15-corpo-1100.png").u8string().c_str());SetWindowSize(1440,900);frame(current);}
            }},
            {"T15 gatilho e camadas configurados no inspetor persistem",[&]{
                const auto p=multiFixture(folder/"TriggerControls");EditorApp current(p.file,folder/"trigger-controls/layout.json");frame(current);current.selectObject(current.document_.objects[1].id);physicsClick(current,PhysicsWidget::Sensor);require(current.document_.objects[1].boxCollider.sensor && current.document_.objects[1].boxCollider.filter.layer==3,"Checkbox nao criou gatilho.");physicsChoice(current,PhysicsWidget::Layer,4);physicsChoice(current,PhysicsWidget::Mask,2);require(current.document_.objects[1].boxCollider.filter.layer==4 && !(current.document_.objects[1].boxCollider.filter.mask&4),"Menus nao alteraram filtros.");current.undo(false);require(current.document_.objects[1].boxCollider.filter.mask&4,"Desfazer mascara falhou.");current.undo(true);require(current.save(false),"Salvar gatilho falhou.");EditorApp loaded(p.file,folder/"trigger-loaded/layout.json");frame(loaded);require(loaded.document_.objects[1].boxCollider.sensor && loaded.document_.objects[1].boxCollider.filter.layer==4,"Reabrir perdeu filtros.");
                if(!qa.empty()){current.showBounds_=true;physicsPoint(current,PhysicsWidget::Layer);frame(current);TakeScreenshot((qa/"t15-gatilho.png").u8string().c_str());}
            }},
            {"T15 dependencias impedem remover colisao e escolher forma incompativel",[&]{
                const auto p=multiFixture(folder/"RigidDependencies");EditorApp current(p.file,folder/"rigid-dependencies/layout.json");frame(current);current.selectObject(current.document_.objects[1].id);componentAdd(current,4);const auto count=current.edits_.undoCount();componentClick(current,ComponentWidget::RemoveCollision);require(current.document_.objects[1].collision && current.document_.objects[1].rigidBody && current.edits_.undoCount()==count && current.statusLevel_==MessageLevel::Error,"Remocao perdeu dependencia.");collisionShape(current,2);pressKey(current,ImGuiKey_Escape);require(current.document_.objects[1].boxCollider.shape==engine::ColliderShape::OrientedBox,"Menu permitiu malha dinamica.");physicsClick(current,PhysicsWidget::Sensor);require(!current.document_.objects[1].boxCollider.sensor,"Corpo foi convertido em sensor.");physicsClick(current,PhysicsWidget::Remove);require(!current.document_.objects[1].rigidBody && current.document_.objects[1].collision,"Remover corpo perdeu forma.");
            }},
            {"T15 teste mostra movimento e F3 sem alterar autoria ou salvar poses temporarias",[&]{
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/physics-lab/Fisica.scene.json";auto scene=engine::SceneDocument::load(source);const auto p=engine::createProject(folder/"RigidSimulation","Fisica T15");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"rigid-simulation/layout.json");frame(current);const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Teste fisico nao iniciou.");for(int n=0;n<180;++n)current.simulation_.session.update(1.f/60,{});const auto index=engine::SceneGraph(current.simulation_.session.renderDocument()).index("light");require(current.simulation_.session.renderDocument().objects[index].position.y<.55f && current.document_.serialize(current.path_)==before,"Teste nao moveu corpo ou alterou autoria.");pressKey(current,ImGuiKey_F3);for(int n=0;n<3;++n)frame(current);if(!qa.empty())TakeScreenshot((qa/"t15-simulacao.png").u8string().c_str());require(current.save(false) && fileText(p.startScene)==before,"Salvar incorporou estado temporario.");current.stop();require(!current.simulation_.session.physics() && !current.dirty_,"Parar manteve mundo ou alterou cena.");current.play();require(current.simulation_.session.renderDocument().objects[index].position.y>3.4f,"Novo teste manteve posicao simulada.");current.stop();
            }},
            {"T15 recuperar ajustes de fisica usa a autoria e preserva original",[&]{
                const auto p=multiFixture(folder/"RigidRecovery");const auto prefs=folder/"rigid-recovery/layout.json";std::string id;{
                    EditorApp writer(p.file,prefs);frame(writer);id=writer.document_.objects[1].id;writer.selectObject(id);componentAdd(writer,4);physicsNumber(writer,PhysicsWidget::Mass,"11");writer.updateRecovery(31);require(writer.recovery_&&fs::exists(writer.recovery_->file()),"Sem recuperacao fisica.");
                }EditorApp restored({},prefs);recoveryButton(restored,0);const auto i=engine::SceneGraph(restored.document_).index(id);require(restored.document_.objects[i].rigidBody && restored.document_.objects[i].rigidBody->mass==11 && !engine::SceneDocument::load(p.startScene).objects[1].rigidBody,"Recuperacao perdeu corpo ou modificou original.");restored.clearRecovery();
            }},
            {"T15 exporta demonstracao portatil com corpos e gatilhos",[&]{
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/physics-lab/Fisica.scene.json";auto scene=engine::SceneDocument::load(source);const auto p=engine::createProject(folder/"RigidExport","Fisica T15");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"rigid-export/layout.json");frame(current);const auto target=qa.empty()?folder/"PhysicsExport":qa/"t15-export";engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto exported=engine::SceneDocument::load(target/"Data/Inicial.scene.json");auto world=engine::buildPhysicsWorld(exported);for(int n=0;n<240;++n)world->step(1.f/120);require(world->dynamicCount()==9 && world->bodyState("light")->position.y<.55f && world->bodyState("zone")->sensor,"Pacote perdeu simulacao.");if(!qa.empty()){const auto path=qa/"t15-project/Scenes/Inicial.scene.json";engine::savePortableScene(scene,path);auto copy=p;copy.file=path.parent_path().parent_path()/"Projeto.engine.json";copy.startScene=path;copy.save();}
             }},
            {"T16 criar pincelar desfazer refazer salvar e reabrir",
             [&] {
                const auto p=engine::createProject(folder/"TerrainEdit","Terreno T16");EditorApp current(p.file,folder/"terrain-edit/layout.json");
                createTerrainUi(current);const auto initial=current.document_.terrain->signature();const auto history=current.edits_.undoCount();
                terrainStroke(current);require(current.edits_.undoCount()==history,"Pincel gerou historico por quadro.");
                frame(current);const auto raised=current.document_.terrain->signature();require(raised!=initial&&current.edits_.undoCount()==history+1,"Gesto nao foi confirmado uma vez.");
                pressKey(current,ImGuiKey_Z,true,false,viewportPoint(current,{0,0,0}));require(current.document_.terrain->signature()==initial,"Ctrl+Z nao restaurou alturas.");
                pressKey(current,ImGuiKey_Z,true,true,viewportPoint(current,{0,0,0}));require(current.document_.terrain->signature()==raised,"Refazer perdeu alturas.");
                require(current.save(false),"Salvar terreno falhou.");current.openProject(p.file);require(current.document_.terrain->signature()==raised&&!current.dirty_,"Reabrir perdeu terreno.");
                auto *w=ImGui::FindWindowByName("Propriedades");w->StateStorage.SetInt(w->GetID("Terreno editavel"),1);
                inspectorPoint(current,[&]{const auto *c=child("FerramentasTerreno");return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()*2+ImGui::GetFrameHeight()};});
                if(!qa.empty()){
                    current.terrainMode_=true;
                    inspectorPoint(current,[&]{const auto *c=child("FerramentasTerreno");return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorStartPos.y+150};});
                    for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t16-terreno.png").u8string().c_str());
                    SetWindowSize(1100,700);
                    inspectorPoint(current,[&]{const auto *c=child("FerramentasTerreno");return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorStartPos.y+150};});
                    for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t16-terreno-1100.png").u8string().c_str());SetWindowSize(1440,900);for(int n=0;n<5;++n)frame(current);
                }
             }},
            {"T16 Esc cancela gesto sem perder historico anterior",
             [&] {
                const auto p=engine::createProject(folder/"TerrainCancel","Terreno");EditorApp current(p.file,folder/"terrain-cancel/layout.json");createTerrainUi(current);const auto hash=current.document_.terrain->signature();const auto history=current.edits_.undoCount();terrainStroke(current);
                pressKey(current,ImGuiKey_Escape,false,false,viewportPoint(current,{0,0,0}));require(!current.terrainBefore_&&current.document_.terrain->signature()==hash&&current.edits_.undoCount()==history,"Esc nao restaurou gesto.");
             }},
            {"T16 pintura com pincel e recuperacao mantem cores",
             [&] {
                const auto p=engine::createProject(folder/"TerrainPaint","Terreno");EditorApp current(p.file,folder/"terrain-paint/layout.json");createTerrainUi(current);current.terrainBrush_=3;const auto hash=current.document_.terrain->signature(),geometry=current.document_.terrain->signature(false);current.terrainPaint_={.8f,.4f,.15f};terrainStroke(current);frame(current);
                require(hash!=current.document_.terrain->signature()&&geometry==current.document_.terrain->signature(false),"Pintura nao mudou cor ou alterou alturas.");
                current.checkpointRecovery();require(current.recovery_&&current.recovery_->read().scene.terrain->signature()==current.document_.terrain->signature(),"Recuperacao perdeu pintura.");
                current.terrainMode_=false;const auto target=inspectorPoint(current,[&]{const auto *c=child("FerramentasTerreno");return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f};});click(current,target);require(!current.document_.terrain,"Remover terreno falhou.");current.undo(false);require(current.document_.terrain&&current.document_.terrain->signature()!=hash,"Desfazer remocao perdeu pintura.");
             }},
            {"T16 simulacao exportacao e projeto portatil preservam terreno",
             [&] {
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/terrain-demo/Terreno.scene.json";auto scene=engine::SceneDocument::load(source);const auto p=engine::createProject(folder/"TerrainPlay","Terreno T16");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"terrain-play/layout.json");frame(current);const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Terreno nao iniciou teste.");for(int n=0;n<180;++n)current.simulation_.session.update(1.f/60,{});require(std::abs(current.simulation_.session.position().y)<.06f,"Jogador nao apoiou no terreno.");
                if(!qa.empty()){frame(current);TakeScreenshot((qa/"t16-teste.png").u8string().c_str());}current.stop();require(current.document_.serialize(current.path_)==before,"Teste alterou terreno.");const auto target=qa.empty()?folder/"TerrainExport":qa/"t16-export";engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto copy=engine::SceneDocument::load(target/"Data/Inicial.scene.json");require(copy.terrain->signature()==scene.terrain->signature()&&engine::buildCollisionWorld(copy)->triangleCount()>8000,"Pacote perdeu terreno.");
                if(!qa.empty()){const auto file=qa/"t16-project/Scenes/Inicial.scene.json";engine::savePortableScene(scene,file);auto project=p;project.file=file.parent_path().parent_path()/"Projeto.engine.json";project.startScene=file;project.save();}
             }},
            {"T17 agua por interface historico salvar remover e reabrir",[&]{
                const auto p=engine::createProject(folder/"WaterEdit","Agua T17");EditorApp current(p.file,folder/"water-edit/layout.json");frame(current);waterCreate(current);const auto count=current.edits_.undoCount();
                const auto point=inspectorPoint(current,[&]{const auto *c=child("AguaCena");return ImVec2{c->DC.CursorStartPos.x+40,c->DC.CursorStartPos.y+ImGui::GetFrameHeightWithSpacing()+ImGui::GetTextLineHeightWithSpacing()+ImGui::GetFrameHeight()*.5f};});
                frame(current,point);frame(current,point,true);frame(current,{point.x+20,point.y},true);frame(current,{point.x+40,point.y},true);frame(current,{point.x+40,point.y},false);frame(current);
                const auto level=current.document_.water->surface.level;require(level>-.59f,"Campo de nivel nao alterou agua.");
                current.undo(false);require(std::abs(current.document_.water->surface.level+.6f)<.001f,"Desfazer nivel falhou.");current.undo(false);require(!current.document_.water,"Desfazer criacao nao removeu agua.");current.undo(true);current.undo(true);require(current.document_.water&&current.edits_.undoCount()==count+1&&current.document_.water->surface.level==level,"Refazer nivel falhou.");require(current.save(false),"Salvar agua falhou.");current.openProject(p.file);require(current.document_.water&&!current.dirty_&&current.document_.water->surface.level==level,"Reabrir perdeu agua.");
                if(!qa.empty()){waterLast(current);for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t17-agua.png").u8string().c_str());SetWindowSize(1100,700);waterLast(current);for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t17-agua-1100.png").u8string().c_str());SetWindowSize(1440,900);for(int n=0;n<5;++n)frame(current);}
                click(current,waterLast(current));require(!current.document_.water,"Remover agua falhou.");current.undo(false);require(current.document_.water.has_value(),"Desfazer remocao perdeu agua.");
            }},
            {"T17 arvores e rochas sao recursos editaveis portateis",[&]{
                const auto p=engine::createProject(folder/"Nature","Ambiente");EditorApp current(p.file,folder/"nature/layout.json");current.layout_.inspectorTab=2;frame(current);frame(current);auto *w=ImGui::FindWindowByName("Propriedades");w->StateStorage.SetInt(w->GetID("Ambiente natural"),1);
                const auto point=inspectorPoint(current,[&]{const auto *c=child("AmbienteNatural");const float text=ImGui::CalcTextSize("Arvores e rochas arredondadas como modelos editaveis. Sao copiadas para o projeto e apoiadas perto do inicio do jogador.",nullptr,false,c->WorkRect.GetWidth()).y;return ImVec2{c->DC.CursorStartPos.x+50,c->DC.CursorStartPos.y+text+ImGui::GetStyle().ItemSpacing.y+ImGui::GetFrameHeight()*.5f};});
                const auto count=current.document_.objects.size();click(current,point);require(current.document_.objects.size()==count+1&&current.document_.objects.back().name=="Arvore"&&!current.document_.objects.back().boxCollider.fitModel,"Botao arvore nao importou tronco.");current.addEnvironment(true);require(current.document_.objects.back().boxCollider.shape==engine::ColliderShape::StaticMesh,"Rocha nao usa superficie real.");require(current.save(false),"Salvar ambiente falhou.");current.openProject(p.file);require(current.document_.objects.size()==count+2,"Modelos de ambiente perdidos.");
            }},
            {"T17 recuperar agua e preservar autoria durante teste",[&]{
                const auto p=engine::createProject(folder/"WaterRecover","Agua");auto scene=engine::SceneDocument::load(fs::path(__FILE__).parent_path().parent_path()/"assets/water-demo/Margens.scene.json");scene.spawn={20,-2,0};engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"water-recover/layout.json");frame(current);current.document_.water->waves=2;current.dirty_=true;current.checkpointRecovery();require(current.recovery_->read().scene.water->waves==2,"Recuperacao perdeu agua.");const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Teste com agua nao iniciou.");for(int n=0;n<300;++n)current.simulation_.session.update(1.f/60,{});require(current.simulation_.session.waterState()==engine::WaterState::Swimming,"Editor nao nada.");current.stop();require(current.document_.serialize(current.path_)==before,"Simulacao alterou ambiente.");
            }},
            {"T17 exportar margem com modelos locais e agua",[&]{
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/water-demo/Margens.scene.json";const auto scene=engine::SceneDocument::load(source);const auto p=engine::createProject(folder/"WaterExport","Margens T17");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"water-export/layout.json");frame(current);const auto target=qa.empty()?folder/"WaterExportPackage":qa/"t17-export";engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto copy=engine::SceneDocument::load(target/"Data/Inicial.scene.json");require(copy.water&&copy.objects.size()==12&&engine::buildCollisionWorld(copy)->bodyCount()==13,"Pacote perdeu ambiente.");
                if(!qa.empty()){const auto file=qa/"t17-project/Scenes/Inicial.scene.json";engine::savePortableScene(scene,file);auto project=p;project.file=file.parent_path().parent_path()/"Projeto.engine.json";project.startScene=file;project.save();current.camera_={{23,16,28},{0,-.5f,0},{0,1,0},55,CAMERA_PERSPECTIVE};for(int n=0;n<4;++n)frame(current);TakeScreenshot((qa/"t17-margem.png").u8string().c_str());}
            }},
            {"T18 configurar audio por widget salvar e desfazer",[&]{
                const auto p=engine::createProject(folder/"AudioConfig","Audio");EditorApp current(p.file,folder/"audio-config/layout.json");openAudioPanel(current);
                click(current,audioConfigurePoint(current));require(current.document_.audio&&current.dirty_,"Configurar audio nao funcionou.");current.undo(false);require(!current.document_.audio,"Desfazer audio falhou.");current.undo(true);require(current.document_.audio.has_value(),"Refazer audio falhou.");require(current.save(false),"Salvar audio falhou.");require(engine::SceneDocument::load(current.path_).audio.has_value(),"Reabrir perdeu audio.");
            }},
            {"T18 criar fonte importar ouvir parar e remover por widgets",[&]{
                const auto p=engine::createProject(folder/"AudioSource","Audio");EditorApp current(p.file,folder/"audio-source/layout.json");openAudioPanel(current);click(current,audioCreatePoint(current));require(current.document_.objects.back().audioSource.has_value(),"Criar fonte falhou.");const auto id=current.document_.objects.back().id;
                const auto wav=folder/"som.wav";writeAudioFixture(wav);destinations.push_back(wav);click(current,audioImportPoint(current));require(destinations.empty()&&chooserKinds.back()==FileKind::Sound&&!current.document_.objects.back().audioSource->file.empty(),"Importar WAV nao funcionou.");require(engine::pathInside(current.document_.objects.back().audioSource->file,p.file.parent_path()),"WAV ficou externo.");
                click(current,audioImportPoint(current,1));require(current.audioPreviewMixer_.active()==1&&!IsAudioDeviceReady(),"Previa automatizada abriu dispositivo ou falhou.");click(current,audioImportPoint(current,2));require(current.audioPreviewMixer_.active()==0,"Parar previa falhou.");
                if(!qa.empty()){audioImportPoint(current);for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t18-fonte.png").u8string().c_str());SetWindowSize(1100,700);audioImportPoint(current);for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t18-fonte-1100.png").u8string().c_str());SetWindowSize(1440,900);for(int n=0;n<5;++n)frame(current);}
                const auto remove=inspectorPoint(current,[&]{const auto *c=child("FonteSonoraObjeto");return ImVec2{c->DC.CursorStartPos.x+65,c->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f};});click(current,remove);require(!current.document_.objects.back().audioSource,"Remover fonte falhou.");current.undo(false);require(current.document_.objects.back().audioSource.has_value()&&current.document_.objects.back().id==id,"Desfazer perdeu fonte.");require(current.save(false),"Salvar fonte falhou.");
            }},
            {"T18 cancelar e recusar importacao invalida preserva cena",[&]{
                const auto p=engine::createProject(folder/"AudioInvalid","Audio");EditorApp current(p.file,folder/"audio-invalid/layout.json");openAudioPanel(current);click(current,audioCreatePoint(current));const auto before=current.document_.serialize(current.path_);destinations.push_back({});click(current,audioImportPoint(current));require(current.document_.serialize(current.path_)==before,"Cancelar alterou cena.");const auto bad=folder/"bad.wav";writeAudioFixture(bad,{1,2,3});destinations.push_back(bad);click(current,audioImportPoint(current));require(current.document_.serialize(current.path_)==before&&current.statusLevel_==MessageLevel::Error,"Som invalido alterou cena.");
            }},
            {"T18 biblioteca classifica WAV e interrompe previa ao selecionar",[&]{
                const auto p=engine::createProject(folder/"AudioBrowser","Audio");const auto wav=p.file.parent_path()/"Assets/Audio/Som.wav";writeAudioFixture(wav);EditorApp current(p.file,folder/"audio-browser/layout.json");frame(current);search(current,"Som.wav");current.browserFilter_=ResourceFilter::Sounds;frame(current);const auto entries=current.browser_.visible("Som.wav",ResourceFilter::Sounds);require(entries.size()==1&&entries[0]->kind==ResourceKind::Sound,"Filtro perdeu WAV.");current.previewSound(wav);require(current.audioPreviewMixer_.active()==1,"Previa nao iniciou.");current.selectProjectEntry(entries[0]->relative);require(current.audioPreviewMixer_.active()==0&&current.browserDetails_.error.empty(),"Selecionar nao parou previa.");
            }},
            {"T18 recuperar testar parar sem modificar autoria",[&]{
                const auto p=engine::createProject(folder/"AudioPlay","Audio");const auto scene=engine::SceneDocument::load(fs::path(__FILE__).parent_path().parent_path()/"assets/audio-demo/Paisagem.scene.json");engine::savePortableScene(scene,p.startScene);EditorApp current(p.file,folder/"audio-play/layout.json");frame(current);current.document_.audio->master=.3f;current.dirty_=true;current.checkpointRecovery();require(current.recovery_->read().scene.audio->master==.3f,"Recuperacao perdeu volume.");const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active()&&current.simulation_.session.audioVoices()==2,"Teste perdeu fontes.");for(int n=0;n<120;++n)current.simulation_.session.update(1.f/60,{});current.stop();require(current.simulation_.session.audioVoices()==0&&current.document_.serialize(current.path_)==before,"Stop alterou autoria ou manteve vozes.");
            }},
            {"T18 exportar demo sem dependencia dos sons originais",[&]{
                const auto p=engine::createProject(folder/"AudioExport","Audio");const auto scene=engine::SceneDocument::load(fs::path(__FILE__).parent_path().parent_path()/"assets/audio-demo/Paisagem.scene.json");engine::savePortableScene(scene,p.startScene);const auto target=qa.empty()?folder/"AudioPackage":qa/"t18-export";engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto copy=engine::SceneDocument::load(target/"Data/Inicial.scene.json");require(engine::loadSceneAudio(copy).size()==10,"Pacote perdeu WAVs.");
                if(!qa.empty()){const auto file=qa/"t18-project/Scenes/Inicial.scene.json";engine::savePortableScene(scene,file);auto project=p;project.file=file.parent_path().parent_path()/"Projeto.engine.json";project.startScene=file;project.save();EditorApp current(project.file,folder/"audio-demo-layout/layout.json");current.camera_={{23,16,28},{0,-.5f,0},{0,1,0},55,CAMERA_PERSPECTIVE};openAudioPanel(current);audioConfigurePoint(current);for(int n=0;n<5;++n)frame(current);TakeScreenshot((qa/"t18-demo.png").u8string().c_str());}
            }},
            {"T04 categorias por clique isolam propriedades e persistem sem alterar cena",[&]{
                const auto p=multiFixture(folder/"UiCategories");
                const auto prefs=folder/"ui-categories/layout.json";
                EditorApp current(p.file,prefs);
                current.layout_.inspectorWidth=500; // All six tabs visible for click verification.
                current.selectObject(current.document_.objects[1].id);
                const auto before=current.document_.serialize(current.path_);
                for(int i:{0,1,2,3,4,5,0}) {
                    inspectorTab(current,i);
                    require(!current.dirty_&&(current.edits_.undoCount() == 0)&&current.document_.serialize(current.path_)==before,
                        "Categoria alterou autoria.");
                    require(loadEditorLayout(prefs).layout.inspectorTab==i,"Categoria nao foi persistida.");
                    bool components=false,lighting=false,character=false;
                    for(auto *w:ImGui::GetCurrentContext()->Windows) if(w->Active) {
                        const std::string name=w->Name;
                        components|=name.find("ComponentesObjeto")!=std::string::npos;
                        lighting|=name.find("IluminacaoCena")!=std::string::npos;
                        character|=name.find("PersonagemRecurso")!=std::string::npos;
                    }
                    require(components==(i==0)&&lighting==(i==2)&&(!character||i==3),"Categoria vazou outra secao.");
                }
                if(!qa.empty())TakeScreenshot((qa/"t04-objeto.png").u8string().c_str());
                SetWindowSize(1100,700);for(int n=0;n<4;++n)frame(current);
                inspectorTab(current,3);
                if(!qa.empty())TakeScreenshot((qa/"t04-jogador-1100.png").u8string().c_str());
                SetWindowSize(1440,900);frame(current);
                EditorApp reopened(p.file,prefs);frame(reopened);frame(reopened);
                require(reopened.layout_.inspectorTab==3,"Reabrir perdeu categoria.");
            }},
            {"T04 miniaturas PNG limitadas e atualizacao nao alteram documento",[&]{
                const auto p=multiFixture(folder/"UiThumbnails");
                const auto image=textureFixture(folder/"ui-png-source");
                const auto textures=p.file.parent_path()/"Assets/Textures";fs::create_directories(textures);
                fs::copy_file(image,textures/"Cor.png");
                {std::ofstream out(textures/"Corrompida.png");out<<"invalid";}
                EditorApp current(p.file,folder/"ui-thumbnails/layout.json");
                frame(current);search(current,"Cor");current.layout_.resourceGrid=true;
                current.browserFilter_=ResourceFilter::Textures;
                for(int n=0;n<8;++n)frame(current);
                require(current.layout_.resourceGrid&&current.thumbnails_.size()==2,"Grade nao preparou previews.");
                require(std::count_if(current.thumbnails_.begin(),current.thumbnails_.end(),[](const auto &x){return x.texture.id!=0;})==1,
                        "PNG valido ou fallback invalido incorreto.");
                const auto *files=child("ArquivosProjeto");
                click(current,{files->DC.CursorStartPos.x+50,files->DC.CursorStartPos.y+40});
                require(current.browserSelection_.filename()=="Cor.png"&&!current.dirty_,"Cartao nao selecionou recurso.");
                if(!qa.empty())TakeScreenshot((qa/"t04-miniaturas.png").u8string().c_str());
                // Exercise eviction without drawing a large grid: production cache remains bounded.
                for(int i=0;i<70;++i){
                    const auto relative=fs::path("Assets/Textures")/("Cache"+std::to_string(i)+".png");
                    fs::copy_file(image,p.file.parent_path()/relative);
                    current.thumbnailBudget_=1;
                    current.resourceThumbnail({relative,ResourceKind::Texture,0,{}});
                    frame(current);
                }
                require(current.thumbnails_.size()<=64,"Cache cresceu sem limite.");
                current.browserRefresh_=true;frame(current);
                require(current.thumbnails_.size()<=2&&!current.dirty_&&(current.edits_.undoCount() == 0),"Atualizar perdeu autoria ou cache.");
                current.layout_.resourceGrid=false;current.layoutDirty_=true;frame(current);
                require(!loadEditorLayout(folder/"ui-thumbnails/layout.json").layout.resourceGrid,"Modo lista nao persistiu.");
            }},
            {"T04 cartoes navegam pastas e arrastam GLB com historico",[&]{
                const auto p=multiFixture(folder/"UiGridDrag");
                EditorApp current(p.file,folder/"ui-grid-drag/layout.json");frame(current);
                const auto *files=child("ArquivosProjeto");
                ImVec2 point{files->DC.CursorStartPos.x+50,files->DC.CursorStartPos.y+40};
                click(current,point);click(current,point);
                require(!current.browser_.folder().empty(),"Duplo clique nao abriu pasta.");
                current.browser_.home();
                const auto filename=current.document_.assets.front().file.filename().u8string();
                search(current,filename.c_str());current.layout_.resourceGrid=true;
                for(int n=0;n<25;++n)frame(current);
                files=child("ArquivosProjeto");point={files->DC.CursorStartPos.x+50,files->DC.CursorStartPos.y+40};
                frame(current,point);frame(current,point,true);frame(current,{point.x+25,point.y},true);
                frame(current,{point.x+25,point.y},true);
                require(current.modelDrag_&&current.modelDrag_->renderer,"Cartao GLB nao iniciou arrasto.");
                const auto count=current.document_.objects.size();
                dragOver(current,{-2,0,3});
                require(current.modelDrag_&&current.modelDrag_->placement,"Grade sem alvo valido para inserir.");
                releaseAt(current,{-2,0,3});
                require(current.document_.objects.size()==count+1&&current.edits_.undoCount()==1,"Arrasto da grade nao inseriu objeto.");
                current.undo(false);require(current.document_.objects.size()==count,"Desfazer perdeu conjunto.");
            }},
            {"T04 menu Cena e Editar executam comandos e preservam cancelamento",[&]{
                const auto p=multiFixture(folder/"UiMenus");
                EditorApp current(p.file,folder/"ui-menus/layout.json");frame(current);frame(current);
                const auto *header=ImGui::FindWindowByName("First Engine | Editor");
                const auto &st=ImGui::GetStyle();
                const float sceneX=header->DC.CursorStartPos.x+ImGui::CalcTextSize("Projeto").x+2*st.FramePadding.x+st.ItemSpacing.x+20;
                click(current,{sceneX,header->DC.CursorStartPos.y+ImGui::GetFrameHeight()*.5f});
                auto *popup=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
                click(current,{popup->DC.CursorStartPos.x+40,popup->DC.CursorStartPos.y+ImGui::GetTextLineHeight()*.5f});
                frame(current);require(current.sceneDialog_==EditorApp::SceneDialog::New,"Menu Cena nao abriu Nova cena.");
                dialogButton(current,false);require(!current.dirty_,"Cancelar nova cena alterou autoria.");
                const auto before=current.document_;current.document_.spawn.x+=2;current.history(before);
                header=ImGui::FindWindowByName("First Engine | Editor");
                const float editX=sceneX+ImGui::CalcTextSize("Cena").x+2*st.FramePadding.x+st.ItemSpacing.x;
                click(current,{editX,header->DC.CursorStartPos.y+ImGui::GetFrameHeight()*.5f});
                popup=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
                click(current,{popup->DC.CursorStartPos.x+40,popup->DC.CursorStartPos.y+ImGui::GetTextLineHeight()*.5f});
                require(current.document_.spawn.x==before.spawn.x&&current.edits_.redoCount()==1,"Menu Editar nao desfez.");
            }},
            {"T19 componente pelo inspetor salva e desfaz propriedades",[&]{
                const auto p=engine::createProject(folder/"BehaviorUi","Comportamentos");
                EditorApp current(p.file,folder/"behavior-ui/layout.json");frame(current);
                current.selection_.setOnly(current.document_.objects.front().id);
                componentAdd(current,6);
                require(current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior.has_value(),"Adicionar Comportamento pelo menu falhou.");
                const auto point=inspectorPoint(current,[&]{const auto *w=child("ComportamentoObjeto");return ImVec2{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+ImGui::GetFrameHeight()*.5f};});
                click(current,point);require(!current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->enabled,"Checkbox nao alterou componente.");
                current.undo(false);require(current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->enabled,"Desfazer perdeu comportamento.");
                current.undo(true);require(!current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->enabled,"Refazer nao restaurou valor.");
                require(current.save(false),"Salvar comportamento falhou.");
                const auto copy=engine::SceneDocument::load(p.startScene);
                require(copy.objects.front().behavior&&!copy.objects.front().behavior->enabled,"Reabrir perdeu propriedade.");
                if(!qa.empty())TakeScreenshot((qa/"t19-componente.png").u8string().c_str());
            }},
            {"T19 exemplo configura regras no inspetor e preserva historico",[&]{
                const auto p=engine::createProject(folder/"BehaviorExample","Exemplo T19");
                EditorApp current(p.file,folder/"behavior-example/layout.json");frame(current);
                const auto count=current.document_.objects.size();current.createBehaviorExample();frame(current);
                require(current.document_.objects.size()==count+2&&current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->rules.size()==1,"Exemplo nao criou interruptor e luz.");
                const auto id=current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].id;
                const auto point=inspectorPoint(current,[&]{const auto *w=child("ComportamentoObjeto");return ImVec2{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+2*ImGui::GetFrameHeightWithSpacing()+ImGui::GetFrameHeight()*.5f};});
                click(current,point);pressKey(current,ImGuiKey_A,true,false,point);
                ImGui::GetIO().AddInputCharactersUTF8("Usar mecanismo");frame(current,point);pressKey(current,ImGuiKey_Enter,false,false,point);frame(current);
                require(current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->prompt=="Usar mecanismo","Texto da interacao nao editou.");
                require(current.save(false),"Salvar exemplo falhou.");
                if(!qa.empty())TakeScreenshot((qa/"t19-regras.png").u8string().c_str());
                current.undo(false);require(current.document_.objects[engine::SceneGraph(current.document_).index(id)].behavior->prompt!="Usar mecanismo","Desfazer nao restaurou texto.");
            }},
            {"T19 alvo apagado informa erro ao testar e bloqueia exportacao",[&]{
                const auto p=engine::createProject(folder/"BehaviorInvalid","Diagnostico T19");
                EditorApp current(p.file,folder/"behavior-invalid/layout.json");frame(current);current.createBehaviorExample();
                const auto target=current.document_.objects[engine::SceneGraph(current.document_).index(current.selection_.active())].behavior->rules[0].actions[0].target;
                deleteObjects(current.document_,{target});current.renderer_.load(current.document_);frame(current);
                current.play();require(!current.simulation_.active()&&!engine::behaviorProblems(current.document_).empty(),"Testar aceitou alvo ausente.");
                require(current.save(false),"Rascunho invalido nao pode ser salvo.");
                const auto targetFolder=folder/"BehaviorInvalidExport";
                bool rejected=false;try{engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",targetFolder);}catch(const std::exception &e){rejected=std::string(e.what()).find("alvo ausente")!=std::string::npos;}
                require(rejected&&!fs::exists(targetFolder),"Exportacao nao diagnosticou referencia ou deixou pacote parcial.");
                if(!qa.empty())TakeScreenshot((qa/"t19-diagnostico.png").u8string().c_str());
            }},
            {"T19 E ativa mecanismo no teste e pacote preserva regras",[&]{
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/behavior-demo/Interacoes.scene.json";
                const auto scene=engine::SceneDocument::load(source);
                const auto p=engine::createProject(folder/"BehaviorRuntime","Interacoes T19");engine::savePortableScene(scene,p.startScene);
                EditorApp current(p.file,folder/"behavior-runtime/layout.json");frame(current);
                const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Teste nao iniciou.");
                current.simulation_.session.update(1.f/60,{});require(current.simulation_.session.interactionTarget()=="switch","Mira inicial da demo nao encontrou interruptor.");
                pressKey(current,ImGuiKey_E);require(current.simulation_.session.behaviors().state("switch"),"Tecla E nao acionou mecanismo.");
                require(current.simulation_.session.renderDocument().objects[engine::SceneGraph(current.document_).index("lamp")].pointLight->enabled,"Mecanismo nao acendeu luz.");
                pressKey(current,ImGuiKey_F6);frame(current);
                if(!qa.empty())TakeScreenshot((qa/"t19-teste.png").u8string().c_str());
                current.stop();require(current.document_.serialize(current.path_)==before,"Simulacao alterou cena editavel.");
                const auto target=qa.empty()?folder/"BehaviorExport":qa/"t19-export";
                engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
                const auto copy=engine::SceneDocument::load(target/"Data/Inicial.scene.json");engine::preflightBehaviors(copy);
                require(copy.objects[engine::SceneGraph(copy).index("switch")].behavior->rules.size()==2&&engine::loadSceneAudio(copy).size()==1,"Exportacao perdeu regras ou som.");
                current.play();current.simulation_.session.update(1.f/60,{});require(!current.simulation_.session.behaviors().state("switch"),"Novo teste conservou estado anterior.");current.stop();
            }},
            {"F2-T06 propriedade de luz preserva ajustes nas duas instancias",[&]{
                const auto project=engine::createProject(folder/"IndividualPrefab","Ajustes individuais");
                auto original=engine::SceneDocument::load(project.startScene);
                auto &lamp=original.objects.front();lamp.pointLight.emplace();
                const auto prefab=engine::makePrefab(original,{lamp.id},"Lampada");
                const auto file=createPrefabFile(project.file.parent_path(),prefab,"Lampada");
                EditorApp app(project.file,folder/"individual-prefs/layout.json");frame(app);
                app.addPrefabToScene(file);const auto first=app.document_.prefabs.back().bindings.at(1).object;
                app.addPrefabToScene(file);const auto second=app.document_.prefabs.back().bindings.at(1).object;
                auto object=[&](const std::string &id)->engine::SceneObject& {
                    return app.document_.objects.at(engine::SceneGraph(app.document_).index(id));
                };
                object(first).position.x=12;
                object(first).pointLight->intensity=5;
                object(first).pointLight->range=16;
                object(second).pointLight->intensity=7;
                app.selectObject(first);
                app.prefabFieldAction("Luz | Intensidade",false);
                require(object(first).pointLight->intensity==lamp.pointLight->intensity && object(first).position.x==12 &&
                        object(first).pointLight->range==16,"Reverter intensidade afetou outros campos.");
                app.undo(false);require(object(first).pointLight->intensity==5,"Desfazer nao restaurou ajuste individual.");
                app.selectObject(first);app.prefabFieldAction("Luz | Intensidade",false);
                app.prefabField_="Luz | Alcance";
                const auto publish=inspectorPoint(app,[&] {
                    const auto *w=child("EstadoPrefab");
                    return ImVec2{w->DC.CursorStartPos.x+55,w->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f};
                });
                click(app,publish);frame(app);
                auto *modal=ImGui::FindWindowByName("Aplicar propriedade na origem");
                require(modal && modal->Active && app.prefabUsers_.size()==2,"Previa nao listou as duas instancias.");
                click(app,{modal->DC.CursorStartPos.x+22,modal->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f});frame(app);

                require(object(second).pointLight->range==lamp.pointLight->range,"Publicacao atualizou outra instancia implicitamente.");
                app.selectObject(second);
                const auto sourceRevision=fileRevision(file);
                app.prefabFieldAction("Luz | Intensidade",true);
                require(app.statusLevel_==MessageLevel::Error && fileRevision(file)==sourceRevision,"Instancia desatualizada publicou.");
                app.prefabAction(EditorApp::PrefabAction::Update);
                require(object(second).pointLight->intensity==7 && object(second).pointLight->range==16,"Atualizar perdeu ajustes na mesma luz.");
                require(app.save(false),"Salvar ajustes falhou.");
                const auto saved=engine::SceneDocument::load(project.startScene);
                const engine::SceneGraph graph(saved);
                const auto &a=saved.objects[graph.index(first)], &b=saved.objects[graph.index(second)];
                require(a.position.x==12 && a.pointLight->range==16 && b.pointLight->range==16 && b.pointLight->intensity==7,
                        "Reabrir perdeu ajustes individuais.");
                const auto source=engine::loadPrefab(file);
                const auto &node=source.objects[engine::SceneGraph(source).index(app.document_.prefabs.front().bindings.at(1).base.id)];
                require(node.position.x!=12 && node.pointLight->intensity==lamp.pointLight->intensity && node.pointLight->range==16,
                        "Origem recebeu outras propriedades.");
            }},
            {"F2-T05 busca contextual por teclado cria adiciona e desfaz",[&]{
                auto project=engine::createProject(folder/"CommandSearch","Busca");
                EditorApp app(project.file,folder/"command-search/layout.json");frame(app);
                const auto original=app.document_.objects.front().id;
                app.selection_.setOnly(original);
                const auto size=app.document_.objects.size();
                auto search=[&](const char *query) {
                    pressKey(app,ImGuiKey_F3);
                    auto *w=ImGui::FindWindowByName("Buscar comandos e componentes");
                    require(w && w->Active,"F3 nao abriu a busca.");
                    ImGui::GetIO().AddInputCharactersUTF8(query);frame(app);
                    require(std::string(app.commandQuery_.data())==query,"Campo nao recebeu a consulta.");
                };
                search("ponto de entrada");pressKey(app,ImGuiKey_DownArrow);pressKey(app,ImGuiKey_Enter);
                require(app.document_.objects.size()==size && app.document_.objects.front().entryPoint &&
                        app.selection_.active()==original && app.edits_.undoCount()==1,"Busca nao adicionou ao selecionado em um passo.");
                app.undo(false);frame(app);require(!app.document_.objects.front().entryPoint,"Desfazer nao removeu o componente.");
                search("entrada ponto");pressKey(app,ImGuiKey_Enter);
                require(app.document_.objects.size()==size+1 && app.selection_.active()!=original &&
                        app.document_.objects.back().entryPoint && app.edits_.undoCount()==1,"Busca nao criou o objeto independente.");
                app.undo(false);frame(app);require(app.document_.objects.size()==size,"Desfazer nao removeu o objeto criado.");
                app.selection_.clear();search("componente ponto");pressKey(app,ImGuiKey_Enter);
                require(app.edits_.undoCount()==0,"Comando sem selecao alterou a cena.");pressKey(app,ImGuiKey_Escape);
                search("xyz-inexistente");pressKey(app,ImGuiKey_Escape);frame(app);
                require(!ImGui::FindWindowByName("Buscar comandos e componentes")->Active,"Esc nao fechou a busca.");
                search(u8"colisão");require(app.commandRow_==0,"Consulta acentuada perdeu selecao.");
                pressKey(app,ImGuiKey_Escape);app.play();pressKey(app,ImGuiKey_F3);
                require(app.simulation_.session.physicsDebug() && !ImGui::FindWindowByName("Buscar comandos e componentes")->Active,
                        "F3 do editor interferiu no diagnostico durante Testar.");
                app.stop();
            }},
            {"F2-T04 inspecao da passada pausa e avanca sobre a rampa",[&]{
                auto project=engine::createProject(folder/"LocomotionInspection","Passada");
                const auto demo=fs::path(__FILE__).parent_path().parent_path()/"assets/physics-demo/Colisoes.scene.json";
                auto scene=engine::SceneDocument::load(demo);
                scene.spawn={-9,2,-1};
                engine::savePortableScene(scene,project.startScene);
                EditorApp app(project.file,folder/"locomotion/layout.json");frame(app);
                const auto before=app.document_.serialize(app.path_);
                app.play();auto &session=app.simulation_.session;
                for(int i=0;i<90;++i) session.update(1.f/60,{});
                require(session.locomotion().grounded && session.position().y>1,"Personagem fora da rampa.");
                engine::MovementInput jump;jump.jumpPressed=true;
                session.update(1.f/60,jump);
                auto air=session.locomotion();
                require(!air.grounded && air.velocity.y>0 && !air.feet[0].contact && !air.feet[1].contact,"Salto manteve apoio.");
                pressKey(app,ImGuiKey_F9);pressKey(app,ImGuiKey_F10);
                const auto frozen=session.elapsed();frame(app);frame(app);
                require(app.locomotionPaused_ && session.elapsed()==frozen,"O quadro pausado avancou.");
                pressKey(app,ImGuiKey_F11);
                require(std::abs(session.elapsed()-frozen-1.f/60)<.0001f,"Avanco nao foi de um quadro.");
                pressKey(app,ImGuiKey_F10);
                for(int i=0;i<120;++i) session.update(1.f/60,{});
                require(session.locomotion().grounded && session.position().y>1,"Aterrissagem fora da rampa.");
                engine::MovementInput walk;walk.direction={1,0,0};
                bool contact=false,run=false;
                for(int i=0;i<100;++i) {
                    walk.sprint=i>=25;
                    session.update(1.f/60,walk,walk.sprint?Vector2{4,0}:Vector2{});
                    const auto sample=session.locomotion();
                    contact|=sample.feet[0].horizontalSpeed>=0 || sample.feet[1].horizontalSpeed>=0;
                    run|=sample.state==2;
                    require(!sample.clip.empty() && sample.phase>=0 && sample.phase<=1,"Clipe ou fase invalida.");
                }
                require(contact && run,"Curva sem amostras de apoio ou corrida.");
                pressKey(app,ImGuiKey_Insert);
                PlayAutomationEvent({0,2,{KEY_A,0,0,0}});
                for(int i=0;i<100 && !app.locomotionPaused_;++i) app.updatePlayInput(1.f/60,true,{},800,600);
                PlayAutomationEvent({0,1,{KEY_A,0,0,0}});
                const auto caught=session.locomotion();
                require(app.locomotionPaused_ && !app.pauseOnFootMotion_ &&
                        (caught.feet[0].horizontalSpeed>.15f || caught.feet[1].horizontalSpeed>.15f),
                        "Pausa automatica nao capturou movimento em apoio.");
                app.stop();require(app.document_.serialize(app.path_)==before,"Inspecao alterou a cena.");
            }},
            {"F2-T04 clipe atribuido e IK desativada no GLB",[&]{
                auto project=engine::createProject(folder/"GlbInspection","Manequim");
                const auto model=fs::path(__FILE__).parent_path().parent_path()/"assets/character/editable-mannequin.character.glb";
                auto scene=engine::SceneDocument::load(project.startScene);
                scene.character=engine::defaultCharacterSettings(model,engine::inspectCharacter(model));
                scene.character->footIK=false;
                engine::savePortableScene(scene,project.startScene);
                EditorApp app(project.file,folder/"glb-inspection/layout.json");frame(app);app.play();
                auto &session=app.simulation_.session;
                for(int i=0;i<30;++i) session.update(1.f/60,{});
                const auto sample=session.locomotion();
                require(!sample.ik && !sample.feet[0].contact && !sample.feet[1].contact &&
                        sample.clip==scene.character->states.at(sample.state).clip && sample.phase>=0 && sample.phase<=1,
                        "Dados do GLB nao correspondem ao clipe e IK configurados.");
                app.stop();
            }},
            {"F2-T02 diagnostico do interruptor com Interagir remapeado",[&]{
                auto project=engine::createProject(folder/"BehaviorTrace","Diagnostico");
                project.controls.keys[size_t(engine::Action::Interact)]=KEY_F;
                project.save();
                const auto source=fs::path(__FILE__).parent_path().parent_path()/"assets/behavior-demo/Interacoes.scene.json";
                engine::savePortableScene(engine::SceneDocument::load(source),project.startScene);
                EditorApp current(project.file,folder/"trace/layout.json");frame(current);
                const auto before=current.document_.serialize(current.path_);
                current.play();
                auto &session=current.simulation_.session;
                pressKey(current,ImGuiKey_F6);pressKey(current,ImGuiKey_F);
                const auto &entries=session.behaviors().traces();
                const auto matches=[&](int rule,const char *result) {
                    return std::any_of(entries.begin(),entries.end(),[&](const auto &row) {
                        return row.source=="switch" && row.rule==size_t(rule) && row.target=="lamp" &&
                               row.event==engine::BehaviorEvent::Interact && row.result==result;
                    });
                };
                require(matches(1,"Executada") && matches(2,"Condicao nao satisfeita"),"Resultado ou alvo da regra incorreto.");
                pressKey(current,ImGuiKey_F);
                require(matches(1,"Intervalo entre ativacoes"),"Recusa sem motivo de intervalo.");
                pressKey(current,ImGuiKey_LeftArrow);pressKey(current,ImGuiKey_PageDown);frame(current);
                current.stop();
                require(current.document_.serialize(current.path_)==before,"Diagnostico modificou a autoria.");
            }},
            {"T20 ponto de entrada pelo componente salva e desfaz",[&]{
                const auto p=engine::createProject(folder/"TravelEntryUi","Entradas");
                EditorApp current(p.file,folder/"travel-entry-ui/layout.json");frame(current);
                current.selection_.setOnly(current.document_.objects.front().id);componentAdd(current,7);
                require(current.document_.objects.front().entryPoint,"Componente Ponto de entrada nao foi adicionado.");
                current.undo(false);require(!current.document_.objects.front().entryPoint,"Desfazer nao removeu ponto.");current.undo(true);
                current.createEntryPoint();frame(current);const auto id=current.selection_.active();
                require(current.document_.objects.back().entryPoint&&current.save(false),"Criar/salvar ponto falhou.");
                const auto copy=engine::SceneDocument::load(p.startScene);require(copy.objects[engine::SceneGraph(copy).index(id)].entryPoint,"Ponto nao persistiu.");
                if(!qa.empty())TakeScreenshot((qa/"t20-ponto.png").u8string().c_str());
            }},
            {"F4-T02 porta seleciona chave de outra cena e preserva ID legado",[&]{
                auto f=makePickupFixture(folder/"RuleItemUi");
                f.b.objects.back().collectible->definition="chave_floresta";
                f.b.save(f.forest);
                const auto portal=engine::SceneGraph(f.a).index("praia-portal");
                f.a.objects[portal].behavior->rules.front().requiredItem="item_legado";
                f.a.save(f.beach);
                EditorApp current(f.project.file,folder/"rule-item-ui/layout.json");
                frame(current);
                current.selection_.setOnly("praia-portal");
                const auto point=inspectorPoint(current,[&]{
                    const auto *w=child("RequisitoItem");
                    return ImVec2{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()+ImGui::GetFrameHeight()*.5f};
                });
                click(current,point);
                require(current.document_.objects[portal].behavior->rules.front().requiredItem=="item_legado","Abrir seletor alterou ID legado.");
                require(current.ruleItems_.count("chave_floresta")==1,"Chave de outra cena ausente.");
                auto *popup=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;
                click(current,{popup->DC.CursorStartPos.x+45,popup->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()*1.5f});
                require(current.save(false)&&engine::SceneDocument::load(f.beach).objects[portal].behavior->rules.front().requiredItem=="chave_floresta","Selecao nao persistiu.");
                current.undo(false);
                require(current.document_.objects[portal].behavior->rules.front().requiredItem=="item_legado","Desfazer perdeu ID legado.");
            }},
            {"T20 escolhe cena de subpasta e ponto pelo inspetor",[&]{
                auto f=makeTravelFixture(folder/"TravelDestinationUi");
                auto &a=f.a.objects[engine::SceneGraph(f.a).index("praia-portal")].behavior->rules[0].actions[0];a.scene.clear();a.entry.clear();f.a.save(f.beach);
                EditorApp current(f.project.file,folder/"travel-destination-ui/layout.json");frame(current);current.selection_.setOnly("praia-portal");
                auto point=inspectorPoint(current,[&]{const auto *w=child("DestinoCena");return ImVec2{w->DC.CursorStartPos.x+55,w->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()+ImGui::GetFrameHeight()*.5f};});
                click(current,point);auto *popup=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;require(popup,"Seletor de destino nao abriu.");
                int row=1;bool found=false;for(const auto *e:current.browser_.visible(".json",ResourceFilter::Scenes)){if(e->kind!=ResourceKind::Scene)continue;if(current.browser_.root()/e->relative==f.forest){found=true;break;}++row;}
                require(found,"Cena da subpasta nao apareceu.");click(current,{popup->DC.CursorStartPos.x+70,popup->DC.CursorStartPos.y+row*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
                point=inspectorPoint(current,[&]{const auto *w=child("DestinoCena");return ImVec2{w->DC.CursorStartPos.x+55,w->DC.CursorStartPos.y+2*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetFrameHeightWithSpacing()+ImGui::GetFrameHeight()*.5f};});
                click(current,point);popup=ImGui::GetCurrentContext()->OpenPopupStack.back().Window;require(popup,"Seletor do ponto nao abriu.");
                click(current,{popup->DC.CursorStartPos.x+65,popup->DC.CursorStartPos.y+ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
                const auto &action=current.document_.objects[engine::SceneGraph(current.document_).index("praia-portal")].behavior->rules[0].actions[0];
                require(action.scene==f.forest&&action.entry=="forest-entry"&&current.save(false),"Destino/ponto nao aplicaram.");
                current.undo(false);require(current.document_.objects[engine::SceneGraph(current.document_).index("praia-portal")].behavior->rules[0].actions[0].entry.empty(),"Desfazer perdeu selecao do destino.");
                if(!qa.empty())TakeScreenshot((qa/"t20-destino.png").u8string().c_str());
            }},
            {"T20 teste percorre Praia Floresta Praia sem alterar autoria",[&]{
                const auto f=makeTravelFixture(folder/"TravelPlay");EditorApp current(f.project.file,folder/"travel-play/layout.json");frame(current);
                const auto before=current.document_.serialize(current.path_);const auto path=current.path_;current.play();require(current.simulation_.active(),"Teste nao iniciou.");
                pressKey(current,ImGuiKey_E);finishTravel(current);
                require(current.simulation_.session.renderDocument().name=="Floresta"&&current.simulation_.travel.renderer(),"Nao chegou na Floresta com renderer novo.");
                if(!qa.empty())TakeScreenshot((qa/"t20-floresta.png").u8string().c_str());
                for(int n=0;n<30;++n)frame(current);pressKey(current,ImGuiKey_E);finishTravel(current);
                require(current.simulation_.session.renderDocument().name=="Praia"&&current.path_==path&&current.document_.serialize(current.path_)==before,"Retorno alterou autoria/caminho ou ficou na Floresta.");
                current.stop();require(!current.simulation_.travel.renderer()&&current.document_.serialize(current.path_)==before,"Parar reteve renderer de teste.");
            }},
            {"T20 destino removido em jogo preserva cena e mostra erro",[&]{
                const auto f=makeTravelFixture(folder/"TravelFailureUi");EditorApp current(f.project.file,folder/"travel-failure-ui/layout.json");frame(current);current.play();require(current.simulation_.active(),"Teste nao iniciou.");
                fs::remove(f.forest);pressKey(current,ImGuiKey_E);finishTravel(current);
                require(current.simulation_.active()&&current.simulation_.session.renderDocument().name=="Praia"&&!current.simulation_.travel.error().empty(),"Falha descartou jogo ou nao mostrou erro.");
                if(!qa.empty())TakeScreenshot((qa/"t20-erro.png").u8string().c_str());current.stop();
            }},
            {"T20 exporta duas cenas e percorre pacote relocavel",[&]{
                const auto f=makeTravelFixture(folder/"TravelExportUi");EditorApp current(f.project.file,folder/"travel-export-ui/layout.json");frame(current);
                auto bad=f.b;bad.assets.front().bounds.max.x+=10;bad.save(f.forest);
                bool rejected=false;try{engine::validateProjectRendering(f.project);}catch(const std::exception&){rejected=true;}
                require(rejected,"Validacao grafica ignorou limites invalidos na segunda cena.");f.b.save(f.forest);
                engine::validateProjectRendering(f.project);
                const auto target=qa.empty()?folder/"TravelPackage":qa/"t20-export";
                engine::exportProject(f.project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
                const auto package=engine::ProjectDocument::load(target/"game.json");const auto initial=engine::SceneDocument::load(package.startScene);
                game::SceneSession session;session.reset(initial,engine::sceneCollisions(initial));game::SceneTravel travel;travel.begin(initial,package.startScene,target);
                const auto finishTrip = [&] {
                    travel.process(session);
                    const auto deadline = GetTime() + 10;
                    while (travel.loading() && GetTime() < deadline) {
                        if (travel.process(session)) return true;
                        PollInputEvents();
                    }
                    return false;
                };
                session.update(.01f,{}, {},0,false,true);require(finishTrip()&&session.renderDocument().name=="Floresta","Pacote perdeu destino/recursos.");
                for(int n=0;n<30;++n)session.update(1.f/60,{});session.update(.01f,{}, {},0,false,true);require(finishTrip()&&session.renderDocument().name=="Praia","Pacote nao retornou.");
            }},
#include "CollectibleWorkflows.inl"
#include "ProgressWorkflows.inl"
#include "InterfaceWorkflows.inl"
#include "ConsolidationWorkflows.inl"
#include "DistributionWorkflows.inl"
#include "PerformanceWorkflows.inl"
#include "CompatibilityWorkflows.inl"
#include "IntegrationWorkflows.inl"
#include "ResourceRepairWorkflows.inl"
            {"T30 importar normal e ORM por canal e ver a superficie na luz da cena", [&] {
                const auto demo=fs::path(__FILE__).parent_path().parent_path()/"assets/material-demo";
                const auto p=multiFixture(folder/"MaterialMaps");
                EditorApp app(p.file,folder/"material-maps/layout.json");
                if (!ImGui::GetCurrentContext()->OpenPopupStack.empty()) ImGui::ClosePopupToLevel(0,true);
                ImGui::ClearActiveID();
                frame(app);
                const auto id=app.document_.objects[1].id;
                app.selectObject(id);
                createUiMaterial(app);
                app.frameCamera(false);
                const auto control = [&](const char *childName) {
                    return inspectorPoint(app,[&]{
                        const auto *w=child(childName);
                        return ImVec2{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+ImGui::GetTextLineHeight()*.5f};
                    });
                };
                click(app,control("DetalheMaterial"));
                frame(app);
                require(app.materialPreviewObject_==id && app.materialPreview_.texture.width==160,"A previa do objeto nao foi capturada.");
                auto previewImage=[&] {
                    auto image=LoadImageFromTexture(app.materialPreview_.texture);
                    auto *colors=LoadImageColors(image);
                    std::vector<Color> pixels(colors,colors+image.width*image.height);
                    UnloadImageColors(colors); UnloadImage(image);
                    return pixels;
                };
                const auto original=previewImage();
                for(int channel=1;channel<=2;++channel) {
                    click(app,control("CanalMaterial"));
                    const auto &stack=ImGui::GetCurrentContext()->OpenPopupStack;
                    require(!stack.empty() && stack.back().Window,"Seletor do mapa nao abriu.");
                    auto *popup=stack.back().Window;
                    click(app,{popup->DC.CursorStartPos.x+35,popup->DC.CursorStartPos.y+
                              channel*ImGui::GetTextLineHeightWithSpacing()+ImGui::GetTextLineHeight()*.5f});
                    require(app.materialChannel_==channel,"Canal selecionado incorreto.");
                    destinations.push_back(demo/"Assets/Textures"/(channel==1?"Bronze-normal.png":"Bronze-orm.png"));
                    materialClick(app,MaterialWidget::Import);
                }
                const auto v=objectMaterial(app,id);
                require(!v.normalMap.empty() && !v.ormMap.empty() && v.texture.empty(),"Importar mapas alterou canal incorreto.");
                const auto mapped=previewImage();
                require(std::memcmp(original.data(),mapped.data(),mapped.size()*sizeof(Color))!=0,"Mapas nao mudaram a previa.");
                materialClick(app,MaterialWidget::RemoveTexture);
                require(objectMaterial(app,id).ormMap.empty() && objectMaterial(app,id).normalMap==v.normalMap,"Remocao atingiu outro canal.");
                app.undo(false);
                require(objectMaterial(app,id).ormMap==v.ormMap && app.save(false),"Desfazer nao restaurou ORM.");
            }},
            };      int failures = 0, executed = 0;
        for (const auto &test : cases) {
            if (test.first == "T24 compilacao real pelo painel com CMake Ninja e clang" && !std::getenv("FIRST_ENGINE_REAL_BUILD_TEST")) continue;
            const auto *filter = std::getenv("FIRST_ENGINE_WORKFLOW_FILTER");
            if (filter && test.first.find(filter) == std::string::npos) continue;
            ++executed;
            try {
                test.second();
                std::cout << "[OK] " << test.first << '\n';
            } catch (const std::exception &error) {
                ++failures;
                std::cerr << "[FALHOU] " << test.first << ": " << error.what() << '\n';
            }
        }
        if(executed==0&&std::getenv("FIRST_ENGINE_WORKFLOW_FILTER"))throw std::runtime_error("Nenhum fluxo corresponde ao filtro.");
        std::cout << executed - failures << '/' << executed
                  << " verificacoes de fluxo do editor passaram.\n";
        if (!qa.empty() && failures == 0) {
            // A reproducible local baseline, not a timing assertion or a FPS claim.
            const auto p = engine::createProject(folder / "LoadBaseline", "Carga de referencia");
            auto scene = engine::SceneDocument::load(p.startScene);
            const auto sample = scene.objects.back();
            scene.objects.clear();
            for (int n = 0; n < 1000; ++n) {
                auto object = sample;
                object.id = "instance-" + std::to_string(n);
                object.position = {float(n % 40) * 2, 0, float(n / 40) * 2};
                scene.objects.push_back(object);
            }
            engine::SceneRenderer renderer;
            std::vector<double> times;
            for (int round = 0; round < 5; ++round) {
                const auto start = std::chrono::steady_clock::now();
                renderer.load(scene);
                times.push_back(
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                        .count());
            }
            std::sort(times.begin(), times.end());
            std::cout << "LOAD_BASELINE instances=1000 models=" << scene.assets.size()
                      << " rounds=5 median_ms=" << times[2] << " min_ms=" << times.front()
                      << " max_ms=" << times.back() << '\n';
        }
        return failures ? 1 : 0;
    }
};
} // namespace editor
int main(int argc, char **argv) {
    const auto qa = argc > 1 ? fs::absolute(fs::u8path(argv[1])) : fs::path{};
    if (!qa.empty()) {
        require(!fs::exists(qa), "A pasta de capturas de teste precisa ser nova.");
        fs::create_directories(qa);
    }
    const auto folder = fs::temp_directory_path() / fs::u8path("engine-workflow-" + engine::newSceneId());
    fs::create_directory(folder);
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(1440, 900, "Editor workflow test");
    if (!IsWindowReady())
        return 2;
    rlImGuiSetLoadFontsCallback([] {
        auto &io = ImGui::GetIO();
        if (fs::is_regular_file("C:/Windows/Fonts/segoeui.ttf"))
            io.FontDefault = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeui.ttf", 17);
        if (!io.FontDefault)
            io.Fonts->AddFontDefaultBitmap();
    });
    rlImGuiSetup(true);
    auto &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {1440, 900};
    io.DeltaTime = 1.f / 60;
    editor::applyEditorTheme();
    int result = 1;
    try {
        result = editor::EditorWorkflowTest::run(folder, qa);
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
    }
    rlImGuiShutdown();
    CloseWindow();
    require(engine::pathInside(folder, fs::temp_directory_path()) &&
                folder.filename().u8string().rfind("engine-workflow-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(folder);
    return result;
}

