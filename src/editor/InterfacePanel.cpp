#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>
namespace editor {
namespace {
bool uiText(const char *label, std::string &value) {
  char buffer[320]{};
  std::strncpy(buffer,value.c_str(),sizeof(buffer)-1);
  ImGui::TextUnformatted(label);
  ImGui::PushID(label);
  ImGui::SetNextItemWidth(-1);
  const bool enter=ImGui::InputText("##Texto",buffer,sizeof(buffer),ImGuiInputTextFlags_EnterReturnsTrue);
  const bool commit=enter||ImGui::IsItemDeactivatedAfterEdit();
  ImGui::PopID();
  if(commit&&value!=buffer){value=buffer;return true;}
  return false;
}
bool uiColor(const char *label, Color &color) {
  float v[]{color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
  if (!ImGui::ColorEdit4(label, v, ImGuiColorEditFlags_NoInputs))
    return false;
  color = {static_cast<unsigned char>(v[0] * 255 + .5f),
           static_cast<unsigned char>(v[1] * 255 + .5f),
           static_cast<unsigned char>(v[2] * 255 + .5f),
           static_cast<unsigned char>(v[3] * 255 + .5f)};
  return true;
}
} // namespace
bool EditorApp::interfaceProperties() {
  ImGui::SeparatorText("INTERFACE DO JOGO");
  ImGui::TextWrapped("Monte suas proprias telas e elementos, defina botoes, slots e acoes e teste o resultado sem herdar a composicao do jogo de exemplo.");
  hudLayoutEditor();
  if (!document_.interface) return false;
  auto &ui = *document_.interface;
  bool changed = false;
  if (ImGui::CollapsingHeader("HUD e opcoes globais",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    changed |= ImGui::Checkbox("Previa do HUD na visao 3D", &interfacePreview_);
    changed |= numeric::SliderFloat("Escala", &ui.scale, .75f, 1.5f, "%.2f");
    ImGui::TextWrapped("Estas opções controlam o HUD e as telas padrão do jogo. Nas telas autorais, ajuste cada elemento no canvas 2D.");
    changed |= uiColor("Texto", ui.text);
    changed |= uiColor("Texto secundario", ui.muted);
    changed |= uiColor("Destaque", ui.accent);
    changed |= uiColor("Fundo dos paineis", ui.panel);
    changed |= uiColor("Fundo de pausa", ui.overlay);
    changed |= ImGui::Checkbox("Mostrar mira", &ui.crosshair);
    changed |= ImGui::Checkbox("Mostrar interacao E", &ui.interaction);
    changed |= ImGui::Checkbox("Mostrar avisos de coleta", &ui.notifications);
    changed |= ImGui::Checkbox("Mostrar estado da agua", &ui.water);
  }
  if (ImGui::CollapsingHeader("Elementos do HUD",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    ImGui::TextWrapped("Textos e paineis por ordem de desenho. Ancoras mantem "
                       "o HUD nas bordas ou no centro ao redimensionar.");
    ImGui::BeginDisabled(ui.hud.size() >= 32);
    if (ImGui::Button("Adicionar texto")) {
      engine::HudElement h;
      h.id = engine::newSceneId();
      h.text = "{scene}";
      h.color = ui.text;
      ui.hud.push_back(h);
      hudSelection_ = int(ui.hud.size()) - 1;
      changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Adicionar painel")) {
      engine::HudElement h;
      h.id = engine::newSceneId();
      h.kind = engine::HudKind::Panel;
      h.size = {440, 80};
      h.color = ui.panel;
      ui.hud.push_back(h);
      hudSelection_ = int(ui.hud.size()) - 1;
      changed = true;
    }
    ImGui::EndDisabled();
    if (ui.hud.empty()) {
      ImGui::TextDisabled(
          "HUD vazio. Menus e inventario continuam acessiveis.");
      return changed;
    }
    hudSelection_ = std::clamp(hudSelection_, 0, int(ui.hud.size()) - 1);
    if (ImGui::BeginListBox("##Elementos", {-1, 110})) {
      for (int i = 0; i < int(ui.hud.size()); ++i) {
        ImGui::PushID(i);
        const auto &h = ui.hud[i];
        const auto label =
            std::to_string(i + 1) + ". " +
            (h.kind == engine::HudKind::Panel ? "Painel" : h.text);
        if (ImGui::Selectable(label.c_str(), hudSelection_ == i))
          hudSelection_ = i;
        ImGui::PopID();
      }
      ImGui::EndListBox();
    }
    auto &h = ui.hud[hudSelection_];
    changed |= ImGui::Checkbox("Visivel", &h.visible);
    if (h.kind == engine::HudKind::Text) {
      changed |= uiText("Texto / vinculos", h.text);
      if (ImGui::BeginCombo("Inserir atalho", "Escolha uma acao")) {
        for (const auto &action : engine::actionSpecs) {
          const std::string token = "{key:" + std::string(action.id) + "}";
          ImGui::BeginDisabled(h.text.size() + token.size() > 256);
          if (ImGui::Selectable(action.label)) {
            h.text += token;
            changed = true;
          }
          ImGui::EndDisabled();
        }
        ImGui::EndCombo();
      }
      ImGui::TextWrapped(
          "Vinculos: {scene} {used} {capacity} {free} {volume} {camera} "
          "{water} e {key:acao}, com acao em forward, back, left, right, "
          "jump, sprint, crouch, interact, camera ou inventory. Confirme "
          "com Enter ou saia do campo.");
      changed |= numeric::SliderFloat("Fonte", &h.fontSize, 12, 48, "%.0f");
    }
    int anchor = int(h.anchor);
    if (ImGui::Combo("Ancora", &anchor,
                     "Topo esquerda\0Topo centro\0Topo direita\0Meio "
                     "esquerda\0Centro\0Meio direita\0Base esquerda\0Base "
                     "centro\0Base direita\0")) {
      h.anchor = engine::UiAnchor(anchor);
      changed = true;
    }
    float offset[]{h.offset.x, h.offset.y};
    if (numeric::drag<2>("Deslocamento", offset, 1, -2000, 2000, "%.0f",
                          ImGuiSliderFlags_AlwaysClamp)) {
      h.offset = {offset[0], offset[1]};
      changed = true;
    }
    changed |= numeric::SliderFloat("Largura", &h.size.x, 48, 1600, "%.0f");
    changed |= numeric::SliderFloat("Altura", &h.size.y, 20, 800, "%.0f");
    changed |= uiColor("Cor do elemento", h.color);
    ImGui::BeginDisabled(hudSelection_ == 0);
    if (ImGui::Button("Desenhar antes")) {
      std::swap(ui.hud[hudSelection_], ui.hud[hudSelection_ - 1]);
      --hudSelection_;
      changed = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(hudSelection_ == int(ui.hud.size()) - 1);
    if (ImGui::Button("Desenhar depois")) {
      std::swap(ui.hud[hudSelection_], ui.hud[hudSelection_ + 1]);
      ++hudSelection_;
      changed = true;
    }
    ImGui::EndDisabled();
    if (ImGui::Button("Remover elemento")) {
      ui.hud.erase(ui.hud.begin() + hudSelection_);
      changed = true;
    }
  }
  return changed;
}
} // namespace editor
