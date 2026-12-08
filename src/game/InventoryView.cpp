#include "game/InventoryView.hpp"
#include "game/SceneInterface.hpp"

#include "rlgl.h"
#include <algorithm>

namespace game {
namespace {


struct Layout {
  float scale;
  Vector2 size;
  explicit Layout(Vector2 pixels, float requested = 1) {
    if (pixels.x <= 0 || pixels.y <= 0)
      pixels = {float(GetScreenWidth()), float(GetScreenHeight())};
    scale = engine::interfaceScale(pixels,{680,540},requested);
    size = {pixels.x / scale, pixels.y / scale};
  }
  Vector2 local(Vector2 p) const { return {p.x / scale, p.y / scale}; }
};
Rectangle panelBounds(Vector2 size,const engine::GameInterface &style) {
  return engine::uiWidgetBounds(style.inventoryLayout.panel,size);
}

Rectangle slotBounds(int index, Vector2 size,const engine::GameInterface &style) {
  const auto panel=panelBounds(size,style);
  const auto grid=engine::uiWidgetBounds(style.inventoryLayout.grid,{panel.width,panel.height});
  const float gap=style.inventoryLayout.slotGap;
  const float cell=std::max(1.f,std::min((grid.width-gap*3)/4,(grid.height-gap*3)/4));
  const float ox=grid.x+(grid.width-(cell*4+gap*3))*.5f;
  const float oy=grid.y+(grid.height-(cell*4+gap*3))*.5f;
  return {panel.x+ox+(index%4)*(cell+gap),panel.y+oy+(index/4)*(cell+gap),cell,cell};
}

void icon(const InventoryItem &item, Vector2 center, float scale) {
  const Color color = item.color;
  switch (item.kind) {
  case engine::ItemKind::Wood:
    DrawRectanglePro({center.x, center.y, 31 * scale, 12 * scale},
                     {15 * scale, 6 * scale}, -32, color);
    DrawCircleV({center.x + 11 * scale, center.y - 7 * scale}, 5 * scale,
                {214, 169, 106, 255});
    break;
  case engine::ItemKind::Ore:
    DrawPoly(center, 6, 17 * scale, 18, color);
    DrawPoly({center.x - 4 * scale, center.y - 4 * scale}, 3, 10 * scale, 12,
             ColorBrightness(color, 0.23f));
    break;
  case engine::ItemKind::Herb:
    DrawRectangle(static_cast<int>(center.x - scale),
                  static_cast<int>(center.y - 14 * scale),
                  static_cast<int>(3 * scale), static_cast<int>(30 * scale),
                  {100, 154, 86, 255});
    DrawEllipse(static_cast<int>(center.x - 8 * scale),
                static_cast<int>(center.y - 4 * scale), 10 * scale, 5 * scale,
                color);
    DrawEllipse(static_cast<int>(center.x + 8 * scale),
                static_cast<int>(center.y - 11 * scale), 10 * scale, 5 * scale,
                color);
    break;
  case engine::ItemKind::Crystal:
    DrawPoly(center, 4, 20 * scale, 0, color);
    DrawTriangle(
        {center.x, center.y - 20 * scale}, {center.x, center.y + 20 * scale},
        {center.x + 20 * scale, center.y}, ColorBrightness(color, -0.22f));
    break;
  default:
    DrawRectangleRounded(
        {center.x - 15 * scale, center.y - 15 * scale, 30 * scale, 30 * scale},
        0.2f, 4, color);
    DrawRectangle(static_cast<int>(center.x - 6 * scale),
                  static_cast<int>(center.y - 6 * scale),
                  static_cast<int>(12 * scale), static_cast<int>(12 * scale),
                  RAYWHITE);
    break;
  }
}

const char *kindName(engine::ItemKind kind) {
  switch (kind) {
  case engine::ItemKind::Wood:
    return "Madeira";
  case engine::ItemKind::Ore:
    return "Minerio";
  case engine::ItemKind::Herb:
    return "Planta";
  case engine::ItemKind::Crystal:
    return "Cristal";
  default:
    return "Reliquia / modulo";
  }
}

} // namespace

void InventoryView::click(Vector2 mouse, Inventory &inventory, Vector2 size, const engine::GameInterface *style) {
  keyboard_=false;
  const Layout layout(size,style?style->scale:1);
  mouse = layout.local(mouse);
  for (int i = 0; i < static_cast<int>(inventory.capacity()); ++i) {
    if (!CheckCollisionPointRec(mouse, slotBounds(i, layout.size,style?*style:engine::defaultInterface())))
      continue;
    if (movingSlot_ >= 0) {
      inventory.move(static_cast<std::size_t>(movingSlot_),
                     static_cast<std::size_t>(i));
      movingSlot_ = -1;
    } else if (inventory.slot(i)) {
      movingSlot_ = i;
    }
    selectedSlot_ = i;
    return;
  }
}
void InventoryView::clickSlot(int i,Inventory &inventory){
  if(i<0||i>=int(inventory.capacity()))return;
  keyboard_=false;
  if(movingSlot_>=0){inventory.move(std::size_t(movingSlot_),std::size_t(i));movingSlot_=-1;}
  else if(inventory.slot(std::size_t(i)))movingSlot_=i;
  selectedSlot_=i;
}

void InventoryView::key(int dx,int dy,bool enter,Inventory &inventory) {
  if(!dx&&!dy&&!enter)return;
  keyboard_=true;
  if(selectedSlot_<0)selectedSlot_=0;
  else {const int x=std::clamp(selectedSlot_%4+dx,0,3),y=std::clamp(selectedSlot_/4+dy,0,3);selectedSlot_=std::min(int(inventory.capacity())-1,y*4+x);}
  if(!enter)return;
  if(movingSlot_>=0){inventory.move(std::size_t(movingSlot_),std::size_t(selectedSlot_));movingSlot_=-1;}
  else if(inventory.slot(selectedSlot_))movingSlot_=selectedSlot_;
}

void InventoryView::draw(const Inventory &inventory, const UiTheme &ui,
                         Vector2 size, Vector2 mouse, const engine::GameInterface *style) const {
  const auto &cfg=style?*style:engine::defaultInterface();
  const auto accent=cfg.accent,muted=cfg.muted;
  const Layout layout(size,cfg.scale);
  mouse = layout.local(mouse.x == -100000 ? GetMousePosition() : mouse);
  rlPushMatrix();
  rlScalef(layout.scale, layout.scale, 1);
  DrawRectangle(0, 0, int(layout.size.x), int(layout.size.y),
                cfg.overlay);
  const Rectangle panel = panelBounds(layout.size,cfg);
  const auto title=engine::uiWidgetBounds(cfg.inventoryLayout.title,{panel.width,panel.height});
  const auto grid=engine::uiWidgetBounds(cfg.inventoryLayout.grid,{panel.width,panel.height});
  const auto details=engine::uiWidgetBounds(cfg.inventoryLayout.details,{panel.width,panel.height});
  const auto instructions=engine::uiWidgetBounds(cfg.inventoryLayout.instructions,{panel.width,panel.height});
  const auto footer=engine::uiWidgetBounds(cfg.inventoryLayout.footer,{panel.width,panel.height});
  // Keep labels readable in the smaller editor preview. Clip UTF-8 names.
  const auto text = [&](const char *value, Vector2 p, float size,
                        Color color = UiTheme::paper, bool title = false) {
    if(color.r==UiTheme::paper.r&&color.g==UiTheme::paper.g&&color.b==UiTheme::paper.b)color=cfg.text;
    size = std::max(size, (title ? 16.f : 14.f) / layout.scale);
    const float available = std::max(0.f, panel.x + panel.width - 26 - p.x);
    std::string label(value);
    if (ui.measure(label.c_str(), size, title) > available) {
      while (!label.empty() &&
             ui.measure((label + "...").c_str(), size, title) > available) {
        auto end = label.size() - 1;
        while (end > 0 &&
               (static_cast<unsigned char>(label[end]) & 0xc0) == 0x80)
          --end;
        label.resize(end);
      }
      label += "...";
    }
    ui.text(label.c_str(), p, size, color, title);
  };
  ui.panel(panel,cfg.panel,cfg.accent);
  const int x = static_cast<int>(panel.x);
  const int y = static_cast<int>(panel.y);
  const float titleFont=std::max(30.f,16/layout.scale);
  text(fitInterfaceText(cfg.inventoryTitle,ui,titleFont,title.width).c_str(), {x + title.x, y + title.y}, titleFont, UiTheme::paper, true);
  text("INVENTÁRIO", {x + grid.x + 2, y + grid.y - 39}, 12, muted);
  text(TextFormat("%02i / %02i espaços",
                  static_cast<int>(inventory.usedSlots()),
                  static_cast<int>(inventory.capacity())),
       {x + 452.0f, y + 35.0f}, 16, accent);
  DrawLine(x + 26, y + 89, x + 614, y + 89, {71, 92, 84, 255});
  int detailSlot = selectedSlot_;
  for (int i = 0; i < static_cast<int>(inventory.capacity()); ++i) {
    const Rectangle slot = slotBounds(i, layout.size,cfg);
    const bool hovered = CheckCollisionPointRec(mouse, slot);
    if (!keyboard_ && hovered && inventory.slot(i))
      detailSlot = i;
    DrawRectangleRounded(slot, 0.07f, 4,
                         inventory.slot(i) ? Color{47, 58, 44, 255}
                                           : Color{29, 41, 34, 255});
    DrawRectangleRoundedLinesEx(
        slot, 0.12f, 4, hovered || i == selectedSlot_ ? 2.0f : 1.0f,
        hovered || i == selectedSlot_ ? accent : Color{72, 83, 65, 170});
    text(TextFormat("%02i", i + 1), {slot.x + 6, slot.y + 4}, 10,
         Fade(muted, 0.65f));
    if (inventory.slot(i)) {
      icon(*inventory.slot(i), {slot.x + 33, slot.y + 33}, 1.0f);
      text("1", {slot.x + 53, slot.y + 48}, 12);
    }
  }

  const int detailX = x + int(details.x);
  const int detailCenterX=detailX+int(details.width*.5f), detailCenterY=y+int(details.y+39);
  if (detailSlot >= 0 && inventory.slot(detailSlot)) {
    const auto &item = *inventory.slot(detailSlot);
    DrawCircleLines(detailCenterX, detailCenterY, 49, Fade(accent, 0.2f));
    icon(item, {float(detailCenterX), float(detailCenterY)}, 2.2f);
    const float font = std::min(
        25.0f,
        255.0f / std::max(1.0f, ui.measure(item.name.c_str(), 25, true)) * 25);
    text(item.name.c_str(), {detailX + 0.0f, detailCenterY+86.0f}, font, UiTheme::paper,
         true);
    text(kindName(item.kind), {detailX + 0.0f, detailCenterY+121.0f}, 14, accent);
    text("Quantidade  1", {detailX + 0.0f, detailCenterY+163.0f}, 16, muted);
    text(TextFormat("Espaço %02i", detailSlot + 1),
         {detailX + 0.0f, detailCenterY+190.0f}, 14, muted);
  } else {
    DrawCircleLines(detailCenterX, detailCenterY, 38, Fade(accent, 0.2f));
    DrawPolyLines({float(detailCenterX), float(detailCenterY)}, 4, 20, 0,
                  Fade(accent, 0.65f));
    text("Nenhum item selecionado", {detailX + 0.0f, detailCenterY+67.0f}, 23,
         UiTheme::paper, true);
    text("Os detalhes do item aparecerão aqui.", {detailX + 0.0f, detailCenterY+114.0f}, 16, muted);
    text("Adicione itens à interface do jogo.", {detailX + 0.0f, detailCenterY+142.0f},
         14, muted);
  }
  DrawLine(x + instructions.x, y + instructions.y-20, x + instructions.x+instructions.width, y + instructions.y-20, {71, 92, 84, 255});
  text(movingSlot_ >= 0 ? "Escolha um espaço para mover ou trocar."
                        : "Selecione um item e escolha seu destino.",
       {x + instructions.x, y + instructions.y}, 15, muted);
  text(style ? "Setas / Enter   Mover itens | Esc   Voltar" : "Tab / Esc   Voltar ao jogo", {x + footer.x, y + footer.y}, 14, accent);
  if (movingSlot_ >= 0 && inventory.slot(movingSlot_)) {
    icon(*inventory.slot(movingSlot_), {mouse.x + 20, mouse.y + 20}, 0.8f);
  }
  rlPopMatrix();
}

} // namespace game
