#include "engine/GameInterface.hpp"
#include "engine/GameControls.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <stdexcept>
namespace engine {
namespace {
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
void label(const std::string &value, std::size_t limit, bool empty = false) {
  check((empty || !value.empty()) && value.size() <= limit,
        "Texto da interface vazio ou longo demais.");
  for (unsigned char c : value)
    check(c >= 32 && c != 127,
          "A interface aceita textos de uma linha sem caracteres de controle.");
}
void validateWidget(const UiWidgetLayout &w) {
  check(int(w.anchor) >= 0 && int(w.anchor) <= 8 &&
            std::isfinite(w.offset.x) && std::isfinite(w.offset.y) &&
            std::abs(w.offset.x) <= 2000 && std::abs(w.offset.y) <= 2000 &&
            std::isfinite(w.size.x) && std::isfinite(w.size.y) &&
            w.size.x >= 24 && w.size.x <= 2400 &&
            w.size.y >= 16 && w.size.y <= 1800,
        "Dimensao ou posicao de widget invalida.");
}
const std::set<std::string> tokens{"scene",  "used",   "capacity", "free",
                                   "volume", "camera", "water"};
bool validToken(const std::string &token) {
  if (tokens.count(token))
    return true;
  if (token.rfind("key:", 0) == 0) {
    Action action;
    return actionById(token.substr(4), action);
  }
  return false;
}
} // namespace
const GameInterface &defaultInterface() {
  static const GameInterface value;
  return value;
}
void validateHudText(const std::string &text) {
  label(text, 256, true);
  for (std::size_t i = 0; i < text.size(); ++i) {
    check(text[i] != '}', "Chave sem abertura no texto do HUD.");
    if (text[i] != '{')
      continue;
    const auto end = text.find('}', i);
    check(end != std::string::npos &&
              validToken(text.substr(i + 1, end - i - 1)),
          "Vinculo desconhecido no HUD. Use scene, used, capacity, free, "
          "volume, camera, water ou key:acao (forward, back, left, right, "
          "jump, sprint, crouch, interact, camera, inventory).");
    i = end;
  }
}
void validateInterface(const GameInterface &ui) {
  check(std::isfinite(ui.scale) && ui.scale >= .75f && ui.scale <= 1.5f,
        "Escala da interface deve estar entre 0,75 e 1,50.");
  label(ui.menuTitle, 80);
  label(ui.inventoryTitle, 80);
  const auto &m=ui.menuLayout;
  for(const auto *w:{&m.panel,&m.title,&m.subtitle,&m.actions,&m.info,&m.footer}) validateWidget(*w);
  check(std::isfinite(m.actionGap) && m.actionGap>=0 && m.actionGap<=48,
        "Espacamento dos botoes do menu invalido.");
  const auto &v=ui.inventoryLayout;
  for(const auto *w:{&v.panel,&v.title,&v.grid,&v.details,&v.instructions,&v.footer}) validateWidget(*w);
  check(std::isfinite(v.slotGap) && v.slotGap>=0 && v.slotGap<=48,
        "Espacamento dos slots invalido.");
  // Keep essential actions reachable exactly once, regardless of labels/order.
  std::set<int> actions;
  for (const auto &b : ui.menu) {
    check(int(b.action) >= 0 && int(b.action) < 6 &&
              actions.insert(int(b.action)).second,
          "Menu deve conter cada uma das seis acoes uma unica vez.");
    label(b.label, 80);
  }
  check(ui.hud.size() <= 32, "Limite de 32 elementos no HUD.");
  std::set<std::string> ids;
  for (const auto &h : ui.hud) {
    label(h.id, 80);
    check(ids.insert(h.id).second, "Identificador repetido no HUD.");
    check(int(h.kind) >= 0 && int(h.kind) <= 1 && int(h.anchor) >= 0 &&
              int(h.anchor) <= 8,
          "Tipo ou ancora de HUD invalida.");
    check(std::isfinite(h.offset.x) && std::isfinite(h.offset.y) &&
              std::abs(h.offset.x) <= 2000 && std::abs(h.offset.y) <= 2000,
          "Posicao do HUD invalida.");
    check(std::isfinite(h.size.x) && std::isfinite(h.size.y) &&
              h.size.x >= 48 && h.size.x <= 1600 && h.size.y >= 20 &&
              h.size.y <= 800,
          "Dimensoes do HUD invalidas.");
    check(std::isfinite(h.fontSize) && h.fontSize >= 12 && h.fontSize <= 48,
          "Fonte do HUD deve estar entre 12 e 48.");
    validateHudText(h.text);
  }
  validateUiCanvas(ui.screens);
}
void validateUiCanvas(const std::vector<UiCanvasScreen> &screens) {
  check(screens.size() <= 32, "Limite de 32 telas autorais.");
  std::set<std::string> screenIds;
  for(const auto &screen:screens){label(screen.id,80);check(screenIds.insert(screen.id).second,"Identificador de tela repetido.");}
  for (const auto &screen : screens) {
    label(screen.name, 80);
    check(int(screen.trigger) >= 0 &&
              int(screen.trigger) <= 3 && screen.elements.size() <= 128,
          "Tela repetida, gatilho invalido ou acima de 128 elementos.");
    std::set<std::string> elementIds;
    for (const auto &element : screen.elements) {
      label(element.id, 80);
      label(element.name, 80);
      label(element.text, 256, true);
      check(elementIds.insert(element.id).second &&
                int(element.kind) >= 0 && int(element.kind) <= 4 &&
                int(element.action) >= 0 && int(element.action) <= 4 &&
                element.slotIndex >= -1 && element.slotIndex <= 255,
            "Elemento de interface invalido ou identificador duplicado.");
      validateWidget(element.layout);
      label(element.target,80,true);
      if (element.action == UiAction::OpenScreen)
        check(!element.target.empty() && screenIds.count(element.target),
              "A tela de destino da acao deve existir antes da tela atual.");
    }
  }
}
std::string resolveHudText(const std::string &text, const HudData &d,
                           const GameControls &controls) {
  validateHudText(text);
  const std::map<std::string, std::string> values{
      {"scene", d.scene},
      {"used", std::to_string(d.used)},
      {"capacity", std::to_string(d.capacity)},
      {"free", std::to_string(std::max(0, d.capacity - d.used))},
      {"volume", std::to_string(d.volume)},
      {"camera", d.camera},
      {"water", d.water}};
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '{') {
      out += text[i];
      continue;
    }
    const auto end = text.find('}', i);
    const std::string token = text.substr(i + 1, end - i - 1);
    if (token.rfind("key:", 0) == 0) {
      Action action;
      if (actionById(token.substr(4), action))
        out += bindingLabel(controls.key(action));
    } else {
      out += values.at(token);
    }
    i = end;
  }
  return out;
}
float interfaceScale(Vector2 viewport, Vector2 design, float requested) {
  return std::max(.05f, std::min({requested, viewport.x / design.x,
                                  viewport.y / design.y}));
}
Rectangle hudBounds(const HudElement &h, Vector2 viewport, float scale) {
  const float margin = 8, w = std::max(0.f, viewport.x - 2 * margin),
              height = std::max(0.f, viewport.y - 2 * margin);
  Rectangle r{0, 0, std::min(w, h.size.x * scale),
              std::min(height, std::max(h.kind == HudKind::Text ? 14.f : 0.f,
                                        h.size.y * scale))};
  const float ax = float(int(h.anchor) % 3) * .5f,
              ay = float(int(h.anchor) / 3) * .5f;
  r.x = std::clamp(margin + (w - r.width) * ax + h.offset.x * scale, margin,
                   margin + w - r.width);
  r.y = std::clamp(margin + (height - r.height) * ay + h.offset.y * scale,
                   margin, margin + height - r.height);
  return r;
}
Rectangle uiWidgetBounds(const UiWidgetLayout &w, Vector2 parentSize) {
  const float ax=float(int(w.anchor)%3)*.5f, ay=float(int(w.anchor)/3)*.5f;
  return {std::floor((parentSize.x-w.size.x)*ax+w.offset.x),
          std::floor((parentSize.y-w.size.y)*ay+w.offset.y),
          w.size.x,w.size.y};
}
Rectangle uiWidgetViewportBounds(const UiWidgetLayout &w,Vector2 viewport,Vector2 design){
  const float scale=std::max(.01f,std::min(viewport.x/design.x,viewport.y/design.y));
  const auto logical=uiWidgetBounds(w,design);
  const float x=(viewport.x-design.x*scale)*.5f,y=(viewport.y-design.y*scale)*.5f;
  return {x+logical.x*scale,y+logical.y*scale,logical.width*scale,logical.height*scale};
}
} // namespace engine
