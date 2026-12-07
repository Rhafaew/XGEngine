#include "game/SceneInterface.hpp"
#include "game/Inventory.hpp"
#include <algorithm>
namespace game {
void drawAuthorScreen(const engine::UiCanvasScreen &screen,
                      const engine::GameInterface &style,
                      const UiTheme &theme, int width, int height,int selected,
                      const Inventory *inventory,int selectedSlot) {
  if(width<1||height<1)return;
  DrawRectangle(0,0,width,height,screen.background);
  for(const auto &e:screen.elements){
    if(!e.visible)continue;
    const auto r=engine::uiWidgetViewportBounds(e.layout,{float(width),float(height)});
    Color fill=e.fill;std::string slotText;
    if(e.kind==engine::UiElementKind::Slot){const int slot=std::max(0,e.slotIndex);if(inventory&&slot<int(inventory->capacity())&&inventory->slot(std::size_t(slot))){const auto &item=*inventory->slot(std::size_t(slot));fill=item.color;slotText=item.name;}else slotText="Slot "+std::to_string(slot+1);}
    if(e.kind==engine::UiElementKind::Panel||e.kind==engine::UiElementKind::Button||
       e.kind==engine::UiElementKind::Slot||e.kind==engine::UiElementKind::Image)
      DrawRectangleRounded(r,.08f,5,fill);
    if(e.kind==engine::UiElementKind::Button||e.kind==engine::UiElementKind::Slot||
       e.kind==engine::UiElementKind::Image){
      const bool highlighted=selected==int(&e-screen.elements.data())||
        (e.kind==engine::UiElementKind::Slot&&e.slotIndex==selectedSlot);
      DrawRectangleRoundedLinesEx(r,.08f,5,highlighted?2:1,
        highlighted?style.accent:Fade(style.accent,.75f));
    }
    if(e.kind==engine::UiElementKind::Text||e.kind==engine::UiElementKind::Button||
       e.kind==engine::UiElementKind::Slot){
      const std::string text=e.kind==engine::UiElementKind::Slot
        ? slotText:e.text;
      const float font=std::min(24.f,std::max(12.f,r.height*.45f));
      theme.text(text.c_str(),{r.x+10,r.y+std::max(0.f,(r.height-font)*.5f)},font,e.color);
    }
  }
}
std::string fitInterfaceText(std::string value, const UiTheme &ui, float font,
                             float width) {
  if (ui.measure(value.c_str(), font) <= width)
    return value;
  if (ui.measure("...", font) > width)
    return {};
  while (!value.empty() && ui.measure((value + "...").c_str(), font) > width) {
    auto end = value.size() - 1;
    while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xc0) == 0x80)
      --end;
    value.resize(end);
  }
  return value + "...";
}
void drawSceneInterface(const engine::GameInterface &ui,
                        const engine::HudData &data, const UiTheme &theme,
                        int width, int height, const engine::GameControls &controls) {
  if (width < 120 || height < 90)
    return;
  const float scale = engine::interfaceScale({float(width), float(height)},
                                             {960, 600}, ui.scale);
  for (const auto &h : ui.hud) {
    if (!h.visible)
      continue;
    const auto r = engine::hudBounds(h, {float(width), float(height)}, scale);
    if (h.kind == engine::HudKind::Panel) {
      DrawRectangleRounded(r, .1f, 6, h.color);
      continue;
    }
    const float font = std::min(r.height, std::max(12.f, h.fontSize * scale));
    // Older projects stored these two built-in hints as literal text.
    const auto &defaults = engine::defaultInterface().hud;
    const std::string *pattern = &h.text;
    if (h.id == "ajuda" && h.text == "WASD Mover | Shift Correr | Ctrl Agachar | Espaco Pular | C Camera")
      pattern = &defaults[1].text;
    else if (h.id == "inventario" && h.text == "Tab Inventario | E Interagir | F8 Partidas")
      pattern = &defaults[2].text;
    const auto text = engine::resolveHudText(*pattern, data, controls);
    const auto label = fitInterfaceText(text,
                                        theme, font, r.width);
    theme.text(label.c_str(), {r.x, r.y + (r.height - font) * .5f}, font,
               h.color);
  }
  for(const auto &screen:ui.screens)
    if(screen.trigger==engine::UiScreenTrigger::Always)
      drawAuthorScreen(screen,ui,theme,width,height);
  if (ui.crosshair)
    DrawCircle(width / 2, height / 2, 2, Fade(ui.text, .8f));
  if (ui.water && !data.water.empty()) {
    const auto value = fitInterfaceText(data.water, theme, 14, width - 40.f);
    theme.text(value.c_str(), {20.f, float(height) - 132}, 14, ui.accent);
  }
}
} // namespace game
