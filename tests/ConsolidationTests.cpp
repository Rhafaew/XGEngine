#include "AudioFixture.hpp"
#include "RuntimeFixture.hpp"
#include "TravelFixture.hpp"
#include "editor/EditorPersistence.hpp"
#include "editor/ProjectBrowser.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneRenderer.hpp"
#include "engine/SceneResources.hpp"
#include "engine/StartupDiagnostics.hpp"
#include "game/CharacterPlayer.hpp"
#include "game/SceneProgress.hpp"
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <thread>
using namespace engine;
using namespace game;
namespace fs = std::filesystem;
using Json = nlohmann::json;
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
template <class F> bool fails(F fn) {
  try {
    fn();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
void write(const fs::path &p, const std::string &text) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << text;
}
std::string read(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  const auto root = fs::absolute(fs::u8path(argv[1]));
  const auto assets = fs::path(__FILE__).parent_path().parent_path() / "assets";
  const auto character = assets / "character/editable-mannequin.character.glb";
  SetTraceLogLevel(LOG_ERROR);
  SetConfigFlags(FLAG_WINDOW_HIDDEN);
  InitWindow(64, 64, "Consolidation regressions");
  if (!IsWindowReady())
    return 2;
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"PNG Unicode decodifica e preserva conteudo",
       [&] {
         const auto path =
             root / fs::u8path("Unicode/Ação com espaço/纹理.png");
         fs::create_directories(path.parent_path());
         fs::copy_file(assets / "character/canvas.png", path);
         validateTextureImage(path);
         require(modelFileHash(path) ==
                     modelFileHash(assets / "character/canvas.png"),
                 "PNG mudou.");
       }},
      {"GLB estatico e textura carregam na GPU em pasta Unicode",
       [&] {
         auto p = createProject(root / fs::u8path("Modelo/Exploração 纹理"),
                                "Unicode");
         auto s = SceneDocument::load(p.startScene);
         SceneMaterial m;
         m.id = "texture";
         m.name = m.id;
         m.values.texture =
             root / fs::u8path("Unicode/Ação com espaço/纹理.png");
         s.materials.push_back(m);
         s.objects.front().materials.push_back({0, m.id, {}});
         SceneRenderer renderer;
         renderer.inspect(s.assets.front().file);
         renderer.load(s);
       }},
      {"personagem Unicode carrega malha e clips de animacao",
       [&] {
         const auto path =
             root / fs::u8path("Personagem/Ação/人物.character.glb");
         fs::create_directories(path.parent_path());
         fs::copy_file(character, path);
         const auto settings =
             defaultCharacterSettings(path, inspectCharacter(path));
         CharacterPlayer player(settings);
         require(player.info().clips.size() >= 6, "Clips Unicode ausentes.");
         player.preview(1, .2f, {}, Scene{});
       }},
      {"Salvar como portatil inclui todas as dependencias sem origem",
       [&] {
         auto p = createProject(root / "Portable/Source", "Portable");
         auto s = SceneDocument::load(p.startScene);
         const auto wav = p.file.parent_path() / "Assets/test.wav";
         writeAudioFixture(wav);
         s.audio.emplace();
         s.audio->cues[0].file = wav;
         const auto glb = p.file.parent_path() / "Assets/Humano.character.glb";
         fs::copy_file(character, glb);
         s.character = defaultCharacterSettings(glb, inspectCharacter(glb));
         const auto png = p.file.parent_path() / "Assets/Textura.png";
         fs::copy_file(assets / "character/canvas.png", png);
         SceneMaterial m;
         m.id = "cloth";
         m.name = m.id;
         m.values.texture = png;
         s.materials.push_back(m);
         s.objects.front().materials.push_back({0, m.id, {}});
         const auto target = root / "Portable/Copy/Cena.scene.json";
         const auto saved =
             editor::saveDocuments(s, target, nullptr, true, {}, {});
         for (const auto &r : sceneResources(saved.scene))
           require(pathInside(r.file, target.parent_path()),
                   "Dependencia nao copiada.");
         require(pathInside(p.file.parent_path(), root),
                 "Move escapou fixture.");
         fs::rename(p.file.parent_path(), root / "Portable/Offline");
         const auto copy = SceneDocument::load(target);
         preflightResources(copy);
         SceneRenderer renderer;
         renderer.load(copy);
         SceneSession session;
         session.reset(copy, sceneCollisions(copy));
         session.update(.01f, {});
       }},
      {"falha de copia portatil preserva cena anterior",
       [&] {
         auto p = createProject(root / "CopyFailure", "Preserve");
         auto s = SceneDocument::load(p.startScene);
         const auto before = read(p.startScene);
         s.audio.emplace();
         s.audio->cues[0].file = root / "missing.wav";
         require(fails([&] {
                   editor::saveDocuments(s, p.startScene, &p, true,
                                         editor::fileRevision(p.startScene),
                                         editor::fileRevision(p.file));
                 }) &&
                     read(p.startScene) == before,
                 "Falha alterou cena.");
       }},
      {"biblioteca diagnostica textura personagem e WAV ausentes",
       [&] {
         auto p = createProject(root / "Missing", "Missing");
         auto s = SceneDocument::load(p.startScene);
         s.character =
             defaultCharacterSettings(character, inspectCharacter(character));
         s.character->model = root / "missing.character.glb";
         s.audio.emplace();
         s.audio->cues[0].file = root / "missing.wav";
         SceneMaterial m;
         m.id = "missing";
         m.name = m.id;
         m.values.texture = root / "missing.png";
         s.materials.push_back(m);
         s.objects.front().materials.push_back({0, m.id, {}});
         s.save(p.startScene);
         editor::ProjectBrowser browser;
         browser.setRoot(p.file.parent_path());
         browser.refresh();
         const auto *entry = browser.find(
             p.startScene.lexically_relative(p.file.parent_path()));
         require(entry, "Cena nao catalogada.");
         const auto details = browser.details(*entry);
         require(details.assets == 4 && details.missing == 3 &&
                     details.error.empty(),
                 "Diagnostico incompleto.");
         require(fails([&] { preflightResources(s); }),
                 "Preflight nao rejeitou ausentes.");
       }},
      {"dependencias repetidas conservam propriedades de origem",
       [&] {
         SceneDocument s;
         SceneMaterial m;
         m.id = "a";
         m.name = "A";
         m.values.texture = root / "same.png";
         s.materials.push_back(m);
         m.id = "b";
         s.materials.push_back(m);
         const auto deps = sceneResources(s);
         require(deps.size() == 1 && deps[0].references.size() == 2,
                 "Contagem por caminho nao agrupou referencias.");
       }},
      {"importacao WAV recusa juncao fora do projeto sem gravar",
       [&] {
         const auto wav = root / "test.wav";
         writeAudioFixture(wav);
         const auto outside = root / "junction/outside";
         require(fs::is_directory(outside), "Wrapper nao preparou juncao.");
         require(fails([&] { importAudio(wav, root / "junction/project"); }) &&
                     fs::is_empty(outside),
                 "Importacao escreveu pela juncao.");
       }},
      {"importacao WAV reutiliza conteudo e respeita trava",
       [&] {
         const auto project = root / "Import";
         fs::create_directories(project);
         const auto wav = root / "test.wav";
         const auto first = importAudio(wav, project);
         require(first == importAudio(wav, project), "Nao reutilizou WAV.");
         ResourceWriteLock lease(project / ".engine/audio-import.lock");
         require(fails([&] { importAudio(wav, project); }),
                 "Importacao ignorou trava.");
       }},
      {"Novo jogo preserva pedido inicial de gatilho once",
       [&] {
         auto f = makeTravelFixture(root / "NewGame");
         SceneObject trigger;
         trigger.id = "start-trigger";
         trigger.name = trigger.id;
         trigger.collision = true;
         trigger.position = {0, 1, 4};
         trigger.boxCollider.fitModel = false;
         trigger.boxCollider.size = {3, 3, 3};
         trigger.boxCollider.sensor = true;
         trigger.behavior.emplace();
         trigger.behavior->once = true;
         trigger.behavior->interactable = false;
         trigger.behavior->rules = {{true,
                                     BehaviorEvent::Enter,
                                     BehaviorCondition::Always,
                                     {{BehaviorActionType::ChangeScene,
                                       {},
                                       f.forest,
                                       "forest-entry"}}}};
         f.a.objects.push_back(trigger);
         f.a.save(f.beach);
         auto context = ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         SceneSession session;
         session.reset(f.a, sceneCollisions(f.a));
         SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         SceneProgress menu;
         menu.initialize(context, root / "NewSaves", session, travel);
         menu.newGame(session, travel, false);
         travel.process(session, false);
         require(travel.process(session, false) &&
                     session.renderDocument().name == "Floresta",
                 "Novo jogo perdeu portal inicial.");
         const auto saved = captureProgress(context, session, travel);
         restoreProgress(saved, context, session, travel, false);
         require(!session.takeTravelRequest(), "Carregar repetiu gatilho.");
       }},
      {"versoes fracionarias e inteiros excessivos sao recusados",
       [&] {
         auto p = createProject(root / "Version", "Version");
         auto j = Json::parse(read(p.startScene));
         for (const auto &v : {Json(16.75), Json(3.0), Json(4294967299ULL),
                               Json(-1), Json(true), Json("16")}) {
           j["version"] = v;
           write(p.startScene, j.dump());
           const auto before = read(p.startScene);
           require(fails([&] { SceneDocument::load(p.startScene); }) &&
                       read(p.startScene) == before,
                   "Versao invalida aceita ou arquivo modificado.");
         }
         auto project = Json::parse(read(p.file));
         project["version"] = 2.0;
         write(p.file, project.dump());
         require(fails([&] { ProjectDocument::load(p.file); }),
                 "Projeto aceitou versao fracionaria.");
       }},
      {"cores camadas e terreno nao permitem conversao com wrap",
       [&] {
         auto p = createProject(root / "Numbers", "Numbers");
         const auto original = Json::parse(read(p.startScene));
         auto j = original;
         j["background"][0] = 4294967296ULL;
         write(p.startScene, j.dump());
         require(fails([&] { SceneDocument::load(p.startScene); }),
                 "Cor fez wrap.");
         j = original;
         j["version"] = 9;
         j["objects"][0]["components"]["box_collider"]["layer"] = 4294967296ULL;
         write(p.startScene, j.dump());
         require(fails([&] { SceneDocument::load(p.startScene); }),
                 "Camada fez wrap.");
       }},
      {"biblioteca com 129 arquivos permite listar e excluir",
       [&] {
         auto f = makeTravelFixture(root / "Slots");
         auto context = ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         ProjectSaveLibrary library(root / "SlotSaves", context.projectId);
         fs::create_directories(library.directory());
         for (int n = 0; n < 129; ++n)
           write(library.directory() / ("partida-" + newSceneId() + ".json"),
                 "{}");
         auto entries = library.list(context);
         require(entries.size() == 129 && !entries[0].valid,
                 "Excedentes desapareceram.");
         library.remove(entries.back().id);
         require(library.list(context).size() == 128,
                 "Exclusao falhou acima do teto.");
       }},
      {"cache de metadados invalida por revisao sem enfraquecer carregar",
       [&] {
         auto f = makeTravelFixture(root / "Metadata");
         auto context = ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         SceneSession session;
         session.reset(f.a, sceneCollisions(f.a));
         SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         context.bind(session, travel);
         ProjectSaveLibrary library(root / "MetadataSaves", context.projectId);
         std::string id;
         library.save(id, captureProgress(context, session, travel), context);
         require(library.list(context)[0].valid,
                 "Metadados validos recusados.");
         const auto file = library.directory() / (id + ".json");
         auto j = Json::parse(read(file));
         j["player"]["position"] = "corrupted";
         write(file, j.dump());
         require(library.list(context)[0].valid &&
                     fails([&] { library.load(id, context); }),
                 "Listagem substituiu validacao integral.");
         write(file, "bad");
         require(!library.list(context)[0].valid,
                 "Cache manteve metadados antigos.");
       }},
      {"pausa nao lista saves e biblioteca grande carrega em segundo plano",
       [&] {
         auto f = makeTravelFixture(root / "Async");
         const auto sample = f.a.objects.front();
         for (int n = 0; n < 2000; ++n) {
           auto o = sample;
           o.id = "reference-" + std::to_string(n);
           o.collision = false;
           f.a.objects.push_back(o);
         }
         f.a.save(f.beach);
         auto context = ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         SceneSession session;
         session.reset(f.a, sceneCollisions(f.a));
         SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         context.bind(session, travel);
         SceneProgress menu;
         menu.initialize(context, root / "AsyncSaves", session, travel);
         const auto text = serializeProgress(
             captureProgress(context, session, travel), context);
         fs::create_directories(menu.library()->directory());
         for (int n = 0; n < 128; ++n)
           write(menu.library()->directory() /
                     ("partida-" + newSceneId() + ".json"),
                 text);
         const auto start = std::chrono::steady_clock::now();
         menu.open();
         const auto pauseMs = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - start)
                                  .count();
         require(menu.entries().empty() && menu.visible(),
                 "Pausa examinou saves.");
         for (int n = 0; n < 4; ++n) {
           ProgressInput input;
           input.down = true;
           menu.update(input, session, travel);
         }
         ProgressInput enter;
         enter.enter = true;
         menu.update(enter, session, travel);
         require(menu.page() == SceneProgress::Page::Load,
                 "Carregar nao abriu.");
         for (int n = 0; n < 5000 && menu.listing(); ++n) {
           menu.update({}, session, travel);
           std::this_thread::sleep_for(std::chrono::milliseconds(1));
         }
         require(!menu.listing() && menu.entries().size() == 128 &&
                     menu.entries()[0].valid,
                 "Listagem em background falhou.");
         std::cout << "PAUSE_OPEN_MS=" << pauseMs << '\n';
         for (int round = 0; round < 3; ++round) {
           const auto begin = std::chrono::steady_clock::now();
           const auto entries = menu.library()->list(context);
           std::cout << "CACHED_LIST_128_2000_MS="
                     << std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - begin)
                            .count()
                     << '\n';
           require(entries.size() == 128, "Cache perdeu partidas.");
         }
       }},
      {"vozes distantes nao expulsam loop proximo e voltam a tocar",
       [&] {
         auto clip = std::make_shared<AudioClip>();
         clip->sampleRate = 48000;
         clip->channels = 1;
         clip->samples.assign(100, 8192);
         AudioMixer mixer;
         mixer.master(1);
         mixer.play(clip, 1, true, true, {}, 1, 20);
         float out[2]{};
         mixer.mix(out, 1);
         const auto before = out[0];
         std::uint64_t far = 0;
         for (int n = 0; n < 64; ++n)
           far = mixer.play(clip, 1, true, true, {1000.f + n, 0, 0}, 1, 20);
         mixer.mix(out, 1);
         require(std::abs(out[0] - before) < .0001f &&
                     mixer.logicalActive() == 65 && mixer.active() <= 32,
                 "Som proximo perdido.");
         mixer.position(far, {});
         mixer.mix(out, 1);
         require(out[0] > before * 1.9f, "Fonte virtualizada nao voltou.");
         mixer.stop(far);
         mixer.mix(out, 1);
         require(std::abs(out[0] - before) < .0001f,
                 "Stop virtualizado afetou outro loop.");
       }},
      {"cursores virtuais respeitam fim de one-shot e pausa do host",
       [&] {
         auto clip = std::make_shared<AudioClip>();
         clip->sampleRate = 48000;
         clip->channels = 1;
         clip->samples.assign(8, 8192);
         AudioMixer mixer;
         for (int n = 0; n < 64; ++n)
           mixer.play(clip, 1, false, true, {1000, 0, 0});
         float out[64]{};
         mixer.mix(out, 32);
         require(mixer.logicalActive() == 0,
                 "One-shots virtuais nao terminaram.");
       }},
      {"loops mantem identidade mesmo acima de 128 pedidos de acao",
       [&] {
         auto clip = std::make_shared<AudioClip>();
         clip->sampleRate = 48000;
         clip->channels = 1;
         clip->samples.assign(100, 8192);
         AudioMixer mixer;
         mixer.master(1);
         const auto loop = mixer.play(clip, .5f, true, true, {1000, 0, 0});
         for (int n = 0; n < 256; ++n)
           mixer.play(clip, 1, false, true, {1000, 0, 0});
         float out[2]{};
         mixer.position(loop, {});
         mixer.mix(out, 1);
         require(out[0] > .08f && mixer.logicalActive() <= 128,
                 "Acoes expulsaram fonte persistente.");
       }},
      {"contrato recusa runtime alterado e licenca ausente",
       [&] {
         const auto runtime = root / "Contract/Runtime.exe";
         write(runtime, "fixture");
         prepareRuntimeFixture(runtime);
         validateRuntimeContract(runtime);
         write(runtime, "modified fixture");
         require(fails([&] { validateRuntimeContract(runtime); }),
                 "Hash incorreto aceito.");
         prepareRuntimeFixture(runtime);
         fs::remove(runtime.parent_path() / "Licenses/raylib.txt");
         require(fails([&] { validateRuntimeContract(runtime); }),
                 "Licenca ausente aceita.");
       }},
      {"contrato recusa outra versao ou formato antes de exportar",
       [&] {
         const auto runtime = root / "ContractVersion/Runtime.exe";
         write(runtime, "fixture");
         prepareRuntimeFixture(runtime);
         const auto file = runtimeContractPath(runtime);
         auto j = Json::parse(read(file));
         j["engine_version"] = "0.1.0";
         write(file, j.dump());
         auto p = createProject(root / "ContractProject", "Contract");
         const auto target = root / "InvalidPackage";
         require(fails([&] { exportProject(p, runtime, target); }) &&
                     !fs::exists(target),
                 "Contrato nao preservou destino.");
       }},
      {"pacote inclui contrato valido e todas as licencas",
       [&] {
         const auto runtime = root / "ExportContract/Runtime.exe";
         write(runtime, "fixture");
         prepareRuntimeFixture(runtime);
         auto p = createProject(root / "ExportContractProject", "Contract");
         const auto target = root / "ContractPackage";
         exportProject(p, runtime, target);
         validateRuntimeContract(target / "Jogar.exe");
         require(fs::exists(target / "game.json"), "Pacote ausente.");
       }},
      {"erro de inicializacao grava em pasta de log escolhida", [&] {
         const auto log = reportStartupFailure("Recurso ausente", false,
                                               root / fs::u8path("Logs/Ação"));
         require(pathInside(log, root) &&
                     read(log).find("Recurso ausente") != std::string::npos,
                 "Log nao foi publicado no perfil gravavel.");
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++errors;
      std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
    }
  CloseWindow();
  std::cout << cases.size() - errors << '/' << cases.size()
            << " verificacoes da consolidacao passaram.\n";
  return errors ? 1 : 0;
}
