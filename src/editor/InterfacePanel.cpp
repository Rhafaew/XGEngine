#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>
namespace editor {
namespace {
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
  ImGui::TextWrapped("Crie telas e elementos para qualquer gênero de jogo. A tela começa vazia e cada componente é configurado aqui.");
  hudLayoutEditor();
  if (!document_.interface) return false;
  auto &ui = *document_.interface;
  bool changed = false;
  if (ImGui::CollapsingHeader("Estilo global",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    changed |= ImGui::Checkbox("Prévia da interface na visão 3D", &interfacePreview_);
    changed |= numeric::SliderFloat("Escala", &ui.scale, .75f, 1.5f, "%.2f");
    ImGui::TextWrapped("Cores e escala base usadas pelos componentes da interface.");
    changed |= uiColor("Texto", ui.text);
    changed |= uiColor("Texto secundario", ui.muted);
    changed |= uiColor("Destaque", ui.accent);
    changed |= uiColor("Fundo dos paineis", ui.panel);
    changed |= uiColor("Fundo de pausa", ui.overlay);
    changed |= ImGui::Checkbox("Mostrar mira", &ui.crosshair);
  }
  return changed;
}
} // namespace editor
