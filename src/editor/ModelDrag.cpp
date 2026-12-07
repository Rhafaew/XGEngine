#include "editor/EditorApp.hpp"
#include "imgui.h"
#include <stdexcept>
namespace editor {
void EditorApp::beginModelDrag(const std::filesystem::path &file) {
    if (modelDrag_)
        return;
    modelDrag_.emplace();
    auto &drag = *modelDrag_;
    drag.source = file;
    navigation_.cancel();
    try {
        if (!project_ || !engine::pathInside(file, project_->file.parent_path()))
            throw std::runtime_error("Arraste um GLB da biblioteca do projeto.");
        drag.hash = engine::modelFileHash(file);
        const auto bounds = renderer_.inspect(file);
        drag.preview.assets.push_back({"preview", file, bounds});
        engine::SceneObject object;
        object.id = "preview";
        object.asset = "preview";
        drag.preview.objects.push_back(object);
        drag.renderer = std::make_unique<engine::SceneRenderer>();
        drag.renderer->load(drag.preview);
        if (engine::modelFileHash(file) != drag.hash)
            throw std::runtime_error("O modelo mudou durante a leitura. Tente arrastar novamente.");
        notify("Arraste para a visao 3D e solte para inserir. Esc cancela.");
    } catch (const std::exception &e) {
        drag.renderer.reset();
        drag.error = e.what();
        notify("Nao foi possivel preparar o modelo: " + drag.error, MessageLevel::Error,
               "Preparar modelo | " + file.u8string());
    }
}
void EditorApp::updateModelDrag() {
    if (!modelDrag_)
        return;
    if (!ImGui::GetDragDropPayload()) {
        notify(modelDrag_->error.empty() ? "Insercao cancelada; a cena foi preservada."
                                         : "Insercao nao concluida: " + modelDrag_->error,
               modelDrag_->error.empty() ? MessageLevel::Info : MessageLevel::Error, "Arrastar modelo");
        modelDrag_.reset();
    } else if (ImGui::GetIO().AppFocusLost || pressed(KEY_ESCAPE) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        modelDrag_->cancelled = true;
        modelDrag_->placement.reset();
        notify("Insercao cancelada; a cena foi preservada.");
    }
}
void EditorApp::commitModelDrag() {
    if (!modelDrag_ || modelDrag_->cancelled || !modelDrag_->renderer || !modelDrag_->placement)
        return;
    try {
        if (!project_ || !engine::pathInside(modelDrag_->source, project_->file.parent_path()) ||
            engine::modelFileHash(modelDrag_->source) != modelDrag_->hash)
            throw std::runtime_error("O modelo mudou durante o arraste. Tente novamente.");
        FileLock lock(project_->file.parent_path() / ".engine/editor-write.lock");
        auto library = engine::AssetLibrary::open(project_->file.parent_path());
        const auto imported = library.importModel(
            modelDrag_->source, [&](const auto &snapshot) { return renderer_.inspect(snapshot); });
        if (imported.model.hash != modelDrag_->hash)
            throw std::runtime_error("O modelo mudou durante o arraste. Tente novamente.");
        addModelToScene(imported.model, modelDrag_->placement->position);
        browserRefresh_ = true;
        notify("Modelo inserido no apoio indicado. Ctrl+Z desfaz a insercao.");
    } catch (const std::exception &e) {
        notify("Insercao nao concluida: " + std::string(e.what()), MessageLevel::Error,
               "Arrastar modelo | " + modelDrag_->source.u8string());
    }
    modelDrag_.reset();
}
} // namespace editor
