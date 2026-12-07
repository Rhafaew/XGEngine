#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "engine/SceneComponents.hpp"
#include "imgui.h"
#include <algorithm>
namespace editor {
void EditorApp::stopAudioPreview() {
  audioPreviewOutput_.reset();
  audioPreviewMixer_.clear();
}
void EditorApp::previewSound(const std::filesystem::path &file,std::optional<engine::AudioGroup> group,float volume) {
  try {
    auto clip =
        std::make_shared<engine::AudioClip>(engine::readAudioClip(file));
    stopAudioPreview();
    audioPreviewMixer_.master(group ? (document_.audio ? document_.audio->master : .7f) : .65f);
    audioPreviewMixer_.groupVolumes(group && document_.audio ? document_.audio->groups : engine::defaultGroupVolumes);
    audioPreviewMixer_.solo(group ? audioSolo_ : std::nullopt);
    audioPreviewMixer_.play(std::move(clip),volume,false,false,{},1,20,1,group.value_or(engine::AudioGroup::Interactions));
    if (audioOutputEnabled_) {
      audioPreviewOutput_ = std::make_unique<engine::AudioOutput>();
      if (!audioPreviewOutput_->start())
        notify(audioPreviewOutput_->error(), MessageLevel::Warning,
               "Previa de audio");
    }
  } catch (const std::exception &e) {
    notify(e.what(), MessageLevel::Error, "Previa de audio");
  }
}
bool EditorApp::soundBinding(const char *label, std::filesystem::path &file,engine::AudioGroup group,float volume) {
  bool changed = false;
  ImGui::PushID(label);
  ImGui::TextWrapped("%s", label);
  ImGui::SetNextItemWidth(-1);
  auto display = file.stem().u8string();
  if (display.size() > 65 && display[display.size() - 65] == '-')
    display.resize(display.size() - 65);
  if (ImGui::BeginCombo("##ArquivoSom",
                        file.empty() ? "Sem som" : display.c_str())) {
    if (ImGui::Selectable("Sem som", file.empty())) {
      file.clear();
      changed = true;
      stopAudioPreview();
    }
    for (const auto *entry : browser_.visible(".wav", ResourceFilter::Sounds)) {
      if (entry->kind != ResourceKind::Sound)
        continue;
      const auto path = browser_.root() / entry->relative;
      if (ImGui::Selectable(entry->relative.generic_u8string().c_str(),
                            file == path)) {
        file = path;
        changed = true;
        stopAudioPreview();
      }
    }
    ImGui::EndCombo();
  }
  ImGui::BeginDisabled(!project_);
  if (ImGui::Button("Importar WAV")) {
    try {
      const auto source = chooseFile(false, {}, FileKind::Sound);
      if (!source.empty()) {
        file = engine::importAudio(source, project_->file.parent_path());
        changed = true;
        browserRefresh_ = true;
        stopAudioPreview();
        browser_.refresh();
        notify("Som validado e importado. Conteudo identico reutiliza o mesmo "
               "arquivo.",
               MessageLevel::Info, "Audio");
      }
    } catch (const std::exception &e) {
      notify(e.what(), MessageLevel::Error, "Importar audio");
    }
  }
  ImGui::EndDisabled();
  ImGui::SameLine();
  ImGui::BeginDisabled(file.empty());
  if (ImGui::Button("Ouvir"))
    previewSound(file,group,volume);
  ImGui::EndDisabled();
  ImGui::SameLine();
  if (ImGui::Button("Parar"))
    stopAudioPreview();
  if (!file.empty() && ImGui::IsItemHovered())
    ImGui::SetTooltip("%s", file.u8string().c_str());
  ImGui::PopID();
  return changed;
}
bool EditorApp::audioProperties() {
  bool changed = false;
  if (!ImGui::CollapsingHeader("Audio"))
    return false;
  ImGui::BeginChild("AudioCena", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  ImGui::TextWrapped(
      "WAV PCM16, mono/estereo, 8-96 kHz, ate 30 s e 16 MiB. Sons sao copiados "
      "para o projeto; a previa so toca ao clicar em Ouvir.");
  if (!document_.audio) {
    if (ImGui::Button("Configurar audio da cena")) {
      document_.audio.emplace();
      changed = true;
    }
  } else {
    auto &a = *document_.audio;
    ImGui::SetNextItemWidth(-1);
    changed |= numeric::SliderFloat("##VolumeCena", &a.master, 0, 1,
                                  "Volume inicial %.2f");
    ImGui::SeparatorText("Mixagem por grupo");
    const char *names[]{"Ambiente","Passos","Interacoes"};
    for(int i=0;i<3;++i) {
      ImGui::PushID(i);
      ImGui::SetNextItemWidth(std::max(65.f,ImGui::GetContentRegionAvail().x-60.f));
      const std::string format=std::string(names[i])+" %.2f";
      if(numeric::SliderFloat("##GanhoGrupo",&a.groups[i],0,1,format.c_str())) {
        changed=true;
        stopAudioPreview();
      }
      ImGui::SameLine();
      bool isolated=audioSolo_==engine::AudioGroup(i);
      if(ImGui::Checkbox("Solo",&isolated)) {
        audioSolo_=isolated ? std::optional<engine::AudioGroup>(engine::AudioGroup(i)) : std::nullopt;
        stopAudioPreview();
      }
      ImGui::PopID();
    }
    ImGui::TextWrapped("Solo vale para Ouvir e Testar. Cada fonte pode escolher um grupo. No modo Automatico, fontes em repeticao usam Ambiente e as demais usam Interacoes. Passos inclui caminhada na agua.");
    int surface = int(a.terrainSurface);
    ImGui::TextUnformatted("Som dos passos no terreno");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##SomTerreno", &surface,
                     "Grama/terra\0Pedra\0Madeira\0")) {
      a.terrainSurface = engine::FootSurface(surface);
      changed = true;
    }
    for (int i = 0; i < engine::audioCueCount; ++i) {
      ImGui::PushID(i);
      if (ImGui::TreeNode(engine::audioCueName(i))) {
        changed |= soundBinding("Arquivo", a.cues[i].file,engine::cueGroup(engine::AudioCue(i)),a.cues[i].volume);
        ImGui::SetNextItemWidth(-1);
        changed |= numeric::SliderFloat("##VolumeAcao", &a.cues[i].volume, 0, 1,
                                      "Volume %.2f");
        ImGui::TreePop();
      }
      ImGui::PopID();
    }
    if (ImGui::Button("Remover sons de acoes")) {
      document_.audio.reset();
      audioSolo_.reset();
      changed = true;
      stopAudioPreview();
    }
  }
  ImGui::Separator();
  if (ImGui::Button("Criar fonte sonora")) {
    engine::SceneObject o;
    o.id = engine::newSceneId();
    o.name = "Fonte sonora";
    o.local = true;
    o.position = document_.spawn;
    o.position.x += 2;
    o.position.y += 1;
    o.audioSource.emplace();
    o.audioOverride = true;
    document_.objects.push_back(o);
    selection_.setOnly(o.id);
    layout_.inspectorTab = 0;
    layoutDirty_ = true;
    changed = true;
  }
  ImGui::TextWrapped(
      "Selecione a fonte para escolher o WAV e ajustar posicao/alcance. O "
      "ouvinte acompanha a camera do jogo. F4 abre volume no jogo exportado.");
  ImGui::EndChild();
  return changed;
}
bool EditorApp::audioSourceProperties(engine::SceneObject &object) {
  bool changed = false;
  if (object.collision) {
    int surface = int(object.boxCollider.surface);
    ImGui::TextUnformatted("Som dos passos nesta colisao");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::Combo("##SuperficieSonora", &surface,
                     "Grama/terra\0Pedra\0Madeira\0")) {
      object.boxCollider.surface = engine::FootSurface(surface);
      object.collisionOverride = true;
      changed = true;
    }
  }
  if (!object.audioSource)
    return changed;
  ImGui::BeginChild("FonteSonoraObjeto", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  ImGui::SeparatorText("Fonte sonora");
  auto &a = *object.audioSource;
  bool edited = ImGui::Checkbox("Fonte ativa", &a.enabled);
  edited |= soundBinding("Som da fonte", a.file,engine::sourceGroup(a),a.volume);
  int group = a.group ? int(*a.group) + 1 : 0;
  if (ImGui::Combo("Grupo da fonte", &group, "Automatico\0Ambiente\0Passos\0Interacoes\0")) {
    if (group) a.group = engine::AudioGroup(group - 1);
    else a.group.reset();
    edited = true;
  }
  edited |= ImGui::Checkbox("Repetir", &a.looping);
  edited |= ImGui::Checkbox("Posicional", &a.spatial);
  edited |= ImGui::Checkbox("Tocar ao iniciar", &a.autoPlay);
  ImGui::SetNextItemWidth(-1);
  edited |= numeric::SliderFloat("##VolumeFonte", &a.volume, 0, 1, "Volume %.2f");
  ImGui::BeginDisabled(!a.spatial);
  ImGui::TextUnformatted("Distancia sem atenuacao (m)");
  ImGui::SetNextItemWidth(-1);
  if (numeric::drag("##PertoFonte", &a.minDistance, .1f, .1f, 999, "%.1f",
                       ImGuiSliderFlags_AlwaysClamp)) {
    a.range = std::max(a.range, a.minDistance + .1f);
    edited = true;
  }
  ImGui::TextUnformatted("Alcance maximo (m)");
  ImGui::SetNextItemWidth(-1);
  edited |=
      numeric::drag("##AlcanceFonte", &a.range, .1f, a.minDistance + .01f,
                       1000, "%.1f", ImGuiSliderFlags_AlwaysClamp);
  ImGui::EndDisabled();
  ImGui::TextWrapped(
      "Metros independentes da escala. Volume cai ate zero no alcance; "
      "panorama estereo segue a camera. Sem oclusao/reverberacao. Desmarcar "
      "Tocar ao iniciar deixa a fonte silenciosa no teste.");
  if (edited) {
    object.audioOverride = true;
    changed = true;
    stopAudioPreview();
  }
  if (ImGui::Button("Remover Fonte sonora")) {
    engine::removeComponent(document_, object.id,
                            engine::ComponentType::AudioSource);
    changed = true;
    stopAudioPreview();
  }
  ImGui::EndChild();
  return changed;
}
} // namespace editor
