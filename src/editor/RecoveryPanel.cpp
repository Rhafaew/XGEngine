#include "editor/EditorApp.hpp"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <ctime>
namespace editor {
void EditorApp::refreshRecovery(bool prompt) {
    recoveryList_ = RecoveryStore::scan(recoveryRoot_);
    if (!recoveryList_.warning.empty())
        notify(recoveryList_.warning, MessageLevel::Warning, "Recuperacao");
    recoveryError_.clear();
    if (prompt) {
        recoveryOpen_ = true;
        if (recoveryId_.empty() && !recoveryList_.entries.empty())
            recoveryId_ = recoveryList_.entries.front().id;
    }
}
void EditorApp::clearRecovery() {
    recoveryElapsed_ = 0;
    recoveryRequested_ = false;
    if (!recovery_)
        return;
    try {
        if (!recovery_->file().empty() && std::filesystem::exists(recovery_->file()))
            recovery_->discard();
        recovery_.reset();
    } catch (const std::exception &e) {
        notify("Edicao mantida, mas a copia de recuperacao nao foi removida: " + std::string(e.what()),
               MessageLevel::Warning, "Recuperacao");
        recovery_.reset();
    }
}
void EditorApp::checkpointRecovery() {
    if (recoveryRoot_.empty() || !hasDocument_ || !dirty_ || simulation_.active())
        return;
    try {
        if (!recovery_)
            recovery_ = std::make_unique<RecoveryStore>(recoveryRoot_);
        recovery_->write(
            {document_, path_, project_, sceneNeedsLocation_, 0, sceneRevision_, projectRevision_});
        notify("Copia de recuperacao atualizada. Os arquivos salvos nao foram alterados.", MessageLevel::Info,
               "Recuperacao | " + path_.u8string());
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Gravar recuperacao | " + path_.u8string());
    }
}
void EditorApp::updateRecovery(float dt) {
    if (recoveryRoot_.empty() || !hasDocument_ || !dirty_) {
        recoveryElapsed_ = 0;
        recoveryRequested_ = false;
        return;
    }
    if (std::isfinite(dt) && dt > 0)
        recoveryElapsed_ = std::min(30.f, recoveryElapsed_ + dt);
    const auto &io = ImGui::GetIO();
    if (simulation_.active() || modelDrag_ || transformDrag_.active() || terrainBefore_ || gesture_ || ImGui::IsAnyItemActive() ||
        io.WantTextInput || pending_ != Action::None || recoveryOpen_ ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel))
        return;
    if (recoveryElapsed_ >= 30 || recoveryRequested_) {
        recoveryElapsed_ = 0;
        recoveryRequested_ = false;
        checkpointRecovery();
    }
}
void EditorApp::restoreRecovery() {
    try {
        auto next = std::make_unique<RecoveryStore>(recoveryRoot_, recoveryId_);
        const auto snapshot = next->read();
        std::error_code ec;
        const bool needsLocation =
            snapshot.needsLocation || !std::filesystem::is_regular_file(snapshot.scenePath, ec);
        renderer_.load(snapshot.scene); // Validate meshes before touching the current document or backup.
        clearRecovery();
        recovery_ = std::move(next); // Keep this snapshot exclusively owned until Save or explicit discard.
        document_ = snapshot.scene;
        path_ = snapshot.scenePath;
        sceneRevision_ = snapshot.sceneRevision;
        projectRevision_ = snapshot.projectRevision;
        project_ = snapshot.project;
        sceneNeedsLocation_ = needsLocation;
        hasDocument_ = true;
        home_ = false;
        resetHistory();
        dirty_ = true;
        browserRefresh_ = true;
        recoveryOpen_ = false;
        recoveryError_.clear();
        notify("Copia recuperada em memoria. Confira a cena e use Salvar ou Salvar como para grava-la.",
               MessageLevel::Info, "Recuperacao | " + path_.u8string());
        if (project_)
            rememberProject();
    } catch (const std::exception &e) {
        recoveryError_ = e.what();
        recoveryOpen_ = true;
        notify(recoveryError_, MessageLevel::Error, "Restaurar recuperacao");
    }
}
void EditorApp::recoveryDialog() {
    if (recoveryOpen_ && pending_ == Action::None && sceneDialog_ == SceneDialog::None)
        ImGui::OpenPopup("Recuperar edicoes");
    ImGui::SetNextWindowSize({780, 550}, ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Recuperar edicoes", nullptr, ImGuiWindowFlags_NoResize))
        return;
    ImGui::TextWrapped(
        "Copias automaticas de edicoes pendentes. Restaurar abre a copia em memoria; somente "
        "Salvar altera a cena e o projeto originais. Os modelos ainda precisam estar disponiveis.");
    ImGui::BeginChild("CopiasRecuperacao", {0, 335}, ImGuiChildFlags_Borders);
    if (recoveryList_.entries.empty())
        ImGui::TextWrapped("Nenhuma copia disponivel. Copias de editores ainda abertos nao aparecem aqui.");
    for (const auto &entry : recoveryList_.entries) {
        ImGui::PushID(entry.id.c_str());
        if (ImGui::Selectable(entry.name.c_str(), recoveryId_ == entry.id))
            recoveryId_ = entry.id;
        ImGui::TextDisabled("%s", entry.project.c_str());
        const auto timestamp = static_cast<std::time_t>(entry.time);
        std::tm time{};
#ifdef _WIN32
        const bool validTime = localtime_s(&time, &timestamp) == 0;
#else
        const bool validTime = localtime_r(&timestamp, &time) != nullptr;
#endif
        char date[64]{};
        if (entry.time > 0 && validTime && std::strftime(date, sizeof(date), "%d/%m/%Y %H:%M:%S", &time))
            ImGui::TextDisabled("Copia de %s", date);
        ImGui::TextWrapped("%s", entry.scenePath.u8string().c_str());
        if (!entry.error.empty())
            ImGui::TextWrapped("Copia indisponivel: %s", entry.error.c_str());
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::TextUnformatted("Ignorar copia remove somente a recuperacao. Agora nao preserva tudo.");
    const auto selected = std::find_if(recoveryList_.entries.begin(), recoveryList_.entries.end(),
                                       [&](const auto &entry) { return entry.id == recoveryId_; });
    ImGui::BeginDisabled(selected == recoveryList_.entries.end() || !selected->error.empty());
    if (ImGui::Button("Restaurar copia")) {
        recoveryOpen_ = false;
        ImGui::CloseCurrentPopup();
        request(Action::Recover);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(selected == recoveryList_.entries.end());
    if (ImGui::Button("Ignorar copia")) {
        try {
            RecoveryStore::ignore(recoveryRoot_, recoveryId_);
            recoveryId_.clear();
            refreshRecovery(true);
            notify("Copia ignorada. Os arquivos originais foram preservados.", MessageLevel::Info,
                   "Recuperacao");
        } catch (const std::exception &e) {
            recoveryError_ = e.what();
            notify(recoveryError_, MessageLevel::Error, "Ignorar recuperacao");
        }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Agora nao") || pressed(KEY_ESCAPE) || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        recoveryOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    if (!recoveryError_.empty())
        ImGui::TextWrapped("%s", recoveryError_.c_str());
    ImGui::EndPopup();
}
} // namespace editor
