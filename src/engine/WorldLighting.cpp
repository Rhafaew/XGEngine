#include "engine/WorldLighting.hpp"

#include "raymath.h"
#include "rlgl.h"

#include <stdexcept>
#include <string>

namespace engine {
namespace {
constexpr int shadowSize = 2048;
constexpr int shadowSlot = 10; // Reserved; raylib materials use the lower slots.
constexpr const char* vertex = R"glsl(#version 330
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec3 worldPosition;
out vec3 normal;
out vec4 color;
out vec2 texCoord;
void main() {
    // rlgl already applies the primitive matrix stack to positions and normals.
    // The terrain mesh is also stored directly in world space.
    worldPosition = vertexPosition;
    normal = vertexNormal;
    color = vertexColor;
    texCoord = vertexTexCoord;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)glsl";
constexpr const char* depthVertex = R"glsl(#version 330
in vec3 vertexPosition;
uniform mat4 mvp;
void main() { gl_Position = mvp * vec4(vertexPosition, 1.0); }
)glsl";
constexpr const char* depthFragment = R"glsl(#version 330
void main() {}
)glsl";

constexpr const char* shadowFunctions = R"glsl(
uniform sampler2D shadowMap;
uniform mat4 lightVP;
uniform vec3 sunDirection;
float sunlightVisibility(vec3 p, vec3 n) {
    vec4 projected = lightVP * vec4(p + n * 0.012, 1.0);
    vec3 coord = projected.xyz / projected.w * 0.5 + 0.5;
    if (coord.z <= 0.0 || coord.z >= 1.0 ||
        any(lessThan(coord.xy, vec2(0.002))) || any(greaterThan(coord.xy, vec2(0.998)))) return 1.0;
    float bias = max(0.0003 * (1.0 - dot(n, sunDirection)), 0.00007);
    float visibility = 0.0;
    vec2 size = vec2(textureSize(shadowMap, 0));
    // Receiver-plane correction compares every tap at the corresponding plane
    // depth. A constant bias alone creates stripes even on flat ground at this
    // sun angle, because neighboring texels contain different ground depths.
    vec3 dx = dFdx(coord), dy = dFdy(coord);
    float determinant = dx.x * dy.y - dx.y * dy.x;
    vec2 gradient = vec2(0.0);
    if (abs(determinant) > 0.000000000001)
        gradient = clamp(vec2(dx.z * dy.y - dy.z * dx.y, dy.z * dx.x - dx.z * dy.x) / determinant, -5.0, 5.0);
    // Bilinear 3x3 PCF, combining repeated taps into sixteen weighted samples.
    vec2 texel = coord.xy * size - 0.5;
    vec2 fraction = fract(texel);
    vec2 base = (floor(texel) + 0.5) / size;
    vec4 wx = vec4(1.0 - fraction.x, 1.0, 1.0, fraction.x);
    vec4 wy = vec4(1.0 - fraction.y, 1.0, 1.0, fraction.y);
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 4; ++x) {
        vec2 uv = base + vec2(x - 1, y - 1) / size;
        float reference = coord.z + dot(uv - coord.xy, gradient) - bias;
        visibility += step(reference, texture(shadowMap, uv).r) * wx[x] * wy[y];
    }
    float edge = smoothstep(0.002, 0.035, min(min(coord.x, coord.y), min(1.0 - coord.x, 1.0 - coord.y)));
    return mix(1.0, visibility / 9.0, edge);
}
)glsl";

constexpr const char* fragment = R"glsl(
in vec3 worldPosition;
in vec3 normal;
in vec4 color;
in vec2 texCoord;
uniform vec3 viewPosition;
#if CHARACTER
uniform sampler2D texture0;
uniform sampler2D texture2;
uniform vec4 colDiffuse;
#endif
out vec4 finalColor;

