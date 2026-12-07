#pragma once
#include "engine/DocumentJson.hpp"
#include <algorithm>
namespace engine {
using SceneJson = nlohmann::json;
inline void checkRoundTripKeys(const SceneJson &raw, const SceneJson &next,
                               const std::string &path = "") {
  if (raw.is_array() && next.is_array()) {
    for (std::size_t i = 0; i < std::min(raw.size(), next.size()); ++i)
      checkRoundTripKeys(raw[i], next[i], path + "/" + std::to_string(i));
  } else if (raw.is_object() && next.is_object())
    for (const auto &e : raw.items()) {
      if (next.contains(e.key())) {
        checkRoundTripKeys(e.value(), next.at(e.key()), path + "/" + e.key());
        continue;
      }
      const auto &v = e.value();
      const auto &k = e.key();
      const std::set<std::string> flags{
          "material_override", "light_override",    "body_override",
          "audio_override",    "behavior_override", "collectible_override",
          "entry_override"};
      if (flags.count(k) && v == false)
        continue;
      if ((k == "materials" || k == "prefabs") && v.is_array() && v.empty())
        continue;
      if (path.empty() && k == "type" && v == "first-engine-scene")
        continue;
      if (k == "shape" && v == "world_box")
        continue;
      if ((k == "sensor" && v == false) || (k == "layer" && v == 0) ||
          (k == "mask" && v == 255) || (k == "surface" && v == 0))
        continue;
      throw std::runtime_error(
          "Campo sem representacao no gravador atual: " + path + "/" + k +
          ". Documento recusado para preservar dados desconhecidos.");
    }
}
inline void verifySceneJsonCoverage(SceneJson raw, const SceneJson &canonical,
                                    const std::string &context) {
  try {
    if (raw.at("version").get<int>() < 3) {
      for (const auto &o : raw.at("objects"))
        requireDocumentKeys(o,
                            {"id", "name", "asset", "collision", "position",
                             "rotation", "scale", "transform_override",
                             "asset_override", "collision_override",
                             "name_override", "local", "editor", "parent",
                             "group", "parent_override"},
                            context);
      raw["objects"] = canonical.at("objects");
    }
    checkRoundTripKeys(raw, canonical);
  } catch (const std::exception &e) {
    throw std::runtime_error(context + ": " + e.what() +
                             " Arquivo original preservado.");
  }
}
} // namespace engine
