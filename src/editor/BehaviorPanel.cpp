#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneComponents.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>
namespace editor {
bool EditorApp::transitionProperties(engine::BehaviorAction &a) {
  ImGui::BeginChild("DestinoCena", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  bool changed = false;
  ImGui::TextUnformatted("Cena de destino");
  ImGui::SetNextItemWidth(-1);
  if (ImGui::BeginCombo("##CenaDestino",
                        a.scene.empty()
                            ? "Escolha uma cena salva"
                            : a.scene.filename().u8string().c_str())) {
    if (ImGui::Selectable("Sem destino", a.scene.empty())) {
      a.scene.clear();
      a.entry.clear();
      changed = true;
    }
    for (const auto *e : browser_.visible(".json", ResourceFilter::Scenes)) {
      if (e->kind != ResourceKind::Scene)
        continue;
      const auto file = browser_.root() / e->relative;
      if (ImGui::Selectable(e->relative.generic_u8string().c_str(),
                            a.scene == file)) {
        a.scene = file;
        a.entry.clear();
        changed = true;
      }
    }
    ImGui::EndCombo();
  }
  if (!a.scene.empty()) {
    try {
      std::error_code error;
      const auto stamp = std::filesystem::last_write_time(a.scene, error);
      if (error)
        throw std::runtime_error(
            "Cena de destino ausente. Selecione outro arquivo.");
      auto found = transitionPreviews_.find(a.scene);
      if (found == transitionPreviews_.end() || found->second.first != stamp) {
        auto data = engine::SceneDocument::load(a.scene);
        if (transitionPreviews_.size() >= 8)
          transitionPreviews_.clear();
        transitionPreviews_[a.scene] = {stamp, std::move(data)};
      }
      const auto &destination = transitionPreviews_.at(a.scene).second;
      std::string display =
          a.entry.empty() ? "Inicio padrao da cena" : "PONTO AUSENTE";
      for (const auto &o : destination.objects)
        if (o.entryPoint && o.id == a.entry)
          display = o.name;
      ImGui::TextUnformatted("Ponto de entrada");
      ImGui::SetNextItemWidth(-1);
      if (ImGui::BeginCombo("##EntradaDestino", display.c_str())) {
        if (ImGui::Selectable("Inicio padrao da cena", a.entry.empty())) {
          a.entry.clear();
          changed = true;
        }
        for (const auto &o : destination.objects)
          if (o.entryPoint) {
            ImGui::PushID(o.id.c_str());
            if (ImGui::Selectable(o.name.c_str(), a.entry == o.id)) {
              a.entry = o.id;
              changed = true;
            }
            ImGui::PopID();
          }
        ImGui::EndCombo();
      }
      engine::sceneArrival(destination, a.entry);
    } catch (const std::exception &e) {
      ImGui::TextWrapped("%s", e.what());
    }
  }
  ImGui::TextWrapped(
      "Salve o destino antes de seleciona-lo. Transicoes aceitam E ou entrada "
      "de gatilho e levam apenas o jogador.");
  ImGui::EndChild();
  return changed;
}
void EditorApp::createEntryPoint() {
  try {
    auto next = document_;
    engine::SceneObject o;
    o.id = engine::newSceneId();
    o.name = "Ponto de entrada";
    o.position = next.spawn;
    o.local = true;
    o.entryPoint = true;
    o.entryOverride = true;
    const auto id = o.id;
    next.objects.push_back(o);
    next.validate();
    history(document_);
    document_ = std::move(next);
    selection_.setOnly(id);
    layout_.inspectorTab = 0;
    notify("Ponto criado. Mova e gire a seta para definir onde e em qual "
           "direcao o jogador chega. Salve a cena.");
  } catch (const std::exception &e) {
    notify(e.what(), MessageLevel::Error, "Ponto de entrada");
  }
}
bool EditorApp::entryProperties(engine::SceneObject &o) {
  if (!o.entryPoint)
    return false;
  ImGui::SeparatorText("Ponto de entrada");
  ImGui::TextWrapped(
      "Origem = pes do jogador. A seta indica a direcao horizontal de chegada. "
      "Nome e apenas rotulo; os portais usam o ID.");
  ImGui::TextWrapped("ID: %s", o.id.c_str());
  if (ImGui::Button("Remover Ponto de entrada")) {
    try {
      engine::removeComponent(document_, o.id,
                              engine::ComponentType::EntryPoint);
      return true;
    } catch (const std::exception &e) {
      notify(e.what(), MessageLevel::Error, "Ponto de entrada");
    }
  }
  return false;
}
bool EditorApp::requiredItemProperties(std::string &id) {
  ImGui::BeginChild("RequisitoItem", {0, 0},
                    ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
  ImGui::TextUnformatted("Item exigido no inventario");
  ImGui::SetNextItemWidth(-1);
  bool changed = false;
  if (ImGui::BeginCombo("##ItemExigido", id.empty() ? "Nenhum" : id.c_str())) {
    if (ImGui::IsWindowAppearing()) {
      ruleItems_.clear();
      unreadableItemScenes_ = 0;
      const auto collect = [&](const engine::SceneDocument &scene) {
        for (const auto &o : scene.objects)
          if (o.collectible && !o.collectible->definition.empty())
            ruleItems_.emplace(o.collectible->definition, o.collectible->name);
      };
      collect(document_);
      for (const auto &entry : browser_.entries()) {
        if (entry.kind != ResourceKind::Scene) continue;
        const auto file = browser_.root() / entry.relative;
        std::error_code ec;
        if (std::filesystem::equivalent(file, path_, ec)) continue;
        try {
          collect(engine::SceneDocument::load(file));
        } catch (const std::exception &) {
          ++unreadableItemScenes_;
        }
      }
    }
    if (ImGui::Selectable("Nenhum", id.empty())) {
      changed = !id.empty();
      id.clear();
    }
    for (const auto &[key, name] : ruleItems_) {
      const auto label = name + " (" + key + ")";
      ImGui::PushID(key.c_str());
      if (ImGui::Selectable(label.c_str(), key == id)) {
        changed = key != id;
        id = key;
      }
      ImGui::PopID();
    }
    if (ruleItems_.empty()) ImGui::TextDisabled("Nenhuma definicao encontrada nas cenas.");
    if (!id.empty() && !ruleItems_.count(id))
      ImGui::TextWrapped("ID atual sem definicao localizada: %s", id.c_str());
    if (unreadableItemScenes_)
      ImGui::TextDisabled("Cenas que nao puderam ser lidas: %u", unreadableItemScenes_);
    ImGui::EndCombo();
  }
  ImGui::EndChild();
  return changed;
}
bool EditorApp::behaviorProperties(engine::SceneObject &object) {
  if (!object.behavior)
    return false;
  if (!ImGui::CollapsingHeader("Comportamento", ImGuiTreeNodeFlags_DefaultOpen))
    return false;
  ImGui::BeginChild("ComportamentoObjeto", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  auto &b = *object.behavior;
  bool changed = false;
  changed |= ImGui::Checkbox("Comportamento ativo", &b.enabled);
  changed |= ImGui::Checkbox("Permitir interacao", &b.interactable);
  char text[97]{};
  std::memcpy(text, b.prompt.data(),
              std::min(b.prompt.size(), sizeof(text) - 1));
  ImGui::SetNextItemWidth(-1);
  if (ImGui::InputTextWithHint("##TextoInteracao", "Texto da interacao", text,
                               sizeof(text))) {
    b.prompt = text;
    changed = true;
  }
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip(
        "Texto exibido ao olhar para o objeto, dentro do alcance.");
  ImGui::SetNextItemWidth(-1);
  changed |= numeric::drag("##AlcanceInteracao", &b.reach, .05f, .5f, 6,
                              "Alcance %.2f m", ImGuiSliderFlags_AlwaysClamp);
  ImGui::SetNextItemWidth(-1);
  changed |= numeric::drag("##IntervaloEventos", &b.cooldown, .05f, 0, 60,
                              "Intervalo %.2f s", ImGuiSliderFlags_AlwaysClamp);
  changed |= ImGui::Checkbox("Estado inicial ligado", &b.initialState);
  changed |= ImGui::Checkbox("Executar uma unica vez", &b.once);
  changed |= ImGui::Checkbox("Apenas o jogador ativa", &b.playerOnly);
  ImGui::TextWrapped(
      "Cada evento verifica o estado deste objeto antes das acoes. Estado e "
      "intervalo sao temporarios; Testar/Reiniciar restaura o inicio.");
  int removeRule = -1;
  for (std::size_t i = 0; i < b.rules.size(); ++i) {
    auto &r = b.rules[i];
    ImGui::PushID(int(i));
    const std::string title = "Regra " + std::to_string(i + 1) + " | " +
                              engine::behaviorEventName(r.event);
    if (ImGui::TreeNodeEx("##Regra", ImGuiTreeNodeFlags_DefaultOpen, "%s",
                          title.c_str())) {
      changed |= ImGui::Checkbox("Regra ativa", &r.enabled);
      int event = int(r.event), condition = int(r.condition);
      ImGui::TextUnformatted("Quando");
      ImGui::SetNextItemWidth(-1);
      if (ImGui::Combo("##Evento", &event,
                       "Interagir\0Entrar no gatilho\0Sair do gatilho\0")) {
        r.event = engine::BehaviorEvent(event);
        changed = true;
      }
      ImGui::TextUnformatted("Condicao");
      ImGui::SetNextItemWidth(-1);
      if (ImGui::Combo("##Condicao", &condition,
                       "Sempre\0Se estado estiver ligado\0Se estado estiver "
                       "desligado\0")) {
        r.condition = engine::BehaviorCondition(condition);
        changed = true;
      }
      changed |= requiredItemProperties(r.requiredItem);
      int removeAction = -1;
      for (std::size_t j = 0; j < r.actions.size(); ++j) {
        auto &a = r.actions[j];
        ImGui::PushID(int(j));
        ImGui::SeparatorText(("Acao " + std::to_string(j + 1)).c_str());
        int type = int(a.type);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo(
                "##Acao", &type,
                "Alternar luz\0Acender luz\0Apagar luz\0Tocar som\0Parar "
                "som\0Alternar estado\0Ligar estado\0Desligar estado\0Trocar "
                "cena\0")) {
          a.type = engine::BehaviorActionType(type);
          if (a.type == engine::BehaviorActionType::ChangeScene)
            a.target.clear();
          else {
            a.scene.clear();
            a.entry.clear();
          }
          changed = true;
        }
        if (a.type == engine::BehaviorActionType::ChangeScene)
          changed |= transitionProperties(a);
        else {
          std::string name = a.target.empty() ? "Este objeto" : "ALVO AUSENTE";
          for (const auto &o : document_.objects)
            if (o.id == a.target)
              name = o.name;
          ImGui::TextUnformatted("Objeto afetado");
      ImGui::SetNextItemWidth(-1);
          if (ImGui::BeginCombo("##Alvo", name.c_str())) {
            if (ImGui::Selectable("Este objeto", a.target.empty())) {
              a.target.clear();
              changed = true;
            }
            for (const auto &o : document_.objects) {
              ImGui::PushID(o.id.c_str());
              if (ImGui::Selectable(o.name.c_str(), a.target == o.id)) {
                a.target = o.id;
                changed = true;
              }
              if (ImGui::IsItemHovered())
                ImGui::SetTooltip("ID: %s", o.id.c_str());
              ImGui::PopID();
            }
            ImGui::EndCombo();
          }
        }
        if (ImGui::SmallButton("Remover acao"))
          removeAction = int(j);
        ImGui::PopID();
      }
      if (removeAction >= 0) {
        r.actions.erase(r.actions.begin() + removeAction);
        changed = true;
      }
      ImGui::BeginDisabled(r.actions.size() >= 8);
      if (ImGui::Button("Adicionar acao")) {
        r.actions.push_back({engine::BehaviorActionType::ToggleState, {}});
        changed = true;
      }
      ImGui::EndDisabled();
      if (ImGui::SmallButton("Remover regra"))
        removeRule = int(i);
      ImGui::TreePop();
    }
    ImGui::PopID();
  }
  if (removeRule >= 0) {
    b.rules.erase(b.rules.begin() + removeRule);
    changed = true;
  }
  ImGui::BeginDisabled(b.rules.size() >= 8);
  if (ImGui::Button("Adicionar regra")) {
    engine::BehaviorRule r;
    r.actions.push_back({object.pointLight
                             ? engine::BehaviorActionType::ToggleLight
                             : engine::BehaviorActionType::ToggleState,
                         {}});
    b.rules.push_back(r);
    changed = true;
  }
  ImGui::EndDisabled();
  const auto problems = engine::behaviorProblems(document_, object.id);
  for (const auto &p : problems) {
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(245, 183, 111, 255));
    ImGui::TextWrapped("%s", p.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::TextWrapped(
      "Gatilhos exigem Colisao ativa > Gatilho. Alvos usam IDs: renomear nao "
      "quebra vinculos. F6 mostra eventos durante o teste.");
  if (changed)
    object.behaviorOverride = true;
  if (ImGui::Button("Remover Comportamento")) {
    try {
      engine::removeComponent(document_, object.id,
                              engine::ComponentType::Behavior);
      changed = true;
    } catch (const std::exception &e) {
      notify(e.what(), MessageLevel::Error, "Comportamento");
    }
  }
  ImGui::EndChild();
  return changed;
}
void EditorApp::createBehaviorExample() {
  try {
    auto next = document_;
    const auto folder = project_
                            ? project_->file.parent_path() / "Assets/Primitives"
                            : path_.parent_path() / "resources/primitives";
    engine::addBox(next, folder, false);
    auto &button = next.objects.back();
    button.name = "Interruptor | E";
    button.position = {next.spawn.x, next.spawn.y + 1.2f, next.spawn.z - 2};
    button.scale = {.65f, .65f, .4f};
    button.behavior.emplace();
    button.behaviorOverride = true;
    button.behavior->prompt = "Alternar iluminacao";
    const auto source = button.id;
    engine::SceneObject light;
    light.id = engine::newSceneId();
    light.name = "Luz do mecanismo";
    light.position = {next.spawn.x + 1, next.spawn.y + 2, next.spawn.z - 3};
    light.pointLight.emplace();
    light.lightOverride = true;
    light.local = true;
    light.pointLight->intensity = 8;
    light.pointLight->range = 9;
    button.behavior->rules.push_back(
        {true,
         engine::BehaviorEvent::Interact,
         engine::BehaviorCondition::Always,
         {{engine::BehaviorActionType::ToggleLight, light.id},
          {engine::BehaviorActionType::ToggleState, {}}}});
    next.objects.push_back(light);
    engine::preflightBehaviors(next);
    next.validate();
    renderer_.load(next);
    history(document_);
    document_ = std::move(next);
    selection_.setOnly(source);
    layout_.inspectorTab = 0;
    notify("Mecanismo criado a frente do inicio. Testar: aproxime, mire e "
           "use Interagir. F6: eventos. Salve a cena para exportar.");
  } catch (const std::exception &e) {
    notify(e.what(), MessageLevel::Error, "Exemplo de mecanismo");
  }
}
} // namespace editor
