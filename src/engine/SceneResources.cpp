#include "engine/SceneResources.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneMaterials.hpp"
#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
namespace engine {
namespace fs = std::filesystem;
namespace {
template <class S, class F> void visit(S &scene, F f) {
  for (auto &a : scene.assets)
    f(a.file, ResourceType::Model, "Modelo " + a.id, std::string{});
  for (auto &m : scene.materials)
    for (const auto &ch : materialChannels)
      f(m.values.*ch.path, ResourceType::Texture, "Material " + m.name + " | " + ch.label, std::string{});
  if (scene.character)
    f(scene.character->model, ResourceType::Character, "Personagem",
      std::string{});
  if (scene.audio)
    for (int i = 0; i < audioCueCount; ++i)
      f(scene.audio->cues[i].file, ResourceType::Audio, audioCueName(i),
        std::string{});
  const auto object = [&](auto &o, const std::string &prefix) {
    for (auto &m : o.materials)
      if (m.overrideValues)
        for (const auto &ch : materialChannels)
          f((*m.overrideValues).*ch.path, ResourceType::Texture, prefix + "Material local | " + ch.label, o.id);
    if (o.audioSource)
      f(o.audioSource->file, ResourceType::Audio, prefix + "Fonte sonora",
        o.id);
  };
  for (auto &o : scene.objects)
    object(o, "");
  for (auto &p : scene.prefabs)
    for (auto &b : p.bindings)
      object(b.base, "Base de prefab: ");
}
void validate(ResourceType type, const fs::path &file) {
  switch (type) {
  case ResourceType::Model:
    validateStaticGlb(file);
    break;
  case ResourceType::Texture:
    validateTextureImage(file);
    break;
  case ResourceType::Character:
    (void)inspectCharacter(file);
    break;
  case ResourceType::Audio:
    (void)readAudioClip(file);
    break;
  }
}
} // namespace
const char *resourceTypeName(ResourceType type) {
  switch (type) {
  case ResourceType::Model:
    return "Modelo GLB";
  case ResourceType::Texture:
    return "Textura PNG";
  case ResourceType::Character:
    return "Personagem GLB";
  case ResourceType::Audio:
    return "Audio WAV";
  }
  return "Recurso";
}
std::vector<SceneResource> sceneResources(const SceneDocument &scene) {
  std::vector<SceneResource> out;
  std::map<std::pair<ResourceType, fs::path>, std::size_t> keys;
  visit(scene, [&](const auto &file, auto type, const auto &origin,
                   const auto &object) {
    if (file.empty())
      return;
    std::error_code error;
    auto key = fs::weakly_canonical(file, error);
    if (error)
      key = file.lexically_normal();
    const auto inserted = keys.emplace(std::make_pair(type, key), out.size());
    if (inserted.second) {
      error.clear();
      const bool present = fs::is_regular_file(file, error);
      out.push_back({type, file, {}, !present || bool(error)});
    }
    out[inserted.first->second].references.push_back({origin, object});
  });
  return out;
}
SceneDocument runtimeResourceDocument(SceneDocument scene) {
  scene.prefabs.clear();
  scene.prefabId.clear();
  scene.source.clear();
  scene.blender.clear();
  scene.deleted.clear();
  std::set<std::string> used;
  for (const auto &o : scene.objects)
    used.insert(o.asset);
  scene.assets.erase(
      std::remove_if(scene.assets.begin(), scene.assets.end(),
                     [&](const auto &a) { return !used.count(a.id); }),
      scene.assets.end());
  retainUsedMaterials(scene);
  return scene;
}
void preflightResources(const SceneDocument &scene) {
  std::string errors;
  for (const auto &r : sceneResources(scene)) {
    try {
      validate(r.type, r.file);
    } catch (const std::exception &e) {
      errors += std::string(resourceTypeName(r.type)) + " | " +
                r.file.u8string() + " | " + r.references.front().origin + ": " +
                e.what() + "\n";
    }
  }
  if (!errors.empty())
    throw std::runtime_error("Dependencias invalidas:\n" + errors);
  if (scene.character)
    validateCharacterBindings(*scene.character,
                              inspectCharacter(scene.character->model));
  (void)loadSceneAudio(scene, true);
}
void requireResourceDestination(const fs::path &file, const fs::path &root) {
  if (!pathInside(file, root) || fs::is_symlink(file))
    throw std::runtime_error("Destino de recurso redirecionado para fora do "
                             "projeto ou substituido por link.");
}
void copySceneResources(SceneDocument &scene, const fs::path &folder) {
  preflightResources(scene);
  // Caller owns this unique staging folder. Publish scene only after
  // validation.
  fs::create_directories(folder);
  std::map<std::pair<ResourceType, fs::path>, fs::path> copied;
  visit(scene, [&](auto &file, auto type, const auto &, const auto &) {
    if (file.empty())
      return;
    const auto key = std::make_pair(type, fs::weakly_canonical(file));
    if (!copied.count(key)) {
      const auto extension = type == ResourceType::Texture ? ".png"
                             : type == ResourceType::Audio ? ".wav"
                             : type == ResourceType::Character
                                 ? ".character.glb"
                                 : ".glb";
      const auto target = fs::absolute(folder / (newSceneId() + extension));
      requireResourceDestination(target, folder);
      fs::copy_file(file, target);
      if (modelFileHash(file) != modelFileHash(target))
        throw std::runtime_error("Recurso mudou durante a copia portatil.");
      validate(type, target);
      copied.emplace(key, target);
    }
    file = copied.at(key);
  });
}
struct ResourceWriteLock::Impl {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
  explicit Impl(const fs::path &file) {
    if (fs::is_symlink(file))
      throw std::runtime_error("Trava de importacao invalida.");
    handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0,
                         nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
      throw std::runtime_error(
          "Outra importacao esta em andamento ou a pasta nao permite escrita.");
  }
  ~Impl() {
    if (handle != INVALID_HANDLE_VALUE) {
      FILE_DISPOSITION_INFO info{TRUE};
      SetFileInformationByHandle(handle, FileDispositionInfo, &info,
                                 sizeof(info));
      CloseHandle(handle);
    }
  }
#else
  int handle = -1;
  explicit Impl(const fs::path &file) {
    handle = ::open(file.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (handle < 0 || flock(handle, LOCK_EX | LOCK_NB) != 0) {
      if (handle >= 0)
        ::close(handle);
      throw std::runtime_error("Outra importacao esta em andamento.");
    }
  }
  ~Impl() {
    if (handle >= 0)
      ::close(handle);
  }
#endif
};
ResourceWriteLock::ResourceWriteLock(const fs::path &file)
    : impl_(std::make_unique<Impl>(file)) {}
ResourceWriteLock::~ResourceWriteLock() = default;
} // namespace engine
