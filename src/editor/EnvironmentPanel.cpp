#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneEnvironment.hpp"
#include "imgui.h"
namespace editor {
void EditorApp::addEnvironment(bool rock) {
  try {
    if (!project_)
      throw std::runtime_error(
          "Abra um projeto para adicionar modelos de ambiente.");
    const auto before = document_;
    auto library = engine::AssetLibrary::open(project_->file.parent_path());
    const auto imported = library.importModel(
        engine::environmentTemplate(rock),
        [&](const auto &p) { return renderer_.inspect(p); });
    auto candidate = document_;
    const auto id = engine::addLibraryModel(candidate, imported.model);
    auto &o = candidate.objects.back();
    o.name = rock ? "Rocha" : "Arvore";
    const Ray ray{{document_.spawn.x + (rock ? 2.f : -2.f),
                   document_.spawn.y + 1000, document_.spawn.z - 2},
                  {0, -1, 0}};
    const auto hit = renderer_.raycast(document_, ray, true);
    o.position = {ray.position.x,
                  (hit.hit ? hit.point.y : 0) - imported.model.bounds.min.y,
                  ray.position.z};
    o.collision = true;
    o.boxCollider.shape = engine::ColliderShape::StaticMesh;
    if (!rock) {
      o.boxCollider.shape = engine::ColliderShape::OrientedBox;
      o.boxCollider.fitModel = false;
      o.boxCollider.center = {0, 1.05f, 0};
      o.boxCollider.size = {.32f, 2.3f, .32f};
    }
    candidate.validate();
    renderer_.load(candidate);
    history(before);
    document_ = std::move(candidate);
    selection_.setOnly(id);
    browserRefresh_ = true;
    notify(
        rock
            ? "Rocha adicionada e apoiada. Use os controles 3D para posicionar."
            : "Arvore adicionada; a colisao usa apenas o tronco. Modelos podem "
              "ser duplicados ou virar prefabs.");
  } catch (const std::exception &e) {
    notify(e.what(), MessageLevel::Error, "Ambiente natural");
  }
}
bool EditorApp::environmentProperties() {
  bool changed = false;
  if (ImGui::CollapsingHeader("Agua e margem")) {
    ImGui::BeginChild("AguaCena", {0, 0},
                      ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysAutoResize);
    if (!document_.water) {
      ImGui::TextWrapped(
          "Uma area de agua por cena, compartilhada por desenho e locomocao. "
          "Rebaixe o terreno para criar a margem e o fundo.");
      if (ImGui::Button("Adicionar agua")) {
        document_.water.emplace();
        changed = true;
      }
    } else {
      auto &w = *document_.water;
      auto &s = w.surface;
      changed |= ImGui::Checkbox("Agua ativa", &w.enabled);
      const auto scalar = [&](const char *label, const char *id, float &value,
                              float a, float b) {
        ImGui::TextWrapped("%s", label);
        ImGui::SetNextItemWidth(-1);
        return numeric::drag(id, &value, .02f, a, b, "%.2f",
                                ImGuiSliderFlags_AlwaysClamp);
      };
      changed |=
          scalar("Nivel da agua (m)", "##NivelAgua", s.level, -10000, 10000);
      ImGui::TextUnformatted("Centro X/Z (m)");
      ImGui::SetNextItemWidth(-1);
      changed |= numeric::drag<2>("##CentroAgua", &s.center.x, .1f, -10000,
                                   10000, "%.2f", ImGuiSliderFlags_AlwaysClamp);
      ImGui::TextUnformatted("Tamanho X/Z (m)");
      ImGui::SetNextItemWidth(-1);
      changed |= numeric::drag<2>("##TamanhoAgua", &s.size.x, .1f, 1, 2048,
                                   "%.2f", ImGuiSliderFlags_AlwaysClamp);
      const auto color = [&](const char *label, Color &c) {
        float v[]{c.r / 255.f, c.g / 255.f, c.b / 255.f};
        ImGui::TextUnformatted(label);
        ImGui::SetNextItemWidth(-1);
        const std::string id=std::string("##")+label;
        if (!ImGui::ColorEdit3(id.c_str(), v))
          return false;
        c = {static_cast<unsigned char>(v[0] * 255),
             static_cast<unsigned char>(v[1] * 255),
             static_cast<unsigned char>(v[2] * 255), 255};
        return true;
      };
      changed |= color("Cor rasa", w.shallow);
      changed |= color("Cor profunda", w.deep);
      changed |= scalar("Opacidade", "##OpacidadeAgua", w.opacity, .1f, 1);
      changed |= scalar("Ondulacao visual", "##OndasAgua", w.waves, 0, 3);
      changed |=
          scalar("Velocidade das ondas", "##RitmoAgua", w.waveSpeed, 0, 4);
      changed |= scalar("Espuma da margem", "##EspumaAgua", w.foam, 0, 1);
      if (ImGui::TreeNode("Locomocao na agua")) {
        changed |= scalar("Profundidade dos pes ao flutuar (m)",
                          "##FlutuarAgua", s.floatDepth, .8f, 1.3f);
        changed |=
            scalar("Caminhada rasa (m/s)", "##RasoAgua", s.wadeSpeed, .25f, 10);
        if(scalar("Natacao (m/s)", "##NadarAgua", s.swimSpeed, .25f, 10)) {
          if(s.fastSwimSpeed<s.swimSpeed)s.fastSwimSpeed=s.swimSpeed;
          changed=true;
        }
        changed |= scalar("Natacao rapida (m/s)", "##RapidoAgua",
                          s.fastSwimSpeed, s.swimSpeed, 15);
        ImGui::TreePop();
      }
      ImGui::TextWrapped(
          "Use o movimento para nadar, Correr para acelerar e Pular para subir. Ondas "
          "sao visuais. Corpos dinamicos ainda afundam. A agua nao bloqueia "
          "selecao, Apoiar ou pintura do terreno.");
      if (ImGui::Button("Remover agua")) {
        document_.water.reset();
        changed = true;
      }
    }
    ImGui::EndChild();
  }
  if (ImGui::CollapsingHeader("Ambiente natural")) {
    ImGui::BeginChild("AmbienteNatural", {0, 0},
                      ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysAutoResize);
    ImGui::TextWrapped(
        "Arvores e rochas arredondadas como modelos editaveis. Sao copiadas "
        "para o projeto e apoiadas perto do inicio do jogador.");
    ImGui::BeginDisabled(!project_);
    if (ImGui::Button("Adicionar arvore"))
      addEnvironment(false);
    if (ImGui::Button("Adicionar rocha"))
      addEnvironment(true);
    ImGui::EndDisabled();
    ImGui::TextWrapped(
        "Use M/R/E, duplicacao, materiais e prefabs para compor o ambiente. "
        "Sem distribuicao automatica ou crescimento de vegetacao.");
    ImGui::EndChild();
  }
  return changed;
}
} // namespace editor
