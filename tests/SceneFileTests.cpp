#include "RuntimeFixture.hpp"
#include "editor/SceneFiles.hpp"
#include "editor/EditorPersistence.hpp"
#include "LargeSceneFixture.hpp"
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
namespace {
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
void rejects(const std::function<void()> &action) {
    bool failed = false;
    try {
        action();
    } catch (const std::exception &) {
        failed = true;
    }
    require(failed, "Operacao invalida foi aceita.");
}
std::string bytes(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
// Reversible test-only write protection; no permissions are changed outside the unique fixture.
struct ReadOnly {
    fs::path file;
    fs::perms previous;
    explicit ReadOnly(fs::path path) : file(std::move(path)), previous(fs::status(file).permissions()) {
        fs::permissions(file, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                        fs::perm_options::remove);
    }
    ~ReadOnly() {
        std::error_code error;
        fs::permissions(file, previous, error);
    }
};
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / fs::u8path("engine-scene-names-" + engine::newSceneId());
    fs::create_directory(root);
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"nomes legiveis preservam espacos e acentos sem identificador aleatorio",
         [&] {
             require(editor::validSceneName("  Praia do Sul  ") == "Praia do Sul",
                     "Espacos nao normalizados.");
             const auto target = editor::namedScenePath(root, "Floresta úmida");
             require(target.filename().u8string() == "Floresta úmida.scene.json" &&
                         target.parent_path() == root,
                     "Nome legivel foi alterado.");
             for (const std::string name :
                  {"", "   ", "../fuga", "C:\\cena", "cena?", "cena.", "NUL", "com1", "LPT9.txt", "a\nb"})
                 rejects([&] { editor::namedScenePath(root, name); });
         }},
        {"renomear cena inicial persiste nome referencia e estado atual",
         [&] {
             auto p = engine::createProject(root / "Inicial", "Jogo");
             const auto old = p.startScene;
             auto scene = engine::SceneDocument::load(old);
             scene.objects[0].position.x = 7;
             p.title = "Titulo atualizado";
             const auto file = editor::renameSceneFile(scene, old, "Praia", &p);
             const auto reopened = engine::ProjectDocument::load(p.file);
             const auto loaded = engine::SceneDocument::load(reopened.startScene);
             require(!fs::exists(old) && reopened.startScene == file && p.startScene == file,
                     "Cena inicial ainda aponta ao nome antigo.");
             require(loaded.name == "Praia" && scene.name == "Praia" && loaded.objects[0].position.x == 7 &&
                         reopened.title == p.title,
                     "Edicoes pendentes perdidas.");
         }},
        {"renomear cena secundaria preserva inicial recursos e fonte Blender",
         [&] {
             auto p = engine::createProject(root / "Secundaria", "Jogo");
             const auto initial = p.startScene;
             auto scene = engine::SceneDocument::load(initial);
             scene.source = p.file.parent_path() / "origem.blender.json";
             scene.blender = p.file.parent_path() / "origem.blend";
             const auto file = p.file.parent_path() / "Scenes/Outra.scene.json";
             scene.save(file);
             const auto asset = scene.assets[0].file;
             const auto content = bytes(asset);
             const auto id = scene.objects[0].id;
             const auto renamed = editor::renameSceneFile(scene, file, "Caverna úmida", &p);
             const auto loaded = engine::SceneDocument::load(renamed);
             require(p.startScene == initial && engine::ProjectDocument::load(p.file).startScene == initial,
                     "Renomear secundaria mudou inicial.");
             require(loaded.source == scene.source && loaded.blender == scene.blender &&
                         loaded.objects[0].id == id && loaded.assets[0].file == asset &&
                         bytes(asset) == content,
                     "Recursos ou autoria foram alterados.");
         }},
        {"arquivo ocupado e nome invalido preservam ambas as cenas",
         [&] {
             auto p = engine::createProject(root / "Colisao", "Jogo");
             const auto original = bytes(p.startScene), manifest = bytes(p.file);
             auto scene = engine::SceneDocument::load(p.startScene);
             const auto occupied = editor::namedScenePath(p.startScene.parent_path(), "Ocupada");
             scene.save(occupied);
             const auto other = bytes(occupied);
             rejects([&] { editor::renameSceneFile(scene, p.startScene, "Ocupada", &p); });
             rejects([&] { editor::renameSceneFile(scene, p.startScene, "../fora", &p); });
             require(bytes(p.startScene) == original && bytes(p.file) == manifest &&
                         bytes(occupied) == other && scene.name == "Cena inicial",
                     "Falha alterou arquivo ou memoria.");
#ifdef _WIN32
             rejects([&] { editor::renameSceneFile(scene, p.startScene, "inicial", &p); });
#endif
         }},
        {"falha ao atualizar projeto mantem original e remove tentativa",
         [&] {
#ifdef _WIN32
             auto p = engine::createProject(root / "FalhaProjeto", "Jogo");
             auto scene = engine::SceneDocument::load(p.startScene);
             const auto original = bytes(p.startScene), manifest = bytes(p.file), oldName = scene.name;
             const auto old = p.startScene;
             {
                 ReadOnly guard(p.file);
                 rejects([&] { editor::renameSceneFile(scene, old, "Destino", &p); });
             }
             require(bytes(old) == original && bytes(p.file) == manifest && p.startScene == old &&
                         scene.name == oldName &&
                         !fs::exists(editor::namedScenePath(old.parent_path(), "Destino")),
                     "Falha no projeto nao reverteu operacao.");
#endif
         }},
        {"falha ao retirar nome antigo restaura projeto e edicoes em memoria",
         [&] {
#ifdef _WIN32
             auto p = engine::createProject(root / "FalhaCena", "Jogo");
             auto scene = engine::SceneDocument::load(p.startScene);
             const auto original = bytes(p.startScene), manifest = bytes(p.file);
             const auto old = p.startScene;
             p.title = "Ainda nao salvo";
             scene.objects[0].position.x = 12;
             {
                 ReadOnly guard(old);
                 rejects([&] { editor::renameSceneFile(scene, old, "Destino", &p); });
             }
             require(bytes(old) == original && bytes(p.file) == manifest && p.startScene == old &&
                         p.title == "Ainda nao salvo" && scene.objects[0].position.x == 12 &&
                         !fs::exists(editor::namedScenePath(old.parent_path(), "Destino")),
                     "Rollback perdeu cena projeto ou edicoes pendentes.");
#endif
         }},
        {"mesmo arquivo e cena avulsa salvam sem copiar recursos",
         [&] {
             auto scene = engine::basicScene(root / "Avulsa/Assets");
             const auto file = editor::namedScenePath(root / "Avulsa", "Praia");
             scene.save(file);
             const auto asset = scene.assets[0].file;
             editor::renameSceneFile(scene, file, "Praia");
             require(engine::SceneDocument::load(file).name == "Praia", "Nome interno nao salvo.");
             const auto renamed = editor::renameSceneFile(scene, file, "Floresta");
             require(!fs::exists(file) && fs::exists(renamed) && scene.assets[0].file == asset,
                     "Cena avulsa nao foi renomeada.");
             rejects([&] { editor::renameSceneFile(scene, root / "ausente.scene.json", "Ausente"); });
         }},
        {"cena acima do limite nao altera originais ao salvar ou renomear com e sem projeto", [&] {
             const auto large = test::largePrefabScene(root / "LimiteFonte");
             for (bool withProject : {false, true})
                 for (bool samePath : {false, true}) {
                     auto p = engine::createProject(root / ("Limite-" + std::to_string(withProject) +
                                                           std::to_string(samePath)), "Limite");
                     const auto old = p.startScene;
                     const auto original = bytes(old), manifest = bytes(p.file);
                     auto scene = large;
                     const auto name = samePath ? "Inicial" : "Destino";
                     rejects([&] { scene.save(old); });
                     rejects([&] {
                         editor::saveDocuments(scene, old, withProject ? &p : nullptr, false,
                                               editor::fileRevision(old), editor::fileRevision(p.file));
                     });
                     rejects([&] {
                         editor::renameSceneFile(scene, old, name, withProject ? &p : nullptr);
                     });
                     require(bytes(old) == original && bytes(p.file) == manifest && p.startScene == old &&
                                 scene.name == large.name && scene.objects.size() == large.objects.size(),
                             "Limite alterou arquivos, manifesto ou edicao em memoria.");
                     if (!samePath)
                         require(!fs::exists(editor::namedScenePath(old.parent_path(), name)),
                                 "Renomeacao publicou uma cena ilegivel.");
                     for (const auto &entry : fs::directory_iterator(old.parent_path()))
                         require(entry.path().filename().u8string().front() != '.',
                                 "Falha de tamanho deixou temporarios.");
                 }
         }},
        {"exportacao usa cena inicial renomeada e nao depende do nome antigo", [&] {
             auto p = engine::createProject(root / "Exportavel", "Jogo");
             auto scene = engine::SceneDocument::load(p.startScene);
             const auto asset = scene.assets[0].file;
             const auto old = p.startScene;
             editor::renameSceneFile(scene, old, "Acampamento", &p);
             const auto runtime = root / "runtime.exe";
             {
                 std::ofstream out(runtime);
                 out << "runtime de teste";
             }
                 prepareRuntimeFixture(runtime);
             engine::exportProject(engine::ProjectDocument::load(p.file), runtime, root / "Exportado");
             const auto game = engine::ProjectDocument::load(root / "Exportado/game.json");
             const auto exported = engine::SceneDocument::load(game.startScene);
             require(!fs::exists(old) && exported.name == "Acampamento" &&
                         bytes(exported.assets[0].file) == bytes(asset),
                     "Exportacao depende da cena antiga.");
         }}};
    int failures = 0;
    for (const auto &test : cases) {
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &error) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << error.what() << '\n';
        }
    }
    require(engine::pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-scene-names-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failures << '/' << cases.size()
              << " verificacoes de arquivos de cena passaram.\n";
    return failures ? 1 : 0;
}
