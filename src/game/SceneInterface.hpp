#pragma once
#include "engine/GameInterface.hpp"
#include "engine/GameControls.hpp"
#include "game/UiTheme.hpp"
namespace game {
class Inventory;
std::string fitInterfaceText(std::string value, const UiTheme &theme,
                             float font, float width);
void drawSceneInterface(const engine::GameInterface &ui,
                        const engine::HudData &data, const UiTheme &theme,
                        int width, int height, const engine::GameControls &controls = {});
void drawAuthorScreen(const engine::UiCanvasScreen &screen,
                      const engine::GameInterface &style,
                      const UiTheme &theme, int width, int height,
                      int selected = -1,const Inventory *inventory = nullptr,
                      int selectedSlot = -1);
} // namespace game
