#include "editor/NumericControls.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/SceneResources.hpp"
#include "editor/EditorApp.hpp"
#include "editor/MaterialComparison.hpp"
#include "editor/EditorInput.hpp"
#include "game/SceneInterface.hpp"
#include "engine/SceneRenderValidation.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneComponents.hpp"
#include "editor/ViewportControls.hpp"
#include "editor/SceneFiles.hpp"
#include "editor/NativeFileDialog.hpp"
#include "imgui.h"
#include "ImGuizmo.h"
#include "rlgl.h"
#include "rlImGui.h"
#include "raymath.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <stdexcept>
namespace editor {
namespace {
const char *handleLabel(ImGuizmo::MOVETYPE handle) {
    using namespace ImGuizmo;
    switch (handle) {
    case MT_MOVE_X: case MT_ROTATE_X: case MT_SCALE_X: return "X";
    case MT_MOVE_Y: case MT_ROTATE_Y: case MT_SCALE_Y: return "Y";
    case MT_MOVE_Z: case MT_ROTATE_Z: case MT_SCALE_Z: return "Z";
    case MT_MOVE_XY: return "XY";
    case MT_MOVE_YZ: return "YZ";
    case MT_MOVE_ZX: return "ZX";
    case MT_ROTATE_SCREEN: case MT_MOVE_SCREEN: return "Tela";
    case MT_SCALE_XYZ: return "XYZ";
    default: return "-";
    }
}
bool isModelFile(const std::filesystem::path &file) {
    auto extension = file.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return extension == ".glb";
}
constexpr auto panelFlags = ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings |
                            ImGuiWindowFlags_NoFocusOnAppearing;
void panel(const char *title, float x, float y, float w, float h, bool scroll = false) {
    ImGui::SetNextWindowPos({x, y});
    ImGui::SetNextWindowSize({w, h});
    ImGui::Begin(title, nullptr,
                 panelFlags | ((std::strstr(title, " | Editor") != nullptr ||
                                std::strcmp(title, "Projeto | Recursos") == 0) ? ImGuiWindowFlags_NoTitleBar : 0) |
                 (scroll ? ImGuiWindowFlags_None : ImGuiWindowFlags_NoScrollbar));
}
void panel(const char *title, Rectangle r, bool scroll = false) {
    panel(title, r.x, r.y, r.width, r.height, scroll);
}
engine::SceneObject *find(engine::SceneDocument &d, const std::string &id) {
    const auto i =
        std::find_if(d.objects.begin(), d.objects.end(), [&](const auto &o) { return o.id == id; });
    return i == d.objects.end() ? nullptr : &*i;
}
} // namespace
EditorApp::EditorApp(const std::filesystem::path &initial, const std::filesystem::path &layoutFile, bool audioOutput)
    : layoutFile_(layoutFile) {
    audioOutputEnabled_=audioOutput;
    const auto loaded = loadEditorLayout(layoutFile_);
    layout_ = loaded.layout;
    if (!loaded.warning.empty())
        notify(loaded.warning, MessageLevel::Warning, "Layout");
    recentsFile_ =
        layoutFile_.empty() ? std::filesystem::path{} : layoutFile_.parent_path() / "recent-projects.json";
    recents_ = RecentProjects::load(recentsFile_);
    if (!recents_.warning.empty())
        notify(recents_.warning, MessageLevel::Warning, "Projetos recentes");
    recoveryRoot_ = layoutFile_.empty() ? std::filesystem::path{} : layoutFile_.parent_path() / "Recovery";
    path_ = engine::applicationDirectory() / "scenes/nova.scene.json";
    if (!initial.empty()) {
        try {
            open(std::filesystem::absolute(initial));
        } catch (const std::exception &e) {
            notify(e.what(), MessageLevel::Error, "Abrir na inicializacao | " + initial.u8string());
        }
    }
    refreshRecovery(false);
    if (!recoveryList_.entries.empty()) {
        recoveryOpen_ = true;
        recoveryId_ = recoveryList_.entries.front().id;
    }
}
EditorApp::~EditorApp() {
    resetRepairSelection();
    healthCancel_=true;
    if(healthCheck_.valid())healthCheck_.wait();
    if(healthCopy_.valid())healthCopy_.wait();
    clearThumbnails();
    if (layoutDirty_)
        persistLayout();
    stop();
    stopAudioPreview();
    if (materialPreview_.id) UnloadRenderTexture(materialPreview_);
    if(hudCanvas_.id) UnloadRenderTexture(hudCanvas_);
    if (viewport_.id)
        UnloadRenderTexture(viewport_);
}
void EditorApp::history(const engine::SceneDocument &before) {
    edits_.record(before);
    dirty_ = true;
}
void EditorApp::open(const std::filesystem::path &file) {
    if (file.filename().u8string().find(".engine.json") != std::string::npos) {
        openProject(file);
        return;
    }
    if (isModelFile(file)) {
        importModel(file);
        return;
    }
    auto opened = readSceneForEditing(file);
    renderer_.load(opened.scene);
    clearRecovery();
    sceneRevision_ = std::move(opened.revision);
    document_ = std::move(opened.scene);
    hasDocument_ = true;
    home_ = false;
    path_ = std::move(opened.target);
    sceneNeedsLocation_ = !sceneRevision_->exists;
    resetHistory();
    browserRefresh_ = true;
    notify("Cena aberta. As alteracoes locais sao salvas separadas da exportacao Blender.");
}
void EditorApp::importModel(const std::filesystem::path &file) {
    if (project_) {
        importLibraryModel(file, true);
        return;
    }
    if (!isModelFile(file))
        throw std::runtime_error("Importe um arquivo GLB ou uma cena JSON exportada pelo complemento.");
    if (!std::filesystem::is_regular_file(file) || std::filesystem::file_size(file) > 64 * 1024 * 1024)
        throw std::runtime_error("GLB ausente ou maior que 64 MB.");
    const auto bounds = renderer_.inspect(file);
    const auto before = document_;
    auto candidate = document_;
    const auto id = engine::newSceneId();
    const auto folder = path_.parent_path() / "imported";
    std::filesystem::create_directories(folder);
    const auto target = folder / (id + ".glb");
    std::filesystem::copy_file(file, target);
    candidate.assets.push_back({id, target, bounds});
    engine::SceneObject object;
    object.id = engine::newSceneId();
    object.name = file.stem().u8string();
    object.asset = id;
    object.local = true;
    candidate.objects.push_back(object);
    renderer_.load(candidate);
    document_ = std::move(candidate);
    selection_.setOnly(object.id);
    history(before);
    browserRefresh_ = true;
    notify("Modelo importado. Ative a colisao no painel de propriedades, se necessario.");
}
void EditorApp::addModelToScene(const engine::LibraryModel &model, std::optional<Vector3> position) {
    const auto before = document_;
    auto candidate = document_;
    const auto object = engine::addLibraryModel(candidate, model);
    if (position)
        find(candidate, object)->position = *position;
    renderer_.load(candidate);
    document_ = std::move(candidate);
    selection_.setOnly(object);
    history(before);
    notify(position
               ? "Modelo adicionado no apoio indicado. Ative a colisao no inspetor se necessario."
               : "Modelo adicionado na origem, apoiado em Y=0. Ative a colisao no inspetor se necessario.",
           MessageLevel::Info, "Adicionar modelo | " + model.name);
}
void EditorApp::importLibraryModel(const std::filesystem::path &file, bool addToScene) {
    if (!project_)
        throw std::runtime_error("Abra ou crie um projeto antes de importar para a biblioteca.");
    FileLock lock(project_->file.parent_path() / ".engine/editor-write.lock");
    auto library = engine::AssetLibrary::open(project_->file.parent_path());
    const auto imported =
        library.importModel(file, [&](const auto &snapshot) { return renderer_.inspect(snapshot); });
    browserRefresh_ = true;
    syncProjectBrowser();
    browser_.enter("Assets/Models");
    browserSearch_.fill(0);
    browserFilter_ = ResourceFilter::Models;
    selectProjectEntry(imported.model.file.lexically_relative(browser_.root()));
    if (addToScene)
        addModelToScene(imported.model);
    else
        notify(imported.restored ? "Modelo restaurado com o mesmo identificador."
               : imported.reused
                   ? "Modelo ja registrado; recurso existente reutilizado."
                   : "Modelo importado para a biblioteca. Use Adicionar a cena para utiliza-lo.");
}
std::filesystem::path EditorApp::sceneFolder() const {
    return project_ ? project_->file.parent_path() / "Scenes" : path_.parent_path();
}
void EditorApp::resetHistory() {
    comparison_.reset();
    audioSolo_.reset();
    transitionPreviews_.clear();
    stopAudioPreview();
    terrainBefore_.reset();terrainHit_.reset();terrainMode_=false;
    selection_.clear();
    edits_.clear();
    dirty_ = false;
    gesture_ = false;
}
void EditorApp::openProject(const std::filesystem::path &file) {
    if(healthBusy())return;
    recoverResourceMove(file);
    auto [next, revision] = readProjectForEditing(file);
    open(next.startScene); // Renderer validates before changing the active project.
    project_ = std::move(next);
    healthReport_.reset();healthCopied_.clear();healthError_.clear();
    projectRevision_ = revision;
    notify("Projeto aberto: " + project_->title);
    rememberProject();
}
bool EditorApp::save(bool choose) {
    if (!hasDocument_)
        return false;
    try {
        auto initial = path_;
        if (project_ && !engine::pathInside(initial, project_->file.parent_path()))
            initial = sceneFolder() / path_.filename();
        if (sceneNeedsLocation_) {
            try {
                initial = namedScenePath(initial.parent_path(), document_.name);
            } catch (const std::exception &) {
            }
        }
        const bool prompt = choose || sceneNeedsLocation_ ||
                            (project_ && !engine::pathInside(path_, project_->file.parent_path()));
        const auto target = prompt ? chooseFile(true, initial) : path_;
        if (target.empty())
            return false;
        const auto absolute = std::filesystem::absolute(target).lexically_normal();
        validateSceneDestination(absolute, document_, project_ ? &*project_ : nullptr, recoveryRoot_);
        if (project_)
            project_->validate();
        const bool same = sameEditorPath(absolute, path_);
        const auto expected = same ? sceneRevision_ : std::optional<FileRevision>{fileRevision(absolute)};
        if (!expected)
            throw std::runtime_error("A copia antiga nao informa a revisao original. Use Salvar como em um "
                                     "novo arquivo para preservar as versoes.");
        // Preserve pending work even when a conflict prevents the explicit save.
        checkpointRecovery();
        FileLock lock(project_ ? project_->file.parent_path() / ".engine/editor-write.lock"
                               : absolute.parent_path() / ".editor-write.lock");
        const bool projectConflict =
            project_ && (!projectRevision_ || fileRevision(project_->file) != *projectRevision_);
        if (projectConflict && choose && !same && !expected->exists) {
            saveDocuments(document_, absolute, nullptr, true, *expected);
            notify("Copia independente da cena criada: " + absolute.u8string() +
                       ". O projeto mudou no disco; configuracoes pendentes e recuperacao foram mantidas. "
                       "Reabra o projeto para conferir as versoes.",
                   MessageLevel::Warning, "Salvar copia sem alterar projeto");
            return false; // The active project is still dirty; never continue a pending switch as if saved.
        }
        if (project_ && !projectRevision_)
            throw std::runtime_error("Revisao original do projeto desconhecida. Use Salvar como em um novo "
                                     "arquivo para criar uma copia independente.");
        const bool external =
            project_ && std::any_of(document_.assets.begin(), document_.assets.end(), [&](const auto &asset) {
                return !engine::pathInside(asset.file, project_->file.parent_path());
            });
        auto saved = saveDocuments(document_, absolute, project_ ? &*project_ : nullptr, !same || external,
                                   *expected, projectRevision_);
        document_ = std::move(saved.scene);
        path_ = absolute;
        sceneRevision_ = saved.sceneRevision;
        projectRevision_ = project_ ? std::optional<FileRevision>{saved.projectRevision} : std::nullopt;
        sceneNeedsLocation_ = false;
        browserRefresh_ = true;
        dirty_ = false;
        clearRecovery();
        notify("Cena e configuracoes salvas: " + path_.u8string());
        return true;
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Salvar cena | " + path_.u8string());
        return false;
    }
}
void EditorApp::request(Action action) {
    if(healthBusy())return;
    if (distribution_.running()) {
        notify("Conclua ou cancele a distribuicao antes de trocar de projeto.", MessageLevel::Warning, "Distribuicao");
        return;
    }
    finishTerrainStroke(false);
    modelDrag_.reset();
    if (transformDrag_.active())
        finishTransform(true);
    if (simulation_.active())
        stop();
    if (dirty_)
        pending_ = action;
    else
        execute(action);
}
void EditorApp::execute(Action action, bool discard) {
    try {
        if (action == Action::Recover) {
            restoreRecovery();
            return;
        }
        if (action == Action::Quit) {
            clearRecovery();
            quit_ = true;
            return;
        }
        if (action == Action::IntegratedDemo) {
            auto root=engine::applicationDirectory();
            for(int i=0;i<4&&!std::filesystem::exists(root/"assets/engine-demo/Projeto.engine.json");++i) root=root.parent_path();
            openProject(root/"assets/engine-demo/Projeto.engine.json");
            return;
        }
        if (action == Action::Demo) {
            open(engine::applicationDirectory() /
                 "assets/editor-demo/clareira.blender.json");
            project_.reset();
            projectRevision_.reset();
            browserRefresh_ = true;
            return;
        }
        std::optional<engine::ProjectDocument> cleanProject;
        std::optional<FileRevision> cleanProjectRevision;
        const auto prepareSceneProject = [&] {
            if (discard && project_) {
                auto opened = readProjectForEditing(project_->file);
                cleanProject = std::move(opened.project);
                cleanProjectRevision = std::move(opened.revision);
            }
        };
        const auto acceptSceneProject = [&] {
            if (cleanProject) {
                project_ = cleanProject;
                projectRevision_ = cleanProjectRevision;
            }
        };
        if (action == Action::Open) {
            const auto file = chooseFile(false, path_);
            if (!file.empty()) {
                const bool scene = !isModelFile(file) &&
                                   file.filename().u8string().find(".engine.json") == std::string::npos;
                if (scene)
                    prepareSceneProject();
                open(file);
                if (scene)
                    acceptSceneProject();
            }
            return;
        }
        if (action == Action::NewProject) {
            const auto target =
                chooseFile(true, engine::applicationDirectory() / "MeuProjeto.engine.json",
                           FileKind::Project);
            if (!target.empty()) {
                auto name = target.filename().u8string();
                const auto suffix = name.find(".engine.json");
                if (suffix != std::string::npos)
                    name.erase(suffix);
                else
                    name = target.stem().u8string();
                const auto created =
                    engine::createProject(target.parent_path() / std::filesystem::u8path(name), name);
                openProject(created.file);
            }
            return;
        }
        if (action == Action::OpenProject) {
            const auto file =
                chooseFile(false, project_ ? project_->file : std::filesystem::path{}, FileKind::Project);
            if (!file.empty())
                openProject(file);
            return;
        }
        if (action == Action::OpenSelected || action == Action::OpenSelectedProject) {
            if (action == Action::OpenSelectedProject)
                openProject(requestedPath_);
            else {
                const bool scene = !isModelFile(requestedPath_) && requestedPath_.filename().u8string().find(
                                                                       ".engine.json") == std::string::npos;
                if (scene)
                    prepareSceneProject();
                open(requestedPath_);
                if (scene)
                    acceptSceneProject();
            }
            return;
        }
        if (action == Action::New) {
            prepareSceneProject();
            beginSceneDialog(SceneDialog::New);
            sceneProjectOnCreate_ = cleanProject;
            sceneProjectRevisionOnCreate_ = cleanProjectRevision;
        }
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Abrir ou criar");
    }
}
void EditorApp::beginSceneDialog(SceneDialog dialog) {
    sceneProjectOnCreate_.reset();
    sceneProjectRevisionOnCreate_.reset();
    sceneDialog_ = dialog;
    sceneNameInput_.fill(0);
    const auto name = dialog == SceneDialog::New ? std::string("Nova cena") : document_.name;
    std::strncpy(sceneNameInput_.data(), name.c_str(), sceneNameInput_.size() - 1);
    sceneNameError_.clear();
    openSceneDialog_ = true;
}
void EditorApp::sceneNameDialog() {
    if (sceneDialog_ == SceneDialog::None)
        return;
    const bool creating = sceneDialog_ == SceneDialog::New;
    const char *title = creating ? "Nova cena" : "Renomear cena";
    const bool opening = openSceneDialog_;
    if (opening) {
        ImGui::OpenPopup(title);
        openSceneDialog_ = false;
    }
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    if (opening)
        ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(360);
    const bool enter =
        ImGui::InputText("Nome", sceneNameInput_.data(), sceneNameInput_.size(),
                         ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    std::optional<std::filesystem::path> target;
    std::string name;
    try {
        name = validSceneName(sceneNameInput_.data());
        target = namedScenePath(creating ? sceneFolder() : path_.parent_path(), name);
        if ((creating || *target != path_) && std::filesystem::exists(*target))
            throw std::runtime_error("Ja existe um arquivo com esse nome. Escolha outro.");
    } catch (const std::exception &e) {
        sceneNameError_ = e.what();
        target.reset();
    }
    if (target)
        sceneNameError_.clear();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 450);
    ImGui::TextWrapped(
        "%s", creating || sceneNeedsLocation_
                  ? "O primeiro Salvar vai pedir o destino. Este nome sera a sugestao para o arquivo."
                  : "Renomeia o arquivo na mesma pasta e salva as alteracoes da cena. A cena inicial sera "
                    "atualizada, se necessario.");
    if (target)
        ImGui::TextWrapped("Arquivo%s: %s", creating || sceneNeedsLocation_ ? " sugerido" : " novo",
                           target->filename().u8string().c_str());
    if (!sceneNameError_.empty())
        ImGui::TextWrapped("%s", sceneNameError_.c_str());
    ImGui::PopTextWrapPos();
    ImGui::BeginDisabled(!target);
    const bool confirm = ImGui::Button(creating ? "Criar cena" : "Renomear");
    ImGui::EndDisabled();
    bool done = false;
    if ((confirm || enter) && target) {
        try {
            if (creating) {
                const auto base = project_ ? project_->file.parent_path() / "Assets/Primitives"
                                           : engine::applicationDirectory() /
                                                 "scenes/resources/primitives";
                auto next = engine::basicScene(base);
                next.name = name;
                const auto nextRevision = fileRevision(*target);
                renderer_.load(next);
                clearRecovery();
                document_ = std::move(next);
                path_ = *target;
                sceneRevision_ = nextRevision;
                if (sceneProjectOnCreate_) {
                    project_ = sceneProjectOnCreate_;
                    projectRevision_ = sceneProjectRevisionOnCreate_;
                }
                resetHistory();
                sceneNeedsLocation_ = true;
                dirty_ = true;
                notify("Nova cena: " + name + ". Use Salvar para escolher o destino.");
            } else if (sceneNeedsLocation_) {
                const auto before = document_;
                const auto nextRevision =
                    *target == path_ ? sceneRevision_ : std::optional<FileRevision>{fileRevision(*target)};
                document_.name = name;
                path_ = *target;
                sceneRevision_ = nextRevision;
                history(before);
                notify("Nome atualizado. A cena ainda precisa ser salva.");
            } else {
                const auto before = document_;
                FileLock lock(project_ ? project_->file.parent_path() / ".engine/editor-write.lock"
                                       : path_.parent_path() / ".editor-write.lock");
                if (!sceneRevision_)
                    throw std::runtime_error("Revisao da cena desconhecida; salve como uma nova cena.");
                requireRevision(path_, *sceneRevision_);
                if (project_) {
                    if (!projectRevision_)
                        throw std::runtime_error("Revisao do projeto desconhecida.");
                    requireRevision(project_->file, *projectRevision_);
                }
                path_ = renameSceneFile(document_, path_, name, project_ ? &*project_ : nullptr);
                sceneRevision_ = fileRevision(path_);
                if (project_)
                    projectRevision_ = fileRevision(project_->file);
                if (before.name != document_.name)
                    history(before);
                dirty_ = false;
                clearRecovery();
                browserRefresh_ = true;
                notify("Cena renomeada e salva: " + path_.u8string());
            }
            done = true;
        } catch (const std::exception &e) {
            // Keep the modal open and show filesystem failures until the input changes.
            notify(e.what(), MessageLevel::Error, "Criar ou renomear cena");
            ImGui::OpenPopup("Falha ao renomear ou criar cena");
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Cancelar") || pressed(KEY_ESCAPE))
        done = true;
    if (ImGui::BeginPopupModal("Falha ao renomear ou criar cena", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 420);
        ImGui::TextWrapped("%s", status_.c_str());
        ImGui::PopTextWrapPos();
        if (ImGui::Button("OK"))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (done) {
        sceneDialog_ = SceneDialog::None;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}
void EditorApp::requestClose() {
    if(healthBusy()){healthCloseRequested_=true;healthCancel_=true;return;}
    if (distribution_.running()) {
        closeAfterBuild_ = true;
        distribution_.cancel();
        notify("Cancelando a distribuicao antes de fechar...", MessageLevel::Info, "Distribuicao");
        return;
    }
    request(Action::Quit);
}
void EditorApp::undo(bool redo) {
    stopAudioPreview();
    try {
        if (!edits_.restore(redo, document_, selection_, [&](const auto &scene) { renderer_.load(scene); }))
            return;
        parentSelection_.clear();
        dirty_ = true;
        notify(redo ? "Alteracao refeita." : "Alteracao desfeita.");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Historico");
    }
}
void EditorApp::addPrimitive(bool floor) {
    try {
        auto next = document_;
        const auto folder = project_ ? project_->file.parent_path() / "Assets/Primitives"
                                     : path_.parent_path() / "resources/primitives";
        engine::addBox(next, folder, floor);
        renderer_.load(next);
        history(document_);
        document_ = std::move(next);
        selection_.setOnly(document_.objects.back().id);
        notify("Objeto criado com colisao. Ajuste a transformacao nas propriedades.");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Criar objeto");
    }
}
void EditorApp::projectMenu() {
    if (!ImGui::BeginPopup("MenuProjeto"))
        return;
    if (ImGui::MenuItem("Inicio / Projetos recentes")) {
        home_ = true;
        recentSearch_.fill(0);
    }
    ImGui::Separator();
    ImGui::BeginDisabled(simulation_.active() || transformDrag_.active() || terrainBefore_ || modelDrag_);
    if (ImGui::MenuItem("Salvar", "Ctrl+S")) save(false);
    if (ImGui::MenuItem("Salvar como", "Ctrl+Shift+S")) save(true);
    ImGui::EndDisabled();
    ImGui::Separator();
    if (ImGui::MenuItem("Novo projeto"))
        request(Action::NewProject);
    if (ImGui::MenuItem("Abrir projeto"))
        request(Action::OpenProject);
    if(ImGui::MenuItem("Verificar projeto / Compatibilidade"))healthOpen_=true;
    if (ImGui::MenuItem("Gestao e reparo de recursos", nullptr, false, project_.has_value()))
        beginRepair(project_->file);
    if (ImGui::MenuItem("Recuperar edicoes..."))
        refreshRecovery(true);
    ImGui::Separator();
    if (project_) {
        if (ImGui::BeginMenu("Controles do jogo")) {
            auto &keys=project_->controls.keys;
            ImGui::TextDisabled("Controles em uso aparecem desabilitados.");
            for(size_t i=0;i<keys.size();++i) {
                if (!ImGui::BeginCombo(engine::actionSpecs[i].label,engine::bindingLabel(keys[i]).c_str())) continue;
                for(int candidate:engine::availableBindings()) {
                    const bool occupied=candidate!=keys[i] && std::find(keys.begin(),keys.end(),candidate)!=keys.end();
                    const bool used=occupied || (static_cast<engine::Action>(i)==engine::Action::Inventory && candidate==-1);
                    ImGui::BeginDisabled(used);
                    if(ImGui::Selectable(engine::bindingLabel(candidate).c_str(),candidate==keys[i])) {
                        keys[i]=candidate;
                        dirty_=true;
                    }
                    ImGui::EndDisabled();
                }
                ImGui::EndCombo();
            }
            if(ImGui::MenuItem("Restaurar controles padrao")) {
                project_->controls={};
                dirty_=true;
            }
            if(ImGui::MenuItem("Salvar controles")) save(false);
            ImGui::EndMenu();
        }
        char title[256]{}, version[64]{};
        std::strncpy(title, project_->title.c_str(), 255);
        std::strncpy(version, project_->version.c_str(), 63);
        if (ImGui::InputText("Nome do jogo", title, sizeof(title))) {
            project_->title = title;
            dirty_ = true;
        }
        if (ImGui::InputText("Versao", version, sizeof(version))) {
            project_->version = version;
            dirty_ = true;
        }
        ImGui::Text("Inicial: %s", project_->startScene.filename().u8string().c_str());
        if (ImGui::MenuItem("Usar esta cena como inicial")) {
            if (save(false)) {
                auto next = *project_;
                next.startScene = path_;
                try {
                    FileLock lock(project_->file.parent_path() / ".engine/editor-write.lock");
                    if (!projectRevision_)
                        throw std::runtime_error("Reabra o projeto antes de mudar a cena inicial.");
                    requireRevision(project_->file, *projectRevision_);
                    next.save();
                    project_ = next;
                    projectRevision_ = fileRevision(project_->file);
                    notify("Cena inicial atualizada.");
                } catch (const std::exception &e) {
                    notify(e.what(), MessageLevel::Error, "Projeto");
                }
            }
        }
        ImGui::TextWrapped("%s", project_->file.u8string().c_str());
    } else
        ImGui::TextDisabled("Cena avulsa. Crie um projeto para exportar um jogo.");
    ImGui::EndPopup();
}

void EditorApp::hierarchy() {
    if (ImGui::Button("+ Bloco"))
        addPrimitive(false);
    ImGui::SameLine();
    if (ImGui::Button("+ Chao"))
        addPrimitive(true);
    ImGui::SameLine();
    if (ImGui::Button("+ Grupo"))
        organizeHierarchy(HierarchyAction::EmptyGroup);
    if (project_ && ImGui::BeginCombo("Cenas", sceneNeedsLocation_ ? (document_.name + " (nao salva)").c_str()
                                                                   : path_.filename().u8string().c_str())) {
        try {
            if (std::filesystem::exists(sceneFolder()))
                for (const auto &f : std::filesystem::directory_iterator(sceneFolder()))
                    if (f.is_regular_file() && f.path().extension() == ".json")
                        if (ImGui::Selectable(f.path().filename().u8string().c_str(), f.path() == path_)) {
                            requestedPath_ = f.path();
                            request(Action::OpenSelected);
                        }
        } catch (const std::exception &e) {
            notify(e.what(), MessageLevel::Error, "Selecionar cena");
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
    selection_.prune(document_);
    const float listHeight = std::max(80.f, ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() - ImGui::GetFrameHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y);
    drawObjectTree(listHeight);
    selectionControls();
}
void EditorApp::inspector() {
    const auto before = document_;
    bool changed = false;
    const auto field = [&](const char *label, const char *id) {
        const float available = ImGui::GetContentRegionAvail().x;
        if (available < 310) {
            ImGui::TextUnformatted(label);
            ImGui::SetNextItemWidth(-1);
            return id;
        }
        ImGui::SetNextItemWidth(std::max(80.f, available - ImGui::CalcTextSize(label).x - 8));
        return label;
    };
    if (layout_.inspectorTab == 1) {
    ImGui::SeparatorText("CENA ATUAL");
    char sceneName[512]{};
    std::strncpy(sceneName, document_.name.c_str(), 511);
    if (ImGui::InputText(field("Nome da cena", "##NomeCena"), sceneName, sizeof(sceneName))) {
        document_.name = sceneName;
        changed = true;
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(
            "Nome exibido e salvo dentro da cena. Use Renomear cena para mudar tambem o arquivo.");
    ImGui::TextDisabled("Arquivo");
    ImGui::TextWrapped("%s", sceneNeedsLocation_ ? "Ainda nao salvo (o destino sera escolhido ao salvar)."
                                                 : path_.u8string().c_str());
    if (ImGui::Button("Renomear cena"))
        beginSceneDialog(SceneDialog::Rename);
    ImGui::Separator();
    }
    if (layout_.inspectorTab == 0) {
    if (auto *object = find(document_, selection_.active()); object && selection_.size() == 1) {
        const bool editable = selectionEditable(document_, selection_.ids());
        if (!editable)
            ImGui::TextWrapped(
                "Subarvore oculta ou bloqueada. Mostre/desbloqueie os objetos e seus ancestrais.");
        ImGui::BeginDisabled(!editable);
        char name[512]{};
        std::strncpy(name, object->name.c_str(), 511);
        if (ImGui::InputText(field("Nome", "##NomeObjeto"), name, sizeof(name))) {
            object->name = name;
            object->nameOverride = true;
            changed = true;
        }
        if (layout_.active==Workspace::Materials) changed |= materialProperties(*object);
        ImGui::TextDisabled("TRANSFORMACAO");
        ImGui::Checkbox("Coordenadas mundiais", &worldProperties_);
        auto edited = *object;
        if (worldProperties_ &&
            !engine::decomposeTransform(engine::SceneGraph(document_).world(object->id), edited)) {
            worldProperties_ = false;
            ImGui::TextWrapped("Composicao com cisalhamento: edite as propriedades locais.");
        }
        ImGui::TextDisabled(worldProperties_ ? "Mundial: resultado dos pais" : "Local: relativo ao pai");
        bool transformChanged = numeric::drag<3>(field("Posicao", "##Posicao"), &edited.position.x, .02f);
        auto angles = Vector3Scale(QuaternionToEuler(edited.rotation), RAD2DEG);
        if (numeric::drag<3>(field("Rotacao", "##Rotacao"), &angles.x, .5f)) {
            edited.rotation = QuaternionFromEuler(angles.x * DEG2RAD, angles.y * DEG2RAD, angles.z * DEG2RAD);
            transformChanged = true;
        }
        transformChanged |= numeric::drag<3>(field("Escala", "##Escala"), &edited.scale.x, .01f, .001f, 1000,
                                              "%.3f", ImGuiSliderFlags_AlwaysClamp);
        if (transformChanged) {
            try {
                if (worldProperties_)
                    engine::setWorldMatrix(document_, object->id, engine::objectMatrix(edited));
                else {
                    object->position = edited.position;
                    object->rotation = edited.rotation;
                    object->scale = edited.scale;
                    object->transformOverride = true;
                }
                changed = true;
            } catch (const std::exception &e) {
                notify(e.what(), MessageLevel::Error, "Transformacao mundial");
            }
        }
        ImGui::TextDisabled("Componente obrigatorio; afeta os filhos.");
        changed |= componentProperties(*object);
        if (layout_.active!=Workspace::Materials) changed |= materialProperties(*object);
        ImGui::EndDisabled();
    } else if (selection_.size() > 1) {
        ImGui::Text("CONJUNTO: %zu objetos", selection_.size());
        if (const auto bounds = selectionBounds(document_, selection_.ids())) {
            const auto center = Vector3Scale(Vector3Add(bounds->min, bounds->max), .5f);
            ImGui::Text("Centro: %.2f, %.2f, %.2f m", center.x, center.y, center.z);
        }
        const bool editable = selectionEditable(document_, selection_.ids());
        if (!editable)
            ImGui::TextWrapped("Mostre e desbloqueie toda a selecao para editar o conjunto.");
        ImGui::BeginDisabled(!editable);
        ImGui::TextWrapped("Valores relativos aos eixos do mundo; confirme com Aplicar.");
        ImGui::TextDisabled("Deslocamento (m)");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputFloat3("##DeslocarConjunto", &selectionMove_.x, "%.3f");
        if (ImGui::Button("Aplicar deslocamento"))
            transformSelection(TransformMode::Move);
        ImGui::TextDisabled("Rotacao (graus)");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputFloat3("##GirarConjunto", &selectionRotation_.x, "%.2f");
        if (ImGui::Button("Aplicar rotacao (graus)"))
            transformSelection(TransformMode::Rotate);
        ImGui::TextDisabled("Fator de escala");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputFloat("##EscalaConjunto", &selectionScale_, .1f, 1, "%.3f");
        if (ImGui::Button("Aplicar escala uniforme"))
            transformSelection(TransformMode::Scale);
        ImGui::TextWrapped("Pivo no centro. Escala uniforme preserva as proporcoes do conjunto.");
        ImGui::EndDisabled();
    } else
        ImGui::TextWrapped("Selecione um objeto na lista ou na visao 3D.");
    hierarchyProperties();
    prefabProperties();
    }
    if (layout_.inspectorTab == 3) {
        ImGui::SeparatorText("JOGADOR");
        changed |= numeric::drag<3>(field("Inicio do jogador", "##Inicio"), &document_.spawn.x, .05f);
        changed |= characterProperties();
    }
    if (layout_.inspectorTab == 2) {
    ImGui::Separator();
    ImGui::TextDisabled("AMBIENTE");
    changed |= numeric::drag<3>(field("Direcao da luz", "##Luz"), &document_.sun.x, .02f);
    float color[]{document_.background.r / 255.f, document_.background.g / 255.f,
                  document_.background.b / 255.f};
    if (ImGui::ColorEdit3(field("Ceu", "##Ceu"), color)) {
        document_.background = {static_cast<unsigned char>(color[0] * 255),
                                static_cast<unsigned char>(color[1] * 255),
                                static_cast<unsigned char>(color[2] * 255), 255};
        changed = true;
    }
    ImGui::Checkbox("Mostrar colisoes", &showBounds_);
    changed |= lightingProperties();
    changed |= terrainProperties();
    changed |= environmentProperties();
    }
    if (layout_.inspectorTab == 4)
        changed |= audioProperties();
    if (layout_.inspectorTab == 5)
        changed |= interfaceProperties();
    if (changed) {
        try {
            document_.validate();
            if (!gesture_)
                history(before);
            gesture_ = ImGui::IsAnyItemActive();
        } catch (const std::exception &e) {
            document_ = before;
            notify(e.what(), MessageLevel::Error, "Editar propriedades");
        }
    }
    if (!ImGui::IsAnyItemActive())
        gesture_ = false;
}
void EditorApp::finishTransform(bool cancel) {
    if (!transformDrag_.active())
        return;
    if (cancel) {
        ImGuizmo::PushID(selection_.active().c_str());
        ImGuizmo::Enable(false);
        ImGuizmo::PopID();
    }
    auto before = transformDrag_.finish(document_, cancel);
    if (before)
        history(*before);
    else
        dirty_ = dragDirtyBefore_;
    gesture_ = false;
    notify(cancel ? "Transformacao cancelada; posicao original restaurada."
                  : "Transformacao concluida. Ctrl+Z para desfazer.");
}
void EditorApp::groundSelection(bool grid) {
    if (!selectionEditable(document_, selection_.ids()))
        return;
    const auto before = document_;
    try {
        const bool changed = grid ? alignSelectionToGrid(document_, selection_.ids(), moveSnap_)
                                  : dropSelectionToGround(document_, selection_.ids());
        if (changed)
            history(before);
        notify(grid ? "Posicao alinhada a grade do mundo."
                    : "Objeto apoiado na superficie de colisao abaixo.");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Apoiar objeto");
    }
}
void EditorApp::frameCamera(bool all) {
    std::optional<BoundingBox> bounds;
    if(all && document_.terrain) {
        const auto &t=*document_.terrain;
        const auto range=std::minmax_element(t.heights.begin(),t.heights.end());
        bounds=BoundingBox{{t.origin.x,t.origin.y+*range.first,t.origin.z},
                           {t.origin.x+t.cells*t.spacing,t.origin.y+*range.second,t.origin.z+t.cells*t.spacing}};
    }
    const engine::SceneGraph graph(document_);
    for (const auto &object : document_.objects) {
        if (graph.hidden(graph.index(object.id)) || (!all && !selection_.contains(object.id)))
            continue;
        const auto box = graph.bounds(graph.index(object.id), true);
        if (!bounds)
            bounds = box;
        else {
            bounds->min = Vector3Min(bounds->min, box.min);
            bounds->max = Vector3Max(bounds->max, box.max);
        }
    }
    if (!bounds && all)
        bounds =
            BoundingBox{Vector3Subtract(document_.spawn, {1, 1, 1}), Vector3Add(document_.spawn, {1, 1, 1})};
    if (bounds)
        navigation_.frameBounds(camera_, *bounds,
                                float(std::max(1, viewport_.texture.width)) /
                                    std::max(1, viewport_.texture.height));
}
void EditorApp::transformToolbar() {
    ImGui::BeginDisabled(transformDrag_.active() || terrainBefore_.has_value() || modelDrag_.has_value());
    bool local = localAxes_ || transformMode_ == TransformMode::Scale;
    ImGui::BeginDisabled(transformMode_ == TransformMode::Scale);
    if (ImGui::Checkbox("Local", &local))
        localAxes_ = local;
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Desmarcado: eixos do mundo. No conjunto, Local segue o ultimo selecionado.\n"
                          "Escala de varios objetos e uniforme, por qualquer alca.");
    ImGui::SameLine();
    ImGui::Checkbox("Encaixe", &snap_);
    ImGui::SameLine();
    float *step = transformMode_ == TransformMode::Move ? &moveSnap_ : transformMode_ == TransformMode::Rotate ? &rotateSnap_ : &scaleSnap_;
    ImGui::SetNextItemWidth(86);
    numeric::drag(transformMode_ == TransformMode::Move ? "m" : transformMode_ == TransformMode::Rotate ? "graus" : "fator", step,
                  transformMode_ == TransformMode::Rotate ? 1.f : .01f,
                  transformMode_ == TransformMode::Rotate ? 1.f : .001f,
                  transformMode_ == TransformMode::Rotate ? 180.f : 100.f, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    ImGui::BeginDisabled(!selectionEditable(document_, selection_.ids()));
    if (ImGui::SmallButton("Alinhar grade")) groundSelection(true);
    ImGui::SameLine();
    if (ImGui::SmallButton("Apoiar (End)")) groundSelection(false);
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    if (selection_.size() > 1 && transformMode_ == TransformMode::Scale)
        ImGui::TextDisabled("Conjunto: escala uniforme em qualquer alca.");
    ImGui::Separator();
}
void EditorApp::viewport(float dt) {
    ImGui::BeginGroup();
    for (int i=0;i<2;++i) {
        const bool active=interface2d_==(i==1);
        ImGui::PushID(i);
        ImGui::PushStyleColor(ImGuiCol_Button,active?ImVec4{.23f,.40f,.64f,1}:ImVec4{.16f,.18f,.20f,1});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4{.29f,.46f,.69f,1});
        if (ImGui::Button(i==0?"Visão 3D":"Editor 2D")&&active==false) interface2d_=i==1;
        ImGui::PopStyleColor(2);
        ImGui::PopID();
        if(!i) ImGui::SameLine();
    }
    ImGui::EndGroup();
    ImGui::Separator();
    if (interface2d_ && !simulation_.active()) { interfaceViewport(); return; }
    if (!simulation_.active())
        transformToolbar();
    if (!simulation_.active() && terrainMode_ && document_.terrain) {
        const char *modes[]{"Elevar","Abaixar","Suavizar","Pintar"};
        ImGui::Text("%s | Raio %.2f m",modes[terrainBrush_],terrainRadius_);
        if (terrainHit_) {
            ImGui::SameLine();
            ImGui::Text("| Solo %.2f m",terrainHit_->y);
            if (document_.water && document_.water->enabled && document_.water->surface.contains(*terrainHit_)) {
                const float depth=document_.water->surface.level-terrainHit_->y;
                ImGui::SameLine();
                ImGui::Text(depth>0 ? "| Profundidade %.2f m" : "| Acima da agua %.2f m",std::abs(depth));
            }
        }
    }
    if (!simulation_.active()) {
        ImGui::BeginGroup();
        ImGui::BeginDisabled(transformDrag_.active() || terrainBefore_.has_value() || modelDrag_.has_value());
        for (const auto mode : {TransformMode::Move, TransformMode::Rotate, TransformMode::Scale}) {
            ImGui::PushID(int(mode));
            const auto pos = ImGui::GetCursorScreenPos();
            const bool active = transformMode_ == mode;
            if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{.23f,.40f,.64f,1});
            if (ImGui::Button("##Ferramenta", {30,30})) transformMode_ = mode;
            if (active) ImGui::PopStyleColor();
            const char *label = mode == TransformMode::Move ? "Mover (M)" :
                                mode == TransformMode::Rotate ? "Girar (R)" : "Escala (E)";
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", label);
            auto *draw = ImGui::GetWindowDrawList();
            const auto color = ImGui::GetColorU32(ImGuiCol_Text);
            const auto pt = [&](float x,float y){return ImVec2{pos.x+x,pos.y+y};};
            if (mode == TransformMode::Move) {
                draw->AddLine(pt(6,15),pt(24,15),color,1.6f);
                draw->AddLine(pt(15,6),pt(15,24),color,1.6f);
                draw->AddTriangleFilled(pt(15,4),pt(11,10),pt(19,10),color);
                draw->AddTriangleFilled(pt(26,15),pt(20,11),pt(20,19),color);
            } else if (mode == TransformMode::Rotate) {
                draw->PathArcTo(pt(15,15),8,.1f,5.4f,18);
                draw->PathStroke(color,0,1.8f);
                draw->AddTriangleFilled(pt(23,12),pt(22,5),pt(17,10),color);
            } else {
                draw->AddRect(pt(5,18),pt(12,25),color);
                draw->AddLine(pt(11,19),pt(23,7),color,1.8f);
                draw->AddTriangleFilled(pt(24,6),pt(16,7),pt(23,14),color);
            }
            ImGui::PopID();
        }
        ImGui::EndDisabled();
        ImGui::EndGroup();
        ImGui::SameLine();
    }
    const auto size = ImGui::GetContentRegionAvail();
    const int width = std::max(16, int(size.x)), height = std::max(16, int(size.y));
    if (!viewport_.id || viewport_.texture.width != width || viewport_.texture.height != height) {
        finishTerrainStroke(true);
        if (transformDrag_.active())
            finishTransform(true);
        if (viewport_.id)
            UnloadRenderTexture(viewport_);
        viewport_ = LoadRenderTexture(width, height);
    }
    const auto origin = ImGui::GetCursorScreenPos();
    const bool hovered =
        ImGui::IsWindowHovered() &&
        ImGui::IsMouseHoveringRect(origin, {origin.x + float(width), origin.y + float(height)});
    const bool popup =
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    const bool blocked = viewportBlocked(ImGui::GetIO().WantTextInput, ImGui::IsAnyItemActive(), popup,
                                         transformDrag_.active() || terrainBefore_.has_value());
    if(!popup&&!blocked&&!ImGui::GetIO().WantTextInput&&(hovered||simulation_.active())&&editorKey(KEY_F7,ImGuiKey_F7))performanceOpen_=!performanceOpen_;
    if (simulation_.active()) {
        updatePlayInput(dt, hovered, {origin.x, origin.y}, width, height);
    } else {
        const bool control =
            ImGui::GetIO().KeyCtrl || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        const bool alt = ImGui::GetIO().KeyAlt || IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
        ViewportInput input;
        input.hovered = hovered;
        input.blocked = blocked || transformDrag_.active() || terrainBefore_.has_value() || modelDrag_.has_value();
        input.focused = IsWindowFocused();
        input.middlePressed = IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
        input.middleDown = IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
        input.leftDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        input.shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        input.control = control;
        input.delta = GetMouseDelta();
        input.wheel = GetMouseWheelMove();
        navigation_.update(camera_, input, {float(width), float(height)});
        if (hovered && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !blocked &&
            !modelDrag_ && !transformDrag_.active() && !navigation_.active() && !input.middleDown &&
            !input.leftDown && !ImGui::GetIO().AppFocusLost) {
            if (const auto mode =
                    editorToolShortcut(pressed(KEY_M) || editorKey(KEY_M, ImGuiKey_M),
                                       pressed(KEY_R) || editorKey(KEY_R, ImGuiKey_R),
                                       pressed(KEY_E) || editorKey(KEY_E, ImGuiKey_E), control || alt))
                transformMode_ = *mode;
            if (!control && !alt) {
                if (pressed(KEY_END))
                    groundSelection(false);
                if (pressed(KEY_F) || pressed(KEY_KP_DECIMAL))
                    frameCamera(false);
                if (pressed(KEY_HOME))
                    frameCamera(true);
                if (pressed(KEY_KP_5))
                    navigation_.toggleProjection(camera_);
            }
            if (!alt) {
                if (pressed(KEY_KP_1))
                    navigation_.axisView(camera_, CameraView::Front, control);
                if (pressed(KEY_KP_3))
                    navigation_.axisView(camera_, CameraView::Right, control);
                if (pressed(KEY_KP_7))
                    navigation_.axisView(camera_, CameraView::Top, control);
            }
        }
    }
    const ImVec2 bottom{origin.x + float(width), origin.y + float(height)};
    const bool placementHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                                  ImGui::IsMouseHoveringRect(origin, bottom);
    if (modelDrag_) {
        modelDrag_->placement.reset();
        if (placementHovered && !popup && !modelDrag_->cancelled && modelDrag_->renderer &&
            !ImGui::GetIO().AppFocusLost) {
            const auto mouse = ImGui::GetIO().MousePos;
            const auto ray =
                GetScreenToWorldRayEx({mouse.x - origin.x, mouse.y - origin.y}, camera_, width, height);
            modelDrag_->placement = placeModel(ray, modelDrag_->preview.assets[0].bounds,
                                               renderer_.raycast(document_, ray, true));
        }
    }
    if(!simulation_.active()) {
        const auto mouse=ImGui::GetIO().MousePos;
        const auto ray=GetScreenToWorldRayEx({mouse.x-origin.x,mouse.y-origin.y},camera_,width,height);
        updateTerrainBrush(dt,ray,hovered&&!popup&&!blocked&&!navigation_.active()&&
                           !ImGui::IsMouseDown(ImGuiMouseButton_Middle)&&!ImGui::GetIO().AppFocusLost);
    }
    const auto camera = simulation_.active() ? simulation_.session.camera() : camera_;
    if(!simulation_.active())prepareCharacterPreview(dt);
    const auto &renderDocument=simulation_.active()?simulation_.session.renderDocument():document_;
    auto &runtimeRenderer=simulation_.active() && simulation_.travel.renderer()?*simulation_.travel.renderer():renderer_;
    const auto viewportDrawStart=GetTime();
    runtimeRenderer.prepareLighting(renderDocument,camera,!simulation_.active(),[&](Shader shader) { if(simulation_.active())simulation_.session.draw(shader,true);else if(showCharacterPreview_&&characterPreview_)characterPreview_->draw(shader); });
    BeginTextureMode(viewport_);
    ClearBackground(renderDocument.background);
    BeginMode3D(camera);
    runtimeRenderer.draw(renderDocument, camera.position, WHITE, !simulation_.active());
    if (simulation_.active())
        simulation_.session.draw(runtimeRenderer.shader());
    else if(showCharacterPreview_&&characterPreview_)characterPreview_->draw(runtimeRenderer.shader());
    runtimeRenderer.finishLighting();
    if (materialPreviewCenter_ && !simulation_.active()) captureMaterialPreview(camera);
    if (!simulation_.active()) {
        for (int i = -12; i <= 12; ++i) {
            DrawLine3D({float(i), .006f, -12}, {float(i), .006f, 12}, Fade(WHITE, .12f));
            DrawLine3D({-12, .006f, float(i)}, {12, .006f, float(i)}, Fade(WHITE, .12f));
        }
        DrawSphere(document_.spawn, .12f, {124, 210, 153, 255});
        DrawLine3D(document_.spawn, Vector3Add(document_.spawn, {0, 1.8f, 0}), {124, 210, 153, 255});
        const engine::SceneGraph graph(document_);
        for (const auto &o : document_.objects) {
            const auto i = graph.index(o.id);
            if (graph.hidden(i))
                continue;
            if(o.entryPoint) {
                const auto center=Vector3Transform({},graph.world(i));
                const auto forward=Vector3Normalize(Vector3Subtract(Vector3Transform({0,0,-1},graph.world(i)),center));
                DrawSphereWires(center,.18f,6,8,GREEN);
                const auto tip=Vector3Add(center,Vector3Scale(forward,1.2f));
                DrawLine3D(center,tip,GREEN);
                const auto side=Vector3Scale(Vector3Normalize(Vector3CrossProduct(forward,{0,1,0})),.18f);
                const auto base=Vector3Subtract(tip,Vector3Scale(forward,.3f));
                DrawLine3D(tip,Vector3Add(base,side),GREEN);DrawLine3D(tip,Vector3Subtract(base,side),GREEN);
                DrawLine3D(center,Vector3Add(center,{0,1.8f,0}),GREEN);
            }
            if(o.audioSource) {
                const auto center=Vector3Transform({},graph.world(i));
                const auto color=o.audioSource->enabled?Color{135,210,229,255}:GRAY;
                DrawSphereWires(center,.22f,6,8,color);
                DrawLine3D(center,Vector3Add(center,{0,.45f,0}),color);
                if(selection_.contains(o.id)&&o.audioSource->spatial)
                    DrawCircle3D(center,o.audioSource->range,{1,0,0},90,Fade(color,.3f));
            }
            if (o.pointLight) {
                const auto center=Vector3Transform({},graph.world(i));
                DrawSphereWires(center,.18f,6,8,o.pointLight->enabled?o.pointLight->color:GRAY);
                if (selection_.contains(o.id)) {
                    for (const auto axis : {Vector3{1,0,0},Vector3{0,1,0},Vector3{0,0,1}})
                        DrawCircle3D(center,o.pointLight->range,axis,axis.z ? 0.f : 90.f,Fade(o.pointLight->color,.2f));
                }
            }

            if (selection_.contains(o.id))
                DrawBoundingBox(graph.bounds(i), o.id == selection_.active() ? ORANGE : YELLOW);
        }
        if (modelDrag_ && modelDrag_->placement && modelDrag_->renderer) {
            auto &drag = *modelDrag_;
            drag.preview.sun = document_.sun;
            drag.preview.objects[0].position = drag.placement->position;
            drag.renderer->draw(drag.preview, camera.position, {120, 220, 200, 150});
            DrawBoundingBox(engine::objectBounds(drag.preview.objects[0], drag.preview.assets[0].bounds),
                            GREEN);
            DrawSphere(drag.placement->contact, .07f, GREEN);
        }
    }
    runtimeRenderer.drawWater(renderDocument,camera,simulation_.active()?simulation_.session.elapsed():float(GetTime()));
    if(!simulation_.active())drawTerrainBrush();
    if(inspectionCollisions_||(!simulation_.active()&&showBounds_)||(simulation_.active()&&simulation_.session.physicsDebug())) {
        runtimeRenderer.drawCollisions(renderDocument,!simulation_.active());
        if(simulation_.active())simulation_.session.drawPlayerCollider();
    }
    EndMode3D();
    runtimeRenderer.waterOverlay(renderDocument,camera,width,height);
    if(simulation_.active()){simulation_.session.drawPhysicsDebug(width,height);if(!simulation_.progress.visible())simulation_.session.drawBehaviorHud(width,height);simulation_.travel.drawHud(width,height);const auto mouse=ImGui::GetIO().MousePos;if(!simulation_.progress.visible())simulation_.session.drawInventory(width,height,{mouse.x-origin.x,mouse.y-origin.y});simulation_.progress.draw(width,height,{mouse.x-origin.x,mouse.y-origin.y},simulation_.session.interface());}
    else if(interfacePreview_) {
      if(!interfaceTheme_)interfaceTheme_=std::make_unique<game::UiTheme>();
      game::drawSceneInterface(document_.interface?*document_.interface:engine::defaultInterface(),{document_.name,"Terceira pessoa","",0,16,70},*interfaceTheme_,width,height,project_ ? project_->controls : engine::GameControls{});
    }
    if(simulation_.active()) drawLocomotionInspection(width,height);
    EndTextureMode();
    viewportCpuMs_=(GetTime()-viewportDrawStart)*1000;
    rlImGuiImageRenderTexture(&viewport_);
    if (simulation_.active())
        return;
    bool viewGizmoHovered=false;
    {
        auto *draw=ImGui::GetWindowDrawList();
        const ImVec2 center{origin.x+float(width)-48,origin.y+48};
        const auto axis=[&](const char *label,ImVec2 p,ImU32 color,CameraView view){
            const ImVec2 a{center.x+p.x,center.y+p.y};
            draw->AddLine(center,a,color,3.0f);draw->AddCircleFilled(a,10,color);draw->AddText({a.x-3,a.y-7},IM_COL32(24,27,30,255),label);
            ImGui::SetCursorScreenPos({a.x-11,a.y-11});ImGui::InvisibleButton(label,{22,22});
            viewGizmoHovered |= ImGui::IsItemHovered();
            if(ImGui::IsItemClicked(ImGuiMouseButton_Left))navigation_.axisView(camera_,view,false);
            if(ImGui::IsItemClicked(ImGuiMouseButton_Right))navigation_.axisView(camera_,view,true);
            if(ImGui::IsItemHovered())ImGui::SetTooltip("%s | botao direito: lado oposto",label);
        };
        draw->AddCircleFilled(center,8,IM_COL32(85,92,100,255));
        axis("X",{20,8},IM_COL32(224,75,72,255),CameraView::Right);
        axis("Y",{-5,-23},IM_COL32(116,190,73,255),CameraView::Top);
        axis("Z",{-22,8},IM_COL32(68,137,226,255),CameraView::Front);
    }
    if (!popup && ImGui::BeginDragDropTarget()) {
        if (const auto *payload =
                ImGui::AcceptDragDropPayload(modelPayloadType, ImGuiDragDropFlags_AcceptPeekOnly);
            payload && payload->IsDelivery())
            commitModelDrag();
        ImGui::EndDragDropTarget();
    }
    if (modelDrag_ && placementHovered) {
        auto *draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, bottom, true);
        draw->AddCircle(ImGui::GetIO().MousePos, 9,
                        modelDrag_->placement ? IM_COL32(90, 230, 160, 255) : IM_COL32(245, 110, 85, 255), 20,
                        2);
        draw->PopClipRect();
    }
    bool cancelled = false;
    if (transformDrag_.active() &&
        (pressed(KEY_ESCAPE) || ImGui::IsKeyPressed(ImGuiKey_Escape) || !IsWindowFocused())) {
        finishTransform(true);
        cancelled = true;
    }
    bool over = viewGizmoHovered, usingGizmo = false;
    if (selectionEditable(document_, selection_.ids()) && !cancelled && !modelDrag_ && !terrainMode_) {
        const auto view = gizmoMatrix(GetCameraMatrix(camera_));
        const auto projection = gizmoMatrix(editorProjection(
            camera_, double(width) / height, rlGetCullDistanceNear(), rlGetCullDistanceFar()));
        const bool localSpace = localAxes_ || transformMode_ == TransformMode::Scale;
        auto matrix = gizmoMatrix(
            transformDrag_.groupMatrix().value_or(selectionMatrix(document_, selection_.ids(), localSpace)));
        const auto operation = transformMode_ == TransformMode::Move     ? ImGuizmo::TRANSLATE
                               : transformMode_ == TransformMode::Rotate ? ImGuizmo::ROTATE
                                                                         : ImGuizmo::SCALE;
        const bool snap = snap_ || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        const float step = transformMode_ == TransformMode::Move     ? moveSnap_
                           : transformMode_ == TransformMode::Rotate ? rotateSnap_
                                                                     : scaleSnap_;
        const float increments[]{step, step, step};
        ImGuizmo::SetOrthographic(camera_.projection == CAMERA_ORTHOGRAPHIC);
        ImGuizmo::SetRect(origin.x, origin.y, float(width), float(height));
        auto *draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(origin, {origin.x + float(width), origin.y + float(height)}, true);
        ImGuizmo::SetDrawlist(draw);
        ImGuizmo::PushID(selection_.active().c_str());
        ImGuizmo::Enable(!blocked && !navigation_.active() &&
                         (!IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || transformDrag_.active()) &&
                         IsWindowFocused());
        const bool changed = ImGuizmo::Manipulate(
            view.data(), projection.data(), operation,
            localSpace ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
            matrix.data(), nullptr, snap ? increments : nullptr);
        over = ImGuizmo::IsOver();
        usingGizmo = ImGuizmo::IsUsing();
        const auto handle = usingGizmo ? ImGuizmo::GetActiveHandleType() : ImGuizmo::GetHoveredHandleType();
        const bool group = selection_.ids().size() > 1;
        const char *axis = handleLabel(handle);
        const char *tool = transformMode_ == TransformMode::Move ? "Mover" :
                           transformMode_ == TransformMode::Rotate ? "Girar" : "Escala";
        const std::string caption = std::string(tool) + "  |  " + (localSpace ? "Local" : "Global") +
            "  |  Pivô: " + (group ? "centro do grupo" : "origem") + "  |  Eixo: " + axis +
            (group && transformMode_ == TransformMode::Scale ? " (uniforme)" : "");
        const ImVec2 pos{origin.x + 8, origin.y + height - ImGui::GetTextLineHeight() - 10};
        const float wrap = std::max(1.f, float(width) - 24);
        const auto size = ImGui::CalcTextSize(caption.c_str(), nullptr, false, wrap);
        const ImVec2 top{pos.x, pos.y + ImGui::GetTextLineHeight() - size.y};
        draw->AddRectFilled({top.x-4, top.y-3}, {top.x+size.x+4, top.y+size.y+3}, IM_COL32(22,25,29,220), 3);
        draw->AddText(nullptr, 0, top, IM_COL32_WHITE, caption.c_str(), nullptr, wrap);
        ImGuizmo::PopID();
        draw->PopClipRect();
        if (usingGizmo && !transformDrag_.active()) {
            dragDirtyBefore_ = dirty_;
            transformDrag_.begin(document_, selection_.ids(), localSpace);
        }
        if (changed && transformDrag_.active()) {
            try {
                if (transformDrag_.apply(document_, engineMatrix(matrix), transformMode_,
                                         snap && transformMode_ == TransformMode::Rotate ? rotateSnap_ : 0))
                    dirty_ = true;
            } catch (const std::exception &e) {
                notify(e.what(), MessageLevel::Error, "Manipulador 3D");
            }
        }
    }
    if (transformDrag_.active() && !usingGizmo)
        finishTransform(false);
    if (hovered && !blocked && !modelDrag_ && !terrainMode_ && !cancelled && !over && !usingGizmo && !navigation_.active() &&
        !IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) && IsWindowFocused() &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const auto mouse = ImGui::GetIO().MousePos;
        const auto ray =
            GetScreenToWorldRayEx({mouse.x - origin.x, mouse.y - origin.y}, camera_, width, height);
        float nearest = INFINITY;
        std::string picked;
        const engine::SceneGraph graph(document_);
        for (std::size_t i = 0; i < document_.objects.size(); ++i) {
            const auto &o = document_.objects[i];
            const auto bounds = engine::localEditorBounds(document_, o);
            if (!bounds || graph.hidden(i) || graph.locked(i))
                continue;
            const auto hit = GetRayCollisionBox(ray, engine::matrixBounds(graph.world(i), *bounds));
            if (hit.hit && hit.distance < nearest) {
                nearest = hit.distance;
                picked = o.id;
            }
        }
        selectObject(picked, ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift);
    }
}
void EditorApp::frame(float dt) {
    if (!home_) {
        const std::string projectTitle = project_ ? project_->title : (path_.empty() ? "Projeto sem nome" : path_.stem().u8string());
        const std::string caption = projectTitle + (dirty_ ? " *" : "") + " - First Engine";
        SetWindowTitle(caption.c_str());
    }
    pollHealth();
    viewportCpuMs_=0;
    pollDistribution();
    if(audioPreviewOutput_)audioPreviewOutput_->pump(audioPreviewMixer_);
    if(terrainBefore_) {
        if(IsKeyPressed(KEY_ESCAPE)||ImGui::IsKeyPressed(ImGuiKey_Escape)||!IsWindowFocused()||ImGui::GetIO().AppFocusLost)
            finishTerrainStroke(true);
        else if(!ImGui::IsMouseDown(ImGuiMouseButton_Left))finishTerrainStroke(false);
    }
    ImGuizmo::BeginFrame();
    pressed_.fill(false);
    for (int key = GetKeyPressed(); key; key = GetKeyPressed())
        if (key >= 0 && key < 512)
            pressed_[key] = true;
    if (home_) {
        focus_ = EditorFocus::None;
        homePanel();
        repairPanel();
        unsavedDialog();
        recoveryDialog();
        if (!distribution_.running()) updateRecovery(dt);
        return;
    }
    updateModelDrag();
    const float width = float(GetScreenWidth()), height = float(GetScreenHeight());
    focus_ = EditorFocus::None;
    drawSplitters({width, height});
    const std::string editorTitle=(project_?project_->title:(path_.empty()?"First Engine":path_.stem().u8string()))+(dirty_?" *":"")+" | Editor";
    panel(editorTitle.c_str(), geometry_.header);
    commandToolbar();
    focusPanel(EditorFocus::Toolbar);
    ImGui::End();
    panel("Cena", geometry_.scene, true);
    ImGui::BeginDisabled(simulation_.active() || transformDrag_.active() || terrainBefore_.has_value() || modelDrag_.has_value());
    hierarchy();
    focusPanel(EditorFocus::Scene);
    ImGui::EndDisabled();
    ImGui::End();
    inspectorTabs();
    auto properties = geometry_.inspector;
    properties.y += 48;
    properties.height -= 48;
    if (resetInspectorScroll_) {
        ImGui::SetNextWindowScroll({0, 0});
        resetInspectorScroll_ = false;
    }
    panel("Propriedades", properties, true);
    ImGui::BeginDisabled(simulation_.active() || transformDrag_.active() || terrainBefore_.has_value() || modelDrag_.has_value());
    materialPreviewCenter_.reset();
    inspector();
    focusPanel(EditorFocus::Inspector);
    ImGui::EndDisabled();
    ImGui::End();
    panel(simulation_.active() ? "Teste | F9 locomocao | F8 partidas | Esc fechar/parar"
                   : interface2d_ ? "Editor 2D | Interface do jogo" : "Visao 3D | Edicao",
          geometry_.viewport);
    viewport(dt);
    focusPanel(EditorFocus::Viewport);
    ImGui::End();
    panel("Projeto | Recursos", geometry_.bottom);
    ImGui::BeginDisabled(simulation_.active() || transformDrag_.active() || terrainBefore_.has_value());
    bottomPanel();
    ImGui::EndDisabled();
    ImGui::End();
    if (modelDrag_) {
        const auto &drag = *modelDrag_;
        const char *hint = drag.cancelled        ? "Insercao cancelada. Solte o mouse."
                           : !drag.error.empty() ? drag.error.c_str()
                           : drag.placement      ? "Solte para inserir. Esc cancela."
                                                 : "Aponte para um apoio ou plano Y=0. Esc cancela.";
        ImGui::SetTooltip("%s\n%s", drag.source.filename().u8string().c_str(), hint);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            notify(drag.error.empty() ? "Insercao cancelada; solte sobre um apoio valido na visao 3D."
                                      : "Insercao nao concluida: " + drag.error,
                   drag.error.empty() ? MessageLevel::Info : MessageLevel::Error,
                   "Arrastar modelo | " + drag.source.u8string());
            modelDrag_.reset();
        }
    }
    ImGui::SetNextWindowPos({geometry_.footer.x, geometry_.footer.y});
    ImGui::SetNextWindowSize({geometry_.footer.width, geometry_.footer.height});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8, 5});
    ImGui::Begin("Estado", nullptr, panelFlags | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar);
    if (ImGui::Button("Mensagens")) {
        layout_.messages = true;
        layoutDirty_ = true;
    }
    ImGui::SameLine();
    ImGui::TextColored(statusLevel_ == MessageLevel::Error ? ImVec4{1, .48f, .42f, 1}
                                                           : ImVec4{.8f, .85f, .84f, 1},
                       "%s", status_.c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", status_.c_str());
    ImGui::End();
    ImGui::PopStyleVar();
    const auto &io = ImGui::GetIO();
    const auto allowed = [&](EditorShortcut shortcut) {
        return !simulation_.active() && !io.AppFocusLost &&
               allowEditorShortcut(
                   shortcut, focus_, io.WantTextInput, ImGui::IsAnyItemActive(),
                   ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel),
                   modelDrag_.has_value() || transformDrag_.active() || terrainBefore_.has_value());
    };
    const bool control = io.KeyCtrl || IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    const bool shift = io.KeyShift || IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    if (pressed(KEY_F5) || editorKey(KEY_F5, ImGuiKey_F5)) {
        if (simulation_.active())
            stop();
        else if (allowed(EditorShortcut::Play))
            play();
    }
    if (allowed(EditorShortcut::Save) && control && (pressed(KEY_S) || editorKey(KEY_S, ImGuiKey_S)))
        save(shift);
    if (allowed(EditorShortcut::Undo) && control && (pressed(KEY_Z) || editorKey(KEY_Z, ImGuiKey_Z)))
        undo(shift);
    if (allowed(EditorShortcut::Objects)) {
        if (control && editorKey(KEY_A, ImGuiKey_A))
            selection_.selectAll(document_);
        if (control && editorKey(KEY_D, ImGuiKey_D))
            objectAction(ObjectAction::Duplicate);
        if (!control && editorKey(KEY_DELETE, ImGuiKey_Delete))
            objectAction(ObjectAction::Delete);
        if (!control && editorKey(KEY_H, ImGuiKey_H))
            objectAction(io.KeyAlt ? ObjectAction::ShowAll : ObjectAction::Hide);
    }
    if (!simulation_.active() && !modelDrag_ && !transformDrag_.active() && !terrainBefore_ && IsFileDropped()) {
        const auto dropped = LoadDroppedFiles();
        try {
            if (dropped.count > 0) {
                const auto file = std::filesystem::u8path(dropped.paths[0]);
                if (isModelFile(file))
                    importModel(file);
                else if (dirty_)
                    notify("Salve ou descarte a cena atual antes de abrir outra pelo botao Abrir.",
                           MessageLevel::Warning, "Abrir arquivo");
                else
                    open(file);
            }
        } catch (const std::exception &e) {
            notify(e.what(), MessageLevel::Error, "Operacao do editor");
        }
        UnloadDroppedFiles(dropped);
    }
    repairPanel();
    healthPanel();
    performancePanel();
    exportDialog();
    unsavedDialog();
    sceneNameDialog();
    recoveryDialog();
    if (!distribution_.running()) updateRecovery(dt);
    if (layoutDirty_ && !ImGui::IsAnyItemActive())
        persistLayout();
}
void EditorApp::unsavedDialog() {
    if (pending_ != Action::None)
        ImGui::OpenPopup("Alteracoes nao salvas");
    if (ImGui::BeginPopupModal("Alteracoes nao salvas", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Deseja salvar a cena antes de continuar?");
        if (ImGui::Button("Salvar e continuar")) {
            if (save(false)) {
                const auto action = pending_;
                pending_ = Action::None;
                ImGui::CloseCurrentPopup();
                execute(action);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Descartar")) {
            const auto action = pending_;
            pending_ = Action::None;
            ImGui::CloseCurrentPopup();
            execute(action, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancelar")) {
            pending_ = Action::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}
} // namespace editor
