#include "RuntimeFixture.hpp"
#include "engine/ProjectDocument.hpp"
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
void rejects(const std::function<void()> &f) {
    bool failed = false;
    try {
        f();
    } catch (const std::exception &) {
        failed = true;
    }
    require(failed, "Operacao invalida foi aceita.");
}
std::string bytes(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
} // namespace
int main(int argc, char **argv) {
    if (argc != 2)
        return 2;
    const auto folder = fs::temp_directory_path() / fs::u8path("engine-projeto-ç-" + engine::newSceneId());
    fs::create_directory(folder);
    auto project = engine::createProject(folder / "Meu Projeto", "Exploracao ç");
    const auto runtime = folder / "runtime.exe";
    {
        std::ofstream f(runtime);
        f << "runtime-test";
    }
                 prepareRuntimeFixture(runtime);
    const auto fixture = engine::SceneDocument::load(fs::u8path(argv[1]));
    std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"criar, salvar e reabrir projeto independente",
         [&] {
             auto opened = engine::ProjectDocument::load(project.file);
             require(opened.title == project.title && opened.startScene == project.startScene,
                     "Projeto nao preservado.");
             auto scene = engine::SceneDocument::load(opened.startScene);
             require(scene.objects.size() == 1 && scene.objects[0].collision, "Novo projeto sem chao.");
             require(engine::sceneCollisions(scene).solids[0].bounds.max.y == 0, "Chao fora do nivel zero.");
             require(bytes(project.file).find("Scenes/Inicial.scene.json") != std::string::npos,
                     "Cena nao e relativa.");
         }},
        {"primitivas compartilham recurso e tem limites corretos",
         [&] {
             auto scene = engine::SceneDocument::load(project.startScene);
             engine::addBox(scene, project.file.parent_path() / "Assets/Primitives", false);
             require(scene.objects.size() == 2 && scene.assets.size() == 1, "Primitiva duplicou recurso.");
             auto b = engine::objectBounds(scene.objects.back(), scene.assets[0].bounds);
             require(b.min.y == 0 && b.max.y == 1, "Bloco nao tem um metro.");
             engine::validateStaticGlb(scene.assets[0].file);
         }},
        {"projeto existente e titulo invalido preservam dados",
         [&] {
             const auto previous = bytes(project.file);
             rejects([&] { engine::createProject(project.file.parent_path(), "Outra"); });
             auto invalid = project;
             invalid.title = "";
             rejects([&] { invalid.save(); });
             require(bytes(project.file) == previous, "Projeto anterior sobrescrito.");
         }},
        {"cena inicial externa e fuga por links sao rejeitadas",
         [&] {
             auto invalid = project;
             invalid.startScene = folder / "externa.json";
             rejects([&] { invalid.save(); });
             invalid.startScene = project.file.parent_path() / "Outro.engine.json";
             rejects([&] { invalid.save(); });
             require(!engine::pathInside(folder / "Meu Projeto-extra/cena.json", project.file.parent_path()),
                     "Teste de prefixo inseguro.");
         }},
        {"salvar como copia recursos e preserva IDs e fonte",
         [&] {
             auto scene = fixture;
             scene.source = fs::absolute(argv[1]);
             const auto file = folder / "Copia/cena.scene.json";
             engine::savePortableScene(scene, file);
             const auto copy = engine::SceneDocument::load(file);
             require(copy.source == scene.source && copy.objects[0].id == scene.objects[0].id,
                     "Metadados perdidos.");
             for (std::size_t i = 0; i < copy.assets.size(); ++i)
                 require(engine::pathInside(copy.assets[i].file, file.parent_path()) &&
                             bytes(copy.assets[i].file) == bytes(scene.assets[i].file),
                         "Recurso nao copiado.");
         }},
        {"exportacao move com cena e apenas recursos usados",
         [&] {
             auto scene = fixture;
             scene.source = fs::absolute(argv[1]);
             scene.objects.resize(1);
             scene.save(project.startScene);
             engine::exportProject(project, runtime, folder / "Build");
             fs::rename(folder / "Build", folder / "Movido");
             const auto game = engine::ProjectDocument::load(folder / "Movido/game.json");
             const auto loaded = engine::SceneDocument::load(game.startScene);
             require(loaded.assets.size() == 1 && loaded.objects.size() == 1,
                     "Exportacao copiou recursos sem uso.");
             require(loaded.source.empty() && loaded.blender.empty(),
                     "Exportacao depende de arquivo de autoria.");
             require(engine::pathInside(loaded.assets[0].file, folder / "Movido") &&
                         fs::is_regular_file(loaded.assets[0].file),
                     "Build movida perdeu recursos.");
             require(bytes(folder / "Movido/Jogar.exe") == bytes(runtime), "Runtime nao copiado.");
         }},
        {"nova exportacao nao sobrescreve versao anterior",
         [&] {
             const auto previous = bytes(folder / "Movido/game.json");
             rejects([&] { engine::exportProject(project, runtime, folder / "Movido"); });
             require(previous == bytes(folder / "Movido/game.json"), "Exportacao anterior alterada.");
         }},
        {"recurso ausente nao publica pasta incompleta",
         [&] {
             auto scene = fixture;
             scene.assets[0].file = folder / "ausente.glb";
             scene.save(project.startScene);
             rejects([&] { engine::exportProject(project, runtime, folder / "Falha"); });
             require(!fs::exists(folder / "Falha"), "Build incompleta foi publicada.");
         }},
        {"recurso corrompido e runtime ausente sao rejeitados",
         [&] {
             auto scene = fixture;
             const auto file = folder / "corrompido.glb";
             {
                 std::ofstream f(file);
                 f << "invalido";
             }
             scene.assets[0].file = file;
             scene.save(project.startScene);
             rejects([&] { engine::exportProject(project, runtime, folder / "Corrompida"); });
             rejects([&] { engine::exportProject(project, folder / "nada.exe", folder / "SemRuntime"); });
             require(!fs::exists(folder / "Corrompida") && !fs::exists(folder / "SemRuntime"),
                     "Falha criou build.");
         }},
        {"manifesto invalido e versao desconhecida", [&] {
             const auto file = folder / "invalido.engine.json";
             {
                 std::ofstream f(file);
                 f << "{\"type\":\"first-engine-project\",\"version\":999}";
             }
             rejects([&] { engine::ProjectDocument::load(file); });
             {
                 std::ofstream f(file);
                 f << "{quebrado";
             }
             rejects([&] { engine::ProjectDocument::load(file); });
         }}};
    int failures = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    // Checked absolute target: remove only this unique test-owned directory.
    require(engine::pathInside(folder, fs::temp_directory_path()) &&
                folder.filename().u8string().rfind("engine-projeto-", 0) == 0,
            "Pasta temporaria invalida.");
    fs::remove_all(folder);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de projeto passaram.\n";
    return failures ? 1 : 0;
}
