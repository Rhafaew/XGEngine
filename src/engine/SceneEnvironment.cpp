#include "engine/NativeFiles.hpp"
#include "engine/SceneEnvironment.hpp"
#include "raylib.h"
#include <stdexcept>
namespace engine {
std::filesystem::path environmentTemplate(bool rock) {
  const auto name = rock ? "Rocha.glb" : "Arvore.glb";
  auto file = engine::applicationDirectory() /
              "assets/environment" / name;
  if (!std::filesystem::is_regular_file(file))
    file = std::filesystem::path(__FILE__)
               .parent_path()
               .parent_path()
               .parent_path() /
           "assets/environment" / name;
  if (!std::filesystem::is_regular_file(file))
    throw std::runtime_error("Modelo de ambiente ausente. Preserve "
                             "assets/environment junto do Editor.");
  return file;
}
} // namespace engine
