#include "editor/EditorPersistence.hpp"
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
std::string read(const fs::path &file) {
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void write(const fs::path &file, const std::string &text) {
    fs::create_directories(file.parent_path());
    std::ofstream output(file, std::ios::binary);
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
void noStages(const fs::path &root) {
    for (const auto &entry : fs::recursive_directory_iterator(root))
        require(entry.path().filename().u8string().rfind(".editor-", 0) != 0,
                "Tentativa deixou temporario ou backup obsoleto.");
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-persistence-" + engine::newSceneId());
    fs::create_directories(root);
    const auto p = engine::createProject(root / "Projeto", "Original");
    const auto original = engine::SceneDocument::load(p.startScene);
    const auto sceneBytes = read(p.startScene), projectBytes = read(p.file);
    const auto sceneRevision = fileRevision(p.startScene), projectRevision = fileRevision(p.file);
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"revisao detecta alteracao exclusao e arquivo vazio",
         [&] {
             const auto file = root / "revision.json";
             require(!fileRevision(file).exists, "Ausente tratado como arquivo.");
             write(file, "");
             const auto empty = fileRevision(file);
             require(empty.exists && empty.hash.size() == 64, "Hash vazio invalido.");
             write(file, "a");
             const auto before = fileRevision(file);
             write(file, "b");
             require(fails([&] { requireRevision(file, before); }), "Alteracao nao detectada.");
             fs::remove(file);
             require(fails([&] { requireRevision(file, before); }), "Exclusao nao detectada.");
         }},
        {"trava impede dois escritores e libera apos fim da operacao",
         [&] {
             const auto file = root / "write.lock";
             {
                 FileLock one(file);
                 require(fails([&] { FileLock two(file); }), "Trava simultanea aceita.");
             }
             FileLock next(file);
         }},
        {"destinos reservados nao podem substituir catalogo manifesto ou modelos",
         [&] {
             const auto catalog = p.file.parent_path() / ".engine/asset-library.json";
             write(catalog, "{\"catalogue\":true}");
             for (const auto &file :
                  {catalog, p.file, original.assets.front().file, p.file.parent_path() / "Assets/config.json",
                   p.file.parent_path() / ".ENGINE/test.scene.json", root / "escape.scene.json"})
                 require(fails([&] { validateSceneDestination(file, original, &p); }),
                         "Destino reservado aceito.");
             require(read(catalog) == "{\"catalogue\":true}" && read(p.file) == projectBytes,
                     "Validacao escreveu no destino.");
         }},
        {"fontes recuperacoes configuracoes e aliases de manifesto protegidos",
         [&] {
             auto scene = original;
             scene.source = root / "fonte.json";
             write(scene.source, "{}");
             const auto config = p.file.parent_path() / "config.json";
             write(config, "{}");
             const auto alias = p.file.parent_path() / "alias.json";
             fs::create_hard_link(p.file, alias);
             for (const auto &file :
                  {scene.source, config, alias, root / "source.blender.json", root / "copy.recovery.json"})
                 require(fails([&] { validateSceneDestination(file, scene); }), "Arquivo protegido aceito.");
             require(fails([&] {
                         validateSceneDestination(root / "Recovery/new.json", scene, nullptr,
                                                  root / "Recovery");
                     }),
                     "Recuperacao aceita.");
             fs::remove(alias);
         }},
        {"caminho equivalente respeita maiusculas e aliases no Windows",
         [&] {
             const auto alias = p.file.parent_path() / "alias.scene.json";
             fs::create_hard_link(p.startScene, alias);
             require(sameEditorPath(alias, p.startScene), "Hardlink nao reconhecido.");
#ifdef _WIN32
             auto upper = p.startScene.wstring();
             for (auto &c : upper)
                 if (c >= L'a' && c <= L'z')
                     c -= L'a' - L'A';
             require(sameEditorPath(upper, p.startScene), "Caixa nao reconhecida.");
#endif
             fs::remove(alias);
         }},
        {"edicao obsoleta nao altera cena nem projeto",
         [&] {
             auto changed = original;
             changed.spawn.x = 10;
             require(fails([&] { saveDocuments(changed, p.startScene, &p, false, {}, projectRevision); }),
                     "Revisao antiga substituiu cena.");
             auto stale = projectRevision;
             stale.hash.assign(64, '0');
             require(fails([&] { saveDocuments(changed, p.startScene, &p, false, sceneRevision, stale); }),
                     "Revisao antiga substituiu projeto.");
             require(read(p.file) == projectBytes && read(p.startScene) == sceneBytes,
                     "Conflito alterou originais.");
         }},
        {"falha ao publicar manifesto preserva ambos os originais",
         [&] {
             auto changed = original;
             changed.spawn.x = 11;
             auto pending = p;
             pending.title = "Pendente";
#ifdef _WIN32
             auto handle = CreateFileW(p.file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                       FILE_ATTRIBUTE_NORMAL, nullptr);
             require(handle != INVALID_HANDLE_VALUE, "Fixture nao bloqueou manifesto.");
             const bool failed = fails([&] {
                 saveDocuments(changed, p.startScene, &pending, true, sceneRevision, projectRevision);
             });
             CloseHandle(handle);
             require(failed, "Publicacao deveria falhar.");
#endif
             require(read(p.file) == projectBytes && read(p.startScene) == sceneBytes,
                     "Falha deixou salvamento parcial.");
             noStages(root);
         }},
        {"falha na cena reverte manifesto ja publicado e limpa recursos da tentativa",
         [&] {
             auto changed = original;
             changed.spawn.x = 12;
             auto pending = p;
             pending.title = "Titulo nao publicado";
#ifdef _WIN32
             auto handle = CreateFileW(p.startScene.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                       OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
             require(handle != INVALID_HANDLE_VALUE, "Fixture nao bloqueou cena.");
             const bool failed = fails([&] {
                 saveDocuments(changed, p.startScene, &pending, true, sceneRevision, projectRevision);
             });
             CloseHandle(handle);
             require(failed, "Publicacao deveria falhar.");
#endif
             require(read(p.file) == projectBytes && read(p.startScene) == sceneBytes,
                     "Manifesto nao revertido byte a byte.");
             noStages(root);
             const auto resources = p.startScene.parent_path() / "resources";
             require(!fs::exists(resources) || fs::is_empty(resources), "Recursos orfaos da tentativa.");
         }},
        {"modelo ausente falha antes da publicacao e preserva destino existente",
         [&] {
             auto changed = original;
             changed.assets.front().file = root / "ausente.glb";
             require(fails([&] {
                         saveDocuments(changed, p.startScene, &p, true, sceneRevision, projectRevision);
                     }),
                     "Modelo ausente aceito.");
             require(read(p.file) == projectBytes && read(p.startScene) == sceneBytes,
                     "Preparacao invalida mudou originais.");
             noStages(root);
         }},
        {"Salvar como copia recursos relativos preservando origem e permite reabrir",
         [&] {
             auto changed = original;
             changed.spawn.x = 21;
             const auto target = p.file.parent_path() / "Scenes/Copia.scene.json";
             const auto saved = saveDocuments(changed, target, &p, true, {}, projectRevision);
             const auto loaded = engine::SceneDocument::load(target);
             require(loaded.spawn.x == 21 && fileRevision(target) == saved.sceneRevision &&
                         fileRevision(p.file) == saved.projectRevision &&
                         loaded.assets.front().file != original.assets.front().file &&
                         fs::is_regular_file(loaded.assets.front().file) &&
                         engine::pathInside(loaded.assets.front().file, target.parent_path()) &&
                         read(p.startScene) == sceneBytes && read(p.file) == projectBytes,
                     "Copia perdeu dados recursos ou alterou origem.");
             noStages(root);
         }},
        {"salvar edicoes da cena e configuracoes atualiza ambas as revisoes", [&] {
             auto changed = original;
             changed.spawn.x = 31;
             auto pending = p;
             pending.title = "Titulo gravado";
             const auto saved =
                 saveDocuments(changed, p.startScene, &pending, false, sceneRevision, projectRevision);
             require(engine::SceneDocument::load(p.startScene).spawn.x == 31 &&
                         engine::ProjectDocument::load(p.file).title == "Titulo gravado" &&
                         saved.sceneRevision != sceneRevision && saved.projectRevision != projectRevision,
                     "Salvamento conjunto nao persistiu.");
             noStages(root);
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
    require(engine::pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-persistence-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(root);
    std::cout << cases.size() - failures << '/' << cases.size()
              << " verificacoes de persistencia passaram.\n";
    return failures ? 1 : 0;
}
