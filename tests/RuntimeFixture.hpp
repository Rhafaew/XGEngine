#pragma once
#include "../third_party/nlohmann/json.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/RuntimeContract.hpp"
#include <fstream>
inline void prepareRuntimeFixture(const std::filesystem::path &runtime) {
  std::filesystem::create_directories(runtime.parent_path() / "Licenses");
  nlohmann::json licenses = nlohmann::json::object();
  for (const auto *name : engine::runtimeLicenses) {
    const auto path = runtime.parent_path() / "Licenses" / name;
    std::ofstream(path) << "License fixture for data-only export tests: "
                        << name;
    licenses[name] = engine::modelFileHash(path);
  }
  nlohmann::json j = {{"type", "first-engine-runtime"},
                      {"version", 1},
                      {"engine_version", engine::engineVersion},
                      {"configuration", "Release"},
                      {"scene_min", 1},
                      {"scene_max", 19},
                      {"project_max", 2},
                      {"progress_max", 1},
                      {"sha256", engine::modelFileHash(runtime)},
                      {"licenses", licenses}};
  std::ofstream(engine::runtimeContractPath(runtime)) << j.dump();
}
