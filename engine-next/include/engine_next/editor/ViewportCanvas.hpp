#pragma once

namespace nova::editor {

struct Viewport3DState {
    double yaw{0.65};
    double pitch{0.45};
    double distance{12.0};
    double targetX{};
    double targetY{};
    double targetZ{};
};

struct Viewport2DState {
    double zoom{1.0};
    double panX{};
    double panY{};
};

void drawViewport3D(Viewport3DState& state);
void drawViewport2D(Viewport2DState& state);

} // namespace nova::editor
