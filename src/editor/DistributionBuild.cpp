#include "engine/DocumentJson.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/BuildProcess.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneMaterials.hpp"
#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <regex>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void check(bool ok, const std::string &message) {
  if (!ok)
    throw std::runtime_error(message);
}
fs::path owned(const fs::path &project, const fs::path &relative) {
  const auto result = project.parent_path() / relative;
  check(engine::pathInside(result, project.parent_path()),
        "Pasta de compilacao sai do projeto.");
  return result;
}
void jsonWrite(const fs::path &file, const Json &data) {
  const auto temp =
      file.parent_path() / (".build-" + engine::newSceneId() + ".tmp");
  try {
    fs::create_directories(file.parent_path());
    std::ofstream out(temp, std::ios::binary);
    out << data.dump(2) << '\n';
    out.close();
    check(bool(out), "Falha ao gravar configuracao de distribuicao.");
#ifdef _WIN32
    check(MoveFileExW(temp.c_str(), file.c_str(),
                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH),
          "Falha ao publicar configuracao de distribuicao.");
#else
    fs::rename(temp, file);
#endif
  } catch (...) {
    std::error_code ignored;
    fs::remove(temp, ignored);
    throw;
  }
}
Json jsonRead(const fs::path &file) {
  check(fs::is_regular_file(file) && fs::file_size(file) <= 65536,
        "Configuracao de compilacao invalida ou muito grande.");
  const auto j=engine::readDocumentJson(file,65536);
  engine::jsonInteger(j.at("version"), 1, 1,
                      "Versao de configuracao de compilacao incompativel.");
  return j;
}
void validateSettings(const fs::path &project, const BuildSettings &s) {
  check(s.configuration == "Release" || s.configuration == "Debug",
        "Escolha Release ou Debug.");
  check(s.engineRoot.is_absolute(),
        "Selecione a pasta do codigo-fonte da engine.");
  check(s.icon.empty() || (s.icon.is_absolute() &&
                           engine::pathInside(s.icon, project.parent_path())),
        "Importe o icone para dentro do projeto.");
}
fs::path tool(const fs::path &root, const std::string &prefix,
              const fs::path &suffix) {
  std::vector<fs::path> folders;
  const auto base = root / ".tools";
  if (fs::is_directory(base))
    for (const auto &e : fs::directory_iterator(base))
      if (e.is_directory() &&
          e.path().filename().u8string().rfind(prefix, 0) == 0)
        folders.push_back(e.path());
  std::sort(folders.rbegin(), folders.rend());
  for (const auto &f : folders)
    if (fs::is_regular_file(f / suffix))
      return f / suffix;
  throw std::runtime_error("Ferramenta ausente: " + prefix +
                           ". Execute scripts/setup.ps1 na pasta da engine.");
}
} // namespace
fs::path findEngineRoot(fs::path from) {
  while (!from.empty()) {
    if (fs::is_regular_file(from / "CMakeLists.txt") &&
        fs::is_regular_file(from / "src/game/RuntimeMain.cpp"))
      return from;
    const auto parent = from.parent_path();
    if (parent == from)
      break;
    from = parent;
  }
  return {};
}
fs::path buildSettingsFile(const fs::path &project) {
  return owned(project, ".engine/build-settings.json");
}
BuildSettings loadBuildSettings(const fs::path &project) {
  BuildSettings s;
  s.engineRoot = findEngineRoot(engine::applicationDirectory());
  if (s.engineRoot.empty())
    s.engineRoot = engine::applicationDirectory();
  const auto file = buildSettingsFile(project);
  if (!fs::exists(file))
    return s;
  const auto j = jsonRead(file);
  check(j.at("type") == "first-engine-build-settings",
        "Tipo de configuracao de compilacao invalido.");
  s.engineRoot = fs::u8path(j.at("engine_root").get<std::string>());
  s.configuration = j.at("configuration");
  const auto icon = j.at("icon").get<std::string>();
  if (!icon.empty())
    s.icon = fs::absolute(project.parent_path() / fs::u8path(icon))
                 .lexically_normal();
  validateSettings(project, s);
  return s;
}
void saveBuildSettings(const fs::path &project, const BuildSettings &s,
                       const FileRevision &expected) {
  validateSettings(project, s);
  const auto file = buildSettingsFile(project);
  FileLock lock(owned(project, ".engine/build-settings.lock"));
  requireRevision(file, expected);
  jsonWrite(file,
            {{"type", "first-engine-build-settings"},
             {"version", 1},
             {"engine_root", s.engineRoot.generic_u8string()},
             {"configuration", s.configuration},
             {"icon", s.icon.empty()
                          ? std::string{}
                          : s.icon.lexically_relative(project.parent_path())
                                .generic_u8string()}});
}
fs::path importGameIcon(const fs::path &project, const fs::path &source) {
  engine::validateTextureImage(source);
  Image image = LoadImage(source.u8string().c_str());
  const bool square = IsImageValid(image) && image.width == image.height;
  if (image.data)
    UnloadImage(image);
  check(square, "O icone deve ser um PNG quadrado.");
  const auto file =
      owned(project, fs::path("Assets/Branding") /
                         (engine::modelFileHash(source) + ".png"));
  fs::create_directories(file.parent_path());
  if (!fs::exists(file))
    fs::copy_file(source, file);
  check(engine::modelFileHash(file) == engine::modelFileHash(source),
        "Icone importado diverge da origem.");
  return file;
}
fs::path lastBuiltRuntime(const fs::path &project) {
  const auto file = owned(project, ".engine/compiled-runtime.json");
  if (!fs::exists(file))
    return {};
  const auto j = jsonRead(file);
  check(j.at("type") == "first-engine-compiled-runtime",
        "Registro de runtime invalido.");
  const auto runtime =
      fs::absolute(project.parent_path() /
                   fs::u8path(j.at("runtime").get<std::string>()))
          .lexically_normal();
  check(engine::pathInside(runtime, owned(project, ".engine/builds")),
        "Runtime registrado fora da pasta de compilacoes.");
  engine::validateRuntimeContract(runtime);
  return runtime;
}
DistributionBuild::~DistributionBuild() {
  cancel();
  if (worker_.joinable())
    worker_.join();
}
BuildSnapshot DistributionBuild::snapshot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_;
}
bool DistributionBuild::running() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return state_.state == BuildState::Running;
}
void DistributionBuild::progress(float value, const std::string &phase) {
  std::lock_guard<std::mutex> lock(mutex_);
  state_.progress = std::clamp(value, 0.f, 1.f);
  state_.phase = phase;
}
void DistributionBuild::start(BuildRequest request) {
  check(!running(), "Ja existe uma compilacao/exportacao em andamento.");
  request.project.validate();
  validateSettings(request.project.file, request.settings);
  if (worker_.joinable())
    worker_.join();
  cancel_ = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = {};
    state_.state = BuildState::Running;
    state_.phase = "Preparando";
  }
  worker_ = std::thread([this, request = std::move(request)]() mutable {
    run(std::move(request));
  });
}
void DistributionBuild::run(BuildRequest r) {
  fs::path work;
  try {
    const auto checkCancel = [&] { check(!cancel_, "Operacao cancelada."); };
    FileLock projectLock(owned(r.project.file, ".engine/distribution.lock"));
    work = owned(r.project.file,
                 fs::path(".engine/builds") / engine::newSceneId());
    check(fs::create_directories(work),
          "Pasta privada de compilacao ja existe.");
    std::ofstream diskLog(work / "build.log", std::ios::binary);
    check(bool(diskLog), "Nao foi possivel criar log.");
    {
      std::lock_guard<std::mutex> lock(mutex_);
      state_.logFile = work / "build.log";
    }
    std::size_t written = 0;
    const auto output = [&](const std::string &text) {
      if (written < 32 * 1024 * 1024) {
        diskLog.write(text.data(), std::streamsize(text.size()));
        diskLog.flush();
        check(bool(diskLog), "Falha ao gravar log da compilacao.");
        written += text.size();
      }
      std::lock_guard<std::mutex> lock(mutex_);
      state_.log += text;
      if (state_.log.size() > 128 * 1024)
        state_.log.erase(0, state_.log.size() - 128 * 1024);
      static const std::regex ninjaProgress(R"(\[(\d+)/(\d+)\])");
      std::smatch match;
      if (state_.phase == "Compilando C++ (game_runtime)" &&
          std::regex_search(text, match, ninjaProgress)) {
        const float total = std::stof(match[2].str());
        if (total > 0)
          state_.progress = .25f + .45f * std::stof(match[1].str()) / total;
      }
    };
    checkCancel();
    if (r.compile) {
      const auto root = r.settings.engineRoot;
      check(findEngineRoot(root) == root,
            "Pasta nao contem o codigo-fonte da engine.");
      const auto cmake = tool(root, "cmake-", "bin/cmake.exe"),
                 compiler = tool(root, "llvm-mingw-", "bin/clang++.exe"),
                 ninja = tool(root, "ninja", "ninja.exe");
      FileLock buildLock(
          root / (".cache/build-" + r.settings.configuration + ".lock"));
      const auto build = root / "build" / r.settings.configuration;
      const auto invoke = [&](std::vector<std::wstring> args) {
        std::string command = ">";
        for (const auto &arg : args)
          command += " [" + fs::path(arg).u8string() + "]";
        output(command + "\n");
        const auto result = runBuildProcess(args, root, compiler.parent_path(),
                                            cancel_, output);
        checkCancel();
        check(!result.cancelled && result.exitCode == 0,
              "Ferramenta terminou com codigo " +
                  std::to_string(result.exitCode) + ". Consulte o log.");
      };
      progress(.05f, "Configurando CMake");
      output("Configurando runtime " + r.settings.configuration + "\n");
      invoke({cmake.wstring(), L"-S", root.wstring(), L"-B", build.wstring(),
              L"-G", L"Ninja", L"-DCMAKE_MAKE_PROGRAM=" + ninja.wstring(),
              L"-DCMAKE_C_COMPILER=" +
                  (compiler.parent_path() / "clang.exe").wstring(),
              L"-DCMAKE_CXX_COMPILER=" + compiler.wstring(),
              L"-DCMAKE_BUILD_TYPE=" +
                  fs::u8path(r.settings.configuration).wstring(),
              L"-DBUILD_TESTING=ON"});
      progress(.25f, "Compilando C++ (game_runtime)");
      invoke({cmake.wstring(), L"--build", build.wstring(), L"--target",
              L"game_runtime", L"--parallel", L"4"});
      checkCancel();
      progress(.72f, "Validando runtime e licencas");
      const auto source = build / "bin/game_runtime.exe";
      engine::validateRuntimeContract(source);
      Json contract;
      std::ifstream(engine::runtimeContractPath(source)) >> contract;
      check(contract.at("configuration") == r.settings.configuration,
            "Runtime compilado nao corresponde a configuracao Release/Debug "
            "solicitada.");
      const auto stage = work / ".runtime-stage", ready = work / "Runtime";
      fs::create_directory(stage);
      fs::copy_file(source, stage / "Jogo.exe");
      fs::copy_file(engine::runtimeContractPath(source),
                    engine::runtimeContractPath(stage / "Jogo.exe"));
      fs::create_directory(stage / "Licenses");
      for (const auto *license : engine::runtimeLicenses)
        fs::copy_file(source.parent_path() / "Licenses" / license,
                      stage / "Licenses" / license);
      engine::validateRuntimeContract(stage / "Jogo.exe");
      checkCancel();
      fs::rename(stage, ready);
      r.runtime = ready / "Jogo.exe";
    }
    checkCancel();
    if (!r.destination.empty()) {
      engine::DistributionOptions options;
      options.icon = r.settings.icon;
      options.windowsMetadata = true;
      options.cancelled = [&] { return bool(cancel_); };
      options.progress = [&](float value, const std::string &text) {
        progress(.78f + .21f * value, text);
        output(text + "\n");
      };
      engine::exportProject(r.project, r.runtime, r.destination, options);
    }
    if (r.compile) {
      // Commit only after the complete requested operation succeeds.
      jsonWrite(owned(r.project.file, ".engine/compiled-runtime.json"),
                {{"type", "first-engine-compiled-runtime"},
                 {"version", 1},
                 {"runtime",
                  r.runtime.lexically_relative(r.project.file.parent_path())
                      .generic_u8string()}});
    }
    {
      std::lock_guard<std::mutex> lock(mutex_);
      state_.state = BuildState::Succeeded;
      state_.progress = 1;
      state_.phase = "Concluido";
      state_.runtime = r.runtime;
      state_.destination = r.destination;
    }
  } catch (const std::exception &e) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.state = cancel_ ? BuildState::Cancelled : BuildState::Failed;
    state_.error = e.what();
    state_.phase = cancel_ ? "Cancelado" : "Falhou";
    if (!work.empty() && !state_.logFile.empty()) {
      std::ofstream log(state_.logFile, std::ios::app);
      log << "\n" << state_.error << '\n';
    }
  }
}
} // namespace editor
