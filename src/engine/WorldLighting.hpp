#pragma once

#include "raylib.h"

namespace engine {

// One fixed directional light covers the island. Keeping its projection fixed
// avoids shadow shimmer when the camera moves. Geometry uses world coordinates.
class WorldLighting {
public:
    WorldLighting();
    ~WorldLighting();
    WorldLighting(const WorldLighting&) = delete;
    WorldLighting& operator=(const WorldLighting&) = delete;

    Shader surfaceShader() const { return surface_; }
    Shader terrainShader() const { return terrain_; }
    Shader characterShader() const { return character_; }
    Shader depthShader() const { return depth_; }
    void beginShadowPass() const;
    void endShadowPass() const;
    void prepare(Shader shader, Vector3 eye) const;
    void finish() const;

    static Vector3 sunDirection(); // Direction from the ground toward the sun.
    static const char* shadowSource();

private:
    Shader surface_{}, terrain_{}, character_{}, depth_{};
    RenderTexture2D shadow_{};
    Camera3D lightCamera_{};
    Matrix lightProjection_{}, lightViewProjection_{};
    void release();
};

} // namespace engine
