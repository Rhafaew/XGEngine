#include "engine/SceneConnections.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <stdexcept>
namespace engine {
std::filesystem::path sceneConnectionPath(const std::filesystem::path &file,
                                          const std::filesystem::path &root) {
  if (file.empty() || !file.is_absolute() || !pathInside(file, root) ||
      file.extension() != ".json")
    throw std::runtime_error("Destino de cena precisa ser um JSON dentro do "
                             "projeto. Selecione uma cena salva.");
  auto path = std::filesystem::weakly_canonical(file);
#ifdef _WIN32
  auto value = path.native();
  std::transform(value.begin(), value.end(), value.begin(),
                 [](wchar_t c) { return wchar_t(std::towlower(c)); });
  path = value;
#endif
  return path;
}
SceneArrival sceneArrival(const SceneDocument &scene, const std::string &id) {
  if (id.empty())
    return {scene.spawn, PI};
  const auto it =
      std::find_if(scene.objects.begin(), scene.objects.end(),
                   [&](const auto &o) { return o.id == id && o.entryPoint; });
  if (it == scene.objects.end())
    throw std::runtime_error("Ponto de entrada ausente: " + id + " na cena " +
                             scene.name +
                             ". Selecione outro ponto ou Inicio padrao.");
  const auto world = SceneGraph(scene).world(id);
  const auto position = Vector3Transform({}, world);
  const auto forward =
      Vector3Subtract(Vector3Transform({0, 0, -1}, world), position);
  if (Vector2Length({forward.x, forward.z}) < .00001f)
    throw std::runtime_error(
        "Ponto de entrada deve indicar uma direcao horizontal: " + it->name);
  return {position, std::atan2(forward.x, forward.z)};
}
ConnectedScenes connectedScenes(const SceneDocument &initial,
                                const std::filesystem::path &file,
                                const std::filesystem::path &root) {
  ConnectedScenes out;
  std::vector<std::filesystem::path> queue{sceneConnectionPath(file, root)};
  out.emplace(queue.front(), initial);
  std::size_t bytes = initial.serialize(file).size();
  for (std::size_t i = 0; i < queue.size(); ++i) {
    const auto path = queue[i];
    const auto &scene = out.at(path);
    scene.validate();
    preflightBehaviors(scene);
    preflightCollectibles(scene);
    if (bytes > 64 * 1024 * 1024)
      throw std::runtime_error(
          "Cenas conectadas excedem 64 MiB de dados JSON nesta versao.");
    for (const auto &o : scene.objects)
      if (o.behavior && o.behavior->enabled)
        for (const auto &r : o.behavior->rules)
          if (r.enabled)
            for (const auto &a : r.actions)
              if (a.type == BehaviorActionType::ChangeScene) {
                try {
                  const auto target = sceneConnectionPath(a.scene, root);
                  if (!out.count(target)) {
                    if (out.size() >= 64)
                      throw std::runtime_error(
                          "Limite de 64 cenas conectadas por projeto.");
                    auto next = SceneDocument::load(target);
                    bytes += next.serialize(target).size();
                    if (bytes > 64 * 1024 * 1024)
                      throw std::runtime_error(
                          "Cenas conectadas excedem 64 MiB de dados JSON nesta "
                          "versao.");
                    if (!next.prefabId.empty())
                      throw std::runtime_error(
                          "Destino e um prefab, escolha uma cena.");
                    out.emplace(target, std::move(next));
                    queue.push_back(target);
                  }
                  (void)sceneArrival(out.at(target), a.entry);
                } catch (const std::exception &e) {
                  throw std::runtime_error("Transicao em " + scene.name +
                                           " / " + o.name + ": " + e.what());
                }
              }
  }
  return out;
}
} // namespace engine
