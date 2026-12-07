#pragma once
// Private scene-format implementation.
#include "engine/GameInterface.hpp"
#include <nlohmann/json.hpp>
namespace engine {
inline nlohmann::json interfaceJson(const GameInterface &ui) {
  const auto color = [](Color c) {
    return nlohmann::json::array({c.r, c.g, c.b, c.a});
  };
  nlohmann::json menu = nlohmann::json::array(), hud = menu;
  for (const auto &b : ui.menu)
    menu.push_back({{"action", int(b.action)}, {"label", b.label}});
  for (const auto &h : ui.hud)
    hud.push_back({{"id", h.id},
                   {"text", h.text},
                   {"kind", int(h.kind)},
                   {"anchor", int(h.anchor)},
                   {"offset", {h.offset.x, h.offset.y}},
                   {"size", {h.size.x, h.size.y}},
                   {"font_size", h.fontSize},
                   {"color", color(h.color)},
                   {"visible", h.visible}});
  const auto widget=[](const UiWidgetLayout &w){return nlohmann::json{
      {"anchor",int(w.anchor)},{"offset",{w.offset.x,w.offset.y}},
      {"size",{w.size.x,w.size.y}}};};
  const auto menuLayout=nlohmann::json{
      {"panel",widget(ui.menuLayout.panel)},{"title",widget(ui.menuLayout.title)},
      {"subtitle",widget(ui.menuLayout.subtitle)},{"actions",widget(ui.menuLayout.actions)},
      {"info",widget(ui.menuLayout.info)},{"footer",widget(ui.menuLayout.footer)},
      {"action_gap",ui.menuLayout.actionGap}};
  const auto inventoryLayout=nlohmann::json{
      {"panel",widget(ui.inventoryLayout.panel)},{"title",widget(ui.inventoryLayout.title)},
      {"grid",widget(ui.inventoryLayout.grid)},{"details",widget(ui.inventoryLayout.details)},
      {"instructions",widget(ui.inventoryLayout.instructions)},{"footer",widget(ui.inventoryLayout.footer)},
      {"slot_gap",ui.inventoryLayout.slotGap}};
  nlohmann::json screens=nlohmann::json::array();
  for(const auto &screen:ui.screens){
    nlohmann::json elements=nlohmann::json::array();
    for(const auto &e:screen.elements)elements.push_back({
      {"id",e.id},{"name",e.name},{"text",e.text},{"kind",int(e.kind)},
      {"layout",widget(e.layout)},{"action",int(e.action)},
      {"target",e.target},{"slot_index",e.slotIndex},
      {"fill",color(e.fill)},{"color",color(e.color)},{"visible",e.visible}});
    screens.push_back({{"id",screen.id},{"name",screen.name},
      {"trigger",int(screen.trigger)},{"background",color(screen.background)},
      {"elements",elements}});
  }
  return {{"scale", ui.scale},
          {"text", color(ui.text)},
          {"muted", color(ui.muted)},
          {"accent", color(ui.accent)},
          {"panel", color(ui.panel)},
          {"overlay", color(ui.overlay)},
          {"menu_title", ui.menuTitle},
          {"inventory_title", ui.inventoryTitle},
          {"menu_layout",menuLayout},{"inventory_layout",inventoryLayout},
          {"screens",screens},
          {"crosshair", ui.crosshair},
          {"interaction", ui.interaction},
          {"notifications", ui.notifications},
          {"water", ui.water},
          {"menu", menu},
          {"hud", hud}};
}
inline GameInterface readInterface(const nlohmann::json &j) {
  const auto check = [](bool ok) {
    if (!ok)
      throw std::runtime_error("Dados de interface invalidos.");
  };
  const auto color = [&](const nlohmann::json &v) {
    check(v.is_array() && v.size() == 4);
    std::array<unsigned char, 4> p{};
    for (int i = 0; i < 4; ++i) {
      check(v[i].is_number_integer() && v[i] >= 0 && v[i] <= 255);
      p[i] = v[i].get<unsigned char>();
    }
    return Color{p[0], p[1], p[2], p[3]};
  };
  const auto vec = [&](const nlohmann::json &v) {
    check(v.is_array() && v.size() == 2 && v[0].is_number() &&
          v[1].is_number());
    return Vector2{v[0].get<float>(), v[1].get<float>()};
  };
  const auto widget=[&](const nlohmann::json &v){
    check(v.is_object()&&v.size()==3&&v.contains("anchor")&&v.contains("offset")&&v.contains("size"));
    check(v.at("anchor").is_number_integer()&&v.at("anchor")>=0&&v.at("anchor")<=8);
    return UiWidgetLayout{UiAnchor(v.at("anchor").get<int>()),vec(v.at("offset")),vec(v.at("size"))};
  };
  GameInterface ui;
  ui.scale = j.at("scale");
  ui.text = color(j.at("text"));
  ui.muted = color(j.at("muted"));
  ui.accent = color(j.at("accent"));
  ui.panel = color(j.at("panel"));
  ui.overlay = color(j.at("overlay"));
  ui.menuTitle = j.at("menu_title");
  ui.inventoryTitle = j.at("inventory_title");
  if(j.contains("menu_layout")){
    const auto &v=j.at("menu_layout");check(v.is_object()&&v.size()==7);
    ui.menuLayout={widget(v.at("panel")),widget(v.at("title")),widget(v.at("subtitle")),
      widget(v.at("actions")),widget(v.at("info")),widget(v.at("footer")),v.at("action_gap").get<float>()};
  }
  if(j.contains("inventory_layout")){
    const auto &v=j.at("inventory_layout");check(v.is_object()&&v.size()==7);
    ui.inventoryLayout={widget(v.at("panel")),widget(v.at("title")),widget(v.at("grid")),
      widget(v.at("details")),widget(v.at("instructions")),widget(v.at("footer")),v.at("slot_gap").get<float>()};
  }
  if(j.contains("screens")){
    check(j.at("screens").is_array()&&j.at("screens").size()<=32);
    for(const auto &v:j.at("screens")){
      check(v.is_object()&&v.size()==5&&v.at("trigger").is_number_integer()&&
        v.at("trigger")>=0&&v.at("trigger")<=3&&v.at("elements").is_array());
      UiCanvasScreen screen;screen.id=v.at("id");screen.name=v.at("name");
      screen.trigger=UiScreenTrigger(v.at("trigger"));screen.background=color(v.at("background"));
      check(screen.elements.size()<=128);
      for(const auto &item:v.at("elements")){
        check(item.is_object()&&item.size()==11&&item.at("kind").is_number_integer()&&
          item.at("kind")>=0&&item.at("kind")<=4&&item.at("action").is_number_integer()&&
          item.at("action")>=0&&item.at("action")<=4&&item.at("slot_index").is_number_integer());
        screen.elements.push_back({item.at("id"),item.at("name"),item.at("text"),
          UiElementKind(item.at("kind")),widget(item.at("layout")),
          UiAction(item.at("action")),item.at("target"),item.at("slot_index"),
          color(item.at("fill")),color(item.at("color")),item.at("visible")});
      }
      ui.screens.push_back(std::move(screen));
    }
  }
  ui.crosshair = j.at("crosshair");
  ui.interaction = j.at("interaction");
  ui.notifications = j.at("notifications");
  ui.water = j.at("water");
  check(j.at("menu").is_array() && j.at("menu").size() == 6);
  for (int i = 0; i < 6; ++i) {
    const auto &b = j.at("menu")[i];
    check(b.at("action").is_number_integer() && b.at("action") >= 0 &&
          b.at("action") < 6);
    const int action = b.at("action");
    ui.menu[i] = {MenuAction(action), b.at("label").get<std::string>()};
  }
  check(j.at("hud").is_array() && j.at("hud").size() <= 32);
  ui.hud.clear();
  for (const auto &v : j.at("hud")) {
    check(v.at("kind").is_number_integer() &&
          v.at("anchor").is_number_integer() && v.at("kind") >= 0 &&
          v.at("kind") <= 1 && v.at("anchor") >= 0 && v.at("anchor") <= 8);
    const int kind = v.at("kind"), anchor = v.at("anchor");
    ui.hud.push_back({v.at("id"), v.at("text"), HudKind(kind), UiAnchor(anchor),
                      vec(v.at("offset")), vec(v.at("size")), v.at("font_size"),
                      color(v.at("color")), v.at("visible")});
  }
  validateInterface(ui);
  return ui;
}
} // namespace engine
