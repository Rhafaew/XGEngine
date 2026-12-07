#include "engine/WaterRenderer.hpp"
#include "engine/WorldLighting.hpp"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace engine {
namespace {
constexpr const char* vertex = R"glsl(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 world;
void main() { world = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)glsl";
constexpr const char* fragment = R"glsl(
in vec3 world;
uniform sampler2D bedMap;
uniform vec4 bounds;
uniform vec3 eye;
uniform float time;
uniform float level;
out vec4 finalColor;
void main() {
    float bed = texture(bedMap, (world.xz - bounds.xy) / bounds.zw).r * 16.0 - 8.0;
    float depth = level - bed;
    if (depth <= 0.0) discard;
    vec2 p = world.xz;
    float a = p.x * 2.1 + p.y * 1.4 + time * 1.2;
    float b = p.x * -1.3 + p.y * 2.6 - time * 0.9;
    float detail = 1.0 - smoothstep(12.0, 65.0, length(world - eye));
    vec3 n = normalize(vec3((cos(a) * 0.065 + cos(b) * 0.04) * detail, 1.0, sin(b) * 0.07 * detail));
    vec3 view = normalize(eye - world);
    float fresnel = pow(1.0 - abs(dot(n, view)), 3.0);
    vec3 color = mix(vec3(0.24, 0.57, 0.52), vec3(0.10, 0.32, 0.39), smoothstep(0.1, 3.0, depth));
    color = mix(color, vec3(0.57, 0.73, 0.73), fresnel * 0.58);
    float visibility = sunlightVisibility(world, vec3(0, 1, 0));
    color *= mix(vec3(0.66, 0.76, 0.83), vec3(1.0), visibility);
    float glint = pow(max(dot(reflect(-sunDirection, n), view), 0.0), 100.0) * visibility;
    color += glint * vec3(0.5, 0.45, 0.3);
    color += (sin(a) + sin(b)) * 0.012;
    float foam = (1.0 - smoothstep(0.03, 0.22, depth)) * (0.5 + 0.5 * sin(p.x * 3.0 + p.y * 2.0 - time * 1.8));
    color = mix(color, vec3(0.83, 0.88, 0.77), foam * 0.6);
    float fog = smoothstep(40.0, 180.0, length(world - eye));
    color = mix(color, vec3(0.73, 0.80, 0.74), fog);
    float alpha = mix(0.38, 0.94, smoothstep(0.0, 1.6, depth));
    finalColor = vec4(color, mix(alpha, 1.0, fog));
}
)glsl";
}

WaterRenderer::~WaterRenderer() {
    if (bed_.id) UnloadTexture(bed_);
    if (shader_.id && shader_.id != rlGetShaderIdDefault()) UnloadShader(shader_);
}

void WaterRenderer::draw(const HeightField& terrain, const WaterSurface& water, Camera3D camera,
    float time, Vector3 character, bool inWater, const WorldLighting& lighting) const {
    if (!shader_.id) {
        const std::string source = std::string("#version 330\n") + WorldLighting::shadowSource() + fragment;
        shader_ = LoadShaderFromMemory(vertex, source.c_str());
        if (!shader_.id || shader_.id == rlGetShaderIdDefault())
            throw std::runtime_error("Nao foi possivel compilar o material da agua.");
    }
    if (source_ != &terrain || revision_ != terrain.revision()) {
        if (bed_.id) UnloadTexture(bed_);
        Image image = GenImageColor(terrain.columns() + 1, terrain.rows() + 1, BLACK);
        for (int z = 0; z <= terrain.rows(); ++z) for (int x = 0; x <= terrain.columns(); ++x) {
            const auto value = static_cast<unsigned char>(std::clamp((terrain.sample(x, z) + 8) / 16 * 255, 0.0f, 255.0f));
            ImageDrawPixel(&image, x, z, {value, value, value, 255});
        }
        bed_ = LoadTextureFromImage(image);
        UnloadImage(image);
        SetTextureFilter(bed_, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(bed_, TEXTURE_WRAP_CLAMP);
        source_ = &terrain;
        revision_ = terrain.revision();
    }
    const auto origin = terrain.origin();
    const float step = terrain.spacing();
    const float bounds[]{origin.x - step * 0.5f, origin.y - step * 0.5f,
        (terrain.columns() + 1) * step, (terrain.rows() + 1) * step};
    SetShaderValue(shader_, GetShaderLocation(shader_, "bounds"), bounds, SHADER_UNIFORM_VEC4);
    SetShaderValue(shader_, GetShaderLocation(shader_, "eye"), &camera.position.x, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, GetShaderLocation(shader_, "time"), &time, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, GetShaderLocation(shader_, "level"), &water.level, SHADER_UNIFORM_FLOAT);
    lighting.prepare(shader_, camera.position);
    BeginShaderMode(shader_);
    SetShaderValueTexture(shader_, GetShaderLocation(shader_, "bedMap"), bed_);
    rlDisableBackfaceCulling();
    DrawPlane({character.x, water.level, character.z}, {4096, 4096}, WHITE);
    rlEnableBackfaceCulling();
    EndShaderMode();
    if (inWater) {
        for (int i = 0; i < 3; ++i) {
            const float t = std::fmod(time * 0.7f + i / 3.0f, 1.0f);
            DrawCircle3D({character.x, water.level + 0.025f, character.z}, 0.25f + t * 0.9f,
                {1, 0, 0}, 90, Fade({204, 225, 206, 255}, (1 - t) * 0.35f));
        }
    }
}
} // namespace engine
