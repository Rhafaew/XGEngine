#pragma once
#include "raylib.h"
#include <array>
#include <string>
#include <vector>
namespace engine {
struct GameControls;
enum class HudKind { Text, Panel };
enum class UiAnchor { TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
enum class MenuAction { Continue, NewGame, Save, SaveCopy, Load, Quit };
// Author-created UI is separate from the demo's legacy HUD/menu/inventory.
enum class UiElementKind { Panel, Text, Button, Slot, Image };
// UI behavior is reusable: navigation, dismissing an overlay, or dispatching
// a scene object's authored behavior. It does not prescribe a game genre.
enum class UiAction { None, OpenScreen, CloseScreen, TriggerBehavior, Quit };
enum class UiScreenTrigger { Always, Pause, Inventory, Manual };
// A reusable rectangle anchored inside a parent screen or panel. Coordinates
// and dimensions are expressed in the parent's logical UI units.
struct UiWidgetLayout {
  UiAnchor anchor = UiAnchor::TopLeft;
  Vector2 offset{};
  Vector2 size{100, 32};
};
struct MenuScreenLayout {
  UiWidgetLayout panel{UiAnchor::Center,{0,0},{660,560}};
  UiWidgetLayout title{UiAnchor::TopLeft,{28,24},{604,32}};
  UiWidgetLayout subtitle{UiAnchor::TopLeft,{28,68},{604,20}};
  UiWidgetLayout actions{UiAnchor::TopLeft,{28,106},{604,42}};
  UiWidgetLayout info{UiAnchor::TopLeft,{28,414},{604,24}};
  UiWidgetLayout footer{UiAnchor::TopLeft,{28,522},{604,20}};
  float actionGap = 6;
};
struct InventoryScreenLayout {
  UiWidgetLayout panel{UiAnchor::Center,{0,0},{640,500}};
  UiWidgetLayout title{UiAnchor::TopLeft,{26,22},{390,36}};
  UiWidgetLayout grid{UiAnchor::TopLeft,{26,104},{288,288}};
  UiWidgetLayout details{UiAnchor::TopLeft,{342,126},{270,260}};
  UiWidgetLayout instructions{UiAnchor::TopLeft,{26,430},{588,26}};
  UiWidgetLayout footer{UiAnchor::TopLeft,{26,465},{588,24}};
  float slotGap = 8;
};
struct HudElement {
  std::string id, text;
  HudKind kind = HudKind::Text;
  UiAnchor anchor = UiAnchor::TopLeft;
  Vector2 offset{24,24}, size{440,28};
  float fontSize = 18;
  Color color{239,234,216,255};
  bool visible = true;
};
struct UiCanvasElement {
  std::string id, name, text;
  UiElementKind kind = UiElementKind::Button;
  UiWidgetLayout layout{UiAnchor::TopLeft,{80,80},{220,48}};
  UiAction action = UiAction::None;
  std::string target;
  int slotIndex = -1;
  Color fill{40,58,51,240}, color{239,234,216,255};
  bool visible = true;
};
struct UiCanvasScreen {
  std::string id, name = "Nova tela";
  UiScreenTrigger trigger = UiScreenTrigger::Manual;
  Color background{12,23,24,180};
  std::vector<UiCanvasElement> elements;
};
struct MenuButton {
  MenuAction action = MenuAction::Continue;
  std::string label;
};
struct GameInterface {
  float scale = 1;
  Color text{239,234,216,255}, muted{179,189,175,255}, accent{205,183,128,255},
        panel{23,36,32,244}, overlay{12,23,24,180};
  std::string menuTitle = "Partidas", inventoryTitle = "Seus pertences";
  MenuScreenLayout menuLayout{};
  InventoryScreenLayout inventoryLayout{};
  bool crosshair = true, interaction = true, notifications = true, water = true;
  std::array<MenuButton,6> menu{{
    {MenuAction::Continue,"Continuar"},{MenuAction::NewGame,"Novo jogo"},
    {MenuAction::Save,"Salvar partida"},{MenuAction::SaveCopy,"Salvar como nova partida"},
    {MenuAction::Load,"Carregar partida"},{MenuAction::Quit,"Sair do jogo"}}};
  std::vector<HudElement> hud{
    {"area","{scene}",HudKind::Text,UiAnchor::TopLeft,{24,24},{460,30},22},
    {"ajuda","{key:forward}/{key:left}/{key:back}/{key:right} Mover | {key:sprint} Correr | {key:crouch} Agachar | {key:jump} Pular | {key:camera} Camera",HudKind::Text,UiAnchor::BottomLeft,{24,-20},{850,26},16},
    {"inventario","{key:inventory} Inventario | {key:interact} Interagir | F8 Partidas",HudKind::Text,UiAnchor::BottomLeft,{24,-52},{650,24},16}};
  std::vector<UiCanvasScreen> screens;
};
struct HudData {
  std::string scene, camera, water;
  int used = 0, capacity = 16, volume = 70;
};
void validateInterface(const GameInterface &ui);
void validateHudText(const std::string &text);
std::string resolveHudText(const std::string &text, const HudData &data,
                           const GameControls &controls);
float interfaceScale(Vector2 viewport, Vector2 design, float requested = 1);
Rectangle hudBounds(const HudElement &element, Vector2 viewport, float scale);
Rectangle uiWidgetBounds(const UiWidgetLayout &widget, Vector2 parentSize);
Rectangle uiWidgetViewportBounds(const UiWidgetLayout &widget,
                                 Vector2 viewport,
                                 Vector2 design = {1280,720});
void validateUiCanvas(const std::vector<UiCanvasScreen> &screens);
const GameInterface &defaultInterface();
} // namespace engine
