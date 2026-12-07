#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "engine/DocumentIO.hpp"
#include "engine/NativeFiles.hpp"
#include "imgui.h"
#include <chrono>
namespace editor {
namespace fs = std::filesystem;
namespace {
fs::path runtimeForCheck() {
  const auto root = engine::applicationDirectory();
  for (const auto &p :
       {root / "tools/runtime/Jogo.exe", root / "game_runtime.exe",
        root / "bin/game_runtime.exe"})
    if (fs::is_regular_file(p))
      return p;
  return root / "tools/runtime/Jogo.exe";
}
} // namespace
void EditorApp::startHealthCheck() {
  if (!project_ || healthBusy())
    return;
  healthError_.clear();
  healthReport_.reset();
  healthCancel_ = false;
  healthProgress_ = 0;
  const auto file = project_->file, runtime = runtimeForCheck();
  healthCheck_ = std::async(std::launch::async, [this, file, runtime] {
    return checkProject(file, runtime,
                        {[this] { return healthCancel_.load(); },
                         [this](float p) { healthProgress_ = p; }});
  });
}
void EditorApp::startHealthCopy(const fs::path &destination) {
  if (!project_ || healthBusy() || dirty_)
    return;
  healthError_.clear();
  healthCopied_.clear();
  healthCancel_ = false;
  healthProgress_ = 0;
  const auto file = project_->file;
  healthCopy_ = std::async(std::launch::async, [this, file, destination] {
    return copyUpdatedProject(file, destination,
                              {[this] { return healthCancel_.load(); },
                               [this](float p) { healthProgress_ = p; }});
  });
}
void EditorApp::pollHealth() {
  const auto ready = [](const auto &job) {
    return job.valid() &&
           job.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
  };
  try {
    if (ready(healthCheck_))
      healthReport_ = healthCheck_.get();
    if (ready(healthCopy_)) {
      healthCopied_ = healthCopy_.get();
      notify("Copia atualizada criada. Abra o projeto copiado para conferir.",
             MessageLevel::Info, "Compatibilidade");
    }
  } catch (const std::exception &e) {
    healthError_ = e.what();
  }
  if (healthCloseRequested_ && !healthBusy()) {
    healthCloseRequested_ = false;
    healthOpen_ = false;
    requestClose();
  }
}
void EditorApp::healthPanel() {
  if (!project_) {
    healthReport_.reset();
    healthCopied_.clear();
  }
  if (healthOpen_ && !ImGui::IsPopupOpen("Verificar projeto"))
    ImGui::OpenPopup("Verificar projeto");
  ImGui::SetNextWindowSize({850, 570}, ImGuiCond_FirstUseEver);
  if (!ImGui::BeginPopupModal("Verificar projeto", nullptr,
                              ImGuiWindowFlags_NoSavedSettings))
    return;
  if (!healthOpen_) {
    ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return;
  }
  ImGui::TextWrapped("Compatibilidade e integridade | First Engine %s",
                     FIRST_ENGINE_VERSION);
  ImGui::TextWrapped("Verifica arquivos em disco, referencias, recursos e "
                     "contrato/licencas do runtime. Nao altera a cena aberta.");
  if (dirty_)
    ImGui::TextColored(
        {1, .78f, .35f, 1},
        "Ha edicoes nao salvas. Salve antes de criar uma copia atualizada.");
  if (!project_)
    ImGui::TextWrapped(
        "Abra ou crie um projeto para verificar o conjunto de cenas.");
  ImGui::BeginDisabled(!project_ || healthBusy());
  if (ImGui::Button("Verificar agora"))
    startHealthCheck();
  ImGui::SameLine();
  ImGui::BeginDisabled(!healthReport_);
  if (ImGui::Button("Salvar relatorio"))
    try {
      const auto file = chooseFile(
          true, project_->file.parent_path() / "verificacao-projeto.txt",
          FileKind::HealthReport);
      if (!file.empty()) {
        saveHealthReport(*healthReport_, file);
        healthError_.clear();
      }
    } catch (const std::exception &e) {
      healthError_ = e.what();
    }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(dirty_);
  if (ImGui::Button("Criar copia atualizada"))
    try {
      const auto file =
          chooseFile(true,
                     project_->file.parent_path().parent_path() /
                         (project_->file.parent_path().filename().u8string() +
                          "-atualizado"),
                     FileKind::ProjectCopy);
      if (!file.empty())
        startHealthCopy(file);
    } catch (const std::exception &e) {
      healthError_ = e.what();
    }
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (healthBusy()) {
    ImGui::ProgressBar(healthProgress_, {440, 0},
                       "Verificando / preparando copia...");
    ImGui::SameLine();
    if (ImGui::Button("Cancelar operacao"))
      healthCancel_ = true;
  }
  if (!healthError_.empty()) {
    ImGui::BeginChild("ErroVerificacao", {0, 70}, ImGuiChildFlags_Borders);
    ImGui::TextWrapped("%s", healthError_.c_str());
    ImGui::EndChild();
  }
  if (!healthCopied_.empty())
    ImGui::TextWrapped("Projeto copiado: %s", healthCopied_.u8string().c_str());
  if (healthReport_) {
    const auto &r = *healthReport_;
    ImGui::Text(
        "%zu cenas | %zu prefabs | %zu recursos | %zu erros | %zu avisos",
        r.scenes, r.prefabs, r.resources, r.count(HealthLevel::Error),
        r.count(HealthLevel::Warning));
    if (ImGui::BeginTable(
            "DiagnosticoProjeto", 3,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
                ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable,
            {0, std::max(120.f, ImGui::GetContentRegionAvail().y - 78)})) {
      ImGui::TableSetupColumn("Nivel", ImGuiTableColumnFlags_WidthFixed, 70);
      ImGui::TableSetupColumn("Arquivo", ImGuiTableColumnFlags_WidthFixed, 210);
      ImGui::TableSetupColumn("Diagnostico");
      ImGui::TableHeadersRow();
      for (const auto &i : r.issues) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(
            i.level == HealthLevel::Error     ? ImVec4{1, .45f, .4f, 1}
            : i.level == HealthLevel::Warning ? ImVec4{1, .78f, .35f, 1}
                                              : ImVec4{.7f, .84f, .82f, 1},
            "%s",
            i.level == HealthLevel::Error     ? "Erro"
            : i.level == HealthLevel::Warning ? "Aviso"
                                              : "Info");
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", i.file.filename().u8string().c_str());
        if (ImGui::IsItemHovered())
          ImGui::SetTooltip("%s", i.file.u8string().c_str());
        ImGui::TableNextColumn();
        ImGui::TextWrapped("%s", i.detail.c_str());
      }
      ImGui::EndTable();
    }
  }
  ImGui::TextWrapped(
      "Copia: pasta nova, originais preservados; sem "
      "caches/recuperacoes/binarios privados. Recursos externos ou dados nao "
      "conversiveis precisam ser resolvidos antes.");
  ImGui::BeginDisabled(healthBusy());
  if (ImGui::Button("Fechar")) {
    healthOpen_ = false;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndDisabled();
  ImGui::EndPopup();
}
} // namespace editor
