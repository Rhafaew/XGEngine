#pragma once
#include "raylib.h"

namespace game {
class UiTheme {
public:
    static constexpr Color paper{239, 234, 216, 255};
    static constexpr Color muted{179, 189, 175, 255};
    static constexpr Color gold{205, 183, 128, 255};
    static constexpr Color forest{23, 36, 32, 244};
    UiTheme();
    ~UiTheme();
    UiTheme(const UiTheme&) = delete;
    UiTheme& operator=(const UiTheme&) = delete;
    void text(const char* value, Vector2 position, float size, Color color = paper, bool title = false) const;
    float measure(const char* value, float size, bool title = false) const;
    void centered(const char* value, float y, float size, Color color = paper, bool title = false) const;
    void button(Rectangle bounds, const char* label, bool primary = false) const;
    void panel(Rectangle bounds, Color fill = forest, Color accent = gold) const;
private:
    Font body_{}, title_{};
};
} // namespace game
