#pragma once
#include "raylib.h"
#include <cmath>

namespace engine {

// A superficie visual e a locomocao usam o mesmo nivel. A ondulacao e apenas
// visual; nao deve fazer o controlador alternar de estado a cada frame.
struct WaterSurface {
    float level = -0.60f;
    float floatDepth = 1.08f;
    float wadeSpeed = 2.5f;
    float swimSpeed = 2.2f;
    float fastSwimSpeed = 3.2f;
    bool bounded = false; // original island keeps its unbounded sea
    Vector2 center{}, size{64,64};
    bool contains(Vector3 feet) const {
        return !bounded || (std::abs(feet.x-center.x)<=size.x*.5f &&
                            std::abs(feet.z-center.y)<=size.y*.5f);
    }
};

enum class WaterState { Dry, Wading, Swimming };

} // namespace engine
