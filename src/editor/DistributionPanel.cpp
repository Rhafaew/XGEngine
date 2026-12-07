#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneRenderValidation.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>
namespace editor {
namespace fs = std::filesystem;
void EditorApp::beginDistribution() {
  buildConfigError_.clear();
  buildRuntime_.clear();
  if (!project_)
    return;
  buildSettings_ = {};
  buildSettings_.engineRoot = findEngineRoot(engine::applicationDirectory());
  if (buildSettings_.engineRoot.empty())
    buildSettings_.engineRoot = engine::applicationDirectory();
  buildSourceInput_.fill(0);
  std::strncpy(buildSourceInput_.data(),
               buildSettings_.engineRoot.u8string().c_str(),
               buildSourceInput_.size() - 1);
  try {
    buildSettingsRevision_ = fileRevision(buildSettingsFile(project_->file));
    buildSettings_ = loadBuildSettings(project_->file);
    buildSourceInput_.fill(0);
    std::strncpy(buildSourceInput_.data(),
                 buildSettings_.engineRoot.u8string().c_str(),
                 buildSourceInput_.size() - 1);
    buildRuntime_ = lastBuiltRuntime(project_->file);
    if (buildRuntime_.empty()) {
      buildRuntime_ = engine::applicationDirectory() / "tools/runtime/Jogo.exe";
      if (!fs::is_regular_file(buildRuntime_))
        buildRuntime_ = engine::applicationDirectory() / "game_runtime.exe";
      if (!fs::is_regular_file(buildRuntime_))
        buildRuntime_ = engine::applicationDirectory() / "bin/game_runtime.exe";
    }
    engine::validateRuntimeContract(buildRuntime_);
  } catch (const std::exception &e) {
    buildRuntime_.clear();
    buildConfigError_ = e.what();
  }
}
void EditorApp::startDistribution(bool compile, bool exportGame) {
  if (!project_ || distribution_.running() || simulation_.active())
    return;
  try {
    buildConfigError_.clear();
    buildSettings_.engineRoot =
        fs::absolute(fs::u8path(buildSourceInput_.data())).lexically_normal();
    if (!save(false)) {
      buildConfigError_ = status_;
      return;
    }
    saveBuildSettings(project_->file, buildSettings_, buildSettingsRevision_);
    buildSettingsRevision_ = fileRevision(buildSettingsFile(project_->file));
    BuildRequest request;
    request.project = *project_;
    request.settings = buildSettings_;
    request.compile = compile;
    request.runtime = buildRuntime_;
    if (exportGame) {
      request.destination =
          chooseFile(true, project_->file.parent_path() / "MeuJogo-Windows",
                     FileKind::ExportFolder);
      if (request.destination.empty())
        return;
      if (fs::exists(request.destination))
        throw std::runtime_error(
            "Escolha uma pasta NOVA. A distribuicao anterior sera preservada.");
      engine::validateProjectRendering(*project_);
    }
    stopAudioPreview();
    distribution_.start(std::move(request));
    buildReported_ = false;
    buildShowLog_ = true;
    notify("Operacao iniciada; acompanhe o progresso e o log.",
           MessageLevel::Info, "Distribuicao");
  } catch (const std::exception &e) {
    buildConfigError_ = e.what();
    notify(e.what(), MessageLevel::Error, "Distribuicao");
  }
}
void EditorApp::pollDistribution() {
  if (buildReported_ && !closeAfterBuild_)
    return;
  const auto state = distribution_.snapshot();
  if (!buildReported_ && state.state != BuildState::Idle &&
      state.state != BuildState::Running) {
    buildReported_ = true;
    if (state.state == BuildState::Succeeded) {
      buildRuntime_ = state.runtime;
      notify(state.destination.empty()
                 ? "Runtime compilado e validado. Pronto para gerar a "
                   "distribuicao."
                 : "Jogo gerado em: " + state.destination.u8string(),
             MessageLevel::Info, "Distribuicao");
    } else
      notify(state.error + " Log: " + state.logFile.u8string(),
             state.state == BuildState::Cancelled ? MessageLevel::Warning
                                                  : MessageLevel::Error,
             "Distribuicao");
  }
  if (closeAfterBuild_ && state.state != BuildState::Running) {
    closeAfterBuild_ = false;
    request(Action::Quit);
  }
}
void EditorApp::exportDialog() {
  if (exportPopup_) {
    beginDistribution();
    ImGui::OpenPopup("Compilar e distribuir");
    exportPopup_ = false;
  }
  const auto &io = ImGui::GetIO();
  ImGui::SetNextWindowSize({std::min(880.f, io.DisplaySize.x - 40),
                            std::min(610.f, io.DisplaySize.y - 40)},
                           ImGuiCond_Appearing);
  if (!ImGui::BeginPopupModal("Compilar e distribuir", nullptr,
                              ImGuiWindowFlags_NoSavedSettings))
    return;
  if (!project_) {
    ImGui::TextWrapped(
        "Crie ou abra um projeto para compilar e distribuir um jogo.");
    if (ImGui::Button("Fechar"))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return;
  }
  const auto state = distribution_.snapshot();
  const bool busy = state.state == BuildState::Running;
  ImGui::TextUnformatted(project_->title.c_str());
  ImGui::SameLine();
  ImGui::TextDisabled("Windows x64 | Engine %s", engine::engineVersion);
  ImGui::Separator();
  ImGui::BeginChild("ConteudoDistribuicao", {0, -110});
  if (ImGui::BeginTabBar("DistribuicaoAbas")) {
    if (ImGui::BeginTabItem("Jogo")) {
      ImGui::BeginDisabled(busy);
      char title[256]{}, version[64]{};
      std::strncpy(title, project_->title.c_str(), sizeof(title) - 1);
      std::strncpy(version, project_->version.c_str(), sizeof(version) - 1);
      if (ImGui::InputText("Titulo", title, sizeof(title))) {
        project_->title = title;
        dirty_ = true;
      }
      if (ImGui::InputText("Versao do jogo", version, sizeof(version))) {
        project_->version = version;
        dirty_ = true;
      }
      ImGui::TextWrapped("Cena inicial: %s",
                         project_->startScene.filename().u8string().c_str());
      ImGui::SeparatorText("Icone da janela e do executavel");
      ImGui::TextWrapped(
          "%s", buildSettings_.icon.empty()
                    ? "Padrao da engine"
                    : buildSettings_.icon.filename().u8string().c_str());
      if (ImGui::Button("Selecionar icone PNG")) {
        try {
          const auto file = chooseFile(false, project_->file.parent_path(),
                                       FileKind::Texture);
          if (!file.empty())
            buildSettings_.icon = importGameIcon(project_->file, file);
        } catch (const std::exception &e) {
          buildConfigError_ = e.what();
        }
      }
      ImGui::SameLine();
      if (ImGui::Button("Usar icone padrao"))
        buildSettings_.icon.clear();
      ImGui::TextDisabled("PNG quadrado, ate 4096 x 4096; convertido para 256 "
                          "x 256 no pacote.");
      if (ImGui::Button("Salvar configuracoes")) {
        try {
          buildSettings_.engineRoot =
              fs::absolute(fs::u8path(buildSourceInput_.data()))
                  .lexically_normal();
          if (save(false)) {
            saveBuildSettings(project_->file, buildSettings_,
                              buildSettingsRevision_);
            buildSettingsRevision_ =
                fileRevision(buildSettingsFile(project_->file));
            buildConfigError_.clear();
            notify("Configuracoes de distribuicao salvas.");
          } else {
            buildConfigError_ = status_;
          }
        } catch (const std::exception &e) {
          buildConfigError_ = e.what();
        }
      }
      ImGui::EndDisabled();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Compilacao")) {
      ImGui::BeginDisabled(busy);
      ImGui::TextWrapped(
          "O compilador e necessario apenas para criar o runtime. O jogo "
          "distribuido roda sem ferramentas de desenvolvimento.");
      ImGui::InputText("Codigo-fonte da engine", buildSourceInput_.data(),
                       buildSourceInput_.size());
      if (ImGui::Button("Localizar codigo-fonte")) {
        try {
          const auto file = chooseFile(
              false, fs::u8path(buildSourceInput_.data()) / "CMakeLists.txt",
              FileKind::EngineSource);
          if (!file.empty()) {
            buildSourceInput_.fill(0);
            std::strncpy(buildSourceInput_.data(),
                         file.parent_path().u8string().c_str(),
                         buildSourceInput_.size() - 1);
          }
        } catch (const std::exception &e) {
          buildConfigError_ = e.what();
        }
      }
      const char *modes[]{"Release (distribuicao)", "Debug (diagnostico)"};
      int mode = buildSettings_.configuration == "Debug" ? 1 : 0;
      if (ImGui::Combo("Configuracao", &mode, modes, 2))
        buildSettings_.configuration = mode ? "Debug" : "Release";
      ImGui::TextWrapped(
          "Ferramentas locais: CMake, Ninja e LLVM-MinGW na pasta .tools da "
          "engine. Para instalar, execute scripts/setup.ps1 uma vez. A "
          "primeira compilacao pode baixar dependencias.");
      ImGui::SeparatorText("Runtime atual");
      ImGui::TextWrapped(
          "%s", buildRuntime_.empty()
                    ? "Nenhum runtime compativel. Use Compilar runtime."
                    : buildRuntime_.u8string().c_str());
      ImGui::TextWrapped("Cada compilacao validada fica em uma pasta propria. "
                         "Cancelar ou falhar preserva a versao ativa anterior "
                         "e as distribuicoes existentes.");
      ImGui::EndDisabled();
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Progresso / Log", nullptr,
                            buildShowLog_ ? ImGuiTabItemFlags_SetSelected
                                          : 0)) {
      buildShowLog_ = false;
      ImGui::TextWrapped("%s", state.phase.empty()
                                   ? "Nenhuma operacao nesta sessao."
                                   : state.phase.c_str());
      const ImVec4 color =
          state.state == BuildState::Succeeded ? ImVec4{.28f, .55f, .40f, 1}
          : state.state == BuildState::Failed  ? ImVec4{.7f, .3f, .25f, 1}
                                               : ImVec4{.33f, .5f, .69f, 1};
      ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
      ImGui::ProgressBar(state.progress, {-1, 0});
      ImGui::PopStyleColor();
      if (!state.logFile.empty())
        ImGui::TextWrapped("Log: %s", state.logFile.u8string().c_str());
      ImGui::BeginChild(
          "LogDistribuicao",
          {0, std::max(100.f, ImGui::GetContentRegionAvail().y - 135)},
          ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
      const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 5;
      ImGui::TextUnformatted(state.log.c_str());
      if (atEnd)
        ImGui::SetScrollHereY(1);
      ImGui::EndChild();
      if (!state.error.empty())
        ImGui::TextWrapped("%s", state.error.c_str());
      if (!state.destination.empty())
        ImGui::TextWrapped("Pacote: %s", state.destination.u8string().c_str());
      if (ImGui::Button("Copiar log"))
        ImGui::SetClipboardText(state.log.c_str());
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  if (!buildConfigError_.empty())
    ImGui::TextWrapped("%s", buildConfigError_.c_str());
  ImGui::EndChild();
  ImGui::Separator();
  ImGui::TextDisabled("Salva a cena atual; gera sempre em uma pasta nova.");
  ImGui::BeginDisabled(busy);
  if (ImGui::Button("Compilar runtime"))
    startDistribution(true, false);
  ImGui::SameLine();
  if (ImGui::Button("Compilar e gerar jogo"))
    startDistribution(true, true);
  ImGui::SameLine();
  ImGui::BeginDisabled(buildRuntime_.empty());
  if (ImGui::Button("Gerar com runtime atual"))
    startDistribution(false, true);
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (busy) {
    if (ImGui::Button("Cancelar operacao"))
      distribution_.cancel();
  } else if (ImGui::Button("Fechar"))
    ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}
} // namespace editor
