#pragma once

#include "engine_next/world/WorldDocument.hpp"
#include "engine_next/world/MaterialLibrary.hpp"

#include <functional>
#include <optional>
#include <vector>

namespace nova::editor {

struct Viewport3DState {
    double yaw{0.65};
    double pitch{0.45};
    double distance{12.0};
    double targetX{};
    double targetY{};
    double targetZ{};
    int activeGizmoAxis{-1};
};

struct Viewport2DState {
    double zoom{1.0};
    double panX{};
    double panY{};
};

void drawViewport3D(Viewport3DState& state);
enum class TransformTool { Move, Rotate, Scale };
void drawWorldViewport3D(Viewport3DState& state, world::WorldDocument& world,
                         const std::vector<world::Material>& materials,
                         const world::WorldLighting& lighting,
                         std::optional<world::EntityId>& selected, TransformTool tool,
                         const std::function<void()>& beginEdit,
                         const std::function<void()>& endEdit);
void drawViewport2D(Viewport2DState& state);

} // namespace nova::editor