#if TERRAIN
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
    vec2 cell = floor(p), t = fract(p);
    t = t * t * (3.0 - 2.0 * t);
    float value = mix(mix(hash(cell), hash(cell + vec2(1, 0)), t.x),
                      mix(hash(cell + vec2(0, 1)), hash(cell + vec2(1, 1)), t.x), t.y);
    // Fade frequencies smaller than a pixel instead of shimmering at distance.
    vec2 footprint = fwidth(p);
    return mix(0.5, value, exp(-dot(footprint, footprint) * 0.7));
}
float organic(vec2 p) {
    return noise(p) * 0.57 + noise(p * 2.07 + 17.3) * 0.28 + noise(p * 4.13 - 8.7) * 0.15;
}
vec3 terrainMaterial(vec3 p, inout vec3 n, out float wet) {
    float broad = organic(p.xz * 0.42);
    float grain = noise(p.xz * 32.0);
    float grassDetail = organic(p.xz * vec2(10.0, 16.0));
    float soilDetail = organic(p.xz * 7.0);
    vec3 weights = pow(abs(n), vec3(4.0));
    weights /= max(dot(weights, vec3(1.0)), 0.001);
    float stone = organic(p.yz * 3.8) * weights.x + organic(p.xz * 3.8) * weights.y + organic(p.xy * 3.8) * weights.z;
    float path = 1.0 - smoothstep(1.05, 1.75, abs(p.x - sin(p.z * 0.17) * 0.55) + (broad - 0.5) * 0.65);
    float camp = 1.0 - smoothstep(0.65, 1.45, abs(p.z - 12.0) + (broad - 0.5) * 0.6);
    float dirt = max(path, camp) * (1.0 - smoothstep(0.1, 0.7, abs(p.y)));
    float rock = smoothstep(0.10, 0.33, 1.0 - n.y + (broad - 0.5) * 0.10);
    float sand = 1.0 - smoothstep(-0.38, 0.16, p.y + (broad - 0.5) * 0.16);
    vec3 grass = mix(vec3(0.29, 0.39, 0.19), vec3(0.40, 0.48, 0.26), broad);
    grass *= 0.89 + grassDetail * 0.23 + (grain - 0.5) * 0.045;
    vec3 soil = mix(vec3(0.43, 0.32, 0.20), vec3(0.60, 0.47, 0.30), soilDetail);
    vec3 stoneColor = mix(vec3(0.35, 0.38, 0.36), vec3(0.55, 0.55, 0.47), stone);
    vec3 sandColor = mix(vec3(0.64, 0.56, 0.39), vec3(0.77, 0.69, 0.49), soilDetail * 0.6 + broad * 0.4);
    sandColor += (grain - 0.5) * 0.05;
    vec3 albedo = mix(mix(mix(grass, soil, dirt), stoneColor, rock), sandColor, sand);
    wet = (1.0 - smoothstep(-0.56, -0.24, p.y)) * sand;
    albedo *= 1.0 - wet * 0.28;

    float relief = mix(mix(grassDetail * 0.012, soilDetail * 0.008, dirt), stone * 0.035, rock);
    relief = mix(relief, grain * 0.0025 + soilDetail * 0.004, sand);
    relief *= 1.0 - smoothstep(12.0, 40.0, length(viewPosition - p));
    vec3 dx = dFdx(p), dy = dFdy(p);
    vec3 r1 = cross(dy, n), r2 = cross(n, dx);
    float determinant = dot(dx, r1);
    if (abs(determinant) > 0.0000001)
        n = normalize(abs(determinant) * n - sign(determinant) * (dFdx(relief) * r1 + dFdy(relief) * r2));
    return albedo;
}
#endif

void main() {
    vec3 n = normalize(normal);
    vec3 base = color.rgb;
    float alpha = color.a, wet = 0.0;
#if CHARACTER
    vec4 painted = texture(texture0, texCoord) * colDiffuse;
    if (painted.a < 0.45) discard;
    base = painted.rgb;
    alpha = painted.a;
    vec3 mapped = texture(texture2, texCoord).xyz * 2.0 - 1.0;
    vec3 dx = dFdx(worldPosition), dy = dFdy(worldPosition);
    vec2 ux = dFdx(texCoord), uy = dFdy(texCoord);
    float det = ux.x * uy.y - ux.y * uy.x;
    if (abs(det) > 0.00000001) {
        vec3 tangent = normalize((dx * uy.y - dy * ux.y) * sign(det));
        tangent = normalize(tangent - n * dot(tangent, n));
        vec3 bitangent = normalize(cross(n, tangent)) * sign(det);
        n = normalize(mat3(tangent, bitangent, n) * mapped);
    }
#endif
#if TERRAIN
    base = terrainMaterial(worldPosition, n, wet);
    alpha = 1.0;
#endif
    float diffuse = max(dot(n, sunDirection), 0.0);
    float visibility = sunlightVisibility(worldPosition, normalize(normal));
    vec3 ambient = mix(vec3(0.25, 0.26, 0.23), vec3(0.54, 0.60, 0.65), n.y * 0.5 + 0.5);
    vec3 lit = base * (ambient + vec3(0.78, 0.69, 0.53) * diffuse * visibility);
    vec3 view = normalize(viewPosition - worldPosition);
    float sheen = pow(max(dot(n, normalize(sunDirection + view)), 0.0), 72.0) * wet * visibility;
    lit += vec3(0.18, 0.17, 0.13) * sheen;
    float fog = smoothstep(30.0, 100.0, length(worldPosition - viewPosition)) * 0.78;
    finalColor = vec4(mix(lit, vec3(0.73, 0.80, 0.77), fog), alpha);
}
)glsl";

