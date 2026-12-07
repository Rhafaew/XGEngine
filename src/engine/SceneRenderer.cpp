#include "engine/SceneRenderer.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneConnections.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneLighting.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneRenderValidation.hpp"
#include "engine/SceneResources.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <stdexcept>
namespace engine {
void validateProjectRendering(const ProjectDocument &project) {
  auto scenes = connectedScenes(SceneDocument::load(project.startScene),
                                project.startScene, project.file.parent_path());
  SceneRenderer validation;
  for (auto &entry : scenes) {
    auto &data = entry.second;
    data = runtimeResourceDocument(std::move(data));
    preflightResources(data);
    validation.load(data);
  }
}

namespace {
const char *vertex = R"(#version 330
in vec3 vertexPosition;in vec3 vertexNormal;in vec2 vertexTexCoord;in vec4 vertexColor;
out vec4 terrainPaint;
uniform mat4 mvp;uniform mat4 matModel;
out vec3 normal;out vec2 uv;out vec3 worldPosition;out vec3 localPosition;out vec3 localNormal;
void main(){terrainPaint=vertexColor;gl_Position=mvp*vec4(vertexPosition,1);normal=transpose(inverse(mat3(matModel)))*vertexNormal;uv=vertexTexCoord;worldPosition=vec3(matModel*vec4(vertexPosition,1));localPosition=vertexPosition;localNormal=vertexNormal;}
)";
const char *fragment = R"(#version 330
in vec3 normal;in vec2 uv;in vec3 worldPosition;in vec3 localPosition;in vec3 localNormal;
in vec4 terrainPaint;uniform int terrainColors;
uniform sampler2D texture0;uniform vec4 colDiffuse;uniform vec3 sun;uniform vec3 eye;
uniform int surfaceEnabled;uniform int surfaceGeneratedUV;uniform vec2 surfaceTiling;uniform float roughness;uniform float metallic;
uniform sampler2D normalMap;
uniform sampler2D ormMap;
uniform int surfaceMaps;
uniform vec3 sunRadiance;uniform vec3 ambientRadiance;
uniform int pointCount;uniform vec3 pointPosition[16];uniform vec3 pointRadiance[16];uniform float pointRange[16];
uniform sampler2D shadowMap;uniform mat4 lightVP;uniform int shadowEnabled;uniform float shadowTexel;
uniform float shadowBias;uniform float shadowNormalBias;uniform float shadowStrength;
out vec4 finalColor;
float visibility(vec3 n,vec3 l){
 if(shadowEnabled==0)return 1.0;
 vec4 q=lightVP*vec4(worldPosition+n*shadowNormalBias,1.0);vec3 p=q.xyz/q.w*.5+.5;
 if(p.z<=0.0||p.z>=1.0||p.x<=0.0||p.x>=1.0||p.y<=0.0||p.y>=1.0)return 1.0;
 float bias=shadowBias*(1.0+2.0*(1.0-max(dot(n,l),0.0))),blocked=0.0;
 for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)blocked+=p.z-bias>texture(shadowMap,p.xy+vec2(x,y)*shadowTexel).r?1.0:0.0;
 float edge=min(min(p.x,1.0-p.x),min(p.y,1.0-p.y));
 return 1.0-shadowStrength*blocked/9.0*smoothstep(0.0,.06,edge);
}
vec3 mappedNormal(vec3 n, vec2 coords) {
 vec3 px = dFdx(worldPosition), py = dFdy(worldPosition);
 vec2 tx = dFdx(coords), ty = dFdy(coords);
 float det = tx.x*ty.y - ty.x*tx.y;
 if (abs(det) < 1e-12) return n;
 vec3 tangent = (px*ty.y - py*tx.y)*sign(det);
 tangent -= n*dot(n,tangent);
 if (dot(tangent,tangent) < 1e-20) return n;
 tangent = normalize(tangent);
 vec3 bitangent = cross(n,tangent);
 if (dot(bitangent, (py*tx.x - px*ty.x)*sign(det)) < 0.0) bitangent = -bitangent;
 vec3 detail = texture(normalMap, coords).xyz*2.0 - 1.0;
 return normalize(tangent*detail.x + bitangent*detail.y + n*detail.z);
}
vec3 response(vec3 base,vec3 n,vec3 l,vec3 v,float rough,float metal){
 float diffuse=max(dot(n,l),0.0);
 if(surfaceEnabled==0)return base*diffuse;
 vec3 h=normalize(l+v);float power=mix(180.0,4.0,rough*rough);
 float shine=pow(max(dot(n,h),0.0),power)*(1.0-rough*.75);
 return (base*(1.0-metal)+mix(vec3(.04),base,metal)*shine*(2.0/.65))*diffuse;
}
void main(){
 vec2 coords=uv;
 if(surfaceEnabled==1 && surfaceGeneratedUV==1){vec3 n=abs(localNormal);coords=n.y>=n.x&&n.y>=n.z?localPosition.xz:(n.x>=n.z?localPosition.zy:localPosition.xy);}
 if (surfaceEnabled==1) coords*=surfaceTiling;
 vec4 a=texture(texture0,coords)*colDiffuse;
 if(terrainColors==1)a*=terrainPaint;
 if(a.a<.3)discard;
 vec3 n=normalize(normal),l=normalize(sun),v=normalize(eye-worldPosition);
 float ao=1.0, rough=roughness, metal=metallic;
 float shadow=visibility(n,l);
 if (surfaceEnabled==1) {
  if ((surfaceMaps & 1)!=0) n=mappedNormal(n,coords);
  if ((surfaceMaps & 2)!=0) {
   vec3 orm=texture(ormMap,coords).rgb;
   ao=orm.r; rough=clamp(rough*orm.g,.04,1.0); metal*=orm.b;
  }
 }
 vec3 color=a.rgb*ambientRadiance*ao+response(a.rgb,n,l,v,rough,metal)*sunRadiance*shadow;
 for(int i=0;i<pointCount;i++){
  vec3 delta=pointPosition[i]-worldPosition;float d=length(delta),falloff=max(1.0-d/pointRange[i],0.0);
  color+=response(a.rgb,n,delta/max(d,.0001),v,rough,metal)*pointRadiance[i]*falloff*falloff/(1.0+.15*d*d);
 }
 finalColor=vec4(color,a.a);
}
)";
const char *depthFragment = R"(#version 330
in vec2 uv;in vec3 localPosition;in vec3 localNormal;
uniform sampler2D texture0;uniform vec4 colDiffuse;uniform int surfaceEnabled;uniform int surfaceGeneratedUV;uniform vec2 surfaceTiling;
void main(){
 vec2 coords=uv;
 if(surfaceEnabled==1&&surfaceGeneratedUV==1){vec3 n=abs(localNormal);coords=n.y>=n.x&&n.y>=n.z?localPosition.xz:(n.x>=n.z?localPosition.zy:localPosition.xy);}
 if(texture(texture0,coords*(surfaceEnabled==1?surfaceTiling:vec2(1))).a*colDiffuse.a<.3)discard;
}
)";
void validateModel(Model model) {
  if (model.meshCount < 1 || model.meshCount > 256)
    throw std::runtime_error("GLB sem malhas estaticas validas.");
  if (model.materialCount < 1 || model.materialCount > 257 ||
      !model.meshMaterial)
    throw std::runtime_error("GLB sem materiais validos.");
  for (int i = 0; i < model.meshCount; ++i)
    if (model.meshMaterial[i] < 0 ||
        model.meshMaterial[i] >= model.materialCount)
      throw std::runtime_error("Parte de malha referencia material ausente.");
  int vertices = 0;
  for (int i = 0; i < model.meshCount; ++i)
    vertices += model.meshes[i].vertexCount;
  if (vertices > 1000000)
    throw std::runtime_error("GLB excede um milhao de vertices nesta versao.");
}
std::vector<int> usedMaterialSlots(const Model &model) {
  std::vector<int> slots(model.meshMaterial, model.meshMaterial + model.meshCount);
  std::sort(slots.begin(), slots.end());
  slots.erase(std::unique(slots.begin(), slots.end()), slots.end());
  return slots;
}
} // namespace
namespace {
SceneRenderer::ResourceStats liveStats;
void account(SceneRenderer::ResourceStats &a,
             const SceneRenderer::ResourceStats &b, bool add = true) {
  if (add) {
    a.models += b.models;
    a.textures += b.textures;
    a.meshes += b.meshes;
    a.triangles += b.triangles;
    a.cpuBytes += b.cpuBytes;
    a.gpuBytes += b.gpuBytes;
  } else {
    a.models -= b.models;
    a.textures -= b.textures;
    a.meshes -= b.meshes;
    a.triangles -= b.triangles;
    a.cpuBytes -= b.cpuBytes;
    a.gpuBytes -= b.gpuBytes;
  }
}
std::uint64_t textureBytes(Texture2D t) {
  std::uint64_t total = 0;
  int w = t.width, h = t.height;
  for (int mip = 0; mip < t.mipmaps; ++mip) {
    total += GetPixelDataSize(w, h, t.format);
    w = std::max(1, w / 2);
    h = std::max(1, h / 2);
  }
  return total;
}
SceneRenderer::ResourceStats modelStats(Model m) {
  SceneRenderer::ResourceStats s;
  s.models = 1;
  s.meshes = m.meshCount;
  for (int i = 0; i < m.meshCount; ++i) {
    const auto &v = m.meshes[i];
    s.triangles += v.triangleCount;
    const auto bytes = std::uint64_t(v.vertexCount) * sizeof(float);
    s.cpuBytes += bytes * ((v.vertices ? 3 : 0) + (v.normals ? 3 : 0) +
                           (v.texcoords ? 2 : 0) + (v.texcoords2 ? 2 : 0) +
                           (v.tangents ? 4 : 0));
    if (v.colors)
      s.cpuBytes += std::uint64_t(v.vertexCount) * 4;
    if (v.indices)
      s.cpuBytes += std::uint64_t(v.triangleCount) * 3 * sizeof(unsigned short);
  }
  s.gpuBytes = s.cpuBytes;
  std::set<unsigned> seen;
  for (int i = 0; i < m.materialCount; ++i)
    for (int j = 0; j < 12; ++j) {
      const auto t = m.materials[i].maps[j].texture;
      if (t.id && t.id != rlGetTextureIdDefault() && seen.insert(t.id).second) {
        ++s.textures;
        s.gpuBytes += textureBytes(t);
      }
    }
  return s;
}
} // namespace
SceneRenderer::SceneRenderer() {
  shader_ = LoadShaderFromMemory(vertex, fragment);
  if (!IsShaderValid(shader_))
    throw std::runtime_error("Falha ao criar shader do editor.");
  shader_.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(shader_, "normalMap");
  shader_.locs[SHADER_LOC_MAP_METALNESS] = GetShaderLocation(shader_, "ormMap");
  depthShader_ = LoadShaderFromMemory(vertex, depthFragment);
  if (!IsShaderValid(depthShader_)) {
    UnloadShader(shader_);
    throw std::runtime_error("Falha no shader de sombras.");
  }
}
SceneRenderer::~SceneRenderer() {
  textures_.clear();
  resources_.clear();
  releaseShadow();
  UnloadShader(depthShader_);
  UnloadShader(shader_);
}
SceneRenderer::TextureResource::~TextureResource() {
  account(liveStats, stats, false);
  if (texture.id)
    UnloadTexture(texture);
}
int SceneRenderer::materialSlots(const std::string &asset) const {
  const auto it = resources_.find(asset);
  return it == resources_.end() ? 0 : int(it->second->slots.size());
}
SceneRenderer::Resource::~Resource() {
  account(liveStats, stats, false);
  std::set<unsigned int> textures;
  for (int i = 0; i < model.materialCount; ++i)
    for (int m = 0; m < 12; ++m) {
      const auto t = model.materials[i].maps[m].texture;
      if (t.id && t.id != rlGetTextureIdDefault() &&
          textures.insert(t.id).second)
        UnloadTexture(t);
    }
  if (model.meshCount)
    UnloadModel(model);
}
SceneRenderer::ResourceStats SceneRenderer::liveResources() {
  return liveStats;
}
std::vector<SceneRenderer::ResourceInfo> SceneRenderer::resourceInfo() const {
  std::vector<ResourceInfo> rows;
  std::set<const Resource *> seen;
  for (const auto &r : resources_)
    if (seen.insert(r.second.get()).second)
      rows.push_back({r.second->file, r.second->stats});
  for (const auto &t : textures_)
    rows.push_back({t.first, t.second->stats});
  return rows;
}
SceneRenderer::ResourceStats SceneRenderer::resourceStats() const {
  ResourceStats s;
  for (const auto &r : resourceInfo())
    account(s, r.stats);
  return s;
}
int SceneRenderer::uniform(Shader shader, const char *name) const {
  const auto key = std::make_pair(shader.id, std::string(name));
  const auto it = uniforms_.find(key);
  if (it != uniforms_.end())
    return it->second;
  return uniforms_.emplace(key, GetShaderLocation(shader, name)).first->second;
}
void SceneRenderer::load(const SceneDocument &document) {
  const auto start = GetTime();
  LoadStats stats;
  document.validate();
  std::map<std::string, std::shared_ptr<Resource>> next;
  ensureNativeFileAccess();
  for (const auto &asset : document.assets) {
    const auto hash = modelFileHash(asset.file);
    std::shared_ptr<Resource> r;
    for (const auto *pool : {&next, &resources_})
      for (const auto &old : *pool)
        if (old.second->file == asset.file && old.second->hash == hash) {
          r = old.second;
          break;
        }
    if (r)
      ++stats.reused;
    else {
      validateStaticGlb(asset.file);
      r = std::make_shared<Resource>();
      r->file = asset.file;
      r->hash = hash;
      r->model = LoadModel(asset.file.u8string().c_str());
      validateModel(r->model);
      for (int i = 0; i < r->model.materialCount; ++i)
        r->model.materials[i].shader = shader_;
      r->slots = usedMaterialSlots(r->model);
      r->stats = modelStats(r->model);
      account(liveStats, r->stats);
      ++stats.uploaded;
    }
    const auto actual = GetModelBoundingBox(r->model);
    if (Vector3Distance(actual.min, asset.bounds.min) > .005f ||
        Vector3Distance(actual.max, asset.bounds.max) > .005f)
      throw std::runtime_error("Malha e limites exportados diferem; exporte "
                               "novamente pelo Blender: " +
                               asset.file.u8string());
    next.emplace(asset.id, std::move(r));
  }
  std::map<std::filesystem::path, std::shared_ptr<TextureResource>> textures;
  std::uint64_t bytes = 0;
  const auto loadTexture = [&](const std::filesystem::path &file) {
      if (file.empty() || textures.count(file))
        return;
      if (textures.size() >= 64)
        throw std::runtime_error("Limite de 64 texturas ativas por cena.");
      validateTexturePng(file);
      const auto hash = modelFileHash(file);
      std::shared_ptr<TextureResource> r;
      const auto old = textures_.find(file);
      if (old != textures_.end() && old->second->hash == hash) {
        r = old->second;
        ++stats.reused;
      } else {
        r = std::make_shared<TextureResource>();
        r->file = file;
        r->hash = hash;
        r->texture = LoadTexture(file.u8string().c_str());
        if (!IsTextureValid(r->texture))
          throw std::runtime_error("Textura PNG invalida: " +
                                   file.u8string());
        SetTextureFilter(r->texture, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(r->texture, TEXTURE_WRAP_REPEAT);
        r->stats.textures = 1;
        r->stats.gpuBytes = textureBytes(r->texture);
        account(liveStats, r->stats);
        ++stats.uploaded;
      }
      bytes += std::uint64_t(r->texture.width) * r->texture.height * 4;
      if (bytes > 256 * 1024 * 1024)
        throw std::runtime_error(
            "Texturas ativas excedem 256 MiB descompactados.");
      textures.emplace(file, std::move(r));
  };
  for (const auto &o : document.objects)
    for (const auto &binding : o.materials) {
      if (binding.slot >= int(next.at(o.asset)->slots.size()))
        throw std::runtime_error("Parte de material nao existe no modelo: " + o.name);
      const auto values = effectiveMaterial(document, binding);
      for (const auto &ch : materialChannels)
        loadTexture(values.*ch.path);
    }
  resources_ = std::move(next);
  textures_ = std::move(textures);
  if (!document.terrain)
    terrainMesh_.clear();
  if (!document.water || !document.water->enabled)
    waterRenderer_.clear();
  collisionKey_.clear();
  collisionCache_ = {};
  stats.milliseconds = (GetTime() - start) * 1000;
  loadStats_ = stats;
}
void SceneRenderer::draw(const SceneDocument &document, Vector3 eye, Color tint,
                         bool editorView) const {
  const auto start = GetTime();
  drawStats_ = {};
  const float sun[]{document.sun.x, document.sun.y, document.sun.z};
  SetShaderValue(shader_, uniform(shader_, "sun"), sun, SHADER_UNIFORM_VEC3);
  SetShaderValue(shader_, uniform(shader_, "eye"), &eye.x, SHADER_UNIFORM_VEC3);
  const auto lighting = effectiveLighting(document);
  const auto radiance = [](Color c, float value) {
    return Vector3{c.r / 255.f * value, c.g / 255.f * value,
                   c.b / 255.f * value};
  };
  const auto sunColor = radiance(
      lighting.sunColor, lighting.sunEnabled ? lighting.sunIntensity : 0);
  const auto ambient =
      radiance(lighting.ambientColor, lighting.ambientIntensity);
  SetShaderValue(shader_, uniform(shader_, "sunRadiance"), &sunColor.x,
                 SHADER_UNIFORM_VEC3);
  SetShaderValue(shader_, uniform(shader_, "ambientRadiance"), &ambient.x,
                 SHADER_UNIFORM_VEC3);
  const SceneGraph graph(document);
  std::array<Vector3, maxPointLights> positions{}, colors{};
  std::array<float, maxPointLights> ranges{};
  int count = 0;
  for (std::size_t i = 0; i < document.objects.size(); ++i) {
    const auto &o = document.objects[i];
    if (!o.pointLight || !o.pointLight->enabled ||
        (editorView && graph.hidden(i)))
      continue;
    const auto &l = *o.pointLight;
    positions[count] = Vector3Transform({}, graph.world(i));
    colors[count] = radiance(l.color, l.intensity);
    ranges[count] = l.range;
    if (++count == maxPointLights)
      break;
  }
  SetShaderValue(shader_, uniform(shader_, "pointCount"), &count,
                 SHADER_UNIFORM_INT);
  if (count) {
    SetShaderValueV(shader_, uniform(shader_, "pointPosition"),
                    positions.data(), SHADER_UNIFORM_VEC3, count);
    SetShaderValueV(shader_, uniform(shader_, "pointRadiance"), colors.data(),
                    SHADER_UNIFORM_VEC3, count);
    SetShaderValueV(shader_, uniform(shader_, "pointRange"), ranges.data(),
                    SHADER_UNIFORM_FLOAT, count);
  }
  const int enabled = shadowReady_ && lighting.shadowQuality > 0 &&
                      lighting.sunEnabled && lighting.sunIntensity > 0;
  SetShaderValue(shader_, uniform(shader_, "shadowEnabled"), &enabled,
                 SHADER_UNIFORM_INT);
  if (enabled) {
    const int slot = 10;
    const float texel = 1.f / shadow_.depth.width;
    SetShaderValueMatrix(shader_, uniform(shader_, "lightVP"), lightVP_);
    SetShaderValue(shader_, uniform(shader_, "shadowMap"), &slot,
                   SHADER_UNIFORM_INT);
    SetShaderValue(shader_, uniform(shader_, "shadowTexel"), &texel,
                   SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, uniform(shader_, "shadowBias"),
                   &lighting.shadowBias, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, uniform(shader_, "shadowNormalBias"),
                   &lighting.shadowNormalBias, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, uniform(shader_, "shadowStrength"),
                   &lighting.shadowStrength, SHADER_UNIFORM_FLOAT);
    rlActiveTextureSlot(slot);
    rlEnableTexture(shadow_.depth.id);
    rlActiveTextureSlot(0);
  }
  drawGeometry(document, tint, editorView, false, graph);
  drawStats_.cpuMs = (GetTime() - start) * 1000;
}
void SceneRenderer::drawGeometry(const SceneDocument &document, Color tint,
                                 bool editorView, bool depth,
                                 const SceneGraph &graph) const {
  const auto shader = depth ? depthShader_ : shader_;
  const int disabled = 0, enabled = 1;
  if (document.terrain) {
    SetShaderValue(shader, uniform(shader, "surfaceEnabled"), &disabled,
                   SHADER_UNIFORM_INT);
    if (!depth)
      SetShaderValue(shader, uniform(shader, "terrainColors"), &enabled,
                     SHADER_UNIFORM_INT);
    terrainMesh_.draw(*document.terrain, shader, tint);
    if (depth)
      ++lightingStats_.shadowMeshes;
  }
  if (!depth)
    SetShaderValue(shader, uniform(shader, "terrainColors"), &disabled,
                   SHADER_UNIFORM_INT);
  const ViewFrustum frustum(
      MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection()));
  for (std::size_t i = 0; i < document.objects.size(); ++i) {
    const auto &object = document.objects[i];
    if (object.asset.empty() || !object.modelEnabled ||
        (editorView && graph.hidden(i)))
      continue;
    const auto found = resources_.find(object.asset);
    if (found == resources_.end())
      continue;
    auto &model = found->second->model;
    if (depth &&
        !intersectsShadow(
            matrixBounds(graph.world(i), document.asset(object.asset)->bounds),
            lightVP_))
      continue;
    if (!depth) {
      ++drawStats_.considered;
      if (cullingEnabled &&
          !frustum.intersects(matrixBounds(
              graph.world(i), document.asset(object.asset)->bounds))) {
        ++drawStats_.culled;
        continue;
      }
      ++drawStats_.visible;
      drawStats_.meshes += model.meshCount;
      for (int mesh = 0; mesh < model.meshCount; ++mesh)
        drawStats_.triangles += model.meshes[mesh].triangleCount;
    }
    const auto original = model.transform;
    model.transform = graph.world(i);
    SetShaderValue(shader, uniform(shader, "surfaceEnabled"), &disabled,
                   SHADER_UNIFORM_INT);
    if (!depth && object.materials.empty())
      DrawModel(model, {}, 1, tint);
    else
      for (int mesh = 0; mesh < model.meshCount; ++mesh) {
        const auto slot = model.meshMaterial[mesh];
        auto material = model.materials[slot];
        material.shader = shader;
        std::array<MaterialMap, 12> maps;
        std::copy_n(material.maps, maps.size(), maps.begin());
        material.maps = maps.data();
        const auto &slots = found->second->slots;
        const auto logical =
            int(std::find(slots.begin(), slots.end(), slot) - slots.begin());
        const auto *binding = materialBinding(object, logical);
        if (binding) {
          const auto values = effectiveMaterial(document, *binding);
          maps[MATERIAL_MAP_ALBEDO].color = values.color;
          maps[MATERIAL_MAP_ALBEDO].texture = {
              rlGetTextureIdDefault(), 1, 1, 1,
              PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
          if (!values.texture.empty()) {
            const auto texture = textures_.find(values.texture);
            if (texture != textures_.end())
              maps[MATERIAL_MAP_ALBEDO].texture = texture->second->texture;
          }
          SetShaderValue(shader, uniform(shader, "surfaceEnabled"), &enabled,
                         SHADER_UNIFORM_INT);
          const int generated = model.meshes[mesh].texcoords ? 0 : 1;
          SetShaderValue(shader, uniform(shader, "surfaceGeneratedUV"),
                         &generated, SHADER_UNIFORM_INT);
          SetShaderValue(shader, uniform(shader, "surfaceTiling"),
                         &values.tiling.x, SHADER_UNIFORM_VEC2);
          if (!depth) {
            int flags = 0;
            const auto bindMap = [&](const std::filesystem::path &file, int slot, int bit) {
              auto &map = maps[slot].texture;
              map = {};
              if (file.empty()) return;
              auto it = textures_.find(file);
              if (it != textures_.end()) {
                map = it->second->texture;
                flags |= bit;
              }
            };
            bindMap(values.normalMap, MATERIAL_MAP_NORMAL, 1);
            bindMap(values.ormMap, MATERIAL_MAP_METALNESS, 2);
            SetShaderValue(shader, uniform(shader, "surfaceMaps"), &flags, SHADER_UNIFORM_INT);
            SetShaderValue(shader, uniform(shader, "roughness"),
                           &values.roughness, SHADER_UNIFORM_FLOAT);
            SetShaderValue(shader, uniform(shader, "metallic"),
                           &values.metallic, SHADER_UNIFORM_FLOAT);
          }
        } else
          SetShaderValue(shader, uniform(shader, "surfaceEnabled"), &disabled,
                         SHADER_UNIFORM_INT);
        maps[MATERIAL_MAP_ALBEDO].color =
            ColorTint(maps[MATERIAL_MAP_ALBEDO].color, tint);
        DrawMesh(model.meshes[mesh], material, graph.world(i));
        if (depth)
          ++lightingStats_.shadowMeshes;
      }
    model.transform = original;
  }
  SetShaderValue(shader, uniform(shader, "surfaceEnabled"), &disabled,
                 SHADER_UNIFORM_INT);
}
void SceneRenderer::releaseShadow() const {
  if (shadow_.id)
    rlUnloadFramebuffer(shadow_.id);
  shadow_ = {};
  shadowReady_ = false;
}
void SceneRenderer::prepareLighting(
    const SceneDocument &document, Camera3D camera, bool editorView,
    const std::function<void(Shader)> &dynamicCasters) const {
  shadowReady_ = false;
  lightingStats_ = {};
  const auto lighting = effectiveLighting(document);
  const int size = shadowResolution(lighting.shadowQuality);
  if (!size || !lighting.sunEnabled || lighting.sunIntensity <= 0 ||
      lighting.shadowStrength <= 0) {
    releaseShadow();
    failedShadowResolution_ = 0;
    return;
  }
  if (failedShadowResolution_ == size) {
    lightingStats_.warning = "Mapa de sombras indisponivel na GPU; reduza a "
                             "qualidade ou desative sombras.";
    return;
  }
  if (shadow_.texture.width != size) {
    // Allocate a candidate before replacing a valid map. Failure leaves a
    // usable unshadowed view.
    RenderTexture2D candidate{};
    candidate.id = rlLoadFramebuffer();
    candidate.texture.width = candidate.texture.height = size;
    if (candidate.id) {
      candidate.depth.id = rlLoadTextureDepth(size, size, false);
      candidate.depth.width = candidate.depth.height = size;
      candidate.depth.mipmaps = 1;
      rlFramebufferAttach(candidate.id, candidate.depth.id, RL_ATTACHMENT_DEPTH,
                          RL_ATTACHMENT_TEXTURE2D, 0);
    }
    const bool complete = candidate.id && candidate.depth.id &&
                          rlFramebufferComplete(candidate.id);
    rlDisableFramebuffer();
    if (!complete) {
      if (candidate.id)
        rlUnloadFramebuffer(candidate.id);
      lightingStats_.warning = "Mapa de sombras indisponivel na GPU; reduza a "
                               "qualidade ou desative sombras.";
      failedShadowResolution_ = size;
      return;
    }
    SetTextureFilter(candidate.depth, TEXTURE_FILTER_POINT);
    SetTextureWrap(candidate.depth, TEXTURE_WRAP_CLAMP);
    releaseShadow();
    shadow_ = candidate;
    failedShadowResolution_ = 0;
  }
  const auto view = sceneShadowView(camera.target, document.sun,
                                    lighting.shadowDistance, size);
  lightVP_ = view.viewProjection;
  const auto begin = GetTime();
  BeginTextureMode(shadow_);
  ClearBackground(WHITE);
  BeginMode3D(view.camera);
  rlSetMatrixProjection(view.projection);
  const SceneGraph graph(document);
  drawGeometry(document, WHITE, editorView, true, graph);
  if (dynamicCasters)
    dynamicCasters(depthShader_);
  EndMode3D();
  EndTextureMode();
  shadowReady_ = true;
  lightingStats_.resolution = size;
  lightingStats_.shadowCpuMs = (GetTime() - begin) * 1000;
}
void SceneRenderer::finishLighting() const {
  rlDrawRenderBatchActive();
  rlActiveTextureSlot(10);
  rlDisableTexture();
  rlActiveTextureSlot(0);
}
std::size_t SceneRenderer::drawCollisions(const SceneDocument &document,
                                          bool editorView) const {
  const SceneGraph graph(document);
  const ViewFrustum frustum(
      MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection()));
  std::size_t drawn = 0;
  for (std::size_t i = 0; i < document.objects.size() && drawn < 256; ++i) {
    const auto &o = document.objects[i];
    const auto bounds = localColliderBounds(document, o);
    if (!bounds || (editorView && graph.hidden(i)) ||
        !frustum.intersects(matrixBounds(graph.world(i), *bounds)))
      continue;
    drawCollider(
        document, o, graph.world(i),
        o.boxCollider.sensor
            ? VIOLET
            : (o.rigidBody && o.rigidBody->enabled ? ORANGE : SKYBLUE));
    ++drawn;
  }
  if (document.terrain) {
    rlEnableWireMode();
    terrainMesh_.draw(*document.terrain,
                      {rlGetShaderIdDefault(), rlGetShaderLocsDefault()},
                      Fade(SKYBLUE, .5f));
    rlDisableWireMode();
  }
  return drawn;
}
RayCollision SceneRenderer::raycast(const SceneDocument &document, Ray ray,
                                    bool editorView) const {
  RayCollision nearest{};
  nearest.distance = INFINITY;
  if (document.terrain)
    nearest = document.terrain->raycast(ray);
  const SceneGraph graph(document);
  for (std::size_t i = 0; i < document.objects.size(); ++i) {
    const auto &object = document.objects[i];
    const auto bounds = localColliderBounds(document, object);
    if (!bounds || object.boxCollider.sensor || (editorView && graph.hidden(i)))
      continue;
    const auto boxHit =
        GetRayCollisionBox(ray, matrixBounds(graph.world(i), *bounds));
    if (!boxHit.hit)
      continue;
    // Custom boxes use the same world AABB as the current physics. Fitted
    // colliders retain mesh-precise placement rays from previous versions.
    if (object.boxCollider.shape == ColliderShape::OrientedBox) {
      const auto inverse = MatrixInvert(graph.world(i));
      Ray local{
          Vector3Transform(ray.position, inverse),
          Vector3Transform(Vector3Add(ray.position, ray.direction), inverse)};
      local.direction = Vector3Subtract(local.direction, local.position);
      const auto hit = GetRayCollisionBox(local, *bounds);
      if (hit.hit) {
        RayCollision result = hit;
        result.point = Vector3Transform(hit.point, graph.world(i));
        result.distance = Vector3Distance(ray.position, result.point);
        const auto normalMatrix = MatrixTranspose(inverse);
        result.normal = Vector3Normalize(Vector3{
            normalMatrix.m0 * hit.normal.x + normalMatrix.m4 * hit.normal.y +
                normalMatrix.m8 * hit.normal.z,
            normalMatrix.m1 * hit.normal.x + normalMatrix.m5 * hit.normal.y +
                normalMatrix.m9 * hit.normal.z,
            normalMatrix.m2 * hit.normal.x + normalMatrix.m6 * hit.normal.y +
                normalMatrix.m10 * hit.normal.z});
        if (result.distance < nearest.distance)
          nearest = result;
      }
      continue;
    }
    if (!object.boxCollider.fitModel) {
      if (boxHit.distance < nearest.distance)
        nearest = boxHit;
      continue;
    }
    const auto resource = resources_.find(object.asset);
    if (resource == resources_.end())
      continue;
    const auto matrix = graph.world(i);
    const auto &model = resource->second->model;
    for (int i = 0; i < model.meshCount; ++i) {
      const auto hit = GetRayCollisionMesh(ray, model.meshes[i], matrix);
      if (hit.hit && hit.distance < nearest.distance)
        nearest = hit;
    }
  }
  return nearest;
}
void SceneRenderer::drawCollider(const SceneDocument &document,
                                 const SceneObject &object, Matrix world,
                                 Color tint) const {
  const auto box = localColliderBounds(document, object);
  if (!box)
    return;
  if (object.boxCollider.shape == ColliderShape::WorldBox) {
    DrawBoundingBox(matrixBounds(world, *box), tint);
    return;
  }
  if (object.boxCollider.shape == ColliderShape::OrientedBox) {
    Vector3 points[8];
    for (int i = 0; i < 8; ++i)
      points[i] = Vector3Transform({i & 1 ? box->max.x : box->min.x,
                                    i & 2 ? box->max.y : box->min.y,
                                    i & 4 ? box->max.z : box->min.z},
                                   world);
    for (int i = 0; i < 8; ++i)
      for (int axis : {1, 2, 4})
        if (!(i & axis))
          DrawLine3D(points[i], points[i | axis], tint);
    return;
  }
  const auto resource = resources_.find(object.asset);
  if (resource == resources_.end())
    return;
  rlEnableWireMode();
  const auto &model = resource->second->model;
  for (int i = 0; i < model.meshCount; ++i) {
    auto material = model.materials[model.meshMaterial[i]];
    MaterialMap maps[12];
    std::copy_n(material.maps, 12, maps);
    maps[MATERIAL_MAP_DIFFUSE].color = tint;
    maps[MATERIAL_MAP_DIFFUSE].texture.id = rlGetTextureIdDefault();
    material.maps = maps;
    material.shader = {rlGetShaderIdDefault(), rlGetShaderLocsDefault()};
    DrawMesh(model.meshes[i], material, world);
  }
  rlDisableWireMode();
}
Scene SceneRenderer::collisions(const SceneDocument &document) const {
  std::ostringstream key;
  key << std::setprecision(9);
  if (document.terrain)
    key << "terrain:" << document.terrain->signature(false) << ";";
  for (const auto &a : document.assets)
    key << std::quoted(a.id) << '|' << std::quoted(a.file.u8string()) << '|'
        << a.bounds.min.x << ',' << a.bounds.min.y << ',' << a.bounds.min.z
        << ',' << a.bounds.max.x << ',' << a.bounds.max.y << ','
        << a.bounds.max.z << ';';
  for (const auto &o : document.objects) {
    key << std::quoted(o.id) << '|' << std::quoted(o.parent) << '|'
        << std::quoted(o.asset) << '|' << o.collision << '|'
        << o.boxCollider.enabled << '|' << o.boxCollider.fitModel << '|'
        << int(o.boxCollider.shape) << '|';
    key << o.boxCollider.sensor << ',' << o.boxCollider.filter.layer << ','
        << o.boxCollider.filter.mask << ';';
    if (o.rigidBody) {
      const auto &b = *o.rigidBody;
      key << b.enabled << ',' << b.lockRotation << ',' << b.mass << ','
          << b.gravityScale << ',' << b.friction << ',' << b.restitution << ','
          << b.linearDamping << ',' << b.angularDamping << ',' << b.velocity.x
          << ',' << b.velocity.y << ',' << b.velocity.z << ';';
    }
    for (float v :
         {o.position.x, o.position.y, o.position.z, o.rotation.x, o.rotation.y,
          o.rotation.z, o.rotation.w, o.scale.x, o.scale.y, o.scale.z,
          o.boxCollider.center.x, o.boxCollider.center.y,
          o.boxCollider.center.z, o.boxCollider.size.x, o.boxCollider.size.y,
          o.boxCollider.size.z})
      key << v << ',';
    key << ';';
  }
  const auto signature = key.str();
  if (!collisionCache_.collisionWorld || signature != collisionKey_) {
    auto next = sceneCollisions(document);
    collisionCache_ = std::move(next);
    collisionKey_ = signature;
  }
  return collisionCache_;
}
BoundingBox SceneRenderer::inspect(const std::filesystem::path &file, int *slotCount) const {
  validateStaticGlb(file);
  Resource r;
  ensureNativeFileAccess();
  r.model = LoadModel(file.u8string().c_str());
  validateModel(r.model);
  if (slotCount)
    *slotCount = int(usedMaterialSlots(r.model).size());
  return GetModelBoundingBox(r.model);
}
} // namespace engine
