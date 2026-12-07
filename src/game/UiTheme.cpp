#include "game/UiTheme.hpp"
#include <cstdlib>
#include <string>
#include <vector>

namespace game {
UiTheme::UiTheme() {
    std::vector<int> glyphs;
    for (int i = 32; i < 256; ++i) glyphs.push_back(i);
    const char* windows = std::getenv("WINDIR");
    const std::string fonts = std::string(windows ? windows : "C:/Windows") + "/Fonts/";
    body_ = FileExists((fonts + "segoeui.ttf").c_str()) ? LoadFontEx((fonts + "segoeui.ttf").c_str(), 48, glyphs.data(), static_cast<int>(glyphs.size())) : GetFontDefault();
    title_ = FileExists((fonts + "georgia.ttf").c_str()) ? LoadFontEx((fonts + "georgia.ttf").c_str(), 64, glyphs.data(), static_cast<int>(glyphs.size())) : GetFontDefault();
    SetTextureFilter(body_.texture, TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(title_.texture, TEXTURE_FILTER_BILINEAR);
}
UiTheme::~UiTheme() {
    if (body_.texture.id != GetFontDefault().texture.id) UnloadFont(body_);
    if (title_.texture.id != GetFontDefault().texture.id) UnloadFont(title_);
}
void UiTheme::text(const char* value, Vector2 p, float size, Color color, bool title) const {
    const Font font = title ? title_ : body_;
    DrawTextEx(font, value, {p.x + 1, p.y + 1}, size, 0.5f, {12, 20, 17, static_cast<unsigned char>(color.a / 2)});
    DrawTextEx(font, value, p, size, 0.5f, color);
}
float UiTheme::measure(const char* value, float size, bool title) const {
    return MeasureTextEx(title ? title_ : body_, value, size, 0.5f).x;
}
void UiTheme::centered(const char* value, float y, float size, Color color, bool title) const {
    text(value, {(GetScreenWidth() - measure(value, size, title)) * 0.5f, y}, size, color, title);
}
void UiTheme::button(Rectangle bounds, const char* label, bool primary) const {
    const bool hovered = CheckCollisionPointRec(GetMousePosition(), bounds);
    const Color fill = primary ? (hovered ? Color{224, 207, 162, 255} : gold) : (hovered ? Color{61, 77, 64, 220} : Color{33, 47, 39, 140});
    DrawRectangleRounded(bounds, 0.12f, 8, fill);
    if (!primary) DrawRectangleRoundedLinesEx(bounds, 0.12f, 8, 1, Fade(gold, hovered ? 0.65f : 0.22f));
    text(label, {bounds.x + (bounds.width - measure(label, 18)) * 0.5f, bounds.y + (bounds.height - 18) * 0.5f},
        18, primary ? Color{29, 42, 33, 255} : paper);
}
void UiTheme::panel(Rectangle bounds, Color fill, Color accent) const {
    DrawRectangleRounded(bounds, 0.035f, 8, fill);
    DrawRectangleRoundedLinesEx(bounds, 0.035f, 8, 1, Fade(accent, 0.24f));
    DrawLineEx({bounds.x + 26, bounds.y + 1}, {bounds.x + 88, bounds.y + 1}, 2, accent);
}
} // namespace game
