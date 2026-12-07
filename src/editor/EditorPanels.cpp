#include "editor/EditorApp.hpp"
#include "imgui.h"
#include <nlohmann/json.hpp>
#include <map>
#include <algorithm>
#include <ctime>
#include <stdexcept>
namespace editor {
namespace {
std::string differenceLabel(const std::string &path) {
    for (const auto &[prefix,label] : {std::pair{"/components/transform/position","Posicao"},
                                       std::pair{"/components/transform/rotation","Rotacao"},
                                       std::pair{"/components/transform/scale","Escala"},
                                       std::pair{"/min","Limite minimo"}, std::pair{"/max","Limite maximo"}}) {
        if (path == prefix) return label;
        for (int axis=0; axis<4; ++axis)
            if (path == std::string(prefix) + "/" + std::to_string(axis))
                return std::string(label) + " " + "XYZW"[axis];
    }
    if (path == "/file") return "Arquivo";
    if (path == "/name") return "Nome";
    if (path == "/parent") return "Pai";
    return path;
}
}
void EditorApp::blenderPreview(bool open) {
    if (open) {
        try {
            auto next = document_.reimport(engine::SceneDocument::load(document_.source));
            blenderPreviewDocument_ = next.serialize(path_);
            const auto before = nlohmann::json::parse(document_.serialize(path_));
            const auto after = nlohmann::json::parse(blenderPreviewDocument_);
            blenderDifferences_.clear();
            for (const char *section : {"objects", "assets"}) {
                using Entry = const nlohmann::json *;
                std::map<std::string, std::pair<Entry, Entry>> entries;
                for (const auto &v : before.at(section)) entries[v.at("id").get<std::string>()].first = &v;
                for (const auto &v : after.at(section)) entries[v.at("id").get<std::string>()].second = &v;
                for (const auto &[id, pair] : entries) {
                    const auto [a,b] = pair;
                    if (a && b && *a == *b) continue;
                    const auto &v = b ? *b : *a;
                    std::string line = !a ? "Adicionar " : !b ? "Remover " : "Atualizar ";
                    line += v.value("name", id);
                    if (v.contains("name")) line += " [" + id + "]";
                    if (a && b) {
                        for (const auto &diff : nlohmann::json::diff(*a,*b))
                        {
                                const auto path = diff.at("path").get<std::string>();
                                line += "  " + differenceLabel(path);
                                const nlohmann::json::json_pointer key(path);
                                if (a->contains(key) && b->contains(key) && a->at(key).is_primitive() && b->at(key).is_primitive())
                                    line += " (" + a->at(key).dump() + " -> " + b->at(key).dump() + ")";
                            }
                    }
                    blenderDifferences_.push_back(std::move(line));
                }
            }
            for (const auto &v : after.items())
                if (v.key() != "assets" && v.key() != "objects" && before.value(v.key(),nlohmann::json{}) != v.value())
                    blenderDifferences_.push_back("Cena / " + v.key());
            for (const auto &v : before.items())
                if (!after.contains(v.key())) blenderDifferences_.push_back("Remover campo da cena / " + v.key());
            ImGui::OpenPopup("Previa de reimportacao Blender");
        } catch (const std::exception &e) { notify(e.what(), MessageLevel::Error, "Reimportar Blender"); }
    }
    if (!ImGui::IsPopupOpen("Previa de reimportacao Blender")) {
        blenderDifferences_.clear();
        blenderPreviewDocument_.clear();
        return;
    }
    ImGui::SetNextWindowSize({540,0}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Previa de reimportacao Blender",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
    ImGui::TextWrapped("Origem: %s",document_.source.filename().u8string().c_str());
    ImGui::TextWrapped("Alteracoes efetivas na cena atual. Ajustes locais sao preservados.");
    ImGui::BeginChild("Diferencas",{0,200},ImGuiChildFlags_Borders);
    if (blenderDifferences_.empty()) ImGui::TextUnformatted("Nenhuma diferenca.");
    for (const auto &line : blenderDifferences_) ImGui::TextWrapped("%s",line.c_str());
    ImGui::EndChild();
    ImGui::BeginDisabled(blenderDifferences_.empty());
    if (ImGui::Button("Aplicar")) {
        try {
            auto next = document_.reimport(engine::SceneDocument::load(document_.source));
            if (next.serialize(path_) != blenderPreviewDocument_)
                throw std::runtime_error("A origem mudou. Abra a previa novamente.");
            renderer_.load(next);
            history(document_);
            document_ = std::move(next);
            selection_.prune(document_);
            notify("Reimportacao concluida; ajustes locais preservados.");
        } catch (const std::exception &e) { notify(e.what(), MessageLevel::Error, "Reimportar Blender"); }
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancelar") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void EditorApp::commandToolbar() {
    const bool busy = simulation_.active() || transformDrag_.active() || terrainBefore_ || modelDrag_;
    bool search=!busy && !ImGui::GetIO().AppFocusLost && !ImGui::GetIO().WantTextInput &&
        !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) &&
        (pressed(KEY_F3) || ImGui::IsKeyPressed(ImGuiKey_F3,false));
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Projeto")) ImGui::OpenPopup("MenuProjeto");
    projectMenu();
    ImGui::SameLine();
    if (ImGui::Button("Visao")) ImGui::OpenPopup("MenuVisaoEditor");
    if (ImGui::BeginPopup("MenuVisaoEditor")) {
        if (ImGui::MenuItem("Enquadrar selecao", "F / Num .", false, !selection_.active().empty())) frameCamera(false);
        if (ImGui::MenuItem("Enquadrar cena", "Home")) frameCamera(true);
        ImGui::Separator();
        if (ImGui::MenuItem("Frente", "Num 1")) navigation_.axisView(camera_, CameraView::Front, false);
        if (ImGui::MenuItem("Tras", "Ctrl+Num 1")) navigation_.axisView(camera_, CameraView::Front, true);
        if (ImGui::MenuItem("Direita", "Num 3")) navigation_.axisView(camera_, CameraView::Right, false);
        if (ImGui::MenuItem("Esquerda", "Ctrl+Num 3")) navigation_.axisView(camera_, CameraView::Right, true);
        if (ImGui::MenuItem("Topo", "Num 7")) navigation_.axisView(camera_, CameraView::Top, false);
        if (ImGui::MenuItem("Base", "Ctrl+Num 7")) navigation_.axisView(camera_, CameraView::Top, true);
        if (ImGui::MenuItem("Perspectiva / Ortografica", "Num 5")) navigation_.toggleProjection(camera_);
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    if (ImGui::Button("Cena")) ImGui::OpenPopup("MenuCena");
    bool preview = false;
    if (ImGui::BeginPopup("MenuCena")) {
        if (ImGui::MenuItem("Nova cena")) request(Action::New);
        if (ImGui::MenuItem("Abrir / Importar")) request(Action::Open);
        ImGui::Separator();
        if (ImGui::MenuItem("Renomear cena")) beginSceneDialog(SceneDialog::Rename);
        ImGui::Separator();
        if (ImGui::MenuItem("Compilar e distribuir jogo")) exportPopup_ = true;
        preview = ImGui::MenuItem("Reimportar Blender", nullptr, false, !document_.source.empty());
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    blenderPreview(preview);
    if (ImGui::Button("Editar")) ImGui::OpenPopup("MenuEditar");
    if (ImGui::BeginPopup("MenuEditar")) {
        if (ImGui::MenuItem("Desfazer", "Ctrl+Z", false, edits_.undoCount() > 0)) undo(false);
        if (ImGui::MenuItem("Refazer", "Ctrl+Shift+Z", false, edits_.redoCount() > 0)) undo(true);
        ImGui::Separator();
        if (ImGui::MenuItem("Buscar comandos e componentes","F3")) search=true;
        ImGui::EndPopup();
    }
    commandSearch(search);
    ImGui::SameLine();
    if (ImGui::Button("Adicionar")) ImGui::OpenPopup("MenuAdicionar");
    if (ImGui::BeginPopup("MenuAdicionar")) {
        ImGui::SeparatorText("Objetos de jogo");
        if (ImGui::MenuItem("Adicionar exemplo de mecanismo")) createBehaviorExample();
        if (ImGui::MenuItem("Criar ponto de entrada")) createEntryPoint();
        if (ImGui::MenuItem("Criar item coletavel")) createCollectible();
        ImGui::EndPopup();
    }
    ImGui::SameLine();
    layoutMenu();
    ImGui::SameLine();
    if (ImGui::Button("Distribuir")) exportPopup_ = true;
    ImGui::SameLine();
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(transformDrag_.active() || terrainBefore_ || modelDrag_);
    ImGui::PushStyleColor(ImGuiCol_Button, simulation_.active() ? ImVec4{.45f,.22f,.20f,1} : ImVec4{.23f,.36f,.29f,1});
    if (ImGui::Button(simulation_.active() ? "Parar (Esc)" : "Testar (F5)")) {
        if (simulation_.active()) stop(); else play();
    }
    ImGui::PopStyleColor();
    ImGui::EndDisabled();
    if(simulation_.active()){ImGui::SameLine();if(ImGui::Button("Partidas (F8)")){simulation_.openProgress();EnableCursor();}}
    ImGui::SameLine();
    if(ImGui::Button("Inspecao"))performanceOpen_=!performanceOpen_;
    ImGui::SameLine();
    if (ImGui::Button("Espacos de trabalho")) ImGui::OpenPopup("MenuEspacosTrabalho");
    if (ImGui::BeginPopup("MenuEspacosTrabalho")) {
        const char *labels[]{"Cena", "Materiais", "Teste"};
        for (int i = 0; i < 3; ++i) {
            const auto space = Workspace(i);
            if (ImGui::MenuItem(labels[i], nullptr, layout_.active == space) && layout_.active != space) {
                layout_.switchTo(space); renderedInspectorTab_ = -1;
                resetInspectorScroll_ = layoutDirty_ = true; revealMessages_ = false;
            }
        }
        ImGui::EndPopup();
    }
}
void EditorApp::inspectorTabs() {
    const auto &r = geometry_.inspector;
    ImGui::SetNextWindowPos({r.x, r.y});
    ImGui::SetNextWindowSize({r.width, 48});
    ImGui::Begin("Categorias", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::BeginDisabled(simulation_.active() || transformDrag_.active() || terrainBefore_ || modelDrag_);
    if (ImGui::BeginTabBar("CategoriasPropriedades", ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_TabListPopupButton)) {
        const char *labels[]{"Objeto", "Cena", "Ambiente", "Jogador", "Audio", "Interface"};
        const int requested = layout_.inspectorTab;
        const bool selectRequested = renderedInspectorTab_ != requested;
        int active = requested;
        for (int i = 0; i < 6; ++i) {
            if (ImGui::BeginTabItem(labels[i], nullptr, selectRequested && requested == i ? ImGuiTabItemFlags_SetSelected : 0)) {
                active = i;
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
        if (!selectRequested && active != requested) {
            layout_.inspectorTab = active;
            layoutDirty_ = true;
            resetInspectorScroll_ = true;
        }
        if (!selectRequested || active == requested)
            renderedInspectorTab_ = layout_.inspectorTab;
    }
    ImGui::EndDisabled();
    focusPanel(EditorFocus::Inspector);
    ImGui::End();
}
namespace {
ImVec4 messageColor(MessageLevel level) {
    if (level == MessageLevel::Error)
        return {1, .48f, .42f, 1};
    if (level == MessageLevel::Warning)
        return {1, .78f, .36f, 1};
    return {.70f, .84f, .82f, 1};
}
const char *messageLabel(MessageLevel level) {
    return level == MessageLevel::Error ? "Erro" : level == MessageLevel::Warning ? "Aviso" : "Info";
}
} // namespace
void EditorApp::notify(std::string message, MessageLevel level, std::string context) {
    status_ = message;
    statusLevel_ = level;
    messages_.append(level, std::move(context), std::move(message));
    if (level == MessageLevel::Error) {
        selectedMessage_ = messages_.entries().back().id;
        revealMessages_ = true;
    }
}
void EditorApp::focusPanel(EditorFocus focus) {
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows))
        focus_ = focus;
}
void EditorApp::persistLayout() {
    layoutDirty_ = false;
    try {
        saveEditorLayout(layoutFile_, layout_);
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Salvar layout");
    }
}
void EditorApp::restoreLayout() {
    static_cast<PanelLayout&>(layout_) = defaultPanels(layout_.active);
    renderedInspectorTab_=-1;
    resetInspectorScroll_=true;
    layoutDirty_ = true;
    revealMessages_ = false;
    notify("Layout padrao restaurado. Cenas e recursos preservados.", MessageLevel::Info, "Interface");
}
void EditorApp::layoutMenu() {
    if (ImGui::Button("Interface"))
        ImGui::OpenPopup("MenuInterface");
    if (ImGui::BeginPopup("MenuInterface")) {
        if (ImGui::MenuItem("Mostrar mensagens", nullptr, &layout_.messages))
            layoutDirty_ = true;
        if (ImGui::MenuItem("Restaurar espaco atual"))
            restoreLayout();
        ImGui::Separator();
        ImGui::TextDisabled("Arraste as divisorias para redimensionar.");
        ImGui::TextDisabled("O layout e salvo ao soltar o mouse.");
        ImGui::Separator();
        ImGui::BeginDisabled(!hasDocument_ || !dirty_ || recoveryRoot_.empty());
        if (ImGui::MenuItem("Criar copia de recuperacao agora"))
            recoveryRequested_ = true;
        ImGui::EndDisabled();
        ImGui::TextDisabled("Copia automatica a cada 30 s, com alteracoes.");
        ImGui::EndPopup();
    }
}
void EditorApp::drawSplitters(Vector2 size) {
    geometry_ = arrangeEditor(size, layout_);
    const bool locked =
        simulation_.active() || modelDrag_ || transformDrag_.active() || terrainBefore_ ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    const auto grip = [&](const char *name, Rectangle r, bool vertical, int side) {
        ImGui::SetNextWindowPos({r.x, r.y});
        ImGui::SetNextWindowSize({r.width, r.height});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, {1, 1});
        ImGui::Begin(name, nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                         ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::BeginDisabled(locked);
        ImGui::InvisibleButton("##Grip", {r.width, r.height});
        const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
        if (hovered || active)
            ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
        ImGui::GetWindowDrawList()->AddRectFilled({r.x, r.y}, {r.x + r.width, r.y + r.height},
                                                  active    ? IM_COL32(96, 148, 210, 255)
                                                  : hovered ? IM_COL32(65, 100, 145, 255)
                                                            : IM_COL32(48, 54, 56, 255));
        if (active) {
            const auto delta = ImGui::GetIO().MouseDelta;
            if ((vertical ? delta.x : delta.y) != 0) {
                if (side == 0)
                    layout_.outlinerHeight = std::clamp(geometry_.scene.height + delta.y, 180.f, 2000.f);
                if (side == 1)
                    layout_.inspectorWidth = std::clamp(geometry_.inspector.width - delta.x, 250.f, 2000.f);
                if (side == 2)
                    layout_.bottomHeight = std::clamp(geometry_.bottom.height - delta.y, 180.f, 2000.f);
                geometry_ = arrangeEditor(size, layout_);
                layout_.outlinerHeight = geometry_.scene.height;
                layout_.inspectorWidth = geometry_.inspector.width;
                layout_.bottomHeight = geometry_.bottom.height;
                layoutDirty_ = true;
            }
        }
        ImGui::EndDisabled();
        ImGui::End();
        ImGui::PopStyleVar(2);
    };
    grip("##SceneSplitter", geometry_.outlinerGrip, false, 0);
    grip("##InspectorSplitter", geometry_.rightGrip, true, 1);
    grip("##BottomSplitter", geometry_.bottomGrip, false, 2);
}
void EditorApp::bottomPanel() {
    if (revealMessages_ && !modelDrag_ && !transformDrag_.active() && !simulation_.active() &&
        !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        layout_.messages = true;
        revealMessages_ = false;
    }
    const auto tab = [&](const char *label, bool messages) {
        const bool selected = layout_.messages == messages;
        if (selected)
            ImGui::PushStyleColor(ImGuiCol_Button, {.26f, .35f, .47f, 1});
        if (ImGui::Button(label)) {
            layout_.messages = messages;
            layoutDirty_ = true;
        }
        if (selected)
            ImGui::PopStyleColor();
    };
    tab("Recursos", false);
    ImGui::SameLine();
    const auto label = "Mensagens (" + std::to_string(messages_.errors()) + " erros)";
    tab(label.c_str(), true);
    if (ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - ImGui::GetItemRectMax().x > 340) {
        ImGui::SameLine();
        ImGui::TextDisabled("Arraste as divisorias para ajustar o espaco");
    }
    if (layout_.messages)
        messagesPanel();
    else
        projectPanel();
    focusPanel(layout_.messages ? EditorFocus::Messages : EditorFocus::Resources);
}
void EditorApp::messagesPanel() {
    ImGui::Checkbox("Info", &messagesInfo_);
    ImGui::SameLine();
    ImGui::Checkbox("Avisos", &messagesWarning_);
    ImGui::SameLine();
    ImGui::Checkbox("Erros", &messagesError_);
    if (ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - ImGui::GetItemRectMax().x < 260)
        ImGui::NewLine();
    else
        ImGui::SameLine();
    ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - 160, 100.f, 260.f));
    ImGui::InputTextWithHint("##BuscarMensagens", "Buscar mensagens...", messagesSearch_.data(),
                             messagesSearch_.size());
    ImGui::SameLine();
    if (ImGui::Button("Limpar")) {
        messages_.clear();
        selectedMessage_ = 0;
    }
    ImGui::SameLine();
    const EditorMessage *selected = nullptr;
    for (const auto &entry : messages_.entries())
        if (entry.id == selectedMessage_)
            selected = &entry;
    ImGui::BeginDisabled(!selected);
    if (ImGui::Button("Copiar") && selected)
        ImGui::SetClipboardText((selected->context + "\n" + selected->text).c_str());
    ImGui::EndDisabled();
    const float listHeight = std::max(48.f, ImGui::GetContentRegionAvail().y * .52f);
    ImGui::BeginChild("ListaMensagens", {0, listHeight}, ImGuiChildFlags_Borders);
    if (ImGui::BeginTable("HistoricoMensagens", 4,
                          ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Hora", ImGuiTableColumnFlags_WidthFixed, 68);
        ImGui::TableSetupColumn("Tipo", ImGuiTableColumnFlags_WidthFixed, 42);
        ImGui::TableSetupColumn("Operacao", ImGuiTableColumnFlags_WidthFixed, 125);
        ImGui::TableSetupColumn("Mensagem");
        ImGui::TableHeadersRow();
        for (auto it = messages_.entries().rbegin(); it != messages_.entries().rend(); ++it) {
            const auto &entry = *it;
            if (!EditorMessages::matches(entry, messagesSearch_.data(), messagesInfo_, messagesWarning_,
                                         messagesError_))
                continue;
            ImGui::PushID(int(entry.id));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            const auto time = std::chrono::system_clock::to_time_t(entry.time);
            char stamp[16]{};
            if (const auto *local = std::localtime(&time))
                std::strftime(stamp, sizeof(stamp), "%H:%M:%S", local);
            const auto point = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##Mensagem", entry.id == selectedMessage_,
                                  ImGuiSelectableFlags_SpanAllColumns))
                selectedMessage_ = entry.id;
            ImGui::SetCursorScreenPos(point);
            ImGui::TextUnformatted(stamp);
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(messageColor(entry.level), "%s", messageLabel(entry.level));
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(entry.context.c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(entry.text.c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", entry.text.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    selected = nullptr;
    for (const auto &entry : messages_.entries())
        if (entry.id == selectedMessage_)
            selected = &entry;
    ImGui::BeginChild("DetalhesMensagem", {0, 0});
    if (selected) {
        ImGui::TextColored(messageColor(selected->level), "%s | %u ocorrencia(s)",
                           messageLabel(selected->level), selected->repeats);
        ImGui::TextWrapped("Operacao: %s", selected->context.c_str());
        ImGui::TextWrapped("%s", selected->text.c_str());
    } else
        ImGui::TextDisabled("Selecione uma mensagem para consultar todos os detalhes.");
    ImGui::EndChild();
}
} // namespace editor
