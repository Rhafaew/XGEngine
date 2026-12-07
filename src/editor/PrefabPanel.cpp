#include "editor/EditorApp.hpp"
#include "editor/PrefabFiles.hpp"
#include "editor/SceneFiles.hpp"
#include "engine/Prefab.hpp"
#include "engine/DocumentIO.hpp"
#include "imgui.h"
namespace editor {
void EditorApp::addPrefabToScene(const std::filesystem::path &file) {
    try {
        if (!project_ || simulation_.active() || modelDrag_ || transformDrag_.active())
            throw std::runtime_error("Abra um projeto e encerre os gestos/teste para instanciar um prefab.");
        if (!engine::pathInside(file, project_->file.parent_path()) || std::filesystem::is_symlink(file))
            throw std::runtime_error(
                "Prefab fora do projeto. Copie a pasta completa do recurso para Assets/Prefabs.");
        const auto revision = fileRevision(file);
        const auto prefab = engine::loadPrefab(file);
        auto next = document_;
        const auto root = engine::instantiatePrefab(next, prefab, file);
        next.prefabs.back().revision = revision.hash;
        requireRevision(file, revision);
        next.serialize(path_); // Reject an instance whose comparison bases cannot be saved.
        renderer_.load(next);
        history(document_);
        document_ = std::move(next);
        selectObject(root);
        notify("Instancia adicionada na origem. Mova o grupo para posicionar o conjunto.", MessageLevel::Info,
               "Prefab");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Instanciar prefab");
    }
}
void EditorApp::prefabAction(PrefabAction action) {
    try {
        if (!project_ || simulation_.active() || modelDrag_ || transformDrag_.active())
            throw std::runtime_error("Abra um projeto e encerre o teste/gesto antes de editar prefabs.");
        const auto before = document_;
        const auto inspect = [&](const auto &file) { return renderer_.inspect(file); };
        if (action == PrefabAction::Create) {
            const auto name = validSceneName(prefabName_.data());
            const auto prefab = engine::makePrefab(document_, selection_.ids(), name);
            const auto file = createPrefabFile(project_->file.parent_path(), prefab, name, inspect);
            browserRefresh_ = true;
            syncProjectBrowser();
            browserSearch_.fill(0);
            browser_.home();
            selectProjectEntry(file.lexically_relative(browser_.root()));
            browser_.enter(file.parent_path().lexically_relative(browser_.root()));
            notify("Prefab salvo na biblioteca. Os objetos originais permanecem independentes.",
                   MessageLevel::Info, "Criar prefab");
            return;
        }
        const auto *link = engine::prefabFor(document_, selection_.active());
        if (!link)
            throw std::runtime_error("Selecione uma instancia ou um de seus filhos.");
        const auto root = link->root;
        const auto file = link->file;
        auto next = document_;
        if (action == PrefabAction::Detach)
            engine::detachPrefab(next, root);
        else if (action == PrefabAction::Publish) {
            engine::PrefabInstance published;
            const auto prefab = engine::prefabFromInstance(next, root, &published);
            for (auto &p : next.prefabs)
                if (p.root == root)
                    p = published;
            next.serialize(path_); // Check new bindings before changing the external resource.
            const auto revision = publishPrefabFile(project_->file.parent_path(), file, prefab,
                                                    {true, link->revision}, inspect);
            published.revision = revision.hash;
            for (auto &p : next.prefabs)
                if (p.root == root)
                    p = published;
            // External resource publication is explicit. Scene undo retains old
            // metadata/objects, but never overwrites a newer resource revision.
        } else {
            const auto revision = fileRevision(file);
            const auto prefab = engine::loadPrefab(file);
            engine::updatePrefab(next, root, prefab, action == PrefabAction::Update, revision.hash);
            requireRevision(file, revision);
            const auto serialized = next.serialize(path_);
            bool changed = true;
            try {
                changed = serialized != before.serialize(path_);
            } catch (const std::runtime_error &) {
                // A valid but oversized edit must still be able to restore a smaller source.
                // updatePrefab already validated 'before'; only its byte budget can fail here.
            }
            renderer_.load(next);
            if (!changed) {
                notify("A instancia ja corresponde a esta revisao. Nenhuma alteracao.", MessageLevel::Info,
                       "Prefab");
                return;
            }
        }
        history(before);
        document_ = std::move(next);
        selection_.prune(document_);
        selectObject(root);
        browserRefresh_ = true;
        notify(action == PrefabAction::Publish  ? "Origem atualizada. Atualize as outras instancias "
                                                  "explicitamente. Desfazer afeta somente a cena."
               : action == PrefabAction::Detach ? "Prefab desvinculado; objetos e recursos preservados."
               : action == PrefabAction::Reset  ? "Origem restaurada. Posicionamento da raiz preservado."
                                                : "Instancia atualizada; ajustes locais preservados.",
               MessageLevel::Info, "Prefab");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Prefab");
    }
}
namespace {
std::vector<std::string> prefabUsers(const engine::ProjectDocument &project,const engine::PrefabInstance &link,
                                    const engine::SceneDocument &active,const std::filesystem::path &path) {
    ProjectBrowser browser;
    browser.setRoot(project.file.parent_path());
    if(!browser.warning().empty()) throw std::runtime_error(browser.warning());
    std::vector<std::string> users;
    auto collect=[&](const auto &scene,const auto &file) {
        for(const auto &p:scene.prefabs) if(p.resource==link.resource && sameEditorPath(p.file,link.file)) {
            const auto node=std::find_if(scene.objects.begin(),scene.objects.end(),[&](const auto &o){return o.id==p.root;});
            const auto label=node==scene.objects.end() ? p.root : node->name+" ["+p.root+"]";
            users.push_back(file.lexically_relative(browser.root()).generic_u8string()+" | "+label);
        }
    };
    collect(active,path);
    for(const auto &entry:browser.entries()) {
        const auto file=browser.root()/entry.relative;
        if(opensScene(entry.kind) && !sameEditorPath(file,path)) collect(engine::SceneDocument::load(file),file);
    }
    return users;
}
}
void EditorApp::prefabFieldAction(const std::string &field,bool publish) {
    try {
        if(!project_ || simulation_.active() || modelDrag_ || transformDrag_.active() || selection_.size()!=1)
            throw std::runtime_error("Selecione um objeto vinculado no modo de edicao.");
        const auto id=selection_.active();
        const auto *link=engine::prefabFor(document_,id);
        if(!link) throw std::runtime_error("Objeto sem vinculo de prefab.");
        const auto file=link->file, root=project_->file.parent_path();
        engine::requireResourceDestination(file,root);
        if(publish && !engine::pathInside(file,root/"Assets/Prefabs"))
            throw std::runtime_error("Publique em um prefab da biblioteca Assets/Prefabs.");
        engine::requireResourceDestination(root/".engine/editor-write.lock",root);
        FileLock projectLock(root/".engine/editor-write.lock");
        FileLock sourceLock(std::filesystem::path(file).concat(".lock"));
        const FileRevision expected{true,link->revision};
        requireRevision(file,expected);
        auto source=engine::loadPrefab(file);
        auto next=document_;
        engine::transferPrefabField(next,source,id,field,publish);
        std::string text;
        if(publish) {
            text=source.serialize(file);
            const auto revision=textRevision(text);
            for(auto &instance:next.prefabs) if(instance.root==link->root) instance.revision=revision.hash;
        }
        next.serialize(path_);
        requireRevision(file,expected);
        if(publish) engine::atomicWriteText(file,text,engine::SceneDocument::maxFileBytes);
        history(document_);
        document_=std::move(next);
        prefabStatusFile_.clear();
        browserRefresh_=publish || browserRefresh_;
        notify(publish ? "Propriedade publicada. Atualize as outras instancias quando desejar." :
                         "Propriedade restaurada nesta instancia.",MessageLevel::Info,field);
    } catch(const std::exception &e) {notify(e.what(),MessageLevel::Error,"Ajuste individual de prefab");}
}
void EditorApp::prefabFieldPanel(const engine::PrefabInstance &link) {
    const auto fields=engine::prefabFieldChanges(document_,selection_.active());
    if(fields.empty()) return;
    ImGui::SeparatorText("Propriedade individual");
    if(std::find(fields.begin(),fields.end(),prefabField_)==fields.end()) prefabField_=fields.front();
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##CampoPrefab",prefabField_.c_str())) {
        for(const auto &field:fields) if(ImGui::Selectable(field.c_str(),field==prefabField_)) prefabField_=field;
        ImGui::EndCombo();
    }
    const auto id = selection_.active();
    for (const auto &binding : link.bindings) if (binding.object == id) {
        const auto obj = std::find_if(document_.objects.begin(),document_.objects.end(),
                                      [&](const auto &o){return o.id == id;});
        if (obj != document_.objects.end()) {
            ImGui::TextWrapped("Origem na ultima atualizacao: %s",engine::prefabFieldValue(binding.base,prefabField_).c_str());
            ImGui::TextWrapped("Local nesta instancia: %s",engine::prefabFieldValue(*obj,prefabField_).c_str());
        }
        break;
    }
    ImGui::BeginDisabled(!project_ || !selectionEditable(document_,{link.root}));
    if(ImGui::Button("Reverter propriedade")) {
        prefabFieldAction(prefabField_,false);
        ImGui::EndDisabled();
        return;
    }
    if(ImGui::Button("Aplicar propriedade na origem...")) {
        try {
            prefabUsers_=prefabUsers(*project_,link,document_,path_);
            ImGui::OpenPopup("Aplicar propriedade na origem");
        } catch(const std::exception &e){notify(e.what(),MessageLevel::Error,"Consultar instancias");}
    }
    ImGui::EndDisabled();
    ImGui::SetNextWindowSize({490,0},ImGuiCond_Appearing);
    if(ImGui::BeginPopupModal("Aplicar propriedade na origem",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextWrapped("%s | %s",link.file.filename().u8string().c_str(),prefabField_.c_str());
        ImGui::Text("Instancias vinculadas no projeto: %zu",prefabUsers_.size());
        ImGui::BeginChild("Vinculos",{0,110},ImGuiChildFlags_Borders);
        for(const auto &user:prefabUsers_) ImGui::TextWrapped("%s",user.c_str());
        ImGui::EndChild();
        ImGui::TextWrapped("Outras instancias recebem a propriedade ao atualizar. Ajustes locais prevalecem. Desfazer afeta somente a cena.");
        if(ImGui::Button("Aplicar")) {prefabFieldAction(prefabField_,true);ImGui::CloseCurrentPopup();}
        ImGui::SameLine();
        if(ImGui::Button("Cancelar") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
void EditorApp::prefabProperties() {
    if (selection_.size() == 0)
        return;
    ImGui::BeginChild("PrefabsObjeto", {0, 0},
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysAutoResize);
    if (!ImGui::CollapsingHeader("Prefab", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::EndChild();
        return;
    }
    const bool editable = project_ && selectionEditable(document_, selection_.ids());
    ImGui::BeginDisabled(!editable);
    ImGui::TextUnformatted("Nome do novo recurso");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputText("##NomePrefab", prefabName_.data(), prefabName_.size());
    if (ImGui::Button("Salvar selecao como prefab"))
        prefabAction(PrefabAction::Create);
    ImGui::EndDisabled();
    if (!project_)
        ImGui::TextWrapped("Abra um projeto para criar e usar prefabs.");
    if (selection_.size() == 1)
        if (const auto *link = engine::prefabFor(document_, selection_.active())) {
            const auto root = link->root;
            ImGui::TextWrapped("Origem: %s", link->file.filename().u8string().c_str());
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", link->file.u8string().c_str());
            if (ImGui::Button("Selecionar raiz do prefab"))
                selectObject(root);
            ImGui::BeginDisabled(!project_ || !selectionEditable(document_, {root}));
            if (ImGui::Button("Atualizar instancia"))
                prefabAction(PrefabAction::Update);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Preserva ajustes locais e exclusoes. Acrescenta novidades da origem.");
            if (ImGui::Button("Restaurar origem"))
                prefabAction(PrefabAction::Reset);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Remove ajustes/adicoes locais e restaura objetos excluidos. Mantem a "
                                  "posicao, rotacao, escala e pai da raiz. Aceita Desfazer.");
            if (ImGui::Button("Publicar na origem"))
                prefabAction(PrefabAction::Publish);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("Altera o arquivo reutilizavel para todas as instancias futuras. Outras "
                                  "instancias atualizam explicitamente. Desfazer afeta so a cena.");
            if (ImGui::Button("Desvincular prefab"))
                prefabAction(PrefabAction::Detach);
            ImGui::EndDisabled();
            // Actions can replace the document or remove the link; reacquire it.
            if (const auto *current = engine::prefabFor(document_, root)) {
                const auto refresh = [&] {
                    prefabStatusFile_ = current->file;
                    prefabStatusRevision_ = current->revision;
                    prefabStatusError_.clear();
                    prefabSourceRevision_.reset();
                    try {
                        prefabSourceRevision_ = fileRevision(current->file);
                    } catch (const std::exception &e) {
                        prefabStatusError_ = e.what();
                    }
                };
                if (prefabStatusFile_ != current->file || prefabStatusRevision_ != current->revision)
                    refresh();
                ImGui::Separator();
                ImGui::BeginChild("EstadoPrefab", {0, 0},
                                  ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
                ImGui::TextDisabled("ORIGEM E AJUSTES LOCAIS");
                if (ImGui::Button("Conferir origem"))
                    refresh();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("Confere o arquivo agora. Atualizacoes das instancias continuam explicitas.");
                if (!prefabStatusError_.empty())
                    ImGui::TextWrapped("Origem indisponivel: %s", prefabStatusError_.c_str());
                else if (!prefabSourceRevision_ || !prefabSourceRevision_->exists)
                    ImGui::TextWrapped("Origem ausente. Os objetos da instancia continuam disponiveis.");
                else
                    ImGui::TextWrapped("%s", prefabSourceRevision_->hash == current->revision
                                                 ? "Origem na mesma revisao (ultima conferencia)."
                                                 : "Origem alterada. Confira antes de atualizar ou publicar.");
                const auto overrides = engine::prefabOverrides(document_, root, selection_.active());
                ImGui::TextWrapped("Instancia: %zu objeto(s) ajustado(s), %zu adicionado(s), %zu excluido(s).",
                                   overrides.modified, overrides.added, overrides.removed);
                if (selection_.active() == root)
                    ImGui::TextWrapped("Posicao, rotacao, escala e pai da raiz posicionam a instancia.");
                if (overrides.properties.empty())
                    ImGui::TextWrapped("Objeto selecionado sem ajustes locais.");
                else {
                    ImGui::TextUnformatted("Ajustes do objeto selecionado:");
                    for (const auto &property : overrides.properties)
                        ImGui::BulletText("%s", property.c_str());
                }
                if (project_ && ImGui::Button("Ver instancias no projeto")) {
                    try {
                        prefabUsers_ = prefabUsers(*project_, *current, document_, path_);
                        ImGui::OpenPopup("Instancias vinculadas");
                    } catch (const std::exception &e) {
                        notify(e.what(), MessageLevel::Error, "Consultar instancias");
                    }
                }
                if (ImGui::BeginPopup("Instancias vinculadas")) {
                    ImGui::Text("Instancias vinculadas: %zu",prefabUsers_.size());
                    ImGui::BeginChild("Lista", {420,150});
                    for (const auto &user : prefabUsers_) ImGui::TextWrapped("%s",user.c_str());
                    ImGui::EndChild();
                    ImGui::TextWrapped("Publicar muda a origem. Cada instancia recebe a revisao ao atualizar.");
                    ImGui::EndPopup();
                }
                prefabFieldPanel(*current);
                ImGui::EndChild();
            }
        }
    ImGui::EndChild();
}
} // namespace editor
