#include "RuntimeFixture.hpp"
#include "TravelFixture.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/ProjectHealth.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/DocumentJson.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneConnections.hpp"
#include "engine/SceneMaterials.hpp"
#include "game/ProjectProgress.hpp"
#include <atomic>
#include <functional>
#include <iostream>
#include <thread>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace fs = std::filesystem;
using namespace engine;
using namespace editor;
using Json = nlohmann::json;
namespace {
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
std::string text(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
void raw(const fs::path &p, const std::string &s) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << s;
}
template <class F> bool fails(F f) {
  try {
    f();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
bool has(const HealthReport &r, const std::string &code) {
  for (const auto &i : r.issues)
    if (i.code == code)
      return true;
  return false;
}
bool stages(const fs::path &root) {
  for (const auto &f : fs::directory_iterator(root))
    if (f.path().filename().u8string().rfind(".engine-upgrade-", 0) == 0)
      return true;
  return false;
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / ("engine-compatibility-" + newSceneId());
  fs::create_directories(root);
  int failed = 0;
  const auto project = [&](const char *name) {
    return createProject(root / name, name);
  };
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"recuperacao desembrulha cena e recusa metadados JSON duplicados", [&] {
         auto p = project("RecoveryEnvelope");
         auto scene = SceneDocument::load(p.startScene);
         scene.spawn.x = 23;
         RecoveryStore store(root / "Recovery");
         store.write({scene, p.startScene, p, false, 0, {}, {}});
         require(store.read().scene.spawn.x == 23 &&
                     store.read().project->identity() == p.identity(),
                 "Envelope de recuperacao perdeu cena ou identidade.");
         auto bytes = text(store.file());
         bytes.insert(bytes.find("\"needs_location\""), "\"needs_location\":true,");
         raw(store.file(), bytes);
         require(fails([&] { store.read(); }) && text(store.file()) == bytes,
                 "Metadado ambiguo foi aceito ou alterado.");
       }},
      {"JSON duplicado no manifesto e recusado sem alterar bytes",
       [&] {
         auto p = project("DuplicateProject");
         auto s = text(p.file);
         const auto pos = s.find("\"title\"");
         s.insert(pos, "\"title\":\"duplicado\",");
         raw(p.file, s);
         require(fails([&] { ProjectDocument::load(p.file); }) &&
                     text(p.file) == s,
                 "Manifesto ambiguo aceito ou alterado.");
       }},
      {"JSON duplicado em componente e recusado",
       [&] {
         auto p = project("DuplicateScene");
         auto s = text(p.startScene);
         const auto pos = s.find("\"position\"");
         s.insert(pos, "\"position\":[90,90,90],");
         raw(p.startScene, s);
         require(fails([&] { SceneDocument::load(p.startScene); }) &&
                     text(p.startScene) == s,
                 "Componente ambiguo aceito.");
       }},
      {"mesma chave em objetos diferentes continua valida",
       [] {
         const auto j = parseDocumentJson("{\"a\":{\"x\":1},\"b\":{\"x\":2}}",
                                          "teste", 1024);
         require(j.at("a").at("x") == 1 && j.at("b").at("x") == 2,
                 "Chaves de objetos diferentes confundidas.");
       }},
      {"JSON profundo nulo e raiz de tipo errado sao diagnosticados",
       [] {
         std::string deep;
         for (int i = 0; i < 140; ++i)
           deep += "{\"x\":";
         deep += "0";
         deep += std::string(140, '}');
         require(fails([&] { parseDocumentJson(deep, "deep", 4096); }) &&
                     fails([] {
                       parseDocumentJson("{\"x\":\"a\\u0000b\"}", "nul", 1024);
                     }) &&
                     fails([] { parseDocumentJson("[]", "array", 1024); }),
                 "JSON estruturalmente ambiguo aceito.");
       }},
      {"campos raiz desconhecidos nao sao descartados silenciosamente",
       [&] {
         auto p = project("Unknown");
         auto j = readDocumentJson(p.startScene, SceneDocument::maxFileBytes);
         j["future_system"] = {{"data", 1}};
         raw(p.startScene, j.dump());
         require(fails([&] { SceneDocument::load(p.startScene); }) &&
                     readDocumentJson(p.startScene,
                                      SceneDocument::maxFileBytes) == j,
                 "Campo futuro descartado.");
       }},
      {"versoes futuras fracionarias e negativas preservam documento",
       [&] {
         auto p = project("Versions");
         auto j = readDocumentJson(p.file, 1024 * 1024);
         for (const auto &v : {Json(3), Json(-1), Json(1.5)}) {
           j["version"] = v;
           raw(p.file, j.dump());
           require(fails([&] { ProjectDocument::load(p.file); }) &&
                       readDocumentJson(p.file, 1024 * 1024) == j,
                   "Versao invalida aceita.");
         }
       }},
      {"gravacao Unicode nao toca um temporario preexistente",
       [&] {
         auto p = project("Atomic");
         auto s = SceneDocument::load(p.startScene);
         const auto file = root / fs::u8path("Cena-探索.scene.json");
         const auto sentinel = fs::path(file).concat(".tmp");
         raw(sentinel, "dados do usuario");
         s.save(file);
         require(SceneDocument::load(file).objects.size() == s.objects.size() &&
                     text(sentinel) == "dados do usuario",
                 "Temporario alheio sobrescrito.");
       }},
      {"limite de gravacao preserva destino anterior",
       [&] {
         const auto file = root / "limited.txt";
         raw(file, "anterior");
         require(fails([&] { atomicWriteText(file, "excede", 2); }) &&
                     text(file) == "anterior",
                 "Limite destruiu destino.");
       }},
      {"falha de publicacao limpa apenas temporario proprio e permite tentar "
       "novamente",
       [&] {
         const auto file = root / "locked.txt";
         raw(file, "anterior");
#ifdef _WIN32
         const auto h =
             CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
         require(h != INVALID_HANDLE_VALUE, "Trava de fixture falhou.");
         const auto error = fails([&] { atomicWriteText(file, "novo", 1024); });
         CloseHandle(h);
         require(error && text(file) == "anterior",
                 "Arquivo bloqueado foi alterado.");
#else
            const auto directory=root/"directory.txt";fs::create_directory(directory);require(fails([&]{atomicWriteText(directory,"novo",1024);}),"Diretorio aceito como arquivo.");
#endif
         atomicWriteText(file, "retomado", 1024);
         require(text(file) == "retomado", "Nao recuperou gravacao.");
         for (const auto &f : fs::directory_iterator(root))
           require(f.path().filename().u8string().rfind(".engine-write-", 0) !=
                       0,
                   "Temporario proprio sobrou.");
       }},
      {"escritores simultaneos nunca misturam conteudo",
       [&] {
         const auto file = root / "concurrent.txt";
         const std::string a(40000, 'A'), b(40000, 'B');
         std::atomic<int> successes{0};
         std::thread one([&] {
           try {
             atomicWriteText(file, a, 50000);
             ++successes;
           } catch (...) {
           }
         }),
             two([&] {
               try {
                 atomicWriteText(file, b, 50000);
                 ++successes;
               } catch (...) {
               }
             });
         one.join();
         two.join();
         require(successes > 0 && (text(file) == a || text(file) == b),
                 "Conteudo parcial/misturado.");
       }},
      {"cenas v1-v19 leem convertem e preservam identidade e transformacoes",
       [&] {
         auto p = project("SceneMatrix");
         const auto base =
             readDocumentJson(p.startScene, SceneDocument::maxFileBytes);
         for (int version = 1; version <= 19; ++version) {
           auto j = base;
           j["version"] = version;
           if (version < 3)
             for (auto &o : j["objects"]) {
               const auto c = o.at("components");
               o["position"] = c.at("transform").at("position");
               o["rotation"] = c.at("transform").at("rotation");
               o["scale"] = c.at("transform").at("scale");
               o["asset"] = c.at("model").at("asset");
               o["collision"] = true;
               o.erase("components");
             }
           const auto file = p.startScene.parent_path() /
                             ("v" + std::to_string(version) + ".scene.json");
           raw(file, j.dump());
           const auto d = SceneDocument::load(file);
           const auto source = text(file);
           const auto target =
               file.parent_path() /
               ("out" + std::to_string(version) + ".scene.json");
           d.save(target);
           const auto next = SceneDocument::load(target);
           require(next.objects.front().id == d.objects.front().id &&
                       next.objects.front().scale.x ==
                           d.objects.front().scale.x &&
                       text(file) == source,
                   "Matriz de cena perdeu dados ou alterou origem.");
         }
       }},
      {"verificacao basica e somente leitura e sem GPU",
       [&] {
         auto p = project("Health");
         const auto before = text(p.file), scene = text(p.startScene);
         const auto r = checkProject(p.file);
         require(!r.count(HealthLevel::Error) && r.scenes == 1 &&
                     r.resources == 1 && text(p.file) == before &&
                     text(p.startScene) == scene,
                 "Verificacao mudou dados ou falhou.");
       }},
      {"recurso ausente mostra caminho origem e falha sem apagar referencias",
       [&] {
         auto p = project("Missing");
         const auto d = SceneDocument::load(p.startScene);
         const auto before = text(p.startScene);
         fs::remove(d.assets.front().file);
         const auto r = checkProject(p.file);
         require(has(r, "recurso") && r.count(HealthLevel::Error) > 0 &&
                     r.text().find(d.assets.front().file.u8string()) !=
                         std::string::npos &&
                     text(p.startScene) == before,
                 "Dependencia ausente nao diagnosticada.");
       }},
      {"cena nao conectada com versao futura aparece no relatorio",
       [&] {
         auto p = project("Unreachable");
         auto j = readDocumentJson(p.startScene, SceneDocument::maxFileBytes);
         j["version"] = 99;
         raw(p.startScene.parent_path() / "Futura.scene.json", j.dump());
         require(checkProject(p.file).count(HealthLevel::Error) > 0,
                 "Cena fora da rota inicial ignorada.");
       }},
      {"transicao inativa ausente e aviso e ativa e erro",
       [&] {
         auto f = makeTravelFixture(root / "Inactive");
         f.a.objects.back().behavior.reset();
         auto &portal = f.a.objects[f.a.objects.size() - 2];
         portal.behavior->enabled = false;
         portal.behavior->rules.front().actions.front().scene =
             f.beach.parent_path() / "missing.scene.json";
         f.a.save(f.beach);
         auto r = checkProject(f.project.file);
         require(has(r, "transicao") && !r.count(HealthLevel::Error),
                 "Rascunho inativo bloqueou jogo.");
         portal.behavior->enabled = true;
         f.a.save(f.beach);
         require(checkProject(f.project.file).count(HealthLevel::Error) > 0,
                 "Transicao ativa invalida aceita.");
       }},
      {"contrato e seis licencas sao conferidos e alteracao e detectada",
       [&] {
         auto p = project("Licenses");
         const auto exe = root / "Runtime/Jogar.exe";
         raw(exe, "runtime de dados");
         prepareRuntimeFixture(exe);
         require(!checkProject(p.file, exe).count(HealthLevel::Error),
                 "Contrato valido recusado.");
         raw(exe.parent_path() / "Licenses/raylib.txt", "alterado");
         require(checkProject(p.file, exe).count(HealthLevel::Error) > 0,
                 "Licenca divergente aceita.");
       }},
      {"copia atualizada preserva origem arquivos extras e identidade de "
       "projeto v2",
       [&] {
         auto p = project("Copy");
         raw(p.file.parent_path() / "Credits.txt", "credito do autor");
         raw(p.file.parent_path() / ".engine/recovery.tmp", "nao copiar");
         const auto before = text(p.file), scene = text(p.startScene);
         const auto copied = copyUpdatedProject(p.file, root / "Copied");
         const auto next = ProjectDocument::load(copied);
         require(
             next.identity() == p.identity() && text(p.file) == before &&
                 text(p.startScene) == scene &&
                 text(next.file.parent_path() / "Credits.txt") ==
                     "credito do autor" &&
                 !fs::exists(next.file.parent_path() / ".engine/recovery.tmp"),
             "Copia perdeu identidade/autoria ou levou cache.");
         require(!checkProject(copied).count(HealthLevel::Error),
                 "Copia nao e valida.");
       }},
      {"manifesto v1 migra em copia para v2 sem mudar biblioteca de progresso",
       [&] {
         auto f = makeTravelFixture(root / "LegacyCopy");
         auto j = readDocumentJson(f.project.file, 1024 * 1024);
         j["version"] = 1;
         j.erase("project_id");
         raw(f.project.file, j.dump());
         const auto p = ProjectDocument::load(f.project.file);
         const auto context = game::ProgressContext::create(
             f.a, f.beach, p.file.parent_path(), &p);
         game::SceneSession session;
         session.reset(f.a, sceneCollisions(f.a));
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, p.file.parent_path());
         context.bind(session, travel);
         const auto progress = game::captureProgress(context, session, travel);
         const auto before = text(p.file);
         const auto copied = copyUpdatedProject(p.file, root / "LegacyUpdated");
         const auto next = ProjectDocument::load(copied);
         const auto d = SceneDocument::load(next.startScene);
         const auto after = game::ProgressContext::create(
             d, next.startScene, next.file.parent_path(), &next);
         game::validateProgress(progress, after);
         require(next.projectId == p.identity() &&
                     readDocumentJson(copied, 1024 * 1024).at("version") == 2 &&
                     text(p.file) == before,
                 "Identidade/progresso legado mudou.");
       }},
      {"referencias internas absolutas tornam-se portateis",
       [&] {
         auto p = project("Absolute");
         auto j = readDocumentJson(p.startScene, SceneDocument::maxFileBytes);
         const auto asset =
             SceneDocument::load(p.startScene).assets.front().file;
         auto absolute = asset.generic_u8string();
#ifdef _WIN32
         std::transform(absolute.begin(), absolute.end(), absolute.begin(),
                        [](unsigned char c) { return char(std::toupper(c)); });
#endif
         j["assets"][0]["file"] = absolute;
         raw(p.startScene, j.dump());
         const auto copied =
             copyUpdatedProject(p.file, root / "AbsoluteUpdated");
         const auto next = ProjectDocument::load(copied);
         require(pathInside(
                     SceneDocument::load(next.startScene).assets.front().file,
                     next.file.parent_path()),
                 "Copia reteve caminho absoluto original.");
       }},
      {"destino existente interno ou ancestral nunca e substituido",
       [&] {
         auto p = project("Destinations");
         const auto target = root / "Existing";
         raw(target / "preservar.txt", "anterior");
         require(
             fails([&] { copyUpdatedProject(p.file, target); }) && fails([&] {
               copyUpdatedProject(p.file, p.file.parent_path() / "Nested");
             }) &&
                 fails([&] { copyUpdatedProject(p.file, root); }) &&
                 text(target / "preservar.txt") == "anterior",
             "Destino protegido alterado.");
       }},
      {"cancelamento apos reservar stage remove somente a tentativa",
       [&] {
         auto p = project("Cancelled");
         const auto before = text(p.file);
         HealthControl control;
         control.cancelled = [&] { return stages(root); };
         require(fails([&] {
                   copyUpdatedProject(p.file, root / "CancelledCopy", control);
                 }) &&
                     !stages(root) && !fs::exists(root / "CancelledCopy") &&
                     text(p.file) == before,
                 "Cancelamento deixou publicacao parcial.");
       }},
      {"alteracao externa durante copia aborta sem desfazer edicao externa",
       [&] {
         auto p = project("ConcurrentCopy");
         bool changed = false;
         HealthControl control;
         control.progress = [&](float) {
           if (!changed && stages(root)) {
             changed = true;
             auto j = readDocumentJson(p.file, 1024 * 1024);
             j["title"] = "edicao externa";
             raw(p.file, j.dump());
           }
         };
         require(fails([&] {
                   copyUpdatedProject(p.file, root / "ChangedCopy", control);
                 }) &&
                     changed && !stages(root) &&
                     !fs::exists(root / "ChangedCopy") &&
                     ProjectDocument::load(p.file).title == "edicao externa",
                 "Copia ignorou conflito ou desfez edicao externa.");
       }},
      {"dependencia externa e avisada e impede copia que ficaria quebrada",
       [&] {
         auto p = project("External");
         auto d = SceneDocument::load(p.startScene);
         const auto outside = root / "external.glb";
         fs::copy_file(d.assets.front().file, outside);
         d.assets.front().file = outside;
         d.save(p.startScene);
         require(has(checkProject(p.file), "recurso-externo") && fails([&] {
                   copyUpdatedProject(p.file, root / "ExternalCopy");
                 }),
                 "Dependencia externa ignorada.");
       }},
      {"dados aninhados desconhecidos bloqueiam normalizacao com perda",
       [&] {
         auto p = project("NestedUnknown");
         auto j = readDocumentJson(p.startScene, SceneDocument::maxFileBytes);
         j["objects"][0]["components"]["transform"]["future_constraint"] = 17;
         raw(p.startScene, j.dump());
         require(checkProject(p.file).count(HealthLevel::Error) > 0 &&
                     fails([&] {
                       copyUpdatedProject(p.file, root / "UnknownCopy");
                     }) &&
                     readDocumentJson(p.startScene,
                                      SceneDocument::maxFileBytes) == j,
                 "Copia descartou campo nao representavel.");
       }},
      {"catalogo e copiado com IDs e arquivos e detecta conteudo alterado",
       [&] {
         auto p = project("Catalog");
         const auto d = SceneDocument::load(p.startScene);
         auto library = AssetLibrary::open(p.file.parent_path());
         const auto imported =
             library.importModel(d.assets.front().file, [](const fs::path &f) {
               validateStaticGlb(f);
               return BoundingBox{{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}};
             });
         const auto copied =
             copyUpdatedProject(p.file, root / "CatalogUpdated");
         const auto other = AssetLibrary::open(copied.parent_path());
         require(other.models().size() == 1 &&
                     other.models().front().id == imported.model.id &&
                     !checkProject(copied).count(HealthLevel::Error),
                 "Catalogo nao foi preservado.");
         raw(imported.model.file, "conteudo alterado");
         require(has(checkProject(p.file), "biblioteca"),
                 "Catalogo ignorou recurso alterado.");
       }},
      {"icone e configuracao acompanham copia sem runtime privado",
       [&] {
         auto p = project("Settings");
         const auto icon = p.file.parent_path() / "Resources/icon.png";
         fs::create_directories(icon.parent_path());
         auto image = GenImageColor(8, 8, BLUE);
         require(ExportImage(image, icon.u8string().c_str()), "PNG falhou.");
         UnloadImage(image);
         saveBuildSettings(p.file, {fs::current_path(), icon, "Debug"}, {});
         raw(p.file.parent_path() / ".engine/compiled-runtime.json",
             "{\"version\":99}");
         require(has(checkProject(p.file), "runtime-projeto"),
                 "Runtime privado invalido nao diagnosticado.");
         const auto copied =
             copyUpdatedProject(p.file, root / "SettingsUpdated");
         const auto settings = loadBuildSettings(copied);
         require(settings.configuration == "Debug" &&
                     pathInside(settings.icon, copied.parent_path()) &&
                     fs::exists(settings.icon) &&
                     !fs::exists(copied.parent_path() /
                                 ".engine/compiled-runtime.json"),
                 "Configuracao perdida ou runtime antigo copiado.");
       }},
      {"prefab sincronizado conserva identidade overrides e nova revisao",
       [&] {
         auto p = project("PrefabCopy");
         auto d = SceneDocument::load(p.startScene);
         const auto file = p.file.parent_path() / "Prefabs/Bloco.prefab.json";
         const auto prefab = makePrefab(d, {d.objects.front().id}, "Bloco");
         prefab.save(file);
         const auto id = instantiatePrefab(d, prefab, file, {2, 0, 0});
         d.save(p.startScene);
         const auto copied = copyUpdatedProject(p.file, root / "PrefabUpdated");
         const auto next = ProjectDocument::load(copied);
         const auto data = SceneDocument::load(next.startScene);
         require(
             data.prefabs.size() == 1 && data.prefabs.front().root == id &&
                 pathInside(data.prefabs.front().file, copied.parent_path()) &&
                 data.prefabs.front().revision ==
                     modelFileHash(data.prefabs.front().file),
             "Vinculo/revisao do prefab mudou indevidamente.");
       }},
      {"fonte de autoria acima de 64 MiB usa fingerprint em blocos",
       [&] {
         auto p = project("LargeSource");
         const auto file = p.file.parent_path() / "Resources/fonte.blend";
         raw(file, "fixture de copia, nao um Blender real");
         fs::resize_file(file, 65 * 1024 * 1024);
         auto d = SceneDocument::load(p.startScene);
         d.blender = file;
         d.save(p.startScene);
         const auto copied = copyUpdatedProject(p.file, root / "LargeUpdated");
         const auto next = ProjectDocument::load(copied);
         const auto after = SceneDocument::load(next.startScene);
         require(pathInside(after.blender, copied.parent_path()) &&
                     fs::file_size(after.blender) == 65 * 1024 * 1024,
                 "Fonte grande perdeu dados ou referencia.");
       }},
      {"relatorio nao pode substituir um arquivo de projeto", [&] {
         auto p = project("ReportGuard");
         const auto before = text(p.file);
         const auto r = checkProject(p.file);
         require(fails([&] { saveHealthReport(r, p.file); }) &&
                     text(p.file) == before,
                 "Relatorio sobrescreveu manifesto.");
         const auto file = root / fs::u8path("relatório-探索.txt");
         saveHealthReport(r, file);
         require(text(file).find("VERIFICACAO") != std::string::npos,
                 "Relatorio Unicode falhou.");
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++failed;
      std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
    }
  require(pathInside(root, fs::temp_directory_path()) &&
              root.filename().u8string().rfind("engine-compatibility-", 0) == 0,
          "Limpeza fora da pasta de teste.");
  fs::remove_all(root);
  std::cout << cases.size() - failed << '/' << cases.size()
            << " verificacoes de compatibilidade passaram.\n";
  return failed ? 1 : 0;
}
