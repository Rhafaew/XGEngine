#include "editor/RecoveryStore.hpp"
#include "LargeSceneFixture.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace fs = std::filesystem;
using namespace editor;
namespace {
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
std::string read(const fs::path &path) {
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void write(const fs::path &path, const std::string &text) {
    std::ofstream output(path, std::ios::binary);
    output << text;
}
template <class F> bool fails(F action) {
    try {
        action();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
} // namespace
int main(int argc, char **argv) {
    if (argc == 3 && std::string(argv[1]) == "--crash-fixture") {
        const auto folder = fs::absolute(fs::u8path(argv[2]));
        const auto project = engine::createProject(folder / "Projeto", "Interrupcao real");
        auto scene = engine::SceneDocument::load(project.startScene);
        scene.spawn.x = 37;
        RecoveryStore store(folder / "Recovery");
        store.write({scene, project.startScene, project, false, 0, {}, {}});
        std::_Exit(73); // Deliberately skip destructors: the OS must release the lease.
    }
    const auto root = fs::temp_directory_path() / fs::u8path("engine-recovery-" + engine::newSceneId());
    fs::create_directory(root);
    const auto project = engine::createProject(root / fs::u8path("Projeto exploração"), "Exploração");
    auto scene = engine::SceneDocument::load(project.startScene);
    const auto originalScene = read(project.startScene), originalProject = read(project.file);
    RecoverySnapshot snapshot{scene, project.startScene, project, false, 0, {}, {}};
    snapshot.scene.spawn.x = 12;
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"cena proxima do limite salva reabre e recupera; excesso preserva a copia anterior", [&] {
             auto large = test::largePrefabScene(root / "Limite", 7000);
             const auto target = root / "Perto.scene.json";
             large.save(target);
             const auto size = fs::file_size(target);
             require(size > engine::SceneDocument::maxFileBytes * .9 &&
                         size < engine::SceneDocument::maxFileBytes - 4096,
                     "Fixture nao esta proxima do limite com margem para metadados.");
             auto loaded = engine::SceneDocument::load(target);
             RecoveryStore store(root / "LimiteRecovery");
             RecoverySnapshot pending{loaded, target, {}, false, 0, editor::fileRevision(target), {}};
             store.write(pending);
             require(store.read().scene.objects.size() == large.objects.size(),
                     "Cena proxima do limite nao recuperou seus objetos.");
             const auto previous = read(store.file());
             pending.scene = test::largePrefabScene(root / "Excesso");
             require(fails([&] { store.write(pending); }) && read(store.file()) == previous &&
                         store.read().scene.objects.size() == large.objects.size(),
                     "Excesso destruiu a recuperacao anterior.");
         }},
        {"revisoes originais sobrevivem ao checkpoint e nao seguem alteracoes no disco",
         [&] {
             auto pending = snapshot;
             pending.sceneRevision = fileRevision(project.startScene);
             pending.projectRevision = fileRevision(project.file);
             RecoveryStore store(root / "revisoes");
             store.write(pending);
             const auto loaded = store.read();
             require(loaded.sceneRevision == pending.sceneRevision &&
                         loaded.projectRevision == pending.projectRevision,
                     "Copia perdeu revisoes de abertura.");
             const auto changed = project.file.parent_path() / "Scenes/Outra.scene.json";
             write(changed, "mudou");
             require(fails([&] { requireRevision(changed, *loaded.sceneRevision); }),
                     "Revisao da recuperacao nao impede alteracao externa.");
         }},
        {"copias antigas sem revisoes continuam legiveis com origem desconhecida",
         [&] {
             RecoveryStore store(root / "legado");
             store.write(snapshot);
             auto data = nlohmann::json::parse(read(store.file()));
             data["recovery"].erase("scene_revision");
             data["recovery"].erase("project_revision");
             write(store.file(), data.dump());
             const auto loaded = store.read();
             require(loaded.scene.spawn.x == snapshot.scene.spawn.x && !loaded.sceneRevision &&
                         !loaded.projectRevision,
                     "Copia antiga foi rejeitada ou inventou revisao.");
         }},
        {"revisao de recuperacao malformada gera diagnostico",
         [&] {
             RecoveryStore store(root / "revisao-invalida");
             store.write(snapshot);
             auto data = nlohmann::json::parse(read(store.file()));
             data["recovery"]["scene_revision"] = {{"exists", true}, {"hash", "falso"}};
             write(store.file(), data.dump());
             require(fails([&] { store.read(); }), "Revisao malformada aceita.");
         }},
        {"leitura vazia e modo desativado nao criam arquivos",
         [&] {
             require(RecoveryStore::scan(root / "ausente").entries.empty() && !fs::exists(root / "ausente"),
                     "Leitura criou pasta.");
             RecoveryStore disabled({});
             disabled.write(snapshot);
             disabled.discard();
             require(disabled.file().empty() && RecoveryStore::scan({}).entries.empty(),
                     "Modo isolado usou disco.");
         }},
        {"copia guarda cena caminhos UTF-8 data e configuracoes sem alterar originais",
         [&] {
             RecoveryStore store(root / "roundtrip");
             store.write(snapshot);
             const auto loaded = store.read();
             require(loaded.scene.spawn.x == 12 && loaded.scenePath == project.startScene &&
                         loaded.time > 0 && loaded.scene.assets[0].file == scene.assets[0].file &&
                         loaded.project->title == "Exploração" && read(project.startScene) == originalScene &&
                         read(project.file) == originalProject,
                     "Copia alterou originais ou dados.");
         }},
        {"atualizacao substitui somente copia da mesma sessao",
         [&] {
             RecoveryStore store(root / "atualizar");
             store.write(snapshot);
             const auto file = store.file();
             auto next = snapshot;
             next.scene.spawn.x = 23;
             store.write(next);
             require(store.file() == file && store.read().scene.spawn.x == 23 &&
                         read(project.startScene) == originalScene,
                     "Atualizacao criou outro snapshot ou alterou original.");
             int count = 0;
             for (const auto &entry : fs::directory_iterator(file.parent_path()))
                 if (entry.path().extension() == ".json")
                     ++count;
             require(count == 1, "Snapshots acumulados por intervalo.");
         }},
        {"sessao ativa nao aparece nem pode ser reivindicada ou ignorada",
         [&] {
             const auto folder = root / "ativo";
             RecoveryStore owner(folder);
             owner.write(snapshot);
             require(RecoveryStore::scan(folder).entries.empty(), "Copia ativa oferecida.");
             require(fails([&] { RecoveryStore other(folder, owner.id()); }) &&
                         fails([&] { RecoveryStore::ignore(folder, owner.id()); }) &&
                         fs::exists(owner.file()),
                     "Outra sessao alterou copia ativa.");
         }},
        {"liberar sessao permite listar reivindicar e continuar copia",
         [&] {
             const auto folder = root / "liberado";
             std::string id;
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 id = store.id();
             }
             const auto list = RecoveryStore::scan(folder);
             require(list.warning.empty() && list.entries.size() == 1 && list.entries[0].id == id &&
                         list.entries[0].name == scene.name && list.entries[0].time > 0,
                     "Copia fechada nao listada.");
             {
                 RecoveryStore adopted(folder, id);
                 auto next = adopted.read();
                 next.scene.spawn.x = 40;
                 adopted.write(next);
                 require(RecoveryStore::scan(folder).entries.empty() && adopted.read().scene.spawn.x == 40,
                         "Reivindicacao falhou.");
             }
             require(RecoveryStore::scan(folder).entries.size() == 1, "Copia perdida ao fechar sem salvar.");
         }},
        {"cena nova sem arquivo e metadados pendentes sao recuperaveis",
         [&] {
             auto pending = snapshot;
             pending.scenePath =
                 project.file.parent_path() / fs::u8path("Scenes/Floresta inédita.scene.json");
             pending.needsLocation = true;
             pending.project->title = "Nome pendente";
             pending.project->version = "0.9.0";
             RecoveryStore store(root / "nova");
             store.write(pending);
             const auto recovered = store.read();
             require(recovered.needsLocation && !fs::exists(recovered.scenePath) &&
                         recovered.project->title == "Nome pendente" &&
                         recovered.project->version == "0.9.0" && read(project.file) == originalProject,
                     "Cena nova ou configuracao perdida.");
         }},
        {"ignorar remove apenas copia escolhida preservando outras e originais",
         [&] {
             const auto folder = root / "ignorar";
             std::string a, b;
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 a = store.id();
             }
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 b = store.id();
             }
             RecoveryStore::ignore(folder, a);
             const auto list = RecoveryStore::scan(folder);
             require(list.entries.size() == 1 && list.entries[0].id == b &&
                         read(project.startScene) == originalScene && read(project.file) == originalProject &&
                         fs::exists(scene.assets[0].file),
                     "Ignorar apagou outros dados.");
         }},
        {"JSON corrompido aparece com erro sem sobrescrita e pode ser ignorado",
         [&] {
             const auto folder = root / "corrompido";
             std::string id;
             fs::path file;
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 id = store.id();
                 file = store.file();
             }
             write(file, "{ invalido");
             const auto list = RecoveryStore::scan(folder);
             require(list.entries.size() == 1 && !list.entries[0].error.empty() && read(file) == "{ invalido",
                     "Copia invalida sumiu.");
             {
                 RecoveryStore store(folder, id);
                 require(fails([&] { store.read(); }), "JSON invalido aceito.");
             }
             RecoveryStore::ignore(folder, id);
             require(!fs::exists(file), "Ignorar copia invalida falhou.");
         }},
        {"versao identificador e destinos invalidos rejeitados",
         [&] {
             const auto folder = root / "validacao";
             std::string id;
             fs::path file;
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 id = store.id();
                 file = store.file();
             }
             const auto original = nlohmann::json::parse(read(file));
             for (int variant = 0; variant < 4; ++variant) {
                 auto data = original;
                 if (variant == 0)
                     data["recovery"]["version"] = 99;
                 if (variant == 1)
                     data["recovery"]["id"] = "outra-sessao";
                 if (variant == 2)
                     data["recovery"]["scene"] = "relativo.scene.json";
                 if (variant == 3)
                     data["recovery"]["scene"] = project.file.u8string();
                 write(file, data.dump());
                 RecoveryStore store(folder, id);
                 require(fails([&] { store.read(); }) && read(file) == data.dump(),
                         "Metadata invalida aceita ou alterada.");
             }
             require(fails([&] { RecoveryStore escape(folder, "../Projeto"); }) &&
                         fails([&] { RecoveryStore::ignore(folder, "../Projeto"); }),
                     "ID permite escapar da pasta.");
         }},
        {"cena invalida preserva a ultima copia valida",
         [&] {
             RecoveryStore store(root / "invalida");
             store.write(snapshot);
             const auto before = read(store.file());
             auto broken = snapshot;
             broken.scene.objects.front().scale.x = -1;
             require(fails([&] { store.write(broken); }) && read(store.file()) == before,
                     "Copia valida sobrescrita por invalida.");
         }},
        {"falha de publicacao preserva copia e limpa temporarios",
         [&] {
             RecoveryStore store(root / "falha");
             store.write(snapshot);
             const auto before = read(store.file());
#ifdef _WIN32
             const auto handle = CreateFileW(store.file().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
             require(handle != INVALID_HANDLE_VALUE, "Fixture nao bloqueou destino.");
             const bool failed = fails([&] { store.write(snapshot); });
             CloseHandle(handle);
             require(failed && read(store.file()) == before, "Falha de publicacao perdeu copia.");
#else
             require(fails([&] { RecoveryStore blocked(store.file() / "filho"); blocked.write(snapshot); }), "Destino invalido aceito.");
#endif
             for (const auto &entry : fs::directory_iterator(store.file().parent_path()))
                 require(entry.path().filename().u8string().find(".recovery-") != 0,
                         "Temporario ficou na pasta.");
         }},
        {"varredura ignora temporarios e diagnostica limite de tamanho",
         [&] {
             const auto folder = root / "limites";
             std::string id;
             fs::path file;
             {
                 RecoveryStore store(folder);
                 store.write(snapshot);
                 id = store.id();
                 file = store.file();
             }
             write(folder / ".recovery-incompleta.tmp", "{} ");
             write(folder / "outro.json", "{}");
             write(file, std::string(16 * 1024 * 1024 + 1, 'x'));
             const auto list = RecoveryStore::scan(folder);
             require(list.entries.size() == 1 && !list.entries[0].error.empty(),
                     "Limite ignorado ou temporario listado.");
         }},
        {"encerramento sem destrutores libera trava e preserva checkpoint", [&] {
#ifdef _WIN32
             wchar_t executable[32768]{};
             GetModuleFileNameW(nullptr, executable, 32768);
             const auto folder = root / "interrupcao";
             fs::create_directory(folder);
             std::wstring command =
                 L"\"" + std::wstring(executable) + L"\" --crash-fixture \"" + folder.wstring() + L"\"";
             STARTUPINFOW startup{};
             startup.cb = sizeof(startup);
             PROCESS_INFORMATION process{};
             require(CreateProcessW(executable, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                                    nullptr, nullptr, &startup, &process) != 0,
                     "Fixture de interrupcao nao iniciou.");
             const auto wait = WaitForSingleObject(process.hProcess, 10000);
             DWORD code = 0;
             if (wait != WAIT_OBJECT_0)
                 TerminateProcess(process.hProcess, 99);
             GetExitCodeProcess(process.hProcess, &code);
             CloseHandle(process.hThread);
             CloseHandle(process.hProcess);
             require(wait == WAIT_OBJECT_0 && code == 73, "Fixture nao encerrou como esperado.");
             const auto list = RecoveryStore::scan(folder / "Recovery");
             require(list.entries.size() == 1 && list.entries[0].error.empty(),
                     "Trava sobreviveu a interrupcao.");
             RecoveryStore store(folder / "Recovery", list.entries[0].id);
             require(store.read().scene.spawn.x == 37 &&
                         engine::SceneDocument::load(store.read().scenePath).spawn.x != 37,
                     "Interrupcao perdeu edicao ou gravou original.");
#else
             RecoveryStore store(root / "interrupcao"); store.write(snapshot); require(store.read().scene.spawn.x == 12, "Checkpoint ausente.");
#endif
         }}};
    int failures = 0;
    for (const auto &test : cases) {
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    }
    if (engine::pathInside(root, fs::temp_directory_path()) &&
        root.filename().u8string().find("engine-recovery-") == 0)
        fs::remove_all(root);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de recuperacao passaram.\n";
    return failures ? 1 : 0;
}
