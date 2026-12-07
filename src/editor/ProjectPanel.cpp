#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "engine/SceneMaterials.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include "raymath.h"
#include <algorithm>
#include <stdexcept>
#include <fstream>
namespace editor {
void EditorApp::clearThumbnails() {
    for (auto &entry : thumbnails_)
        if (entry.texture.id) UnloadTexture(entry.texture);
    thumbnails_.clear();
}
Texture2D EditorApp::resourceThumbnail(const ProjectEntry &entry) {
    if (entry.kind != ResourceKind::Texture) return {};
    const auto file = browser_.root() / entry.relative;
    for (auto &cached : thumbnails_)
        if (cached.file == file) {
            cached.lastFrame = ImGui::GetFrameCount();
            return cached.texture;
        }
    if (thumbnailBudget_ <= 0 || !engine::pathInside(file, browser_.root())) return {};
    --thumbnailBudget_;
    if (thumbnails_.size() >= 64) {
        const auto oldest = std::min_element(thumbnails_.begin(), thumbnails_.end(),
            [](const auto &a, const auto &b) { return a.lastFrame < b.lastFrame; });
        if (oldest->lastFrame == ImGui::GetFrameCount()) return {};
        if (oldest->texture.id) UnloadTexture(oldest->texture);
        thumbnails_.erase(oldest);
    }
    Texture2D texture{};
    try {
        if (!engine::pathInside(file, browser_.root())) return {};
        engine::validateTexturePng(file);
        std::ifstream input(file, std::ios::binary);
        const auto size = std::filesystem::file_size(file);
        if (size > 16*1024*1024) return {};
        std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
        input.read(reinterpret_cast<char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!input) return {};
        auto image = LoadImageFromMemory(".png", bytes.data(), int(bytes.size()));
        if (image.data) {
            const float scale = 96.f / float(std::max(image.width, image.height));
            ImageResize(&image, std::max(1, int(image.width * scale)), std::max(1, int(image.height * scale)));
            texture = LoadTextureFromImage(image);
            UnloadImage(image);
            if (texture.id) SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
        }
    } catch (const std::exception &) { /* Broken previews retain a type icon; explicit import diagnoses. */ }
    thumbnails_.push_back({file, texture, ImGui::GetFrameCount()});
    return texture;
}
void EditorApp::syncProjectBrowser() {
    const auto root = (project_ ? project_->file.parent_path() : path_.parent_path()).lexically_normal();
    if (browser_.root() != root) {
        clearThumbnails();
        browser_.setRoot(root);
        browserSelection_.clear();
        browserSearch_.fill(0);
        browserBounds_.reset();
        browserModel_.reset();
        browserDetails_ = {};
        browserFilter_ = ResourceFilter::All;
        browserRefresh_ = false;
    } else if (browserRefresh_) {
        clearThumbnails();
        browser_.refresh();
        browserRefresh_ = false;
        browserModel_.reset();
        browserBounds_.reset();
        if (const auto *entry = browser_.find(browserSelection_))
            selectProjectEntry(entry->relative);
        else {
            browserSelection_.clear();
            browserDetails_ = {};
            browserBounds_.reset();
        }
    }
    if (browser_.warning() != lastBrowserWarning_) {
        lastBrowserWarning_ = browser_.warning();
        if (!lastBrowserWarning_.empty())
            notify(lastBrowserWarning_, MessageLevel::Warning, "Recursos");
    }
}
void EditorApp::selectProjectEntry(const std::filesystem::path &relative) {
    stopAudioPreview();
    browserModel_.reset();
    if (const auto *entry = browser_.find(relative)) {
        browserSelection_ = relative;
        browserBounds_.reset();
        browserDetails_ = browser_.details(*entry);
        if (project_ && entry->kind == ResourceKind::Model) {
            try {
                const auto library = engine::AssetLibrary::open(project_->file.parent_path());
                if (const auto *model = library.findFile(browser_.root() / relative))
                    browserModel_ = *model;
            } catch (const std::exception &e) {
                browserDetails_.error = e.what();
            }
        }
        if (!browserDetails_.error.empty())
            notify(browserDetails_.error, MessageLevel::Error,
                   "Consultar recurso | " + relative.generic_u8string());
    }
}
void EditorApp::activateProjectEntry(const std::filesystem::path &relative) {
    const auto *entry = browser_.find(relative);
    if (!entry)
        return;
    const auto kind = entry->kind;
    selectProjectEntry(relative);
    if (!browserDetails_.error.empty()) {
        notify(browserDetails_.error, MessageLevel::Error, "Abrir recurso");
        return;
    }
    if (kind == ResourceKind::Folder) {
        if (browser_.enter(relative)) {
            browserSearch_.fill(0);
            browserSelection_.clear();
            browserDetails_ = {};
        }
    } else if (kind == ResourceKind::Prefab) {
        addPrefabToScene(browser_.root() / relative);
    } else if(kind==ResourceKind::Character){
        if(simulation_.active()||transformDrag_.active()||modelDrag_)return;
        const auto before=document_;try{if(assignCharacter(browser_.root()/relative))history(before);}catch(const std::exception &e){notify(e.what(),MessageLevel::Error,"Personagem");}
    } else if (opensScene(kind) || kind == ResourceKind::Project) {
        requestedPath_ = browser_.root() / relative;
        request(kind == ResourceKind::Project ? Action::OpenSelectedProject : Action::OpenSelected);
    }
}
void EditorApp::confirmResourceMove() {
    if(!project_ || !movePreview_ || !sameEditorPath(project_->file,movePreview_->project))
        throw std::runtime_error("O projeto mudou. Reabra a previa.");
    if(dirty_ || sceneNeedsLocation_)
        throw std::runtime_error("Salve a cena e as configuracoes pendentes antes de mover o recurso.");
    if(distribution_.running() || healthBusy() || simulation_.active())
        throw std::runtime_error("Aguarde a operacao atual antes de mover o recurso.");
    const auto relative=std::filesystem::u8path(moveDestination_.data());
    if(!sceneRevision_ || !projectRevision_) throw std::runtime_error("Reabra o projeto para atualizar as revisoes.");
    requireRevision(path_,*sceneRevision_);
    requireRevision(project_->file,*projectRevision_);
    const bool reload=std::any_of(movePreview_->uses.begin(),movePreview_->uses.end(),
        [&](const auto &entry){return sameEditorPath(entry.first,path_);});
    moveProjectResource(*movePreview_,relative);
    browserRefresh_=true;
    browserSelection_=relative;
    movePreview_.reset();
    resetHistory(); // Undo snapshots may refer to the old path even if the current scene does not.
    if(reload) open(path_);
    notify("Recurso movido e referencias atualizadas.");
}
void EditorApp::resourceMovePanel() {
    ImGui::SetNextWindowSize({590,380},ImGuiCond_FirstUseEver);
    if(!ImGui::BeginPopupModal("Mover ou renomear recurso")) return;
    if(!movePreview_) {ImGui::CloseCurrentPopup();ImGui::EndPopup();return;}
    const auto root=movePreview_->project.parent_path();
    ImGui::TextWrapped("Origem: %s",movePreview_->source.lexically_relative(root).generic_u8string().c_str());
    ImGui::TextUnformatted("Destino relativo ao projeto (pasta existente)");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##DestinoDoRecurso",moveDestination_.data(),moveDestination_.size());
    if(movePreview_->libraryModel) ImGui::TextDisabled("Modelo catalogado: mantenha em Assets/Models.");
    ImGui::SeparatorText("Referencias afetadas");
    ImGui::BeginChild("UsosDoRecurso",{0,140},ImGuiChildFlags_Borders);
    if(movePreview_->uses.empty()) ImGui::TextDisabled("Nenhuma referencia encontrada.");
    for(const auto &[doc,use]:movePreview_->uses) {
        ImGui::TextWrapped("%s",doc.lexically_relative(root).generic_u8string().c_str());
        for(const auto &field:use.fields) ImGui::TextWrapped("  %s",field.second.c_str());
        for(const auto &field:use.prefabRevisions)
            ImGui::TextWrapped("  Instancia de %s",field.second.filename().u8string().c_str());
    }
    ImGui::EndChild();
    ImGui::TextWrapped("Ao aplicar, o historico de desfazer da cena sera reiniciado.");
    if(!moveError_.empty()) ImGui::TextWrapped("%s",moveError_.c_str());
    if(ImGui::Button("Aplicar movimento")) {
        try {confirmResourceMove();ImGui::CloseCurrentPopup();}
        catch(const std::exception &e){moveError_=e.what();notify(moveError_,MessageLevel::Error,"Mover recurso");}
    }
    ImGui::SameLine();
    if(ImGui::Button("Cancelar") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        movePreview_.reset();ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
void EditorApp::projectPanel() {
    syncProjectBrowser();
    thumbnailBudget_ = 2;
    const auto clearSelection = [&] {
        browserSelection_.clear();
        browserDetails_ = {};
        browserBounds_.reset();
        browserModel_.reset();
    };
    ImGui::BeginDisabled(modelDrag_.has_value());
    if (ImGui::Button("Raiz")) {
        browser_.home();
        browserSearch_.fill(0);
        clearSelection();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(browser_.folder().empty());
    if (ImGui::Button("Subir")) {
        browser_.up();
        browserSearch_.fill(0);
        clearSelection();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Atualizar")) {
        browserRefresh_ = true;
        syncProjectBrowser();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!project_);
    if (ImGui::Button("Importar GLB")) {
        std::filesystem::path file;
        try {
            file = chooseFile(false, browser_.root() / "modelo.glb", FileKind::Model);
            if (!file.empty())
                importLibraryModel(file, false);
        } catch (const std::exception &e) {
            notify("Importacao nao concluida: " + std::string(e.what()), MessageLevel::Error,
                   "Importar GLB | " + file.u8string());
        }
    }
    ImGui::EndDisabled();
    if (!project_ && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Abra ou crie um projeto para organizar os modelos na biblioteca.");
    if (ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - ImGui::GetItemRectMax().x < 320)
        ImGui::NewLine();
    else
        ImGui::SameLine();
    ImGui::SetNextItemWidth(std::clamp(ImGui::GetContentRegionAvail().x - 130, 100.f, 190.f));
    ImGui::InputTextWithHint("##BuscaProjeto", "Buscar no projeto...", browserSearch_.data(),
                             browserSearch_.size());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100);
    int filter = int(browserFilter_);
    if (ImGui::Combo("##FiltroProjeto", &filter, "Todos\0Cenas\0Modelos\0Prefabs\0Texturas\0Personagens\0Sons\0"))
        browserFilter_ = ResourceFilter(filter);
    if (ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x - ImGui::GetItemRectMax().x > 100) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", project_ ? project_->title.c_str() : "Cena avulsa");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", browser_.root().u8string().c_str());
    }
    ImGui::EndDisabled();
    if (ImGui::RadioButton("Lista", !layout_.resourceGrid)) {
        layout_.resourceGrid = false;
        layoutDirty_ = true;
    }
    ImGui::SameLine();
    if (ImGui::RadioButton("Miniaturas", layout_.resourceGrid)) {
        layout_.resourceGrid = true;
        layoutDirty_ = true;
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%s", browserSearch_[0] ? "Resultados em todas as pastas"
                              : browser_.folder().empty()
                                  ? "Pasta: /"
                                  : ("Pasta: " + browser_.folder().generic_u8string()).c_str());
    if (!browser_.warning().empty()) {
        ImGui::SameLine();
        ImGui::TextColored({1, .7f, .3f, 1}, "Aviso");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", browser_.warning().c_str());
    }
    const auto available = ImGui::GetContentRegionAvail();
    const float infoWidth = std::clamp(available.x * layout_.infoFraction, std::min(200.f, available.x * .4f),
                                       available.x - std::min(180.f, available.x * .4f) - 6);
    ImGui::BeginChild("ArquivosProjeto", {available.x - infoWidth - 6, 0}, ImGuiChildFlags_Borders);
    const auto entries = browser_.visible(browserSearch_.data(), browserFilter_);
    std::optional<std::filesystem::path> activate, addModel;
    const auto dragSource = [&](const ProjectEntry &entry) {
        if (entry.kind == ResourceKind::Model && project_ && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
            const auto file = browser_.root() / entry.relative;
            if (!modelDrag_) beginModelDrag(file);
            if (modelDrag_) {
                ImGui::SetDragDropPayload(modelPayloadType, modelDrag_->hash.c_str(), modelDrag_->hash.size()+1);
                ImGui::TextUnformatted(entry.relative.filename().u8string().c_str());
            }
            ImGui::EndDragDropSource();
        }
    };
    if (layout_.resourceGrid) {
        constexpr float tileWidth = 112, tileHeight = 116;
        const int columns = std::max(1, int(ImGui::GetContentRegionAvail().x / (tileWidth + ImGui::GetStyle().ItemSpacing.x)));
        // Only visible rows decode previews. A bounded cache avoids allocating for the entire project.
        ImGuiListClipper clipper;
        clipper.Begin(int((entries.size()+columns-1)/columns), tileHeight + ImGui::GetStyle().ItemSpacing.y);
        while (clipper.Step()) for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            for (int col = 0; col < columns; ++col) {
                const auto n = std::size_t(row*columns+col);
                if (n >= entries.size()) break;
                const auto &entry = *entries[n];
                if (col) ImGui::SameLine();
                ImGui::PushID(entry.relative.generic_u8string().c_str());
                const auto point = ImGui::GetCursorScreenPos();
                const bool selected = browserSelection_ == entry.relative;
                if (selected) ImGui::PushStyleColor(ImGuiCol_Button, {.27f,.37f,.50f,1});
                if (ImGui::Button("##Recurso", {tileWidth,tileHeight})) selectProjectEntry(entry.relative);
                if (selected) ImGui::PopStyleColor();
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s\n%s\nDuplo clique para abrir. GLB: arraste para a visao 3D.",
                        entry.relative.generic_u8string().c_str(), resourceKindName(entry.kind));
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) activate = entry.relative;
                }
                dragSource(entry);
                auto *draw = ImGui::GetWindowDrawList();
                const auto texture = resourceThumbnail(entry);
                if (texture.id) {
                    const float scale = std::min(88.f/texture.width, 64.f/texture.height);
                    const ImVec2 a{point.x+(tileWidth-texture.width*scale)*.5f, point.y+8};
                    draw->AddImage((ImTextureID)(intptr_t)texture.id, a, {a.x+texture.width*scale,a.y+texture.height*scale});
                } else {
                    const bool folder = entry.kind == ResourceKind::Folder;
                    const ImU32 color = folder ? IM_COL32(206,167,92,255) : IM_COL32(113,155,204,255);
                    draw->AddRectFilled({point.x+32,point.y+12},{point.x+80,point.y+61},color,4);
                    if (folder) draw->AddRectFilled({point.x+32,point.y+7},{point.x+56,point.y+20},color,3);
                    else {
                        const char *type = entry.kind == ResourceKind::Sound ? "WAV" :
                            entry.kind == ResourceKind::Model ? "GLB" : entry.kind == ResourceKind::Character ? "RIG" :
                            entry.kind == ResourceKind::Prefab ? "PRE" : entry.kind == ResourceKind::Texture ? "PNG" :
                            entry.kind == ResourceKind::Project ? "PROJ" : entry.kind == ResourceKind::BlenderSource ? "BLEND" :
                            entry.kind == ResourceKind::Json ? "JSON" : "CENA";
                        const float width = ImGui::CalcTextSize(type).x;
                        draw->AddText({point.x+(tileWidth-width)*.5f,point.y+28},IM_COL32(22,30,40,255),type);
                    }
                }
                auto label = entry.relative.filename().u8string();
                if (ImGui::CalcTextSize(label.c_str()).x > tileWidth-12)
                while (!label.empty() && ImGui::CalcTextSize((label+"...").c_str()).x > tileWidth-12) {
                    auto cut = label.size()-1;
                    while (cut && (static_cast<unsigned char>(label[cut])&0xc0)==0x80) --cut;
                    label.resize(cut);
                }
                if (label != entry.relative.filename().u8string()) label += "...";
                draw->AddText({point.x+6,point.y+77},IM_COL32(223,226,232,255),label.c_str());
                const auto type = resourceKindName(entry.kind);
                draw->AddText({point.x+6,point.y+96},IM_COL32(153,164,179,255),type);
                ImGui::PopID();
            }
        }
    } else if (ImGui::BeginTable("ListaProjeto", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Nome", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Tipo", ImGuiTableColumnFlags_WidthFixed, 105);
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(int(entries.size()), ImGui::GetFrameHeight());
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const auto &entry = *entries[std::size_t(i)];
                const auto label = browserSearch_[0] ? entry.relative.generic_u8string()
                                                     : entry.relative.filename().u8string();
                ImGui::PushID(entry.relative.generic_u8string().c_str());
                ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight());
                ImGui::TableSetColumnIndex(0);
                if (ImGui::Selectable(label.c_str(), entry.relative == browserSelection_,
                                      ImGuiSelectableFlags_SpanAllColumns |
                                          ImGuiSelectableFlags_AllowDoubleClick)) {
                    selectProjectEntry(entry.relative);
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                        activate = entry.relative;
                }
                if (project_ && entry.kind == ResourceKind::Model &&
                    ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoPreviewTooltip)) {
                    beginModelDrag(browser_.root() / entry.relative);
                    const auto payload = entry.relative.generic_u8string();
                    ImGui::SetDragDropPayload(modelPayloadType, payload.c_str(), payload.size() + 1);
                    ImGui::EndDragDropSource();
                }
                if (!modelDrag_ && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", entry.relative.generic_u8string().c_str());
                ImGui::TableSetColumnIndex(1);
                ImGui::TextDisabled("%s", resourceKindName(entry.kind));
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    if (entries.empty())
        ImGui::TextWrapped("Nenhum recurso encontrado. Pastas, cenas, GLBs e fontes Blender aparecem aqui.");
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    const auto splitPoint = ImGui::GetCursorScreenPos();
    ImGui::BeginDisabled(modelDrag_.has_value());
    ImGui::InvisibleButton("##ResourceInfoSplitter", {6, std::max(16.f, ImGui::GetContentRegionAvail().y)});
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::GetWindowDrawList()->AddRectFilled(splitPoint, {splitPoint.x + 6, splitPoint.y + available.y},
                                                  IM_COL32(65, 115, 110, 255));
    }
    if (ImGui::IsItemActive() && ImGui::GetIO().MouseDelta.x != 0) {
        layout_.infoFraction = std::clamp((infoWidth - ImGui::GetIO().MouseDelta.x) / available.x, .2f, .6f);
        layoutDirty_ = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("InformacoesProjeto", {0, 0}, ImGuiChildFlags_Borders);
    if (const auto *entry = browser_.find(browserSelection_)) {
        ImGui::TextWrapped("%s", entry->relative.filename().u8string().c_str());
        ImGui::TextDisabled("%s", resourceKindName(entry->kind));
        ImGui::TextWrapped("%s", entry->relative.generic_u8string().c_str());
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", (browser_.root() / entry->relative).u8string().c_str());
        if (entry->kind != ResourceKind::Folder)
            ImGui::Text("Tamanho: %.1f KiB", double(entry->bytes) / 1024);
        if (!browserDetails_.name.empty())
            ImGui::TextWrapped("Nome: %s", browserDetails_.name.c_str());
        if ((opensScene(entry->kind) || entry->kind == ResourceKind::Prefab) && browserDetails_.error.empty())
            ImGui::Text("%zu objetos | %zu recursos", browserDetails_.objects, browserDetails_.assets);
        if(entry->kind==ResourceKind::Character&&browserDetails_.error.empty())ImGui::Text("%zu ossos | %zu clipes",browserDetails_.objects,browserDetails_.assets);
        if (browserDetails_.missing)
            ImGui::TextWrapped("Recursos ausentes: %zu", browserDetails_.missing);
        if (!browserDetails_.error.empty())
            ImGui::TextWrapped("Problema: %s", browserDetails_.error.c_str());
        for (const auto &resource : browserDetails_.dependencies) {
            if (!resource.missing) continue;
            ImGui::PushID(resource.file.u8string().c_str());
            ImGui::TextWrapped("Ausente: %s | %s", engine::resourceTypeName(resource.type), resource.file.u8string().c_str());
            for (const auto &ref : resource.references) {
                ImGui::TextWrapped("Origem: %s", ref.origin.c_str());
                if (!ref.object.empty() && sameEditorPath(browser_.root()/entry->relative,path_) && std::any_of(document_.objects.begin(),document_.objects.end(),[&](const auto &o){return o.id==ref.object;})) {
                    if (ImGui::SmallButton(("Selecionar " + ref.object).c_str())) {
                        selection_.setOnly(ref.object);
                    }
                }
            }
            ImGui::PopID();
        }
        if (entry->kind == ResourceKind::Folder || opensScene(entry->kind) ||
            entry->kind == ResourceKind::Project) {
            ImGui::BeginDisabled(!browserDetails_.error.empty());
            if (ImGui::Button(entry->kind == ResourceKind::Folder ? "Abrir pasta" : "Abrir"))
                activate = entry->relative;
            ImGui::EndDisabled();
        } else if(entry->kind==ResourceKind::Sound){
            if(ImGui::Button("Ouvir som"))previewSound(browser_.root()/entry->relative);
            ImGui::SameLine();if(ImGui::Button("Parar som"))stopAudioPreview();
            ImGui::TextWrapped("Atribua o WAV em Propriedades > Audio ou no componente Fonte sonora.");
        } else if(entry->kind==ResourceKind::Character){
            ImGui::BeginDisabled(!project_||!browserDetails_.error.empty());if(ImGui::Button("Usar no jogador"))activate=entry->relative;ImGui::EndDisabled();
            ImGui::TextWrapped("Duplo clique atribui ao jogador. Ajuste clipes e previa em Propriedades > Personagem e animacoes.");
        } else if (entry->kind == ResourceKind::Prefab) {
            ImGui::BeginDisabled(!project_ || !browserDetails_.error.empty());
            if (ImGui::Button("Instanciar prefab"))
                activate = entry->relative;
            ImGui::EndDisabled();
            ImGui::TextWrapped("Duplo clique cria uma instancia na origem. Posicione a raiz pela visao 3D.");
        } else if (entry->kind == ResourceKind::Model) {
            ImGui::BeginDisabled(modelDrag_.has_value());
            if (ImGui::Button("Verificar modelo")) {
                try {
                    if (!engine::pathInside(browser_.root() / entry->relative, browser_.root()))
                        throw std::runtime_error("Modelo fora da biblioteca. Atualize a lista.");
                    browserBounds_ = renderer_.inspect(browser_.root() / entry->relative);
                    browserDetails_.error.clear();
                } catch (const std::exception &e) {
                    browserBounds_.reset();
                    browserDetails_.error = e.what();
                    notify(e.what(), MessageLevel::Error,
                           "Verificar modelo | " + entry->relative.generic_u8string());
                }
            }
            if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x +
                    ImGui::CalcTextSize("Adicionar a cena").x + 2 * ImGui::GetStyle().FramePadding.x <=
                ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x)
                ImGui::SameLine();
            ImGui::BeginDisabled(!project_);
            if (ImGui::Button("Adicionar a cena")) {
                // Importing refreshes the catalogue; delay it until after drawing
                // so the current entry pointer remains valid.
                addModel = browser_.root() / entry->relative;
            }
            ImGui::EndDisabled();
            ImGui::EndDisabled();
            if (browserModel_) {
                ImGui::TextDisabled("ID: %.18s...", browserModel_->id.c_str());
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", browserModel_->id.c_str());
            }
            if (browserBounds_) {
                const auto dimensions = Vector3Subtract(browserBounds_->max, browserBounds_->min);
                ImGui::TextWrapped("Dimensoes: %.2f x %.2f x %.2f m", dimensions.x, dimensions.y,
                                   dimensions.z);
            }
        }
        const bool movable=entry->kind==ResourceKind::Model || entry->kind==ResourceKind::Character ||
                           entry->kind==ResourceKind::Texture || entry->kind==ResourceKind::Sound;
        if(project_ && movable && ImGui::Button("Mover / renomear...")) {
            try {
                movePreview_=previewResourceMove(project_->file,browser_.root()/entry->relative);
                moveError_.clear();
                snprintf(moveDestination_.data(),moveDestination_.size(),"%s",entry->relative.generic_u8string().c_str());
                ImGui::OpenPopup("Mover ou renomear recurso");
            } catch(const std::exception &e) {notify(e.what(),MessageLevel::Error,"Consultar dependencias");}
        }
        if (project_ && (entry->kind == ResourceKind::Model || entry->kind == ResourceKind::Texture ||
                         entry->kind == ResourceKind::Sound || entry->kind == ResourceKind::Character ||
                         opensScene(entry->kind) || entry->kind == ResourceKind::Prefab) &&
            ImGui::Button("Ver usos / reparar"))
            beginRepair(project_->file, entry->relative.generic_u8string());
    } else
        ImGui::TextWrapped("Selecione um recurso para ver informacoes. Duplo clique abre pastas e cenas.");
    resourceMovePanel();
    if (!project_)
        ImGui::TextWrapped("Biblioteca da pasta da cena. Abra um projeto para ver todos os seus recursos.");
    ImGui::EndChild();
    // Delay navigation until after the list iteration: refreshing/opening must
    // never invalidate the entry pointers being drawn in the same frame.
    if (activate)
        activateProjectEntry(*activate);
    if (addModel) {
        try {
            importLibraryModel(*addModel, true);
        } catch (const std::exception &e) {
            notify("Nao foi possivel adicionar: " + std::string(e.what()), MessageLevel::Error,
                   "Adicionar modelo");
        }
    }
}
} // namespace editor
