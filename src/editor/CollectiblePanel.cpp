#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneComponents.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>
namespace editor {
bool EditorApp::collectibleProperties(engine::SceneObject &object) {
  if (!object.collectible)
    return false;
  if (!ImGui::CollapsingHeader("Coletavel", ImGuiTreeNodeFlags_DefaultOpen))
    return false;
  ImGui::BeginChild("ColetavelObjeto", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  auto &c = *object.collectible;
  bool changed = ImGui::Checkbox("Coleta ativa", &c.enabled);
  char name[97]{};
  std::memcpy(name, c.name.data(), std::min(c.name.size(), sizeof(name) - 1));
  ImGui::TextUnformatted("Nome no inventario");
  ImGui::SetNextItemWidth(-1);
  if (ImGui::InputText("##NomeItem", name, sizeof(name)) && name[0] &&
      std::any_of(name, name + std::strlen(name),
                  [](char v) { return v != ' '; })) {
    c.name = name;
    changed = true;
  }
  ImGui::TextUnformatted("Tipo / icone");
  ImGui::SetNextItemWidth(-1);
  const char *types[]{"Reliquia / modulo", "Madeira", "Minerio", "Planta",
                      "Cristal"};
  int kind = int(c.kind);
  if (ImGui::Combo("##TipoItem", &kind, types, 5)) {
    c.kind = engine::ItemKind(kind);
    changed = true;
  }
  float color[]{c.color.r / 255.f, c.color.g / 255.f, c.color.b / 255.f};
  if (ImGui::ColorEdit3("Cor do icone", color, ImGuiColorEditFlags_NoInputs)) {
    c.color = ColorFromNormalized({color[0], color[1], color[2], 1});
    changed = true;
  }
  ImGui::SetNextItemWidth(-1);
  changed |= numeric::drag("##AlcanceColeta", &c.reach, .05f, .5f, 6,
                              "Alcance %.2f m", ImGuiSliderFlags_AlwaysClamp);
  ImGui::TextWrapped("Interagir coleta uma unidade e seus filhos visuais. O inventario tem 16 "
                     "slots. Alcance parte dos olhos; paredes bloqueiam. Cor e "
                     "tipo definem o icone, sem alterar o material do modelo.");
  ImGui::TextWrapped(
      "Se tambem houver Comportamento, a coleta tem prioridade no mesmo "
      "objeto. Sem empilhamento, descarte ou crafting nesta etapa.");
  for (const auto &error : engine::collectibleProblems(document_, object.id))
    ImGui::TextWrapped("%s", error.c_str());
  char definition[97]{};
  c.definition.copy(definition,sizeof(definition)-1);
  ImGui::TextUnformatted("Definicao do item");
  if (ImGui::InputTextWithHint("##DefinicaoItem","Ex.: chave_porto",definition,sizeof(definition))) {
    c.definition=definition;
    changed=true;
  }
  if (changed)
    object.collectibleOverride = true;
  if (ImGui::Button("Remover Coletavel")) {
    try {
      engine::removeComponent(document_, object.id,
                              engine::ComponentType::Collectible);
      changed = true;
    } catch (const std::exception &e) {
      notify(e.what(), MessageLevel::Error, "Coletavel");
    }
  }
  ImGui::EndChild();
  return changed;
}
void EditorApp::createCollectible() {
  try {
    auto next = document_;
    const auto folder = project_
                            ? project_->file.parent_path() / "Assets/Primitives"
                            : path_.parent_path() / "resources/primitives";
    engine::addBox(next, folder, false);
    auto &o = next.objects.back();
    o.name = "Item coletavel";
    o.position = {next.spawn.x + .65f, next.spawn.y + 1.4f,
                  next.spawn.z - 1.5f};
    o.scale = {.3f, .3f, .3f};
    o.collision = false;
    o.collectible.emplace();
    o.collectibleOverride = true;
    o.collectible->name = "Reliquia";
    engine::SceneMaterial material;
    material.id = engine::newSceneId();
    material.name = "Item dourado";
    material.values.color = o.collectible->color;
    o.materials = {{0, material.id, {}}};
    o.materialOverride = true;
    next.materials.push_back(material);
    const auto id = o.id;
    next.validate();
    renderer_.load(next);
    history(document_);
    document_ = std::move(next);
    selection_.setOnly(id);
    layout_.inspectorTab = 0;
    notify("Item criado. Escolha nome, tipo e alcance em Objeto > Componentes "
           "> Coletavel. Use F5 e as acoes Interagir e Inventario para testar.");
  } catch (const std::exception &e) {
    notify(e.what(), MessageLevel::Error, "Criar coletavel");
  }
}
} // namespace editor