Shader loadChecked(const char* vs, const char* fs) {
    Shader shader = LoadShaderFromMemory(vs, fs);
    if (!shader.id || shader.id == rlGetShaderIdDefault())
        throw std::runtime_error("Nao foi possivel compilar a iluminacao do cenario.");
    return shader;
}
}

Vector3 WorldLighting::sunDirection() { return Vector3Normalize({-0.5f, 0.85f, 0.35f}); }
const char* WorldLighting::shadowSource() { return shadowFunctions; }

WorldLighting::WorldLighting() {
    try {
        surface_ = loadChecked(vertex, (std::string("#version 330\n#define TERRAIN 0\n") + shadowFunctions + fragment).c_str());
        terrain_ = loadChecked(vertex, (std::string("#version 330\n#define TERRAIN 1\n") + shadowFunctions + fragment).c_str());
        character_ = loadChecked(vertex, (std::string("#version 330\n#define TERRAIN 0\n#define CHARACTER 1\n") + shadowFunctions + fragment).c_str());
        character_.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(character_, "texture2");
        depth_ = loadChecked(depthVertex, depthFragment);
        shadow_.id = rlLoadFramebuffer();
        if (!shadow_.id) throw std::runtime_error("Nao foi possivel criar o mapa de sombras.");
        shadow_.texture.width = shadow_.texture.height = shadowSize;
        shadow_.depth.id = rlLoadTextureDepth(shadowSize, shadowSize, false);
        shadow_.depth.width = shadow_.depth.height = shadowSize;
        shadow_.depth.mipmaps = 1;
        rlFramebufferAttach(shadow_.id, shadow_.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
        if (!shadow_.depth.id || !rlFramebufferComplete(shadow_.id))
            throw std::runtime_error("Mapa de sombras indisponivel nesta placa de video.");
        SetTextureFilter(shadow_.depth, TEXTURE_FILTER_POINT);
        SetTextureWrap(shadow_.depth, TEXTURE_WRAP_CLAMP);
        lightCamera_.position = Vector3Scale(sunDirection(), 75.0f);
        lightCamera_.target = {};
        lightCamera_.up = {0, 1, 0};
        lightCamera_.projection = CAMERA_ORTHOGRAPHIC;
        lightCamera_.fovy = 76;
        lightProjection_ = MatrixOrtho(-38, 38, -38, 38, 1, 150);
        lightViewProjection_ = MatrixMultiply(GetCameraMatrix(lightCamera_), lightProjection_);
    } catch (...) { release(); throw; }
}

void WorldLighting::release() {
    if (shadow_.id) rlUnloadFramebuffer(shadow_.id); // Also deletes the attached depth texture.
    for (Shader shader : {surface_, terrain_, character_, depth_}) if (shader.id) UnloadShader(shader);
    shadow_ = {}; surface_ = {}; terrain_ = {}; character_ = {}; depth_ = {};
}
WorldLighting::~WorldLighting() { release(); }

void WorldLighting::beginShadowPass() const {
    BeginTextureMode(shadow_);
    ClearBackground(WHITE);
    BeginMode3D(lightCamera_);
    rlSetMatrixProjection(lightProjection_);
    BeginShaderMode(depth_);
}
void WorldLighting::endShadowPass() const {
    EndShaderMode();
    EndMode3D();
    EndTextureMode();
}
void WorldLighting::prepare(Shader shader, Vector3 eye) const {
    const Vector3 sun = sunDirection();
    SetShaderValue(shader, GetShaderLocation(shader, "viewPosition"), &eye.x, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader, GetShaderLocation(shader, "sunDirection"), &sun.x, SHADER_UNIFORM_VEC3);
    SetShaderValueMatrix(shader, GetShaderLocation(shader, "lightVP"), lightViewProjection_);
    SetShaderValue(shader, GetShaderLocation(shader, "shadowMap"), &shadowSlot, SHADER_UNIFORM_INT);
    rlActiveTextureSlot(shadowSlot);
    rlEnableTexture(shadow_.depth.id);
    rlActiveTextureSlot(0);
}
void WorldLighting::finish() const {
    rlDrawRenderBatchActive();
    rlActiveTextureSlot(shadowSlot);
    rlDisableTexture();
    rlActiveTextureSlot(0);
}
} // namespace engine
