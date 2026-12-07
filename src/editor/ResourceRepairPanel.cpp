#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "editor/TextSearch.hpp"
#include "engine/NativeFiles.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include <chrono>
#include <cstring>

namespace editor {
namespace fs = std::filesystem;
namespace {
const char *title = "Gestao e reparo de recursos";
std::string displayPath(const fs::path &path, const fs::path &root) {
    const auto relative = path.lexically_relative(root);
    return (relative.empty() ? path : relative).generic_u8string();
}
} // namespace
void EditorApp::resetRepairSelection() {
    replacement_.reset();
    repairSelected_.clear();
    repairRow_ = -1;
    if (repairThumbnail_.id)
        UnloadTexture(repairThumbnail_);
    repairThumbnail_ = {};
}
void EditorApp::beginRepair(const fs::path &project, const std::string &filter) {
    try {
        if (distribution_.running() || healthBusy() || simulation_.active())
            return;
        auto manifest = project;
        if (manifest.empty())
            manifest = chooseFile(false, {}, FileKind::Project);
        if (manifest.empty())
            return;
        resetRepairSelection();
        repairSearch_.fill(0);
        std::strncpy(repairSearch_.data(), filter.c_str(), repairSearch_.size() - 1);
        if (!repairOpen_ || !sameEditorPath(manifest, repairProject_))
            repairMissing_ = false;
        repairProject_ = manifest;
        repairIndex_ = {};
        repairMessage_.clear();
        repairOpen_ = true;
        repairScan_ = std::async(std::launch::async, [manifest] { return scanRepairResources(manifest); });
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Recursos");
    }
}
void EditorApp::chooseReplacement(const RepairRow &row) {
    const auto kind = row.type == engine::ResourceType::Texture     ? FileKind::Texture
                      : row.type == engine::ResourceType::Audio     ? FileKind::Sound
                      : row.type == engine::ResourceType::Character ? FileKind::Character
                                                                    : FileKind::Model;
    try {
        const auto file = chooseFile(false, row.file, kind);
        if (file.empty())
            return;
        replacement_.reset();
        if (repairThumbnail_.id)
            UnloadTexture(repairThumbnail_);
        repairThumbnail_ = {};
        auto next = inspectReplacement(row, file, repairProject_.parent_path(), renderer_);
        if (row.type == engine::ResourceType::Texture) {
            engine::ensureNativeFileAccess();
            auto image = LoadImage(file.u8string().c_str());
            if (image.data) {
                const float scale = 112.f / std::max(image.width, image.height);
                ImageResize(&image, std::max(1, int(image.width * scale)),
                            std::max(1, int(image.height * scale)));
                repairThumbnail_ = LoadTextureFromImage(image);
                UnloadImage(image);
            }
        }
        replacement_ = std::move(next);
        repairMessage_.clear();
    } catch (const std::exception &e) {
        repairMessage_ = e.what();
    }
}
void EditorApp::confirmRepair(const RepairRow &row) {
    const bool current = hasDocument_ && sameEditorPath(path_, row.document);
    const bool active = current && !home_;
    try {
        if (!replacement_)
            return;
        AcceptRepair accept;
        if (current && (dirty_ || !sceneRevision_ || *sceneRevision_ != row.revision))
            throw std::runtime_error("A cena aberta tem edicoes ou uma revisao diferente. Salve ou reabra "
                                     "e atualize a consulta.");
        if (active) {
            accept = [&](engine::SceneDocument scene) {
                renderer_.load(scene);
                history(document_);
                document_ = std::move(scene);
                stopAudioPreview();
                characterInfoPath_.clear();
                characterInfo_.reset();
                characterPreview_.reset();
            };
        }
        applyRepair(row, repairSelected_, *replacement_, repairProject_.parent_path(), accept);
        if (current && home_) {
            // Offline repair can proceed one file at a time even if other GPU resources
            // are missing. A subsequent Open must read the newly published document.
            resetHistory();
            hasDocument_ = false;
            project_.reset();
            sceneRevision_.reset();
            projectRevision_.reset();
        }
        browserRefresh_ = true;
        healthReport_.reset();
        transitionPreviews_.clear();
        const std::string message = active ? "Reparo aplicado a cena. Salve para gravar." : "Reparo gravado.";
        notify(message, MessageLevel::Info, "Recursos");
        if (active) {
            resetRepairSelection();
            repairOpen_ = false;
        } else {
            const auto manifest = repairProject_;
            const std::string filter = repairSearch_.data();
            beginRepair(manifest, filter);
        }
        repairMessage_ = message;
    } catch (const std::exception &e) {
        repairMessage_ = e.what();
    }
}
void EditorApp::repairPanel() {
    if (!repairOpen_)
        return;
    if (!ImGui::IsPopupOpen(title))
        ImGui::OpenPopup(title);
    ImGui::SetNextWindowSize({850, 560}, ImGuiCond_FirstUseEver);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings))
        return;
    if (repairScan_.valid() && repairScan_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            repairIndex_ = repairScan_.get();
        } catch (const std::exception &e) {
            repairMessage_ = e.what();
        }
    }
    const auto root = repairProject_.parent_path();
    ImGui::SetNextItemWidth(310);
    ImGui::InputTextWithHint("##BuscaUsos", "Buscar arquivo ou documento...", repairSearch_.data(),
                             repairSearch_.size());
    ImGui::SameLine();
    ImGui::Checkbox("Somente ausentes", &repairMissing_);
    ImGui::SameLine();
    ImGui::BeginDisabled(repairScan_.valid());
    if (ImGui::Button("Atualizar")) {
        const auto manifest = repairProject_;
        const std::string filter = repairSearch_.data();
        beginRepair(manifest, filter);
    }
    ImGui::EndDisabled();
    if (!repairIndex_.warnings.empty() && ImGui::CollapsingHeader("Avisos da consulta"))
        for (const auto &warning : repairIndex_.warnings)
            ImGui::TextWrapped("%s", warning.c_str());
    const float height = std::max(100.f, ImGui::GetContentRegionAvail().y - 90);
    ImGui::BeginChild("Documentos e recursos", {ImGui::GetContentRegionAvail().x * .44f, height},
                      ImGuiChildFlags_Borders);
    if (repairScan_.valid())
        ImGui::TextDisabled("Lendo referencias...");
    const auto query = folded(repairSearch_.data());
    bool visible = false, activeVisible = false;
    for (std::size_t i = 0; i < repairIndex_.rows.size(); ++i) {
        const auto &row = repairIndex_.rows[i];
        const auto path = displayPath(row.file, root), doc = displayPath(row.document, root);
        if ((repairMissing_ && !row.missing) || folded(path + " " + doc).find(query) == std::string::npos)
            continue;
        visible = true;
        ImGui::PushID(int(i));
        const auto text = std::string(row.missing ? "Ausente | " : "") + row.file.filename().u8string();
        if (ImGui::Selectable(text.c_str(), repairRow_ == int(i))) {
            resetRepairSelection();
            repairRow_ = int(i);
            repairMessage_.clear();
            for (const auto &use : row.uses)
                repairSelected_.insert(use.pointer);
        }
        ImGui::TextDisabled("%s", doc.c_str());
        ImGui::PopID();
        if (repairRow_ == int(i))
            activeVisible = true;
    }
    if (!visible && !repairScan_.valid())
        ImGui::TextWrapped("Nenhuma referencia encontrada.");
    if (repairRow_ >= 0 && !activeVisible)
        resetRepairSelection();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Referencias afetadas", {0, height}, ImGuiChildFlags_Borders);
    if (repairRow_ >= 0) {
        const auto &row = repairIndex_.rows.at(std::size_t(repairRow_));
        ImGui::TextWrapped("%s | %s", engine::resourceTypeName(row.type), displayPath(row.file, root).c_str());
        ImGui::TextWrapped("%s", displayPath(row.document, root).c_str());
        ImGui::SeparatorText("Usado por");
        for (const auto &use : row.uses) {
            ImGui::PushID(use.pointer.c_str());
            bool selected = repairSelected_.count(use.pointer) != 0;
            if (ImGui::Checkbox("##incluir", &selected)) {
                if (selected)
                    repairSelected_.insert(use.pointer);
                else
                    repairSelected_.erase(use.pointer);
            }
            ImGui::SameLine();
            ImGui::TextWrapped("%s", use.label.c_str());
            ImGui::PopID();
        }
        ImGui::Separator();
        if (row.blenderSource)
            ImGui::TextWrapped("Origem Blender. Repare a cena editavel ou exporte a origem pelo Blender.");
        else if (ImGui::Button("Localizar arquivo..."))
            chooseReplacement(row);
        if (replacement_) {
            ImGui::TextWrapped("%s", replacement_->source.u8string().c_str());
            ImGui::TextWrapped("%s", replacement_->description.c_str());
            if (repairThumbnail_.id)
                rlImGuiImage(&repairThumbnail_);
            if (replacement_->source != replacement_->destination)
                ImGui::TextWrapped("Copiar para: %s", displayPath(replacement_->destination, root).c_str());
            ImGui::TextWrapped("%zu de %zu referencia(s) selecionada(s).", repairSelected_.size(),
                               row.uses.size());
            if (row.catalogue)
                ImGui::TextWrapped("Restaura o arquivo original compartilhado pela biblioteca.");
            else if (hasDocument_ && sameEditorPath(path_, row.document)) {
                ImGui::TextWrapped(home_ ? "Grava o documento e fecha a edicao anterior. Reabra depois do reparo."
                                         : "Altera a cena aberta. Use Salvar para gravar.");
            }
            else
                ImGui::TextWrapped("Grava as referencias selecionadas neste documento.");
        }
    } else
        ImGui::TextWrapped("Selecione um recurso para consultar seus usos.");
    ImGui::EndChild();
    if (!repairMessage_.empty())
        ImGui::TextWrapped("%s", repairMessage_.c_str());
    ImGui::BeginDisabled(!replacement_ || repairSelected_.empty());
    if (ImGui::Button("Aplicar reparo") && repairRow_ >= 0)
        confirmRepair(repairIndex_.rows[repairRow_]);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Fechar") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
        repairOpen_ = false;
        resetRepairSelection();
    }
    if (!repairOpen_)
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
} // namespace editor
