#include "engine/DocumentJson.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/ProjectDocument.hpp"
#include <fstream>
namespace engine {
std::filesystem::path
runtimeContractPath(const std::filesystem::path &runtime) {
  auto file = runtime;
  file += ".manifest.json";
  return file;
}
void validateRuntimeContract(const std::filesystem::path &runtime) {
  const auto manifest = runtimeContractPath(runtime);
  const auto check = [](bool ok, const char *message) {
    if (!ok)
      throw std::runtime_error(message);
  };
  check(std::filesystem::is_regular_file(runtime) &&
            std::filesystem::file_size(runtime) > 0,
        "Runtime ausente. Compile a engine.");
  check(std::filesystem::is_regular_file(manifest) &&
            std::filesystem::file_size(manifest) <= 65536,
        "Contrato do runtime ausente ou invalido. Recompile e publique o "
        "conjunto completo.");
  const auto j=readDocumentJson(manifest,65536);
  check(j.at("type") == "first-engine-runtime" &&
            jsonInteger(j.at("version"), 1, 1, "Contrato incompativel.") == 1 &&
            j.at("engine_version") == engineVersion,
        "Runtime de outra versao da engine. Recompile antes de exportar.");
  check(jsonInteger(j.at("scene_min"), 1, 1, "Cenas incompativeis.") == 1 &&
            jsonInteger(j.at("scene_max"), 19, 19, "Cenas incompativeis.") ==
                19 &&
            jsonInteger(j.at("project_max"), 2, 2, "Projeto incompativel.") ==
                2 &&
            jsonInteger(j.at("progress_max"), 1, 1,
                        "Progresso incompativel.") == 1,
        "Formatos do runtime incompativeis.");
  check(j.at("configuration") == "Debug" || j.at("configuration") == "Release",
        "Configuracao de runtime invalida.");
  check(j.at("sha256") == modelFileHash(runtime),
        "Runtime nao corresponde ao manifesto. Publique novamente.");
  for (const auto *name : runtimeLicenses) {
    const auto file = runtime.parent_path() / "Licenses" / name;
    check(pathInside(file, runtime.parent_path()) &&
              std::filesystem::is_regular_file(file),
          "Licenca obrigatoria ausente no runtime. Publique o conjunto "
          "completo.");
    check(j.at("licenses").at(name) == modelFileHash(file),
          "Licenca nao corresponde ao manifesto do runtime.");
  }
}
} // namespace engine
