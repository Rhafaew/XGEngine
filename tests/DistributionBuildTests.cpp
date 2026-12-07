#include "RuntimeFixture.hpp"
#include "editor/BuildProcess.hpp"
#include "editor/DistributionBuild.hpp"
#include "engine/ContentHash.hpp"
#include "engine/NativeFiles.hpp"
#include "engine/SceneMaterials.hpp"
#include <chrono>
#include <functional>
#include <iostream>
#include <set>
#include <thread>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOUSER
#define NOGDI
#include <windows.h>
#include <winver.h>
namespace fs = std::filesystem;
using namespace editor;
using Json = nlohmann::json;
namespace {
void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}
template <class F> bool rejects(F f) {
  try {
    f();
  } catch (...) {
    return true;
  }
  return false;
}
std::string bytes(const fs::path &file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path &file, const Json &j) {
  std::ofstream(file) << j.dump(2);
}
BuildSnapshot finish(DistributionBuild &job) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::seconds(20);
  while (job.running() && std::chrono::steady_clock::now() < deadline)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  require(!job.running(), "Job nao terminou no prazo.");
  return job.snapshot();
}
void png(const fs::path &file, int w = 64, int h = 64) {
  auto image = GenImageColor(w, h, {18, 146, 203, 255});
  int size = 0;
  auto *data = ExportImageToMemory(image, ".png", &size);
  UnloadImage(image);
  std::ofstream out(file, std::ios::binary);
  out.write(reinterpret_cast<char *>(data), size);
  MemFree(data);
}
} // namespace
int main(int argc, char **argv) {
  if (argc != 3)
    return 2;
  const auto helper = fs::absolute(fs::u8path(argv[1])),
             realRuntime = fs::absolute(fs::u8path(argv[2]));
  const auto root = fs::temp_directory_path() /
                    fs::u8path("engine-build-ç-探索-" + engine::newSceneId());
  fs::create_directory(root);
  const auto engineRoot = root / "Engine source & space";
  fs::create_directories(engineRoot / "src/game");
  std::ofstream(engineRoot / "CMakeLists.txt") << "fixture";
  std::ofstream(engineRoot / "src/game/RuntimeMain.cpp") << "fixture";
  for (const auto &relative :
       {".tools/cmake-fixture/bin/cmake.exe", ".tools/ninja/ninja.exe",
        ".tools/llvm-mingw-fixture/bin/clang++.exe",
        ".tools/llvm-mingw-fixture/bin/clang.exe"}) {
    const auto file = engineRoot / relative;
    fs::create_directories(file.parent_path());
    fs::copy_file(helper, file);
  }
  const auto seed = root / "seed/runtime.exe";
  fs::create_directories(seed.parent_path());
  std::ofstream(seed) << "runtime data fixture";
  prepareRuntimeFixture(seed);
  const auto fixture = engineRoot / "fixture.json";
  const auto configure = [&](int buildExit = 0, int delay = 0) {
    write(fixture, {{"runtime", seed.generic_u8string()},
                    {"build_exit", buildExit},
                    {"delay", delay}});
  };
  configure();
  auto project = engine::createProject(root / "Projeto ç", "Exploracao T24");
  BuildSettings settings;
  settings.engineRoot = engineRoot;
  const auto image = root / "icon.png";
  png(image);
  const auto pointer =
      project.file.parent_path() / ".engine/compiled-runtime.json";
  std::atomic<bool> cancel{false};
  int failures = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"hashes concorrentes preservam o resultado sem compartilhar buffer",
       [&] {
         std::atomic<bool> ok{true};
         std::vector<std::thread> threads;
         for (int n = 0; n < 4; ++n)
           threads.emplace_back([&, n] {
             const std::string text(3000 + n * 123, char('a' + n));
             const auto expected = engine::sha256Words(
                 reinterpret_cast<const unsigned char *>(text.data()),
                 int(text.size()));
             for (int k = 0; k < 100; ++k)
               if (engine::sha256Words(
                       reinterpret_cast<const unsigned char *>(text.data()),
                       int(text.size())) != expected)
                 ok = false;
           });
         for (auto &thread : threads)
           thread.join();
         require(ok, "Hash mudou entre threads.");
       }},
      {"IDs gerados em threads distintas permanecem unicos",
       [&] {
         std::set<std::string> ids;
         std::mutex mutex;
         std::vector<std::thread> threads;
         for (int n = 0; n < 4; ++n)
           threads.emplace_back([&] {
             for (int k = 0; k < 100; ++k) {
               const auto id = engine::newSceneId();
               std::lock_guard<std::mutex> lock(mutex);
               ids.insert(id);
             }
           });
         for (auto &thread : threads)
           thread.join();
         require(ids.size() == 400, "IDs duplicados.");
       }},
      {"vetor de argumentos preserva Unicode espacos aspas barras e "
       "metacaracteres",
       [&] {
         std::string log;
         const auto result =
             runBuildProcess({helper.wstring(), L"", L"a b", L"aspas\"fim\\",
                              L"$(naoexecutar)&;", L"ç探索"},
                             root, {}, cancel, [&](auto s) { log += s; });
         const auto j = Json::parse(log);
         require(result.exitCode == 0 && j["arguments"][1] == "" &&
                     j["arguments"][3] == "aspas\"fim\\" &&
                     j["arguments"][4] == "$(naoexecutar)&;" &&
                     j["arguments"][5] == "ç探索",
                 "Argumentos alterados ou interpretados por shell.");
         require(j["directory"] == root.generic_u8string(),
                 "Pasta Unicode nao aplicada.");
       }},
      {"PATH muda apenas no filho",
       [&] {
         wchar_t before[32768]{}, after[32768]{};
         GetEnvironmentVariableW(L"PATH", before, 32768);
         std::string log;
         runBuildProcess({helper.wstring()}, root, engineRoot, cancel,
                         [&](auto s) { log += s; });
         GetEnvironmentVariableW(L"PATH", after, 32768);
         require(std::wstring(before) == after &&
                     Json::parse(log)["path"].get<std::string>().rfind(
                         engineRoot.u8string() + ";", 0) == 0,
                 "PATH global alterado.");
       }},
      {"stderr e codigo de saida sao preservados",
       [&] {
         std::string log;
         const auto result =
             runBuildProcess({helper.wstring(), L"--exit", L"37"}, root, {},
                             cancel, [&](auto s) { log += s; });
         require(result.exitCode == 37 &&
                     log.find("stderr-fixture") != std::string::npos,
                 "Diagnostico perdido.");
       }},
      {"cancelamento encerra somente a arvore filha sem deixar neto",
       [&] {
         const auto pidFile = root / "grandchild.pid";
         std::string log;
         std::thread timer([&] {
           for (int n = 0; n < 200 && !fs::exists(pidFile); ++n)
             std::this_thread::sleep_for(std::chrono::milliseconds(5));
           cancel = true;
         });
         const auto result =
             runBuildProcess({helper.wstring(), L"--tree", pidFile.wstring()},
                             root, {}, cancel, [&](auto s) { log += s; });
         timer.join();
         cancel = false;
         require(result.cancelled && fs::exists(pidFile),
                 "Arvore nao foi iniciada/cancelada.");
         DWORD pid = 0;
         std::ifstream(pidFile) >> pid;
         HANDLE child = OpenProcess(SYNCHRONIZE, FALSE, pid);
         if (child) {
           const bool exited =
               WaitForSingleObject(child, 3000) == WAIT_OBJECT_0;
           CloseHandle(child);
           require(exited, "Neto ficou vivo.");
         }
       }},
      {"argumento NUL e executavel ausente sao recusados",
       [&] {
         require(rejects([&] {
                   runBuildProcess({helper.wstring(), std::wstring(L"a\0b", 3)},
                                   root, {}, cancel, [](auto) {});
                 }) &&
                     rejects([&] {
                       runBuildProcess({(root / "missing.exe").wstring()}, root,
                                       {}, cancel, [](auto) {});
                     }),
                 "Comando invalido aceito.");
       }},
      {"configuracao persiste icon relative e raiz Unicode",
       [&] {
         settings.icon = importGameIcon(project.file, image);
         saveBuildSettings(project.file, settings, {});
         const auto s = loadBuildSettings(project.file);
         require(s.icon == settings.icon && s.engineRoot == engineRoot &&
                     s.configuration == "Release",
                 "Configuracao nao voltou.");
         require(
             bytes(buildSettingsFile(project.file)).find("Assets/Branding/") !=
                 std::string::npos,
             "Icone nao relativo.");
       }},
      {"configuracao externa modificada nao e sobrescrita",
       [&] {
         require(
             rejects([&] { saveBuildSettings(project.file, settings, {}); }),
             "Conflito ignorado.");
       }},
      {"versao futura configuracao invalida e icone externo sao recusados",
       [&] {
         const auto original = bytes(buildSettingsFile(project.file));
         auto j = Json::parse(original);
         j["version"] = 2;
         write(buildSettingsFile(project.file), j);
         require(rejects([&] { loadBuildSettings(project.file); }),
                 "Versao futura aceita.");
         j["version"] = 1;
         j["icon"] = "../../fora.png";
         write(buildSettingsFile(project.file), j);
         require(rejects([&] { loadBuildSettings(project.file); }),
                 "Icone externo aceito.");
         j["icon"] = "";
         j["configuration"] = "Other";
         write(buildSettingsFile(project.file), j);
         require(rejects([&] { loadBuildSettings(project.file); }),
                 "Configuracao invalida aceita.");
         std::ofstream(buildSettingsFile(project.file)) << original;
       }},
      {"icone importado fica portatil e PNG retangular e recusado",
       [&] {
         fs::remove(image);
         require(fs::is_regular_file(settings.icon),
                 "Importacao dependia da origem.");
         const auto bad = root / "rectangle.png";
         png(bad, 64, 32);
         require(rejects([&] { importGameIcon(project.file, bad); }),
                 "Icone retangular aceito.");
       }},
      {"descoberta da engine sobe da pasta bin e falha fora da origem",
       [&] {
         require(findEngineRoot(engineRoot / "build/Release/bin") ==
                         engineRoot &&
                     findEngineRoot(root).empty(),
                 "Descoberta incorreta.");
       }},
      {"compilacao fixture publica copia privada validada e log",
       [&] {
         DistributionBuild job;
         job.start({project, settings, true, {}, {}});
         const auto result = finish(job);
         require(result.state == BuildState::Succeeded &&
                     result.progress == 1 &&
                     result.log.find("[1/1]") != std::string::npos,
                 result.error.c_str());
         require(lastBuiltRuntime(project.file) == result.runtime &&
                     bytes(result.runtime) == bytes(seed),
                 "Runtime privado incorreto.");
       }},
      {"segunda compilacao preserva a pasta ativa anterior",
       [&] {
         const auto previous = lastBuiltRuntime(project.file);
         DistributionBuild job;
         job.start({project, settings, true, {}, {}});
         const auto result = finish(job);
         require(result.state == BuildState::Succeeded &&
                     result.runtime != previous && fs::exists(previous),
                 "Versao anterior removida.");
       }},
      {"erro do compilador preserva ponteiro anterior e mostra log",
       [&] {
         const auto previous = bytes(pointer);
         configure(37);
         DistributionBuild job;
         job.start({project, settings, true, {}, {}});
         const auto result = finish(job);
         configure();
         require(result.state == BuildState::Failed &&
                     result.error.find("37") != std::string::npos &&
                     result.log.find("erro proposital") != std::string::npos &&
                     bytes(pointer) == previous,
                 "Falha substituiu publicacao.");
       }},
      {"runtime de configuracao diferente nao e publicado",
       [&] {
         const auto previous = bytes(pointer);
         auto debug = settings;
         debug.configuration = "Debug";
         DistributionBuild job;
         job.start({project, debug, true, {}, {}});
         const auto result = finish(job);
         require(result.state == BuildState::Failed &&
                     bytes(pointer) == previous &&
                     result.error.find("Debug") != std::string::npos,
                 "Runtime Release publicado como Debug.");
       }},
      {"contrato corrompido nao substitui runtime ativo",
       [&] {
         const auto previous = bytes(pointer),
                    original = bytes(engine::runtimeContractPath(seed));
         auto j = Json::parse(original);
         j["sha256"] = std::string(64, '0');
         write(engine::runtimeContractPath(seed), j);
         DistributionBuild job;
         job.start({project, settings, true, {}, {}});
         const auto result = finish(job);
         std::ofstream(engine::runtimeContractPath(seed)) << original;
         require(result.state == BuildState::Failed &&
                     bytes(pointer) == previous,
                 "Contrato invalido publicado.");
       }},
      {"ferramentas ausentes geram falha recuperavel sem mudar publicacao",
       [&] {
         const auto previous = bytes(pointer);
         auto bad = settings;
         bad.engineRoot = root;
         DistributionBuild job;
         job.start({project, bad, true, {}, {}});
         const auto result = finish(job);
         require(result.state == BuildState::Failed &&
                     bytes(pointer) == previous,
                 "Origem ausente passou.");
       }},
      {"cancelar configuracao preserva ponteiro e deixa log consultavel",
       [&] {
         const auto previous = bytes(pointer);
         configure(0, 5000);
         DistributionBuild job;
         job.start({project, settings, true, {}, {}});
         for (int n = 0;
              n < 300 && job.snapshot().log.find("Configurando fixture") ==
                             std::string::npos;
              ++n)
           std::this_thread::sleep_for(std::chrono::milliseconds(5));
         job.cancel();
         const auto result = finish(job);
         configure();
         require(result.state == BuildState::Cancelled &&
                     fs::exists(result.logFile) && bytes(pointer) == previous,
                 "Cancelamento publicou resultado.");
       }},
      {"duas operacoes no mesmo projeto nao se misturam",
       [&] {
         configure(0, 150);
         DistributionBuild a, b;
         a.start({project, settings, true, {}, {}});
         b.start({project, settings, true, {}, {}});
         const auto x = finish(a), y = finish(b);
         configure();
         require((x.state == BuildState::Succeeded &&
                  y.state == BuildState::Failed) ||
                     (x.state == BuildState::Failed &&
                      y.state == BuildState::Succeeded),
                 "Concorrencia nao protegida.");
         engine::validateRuntimeContract(lastBuiltRuntime(project.file));
       }},
      {"registro de runtime nao pode apontar fora das versoes privadas",
       [&] {
         const auto previous = bytes(pointer);
         write(pointer, {{"type", "first-engine-compiled-runtime"},
                         {"version", 1},
                         {"runtime", seed.generic_u8string()}});
         require(rejects([&] { lastBuiltRuntime(project.file); }),
                 "Ponteiro externo aceito.");
         std::ofstream(pointer) << previous;
       }},
      {"exportacao real personaliza PE icone e contrato sem mudar runtime "
       "fonte",
       [&] {
         const auto hash = engine::modelFileHash(realRuntime);
         project.title = "Exploracao ç T24";
         project.version = "2.3.4";
         DistributionBuild job;
         const auto dest = root / "Jogo exportado ç";
         job.start({project, settings, false, realRuntime, dest});
         const auto result = finish(job);
         require(result.state == BuildState::Succeeded, result.error.c_str());
         engine::validateRuntimeContract(dest / "Jogar.exe");
         require(engine::modelFileHash(realRuntime) == hash &&
                     engine::modelFileHash(dest / "Jogar.exe") != hash,
                 "Runtime fonte alterado.");
         engine::validateTextureImage(dest / "Data/game-icon.png");
         HMODULE module = LoadLibraryExW((dest / "Jogar.exe").c_str(), nullptr,
                                         LOAD_LIBRARY_AS_DATAFILE |
                                             LOAD_LIBRARY_AS_IMAGE_RESOURCE);
         require(module != nullptr, "PE personalizado nao carrega.");
         const auto id = [](int n) {
           return reinterpret_cast<LPCWSTR>(static_cast<ULONG_PTR>(n));
         };
         const auto icon = FindResourceW(module, id(1), id(14)),
                    version = FindResourceW(module, id(1), id(16));
         require(icon && version, "Recursos Windows ausentes.");
         const auto data = LoadResource(module, version);
         const auto *p = static_cast<const wchar_t *>(LockResource(data));
         const std::wstring words(p, SizeofResource(module, version) / 2);
         require(words.find(L"Exploracao ç T24") != std::wstring::npos &&
                     words.find(L"2.3.4") != std::wstring::npos,
                 "Titulo/versao ausentes no PE.");
         FreeLibrary(module);
         DWORD unused = 0;
         const auto exe = dest / "Jogar.exe";
         const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), &unused);
         require(size > 0, "Windows nao reconhece metadados de versao.");
         std::vector<unsigned char> info(size);
         require(GetFileVersionInfoW(exe.c_str(), 0, size, info.data()),
                 "Windows nao le metadados.");
         void *value = nullptr;
         UINT valueSize = 0;
         require(VerQueryValueW(info.data(),
                                L"\\StringFileInfo\\040904b0\\ProductName",
                                &value, &valueSize) &&
                     std::wstring(static_cast<wchar_t *>(value)) ==
                         L"Exploracao ç T24",
                 "Windows nao interpreta titulo configurado.");
         const auto reopened =
             engine::ProjectDocument::load(dest / "game.json");
         require(reopened.identity() == project.identity(),
                 "Identidade mudou ao exportar.");
       }},
      {"pasta existente e preservada em falha de exportacao",
       [&] {
         const auto dest = root / "Previous";
         fs::create_directory(dest);
         std::ofstream(dest / "keep.txt") << "anterior";
         DistributionBuild job;
         job.start({project, settings, false, realRuntime, dest});
         const auto result = finish(job);
         require(result.state == BuildState::Failed &&
                     bytes(dest / "keep.txt") == "anterior",
                 "Distribuicao anterior alterada.");
       }},
      {"cancelamento de exportacao limpa apenas o estagio proprio",
       [&] {
         bool stop = false;
         engine::DistributionOptions options;
         options.cancelled = [&] { return stop; };
         options.progress = [&](float value, const auto &) {
           if (value > .1f)
             stop = true;
         };
         const auto dest = root / "CancelPackage";
         require(rejects([&] {
                   engine::exportProject(project, realRuntime, dest, options);
                 }) &&
                     !fs::exists(dest),
                 "Cancelamento publicou pacote.");
         for (const auto &e : fs::directory_iterator(root))
           require(e.path().filename().u8string().rfind(".engine-export-", 0) !=
                       0,
                   "Estagio abandonado.");
       }},
      {"titulo e versao com caracteres de controle sao recusados antes do PE",
       [&] {
         auto bad = project;
         bad.title = std::string("Jogo\0invalido", 13);
         require(rejects([&] { bad.validate(); }), "Titulo NUL aceito.");
         bad = project;
         bad.version = "1.0\nextra";
         require(rejects([&] { bad.validate(); }),
                 "Versao com controle aceita.");
       }},
      {"falha ao personalizar icone preserva ativo e remove pacote parcial",
       [&] {
         auto bad = settings;
         bad.icon = project.file.parent_path() / "Assets/Branding/missing.png";
         const auto previous = bytes(pointer);
         const auto dest = root / "InvalidIcon";
         DistributionBuild job;
         job.start({project, bad, false, realRuntime, dest});
         const auto result = finish(job);
         require(result.state == BuildState::Failed &&
                     bytes(pointer) == previous && !fs::exists(dest),
                 "Pacote parcial publicado.");
       }}};
  for (const auto &test : cases)
    try {
      test.second();
      std::cout << "[OK] " << test.first << '\n';
    } catch (const std::exception &e) {
      ++failures;
      std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
    }
  std::cout << cases.size() - failures << '/' << cases.size()
            << " verificacoes de compilacao e distribuicao passaram.\n";
  require(engine::pathInside(root, fs::temp_directory_path()) &&
              root.filename().u8string().rfind("engine-build-", 0) == 0,
          "Pasta de teste invalida.");
  fs::remove_all(root);
  return failures ? 1 : 0;
}
