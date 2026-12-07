#pragma once
#include "engine/HeightField.hpp"
#include "engine/WaterSurface.hpp"
#include <limits>

namespace engine {
class WorldLighting;
class WaterRenderer {
public:
    ~WaterRenderer();
    void draw(const HeightField& terrain, const WaterSurface& water, Camera3D camera,
        float time, Vector3 character, bool inWater, const WorldLighting& lighting) const;
private:
    mutable Shader shader_{};
    mutable Texture2D bed_{};
    mutable const HeightField* source_ = nullptr;
    mutable std::uint64_t revision_ = std::numeric_limits<std::uint64_t>::max();
};
} // namespace engine
