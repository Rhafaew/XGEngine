#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "imgui.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
namespace editor {
bool EditorApp::terrainProperties() {
  if (!ImGui::CollapsingHeader("Terreno editavel"))
    return false;
  ImGui::BeginChild("FerramentasTerreno", {0, 0},
                    ImGuiChildFlags_AutoResizeY |
                        ImGuiChildFlags_AlwaysAutoResize);
  bool changed = false;
  if (!document_.terrain) {
    ImGui::TextWrapped("Uma grade de alturas por cena, com colisao e pintura "
                       "de cores. Crie sem um piso sobreposto.");
    ImGui::SetNextItemWidth(-1);
    numeric::SliderInt("##CelulasTerreno", &terrainCells_, 4, 128,
                     "%d celulas por eixo");
    ImGui::SetNextItemWidth(-1);
    numeric::SliderFloat("##EspacamentoTerreno", &terrainSpacing_, .25f, 4,
                       "%.2f m por celula");
    ImGui::Text("Tamanho: %.1f x %.1f m", terrainCells_ * terrainSpacing_,
                terrainCells_ * terrainSpacing_);
    if (ImGui::Button("Criar terreno")) {
      document_.terrain =
          engine::SceneTerrain::flat(terrainCells_, terrainSpacing_);
      terrainMode_ = true;
      changed = true;
    }
  } else {
    auto &t = *document_.terrain;
    ImGui::Text("%d x %d celulas | %.2f m | %.1f m por eixo", t.cells, t.cells,
                t.spacing, t.cells * t.spacing);
    ImGui::TextUnformatted("Origem do terreno (m)");
    ImGui::SetNextItemWidth(-1);
    changed |= numeric::drag<3>("##OrigemTerreno", &t.origin.x, .05f, -10000,
                                 10000, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::Checkbox("Editar com pincel", &terrainMode_);
    if (terrainMode_) {
      ImGui::SetNextItemWidth(-1);
      ImGui::Combo("##PincelTerreno", &terrainBrush_,
                   "Elevar\0Abaixar\0Suavizar\0Pintar\0");
      ImGui::TextUnformatted("Raio (m)");
      ImGui::SetNextItemWidth(-1);
      numeric::SliderFloat("##RaioTerreno", &terrainRadius_, .25f, 16, "%.2f m");
      ImGui::TextUnformatted(terrainBrush_ < 2 ? "Intensidade (m/s)"
                                               : "Intensidade (1/s)");
      ImGui::SetNextItemWidth(-1);
      numeric::SliderFloat("##ForcaTerreno", &terrainStrength_, .1f, 10, "%.2f");
      if (terrainBrush_ == 3) {
        ImGui::ColorEdit3("Cor da superficie", terrainPaint_.data());
        const auto preset = [&](const char *label, Color c) {
          if (ImGui::Button(label))
            terrainPaint_ = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
        };
        preset("Grama", {100, 128, 73, 255});
        ImGui::SameLine();
        preset("Terra", {125, 91, 61, 255});
        preset("Areia", {198, 181, 128, 255});
        ImGui::SameLine();
        preset("Rocha", {123, 128, 126, 255});
      }
      ImGui::TextWrapped(
          "Arraste com botao esquerdo no terreno. Esc cancela o gesto; Ctrl+Z "
          "desfaz. Meio/Shift+Meio/scroll continuam navegando. Desligue o "
          "pincel para selecionar objetos.");
    }
    ImGui::TextWrapped(
        "Alturas: -100 a 100 m em relacao a origem. Pintura mistura cores por "
        "vertice; nao inclui texturas de camadas nesta entrega.");
    if (ImGui::Button("Remover terreno")) {
      document_.terrain.reset();
      terrainMode_ = false;
      changed = true;
    }
  }
  ImGui::EndChild();
  return changed;
}
void EditorApp::finishTerrainStroke(bool cancel) {
  if (!terrainBefore_)
    return;
  if (cancel) {
    document_ = std::move(*terrainBefore_);
    dirty_ = terrainDirtyBefore_;
  } else
    history(*terrainBefore_);
  terrainBefore_.reset();
  notify(cancel ? "Pincel cancelado; terreno restaurado."
                : "Terreno alterado. Ctrl+Z desfaz o gesto completo.");
}
void EditorApp::updateTerrainBrush(float dt, Ray ray, bool allowed) {
  terrainHit_.reset();
  if (!terrainMode_ || !document_.terrain || simulation_.active() || modelDrag_ ||
      transformDrag_.active())
    return;
  if (allowed) {
    const auto hit = document_.terrain->raycast(ray);
    // Objects in front occlude the terrain; never sculpt through them.
    const auto visible = renderer_.raycast(document_, ray, true);
    if (hit.hit && (!visible.hit || hit.distance <= visible.distance + .01f))
      terrainHit_ = hit.point;
  }
  if (!terrainHit_ ||
      (!terrainBefore_ && !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) ||
      !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    return;
  auto candidate = *document_.terrain;
  const Color paint{static_cast<unsigned char>(terrainPaint_[0] * 255),
                    static_cast<unsigned char>(terrainPaint_[1] * 255),
                    static_cast<unsigned char>(terrainPaint_[2] * 255), 255};
  if (engine::brushTerrain(candidate, *terrainHit_,
                           static_cast<engine::TerrainBrush>(terrainBrush_),
                           terrainRadius_, terrainStrength_,
                           std::clamp(dt, 0.f, .1f), paint)) {
    if (!terrainBefore_) {
      terrainBefore_ = document_;
      terrainDirtyBefore_ = dirty_;
    }
    document_.terrain = std::move(candidate);
    dirty_ = true;
  }
}
void EditorApp::drawTerrainBrush() const {
  if (!terrainHit_ || !document_.terrain)
    return;
  const auto &t = *document_.terrain;
  const auto point = [&](int i) -> std::optional<Vector3> {
    const float angle = i * 2 * PI / 48;
    Vector3 p{terrainHit_->x + std::cos(angle) * terrainRadius_,
              terrainHit_->y + .04f,
              terrainHit_->z + std::sin(angle) * terrainRadius_};
    const float gx = (p.x - t.origin.x) / t.spacing,
                gz = (p.z - t.origin.z) / t.spacing;
    if (gx >= 0 && gz >= 0 && gx <= t.cells && gz <= t.cells) {
      const int x = std::min(int(gx),t.cells-1), z = std::min(int(gz),t.cells-1);
      const float u = gx - x, v = gz - z;
      const float a = t.vertex(x, z).y, b = t.vertex(x + 1, z).y,
                  c = t.vertex(x, z + 1).y, d = t.vertex(x + 1, z + 1).y;
      p.y = (u + v <= 1 ? a + (b - a) * u + (c - a) * v
                        : d + (c - d) * (1 - u) + (b - d) * (1 - v)) +
            .04f;
    } else return {};
    return p;
  };
  const Color colors[]{LIME, ORANGE, SKYBLUE, ColorFromNormalized({terrainPaint_[0],terrainPaint_[1],terrainPaint_[2],1})};
  const auto color = colors[terrainBrush_];
  for (int i = 0; i < 48; ++i) {
    const auto a=point(i), b=point(i+1);
    if (a && b) DrawLine3D(*a,*b,color);
  }
  // Mark only the grid samples that this brush can actually affect.
  const auto &hit=*terrainHit_;
  const float half=std::min(.075f,t.spacing*.12f);
  for (int z=std::max(0,int((hit.z-terrainRadius_-t.origin.z)/t.spacing)); z<=t.cells && t.origin.z+z*t.spacing<=hit.z+terrainRadius_; ++z) {
    for (int x=std::max(0,int((hit.x-terrainRadius_-t.origin.x)/t.spacing)); x<=t.cells && t.origin.x+x*t.spacing<=hit.x+terrainRadius_; ++x) {
      auto p=t.vertex(x,z);
      const float w=engine::terrainBrushWeight(p,hit,terrainRadius_);
      if (w<=0) continue;
      p.y+=.035f;
      const float d=half*(.25f+.75f*w);
      DrawLine3D({p.x-d,p.y,p.z},{p.x+d,p.y,p.z},color);
      DrawLine3D({p.x,p.y,p.z-d},{p.x,p.y,p.z+d},color);
    }
  }
  DrawSphere(Vector3Add(hit,{0,.04f,0}),.045f,color);
  if (document_.water && document_.water->enabled && document_.water->surface.contains(hit)) {
    const float level=document_.water->surface.level;
    if (level>hit.y) {
      const Vector3 surface{hit.x,level+.02f,hit.z};
      DrawLine3D(hit,surface,SKYBLUE);
      DrawSphere(surface,.055f,SKYBLUE);
    }
  }
}
} // namespace editor
