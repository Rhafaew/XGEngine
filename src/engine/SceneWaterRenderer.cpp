#include "engine/SceneWaterRenderer.hpp"
#include "engine/SceneLighting.hpp"
#include "rlgl.h"
#include <stdexcept>
namespace engine {
namespace {
const char *vertex = R"(#version 330
in vec3 vertexPosition;uniform mat4 mvp;out vec3 world;
void main(){world=vertexPosition;gl_Position=mvp*vec4(vertexPosition,1);}
)";
const char *fragment = R"(#version 330
in vec3 world;out vec4 finalColor;
uniform sampler2D bedMap;uniform int hasTerrain;uniform vec4 terrainGrid;
uniform vec3 eye;uniform vec3 shallowColor;uniform vec3 deepColor;uniform vec3 lightColor;
uniform float level;uniform float time;uniform float waves;uniform float waveSpeed;uniform float opacity;uniform float foamAmount;
float bedAt(vec2 p){
 if(hasTerrain==0)return level-4.;
 vec2 g=(p-terrainGrid.xy)/terrainGrid.z;
 if(min(g.x,g.y)<0.||max(g.x,g.y)>terrainGrid.w)return level-4.;
 ivec2 cell=ivec2(min(floor(g),vec2(terrainGrid.w-1.)));vec2 f=g-vec2(cell);
 float a=texelFetch(bedMap,cell,0).r,b=texelFetch(bedMap,cell+ivec2(1,0),0).r;
 float c=texelFetch(bedMap,cell+ivec2(0,1),0).r,d=texelFetch(bedMap,cell+ivec2(1,1),0).r;
 return f.x+f.y<=1.?a+(b-a)*f.x+(c-a)*f.y:d+(c-d)*(1.-f.x)+(b-d)*(1.-f.y);
}
void main(){
 float depth=level-bedAt(world.xz);if(depth<=0.)discard;
 float a=world.x*2.1+world.z*1.4+time*1.2*waveSpeed;
 float b=-world.x*1.3+world.z*2.6-time*.9*waveSpeed;
 float detail=1.-smoothstep(12.,90.,length(world-eye));
 vec3 n=normalize(vec3((cos(a)*.065+cos(b)*.04)*waves*detail,1.,sin(b)*.07*waves*detail));
 vec3 v=normalize(eye-world);float fresnel=pow(1.-abs(dot(n,v)),3.);
 vec3 color=mix(shallowColor,deepColor,smoothstep(.1,3.,depth));
 color=mix(color,vec3(.58,.73,.75),fresnel*.45);
 color+=(sin(a)+sin(b))*.012*waves*detail;
 float foam=(1.-smoothstep(.02,.25,depth))*(.55+.45*sin(world.x*3.+world.z*2.-time*1.8*waveSpeed));
 color=mix(color,vec3(.83,.88,.78),foam*foamAmount);
 finalColor=vec4(color*lightColor,opacity*mix(.45,1.,smoothstep(0.,1.5,depth)));
}
)";
} // namespace
SceneWaterRenderer::~SceneWaterRenderer() {
  clear();
}
void SceneWaterRenderer::clear() {
  if (bed_.id)
    UnloadTexture(bed_);
  if (shader_.id)
    UnloadShader(shader_);
  shader_={};bed_={};bedKey_=0;
}
void SceneWaterRenderer::draw(const SceneDocument &d, Camera3D camera,
                              float time) const {
  if (!d.water || !d.water->enabled)
    return;
  if (!shader_.id) {
    shader_ = LoadShaderFromMemory(vertex, fragment);
    if (!IsShaderValid(shader_))
      throw std::runtime_error("Falha no material da agua.");
  }
  const auto &w = *d.water;
  const auto &s = w.surface;
  const auto key = d.terrain ? d.terrain->signature(false) : 0;
  if (!bed_.id || bedKey_ != key) {
    std::vector<float> values;
    int width = 1;
    if (d.terrain) {
      width = d.terrain->cells + 1;
      values = d.terrain->heights;
      for (auto &v : values)
        v += d.terrain->origin.y;
    } else
      values = {-100};
    Image image{values.data(), width, width, 1, PIXELFORMAT_UNCOMPRESSED_R32};
    auto next = LoadTextureFromImage(image);
    if (!IsTextureValid(next))
      throw std::runtime_error("Falha na leitura do fundo da agua.");
    if (bed_.id)
      UnloadTexture(bed_);
    bed_ = next;
    bedKey_ = key;
    SetTextureFilter(bed_, TEXTURE_FILTER_POINT);
  }
  const int hasTerrain = d.terrain ? 1 : 0;
  float grid[4]{};
  if (d.terrain) {
    const auto &t = *d.terrain;
    grid[0] = t.origin.x;
    grid[1] = t.origin.z;
    grid[2] = t.spacing;
    grid[3] = float(t.cells);
  }
  const auto vec = [&](const char *name, Vector3 v) {
    SetShaderValue(shader_, GetShaderLocation(shader_, name), &v.x,
                   SHADER_UNIFORM_VEC3);
  };
  const auto scalar = [&](const char *name, float v) {
    SetShaderValue(shader_, GetShaderLocation(shader_, name), &v,
                   SHADER_UNIFORM_FLOAT);
  };
  vec("eye", camera.position);
  vec("shallowColor",
      {w.shallow.r / 255.f, w.shallow.g / 255.f, w.shallow.b / 255.f});
  vec("deepColor", {w.deep.r / 255.f, w.deep.g / 255.f, w.deep.b / 255.f});
  const auto l = effectiveLighting(d);
  vec("lightColor",
      {l.ambientColor.r / 255.f * l.ambientIntensity +
           (l.sunEnabled ? l.sunColor.r / 255.f * l.sunIntensity : 0),
       l.ambientColor.g / 255.f * l.ambientIntensity +
           (l.sunEnabled ? l.sunColor.g / 255.f * l.sunIntensity : 0),
       l.ambientColor.b / 255.f * l.ambientIntensity +
           (l.sunEnabled ? l.sunColor.b / 255.f * l.sunIntensity : 0)});
  scalar("level", s.level);
  scalar("time", time);
  scalar("waves", w.waves);
  scalar("waveSpeed", w.waveSpeed);
  scalar("opacity", w.opacity);
  scalar("foamAmount", w.foam);
  SetShaderValue(shader_, GetShaderLocation(shader_, "hasTerrain"), &hasTerrain,
                 SHADER_UNIFORM_INT);
  SetShaderValue(shader_, GetShaderLocation(shader_, "terrainGrid"), grid,
                 SHADER_UNIFORM_VEC4);
  BeginShaderMode(shader_);
  SetShaderValueTexture(shader_, GetShaderLocation(shader_, "bedMap"), bed_);
  rlDisableBackfaceCulling();
  rlDisableDepthMask();
  DrawPlane({s.center.x, s.level, s.center.y}, s.size, WHITE);
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
  rlEnableBackfaceCulling();
  EndShaderMode();
}
void SceneWaterRenderer::overlay(const SceneDocument &d, Camera3D camera,
                                 int width, int height) const {
  if (d.water && d.water->enabled &&
      d.water->surface.contains(camera.position) &&
      camera.position.y < d.water->surface.level - .04f)
    DrawRectangle(0, 0, width, height, Fade(d.water->deep, .24f));
}
} // namespace engine
