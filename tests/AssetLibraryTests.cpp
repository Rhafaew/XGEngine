#include "RuntimeFixture.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/ProjectDocument.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace fs = std::filesystem;
using Json = nlohmann::json;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void rejects(const std::function<void()> &f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception &) {
        rejected = true;
    }
    require(rejected, "Operacao invalida aceita.");
}
std::string bytes(const fs::path &f) {
    std::ifstream in(f, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path &f, const std::string &data) {
    fs::create_directories(f.parent_path());
    std::ofstream out(f, std::ios::binary);
    out << data;
}
BoundingBox inspect(const fs::path &snapshot) {
    engine::validateStaticGlb(snapshot);
    return {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}};
}
std::size_t modelsOnDisk(const fs::path &root) {
    std::size_t count = 0;
    if (fs::exists(root / "Assets/Models"))
        for (const auto &f : fs::directory_iterator(root / "Assets/Models"))
            if (f.path().extension() == ".glb")
                ++count;
    return count;
}
struct ReadOnly {
    fs::path file;
    fs::perms old;
    explicit ReadOnly(fs::path f) : file(std::move(f)), old(fs::status(file).permissions()) {
        fs::permissions(file, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                        fs::perm_options::remove);
    }
    ~ReadOnly() {
        std::error_code error;
        fs::permissions(file, old, error);
    }
};
} // namespace
int main() {
    const auto temp = fs::temp_directory_path() / fs::u8path("engine-assets-" + engine::newSceneId());
    fs::create_directories(temp);
    const auto fixture = engine::basicScene(temp / "Fixture").assets[0].file;
    const auto a = temp / "OrigemA/pedra.glb", b = temp / "OrigemB/pedra.glb";
    write(a, bytes(fixture));
    auto variant = bytes(fixture);
    const auto color = variant.find("0.52");
    require(color != std::string::npos, "Material da fixture mudou.");
    variant.replace(color, 4, "0.42");
    write(b, variant);
    const auto project = [&](const char *name) {
        return engine::createProject(temp / name, "Teste de recursos");
    };
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"assinatura SHA256 conhecida e biblioteca nova sem alteracoes",
         [&] {
             write(temp / "abc", "abc");
             require(engine::modelFileHash(temp / "abc") ==
                         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
                     "Assinatura nao corresponde a SHA256.");
             const auto p = project("Vazia");
             const auto lib = engine::AssetLibrary::open(p.file.parent_path());
             require(lib.models().empty() && !fs::exists(lib.manifest()),
                     "Abrir biblioteca gravou arquivos.");
         }},
        {"importacao copia snapshot valida limites e persiste identificador",
         [&] {
             const auto p = project("Importar");
             auto lib = engine::AssetLibrary::open(p.file.parent_path());
             const auto imported = lib.importModel(a, inspect);
             const auto opened = engine::AssetLibrary::open(p.file.parent_path());
             require(!imported.reused && opened.models().size() == 1 &&
                         opened.models()[0].id == imported.model.id &&
                         imported.model.id == "model-" + engine::modelFileHash(a) &&
                         bytes(imported.model.file) == bytes(a),
                     "Modelo nao persistiu.");
             require(imported.model.file != a &&
                         engine::pathInside(imported.model.file, p.file.parent_path() / "Assets/Models") &&
                         bytes(lib.manifest()).find(p.file.parent_path().generic_u8string()) ==
                             std::string::npos,
                     "Biblioteca depende de caminho absoluto.");
         }},
        {"conteudo repetido reutiliza recurso mesmo com outra origem e nome",
         [&] {
             const auto p = project("Reusar");
             auto lib = engine::AssetLibrary::open(p.file.parent_path());
             int calls = 0;
             const auto probe = [&](const fs::path &file) {
                 ++calls;
                 return inspect(file);
             };
             const auto first = lib.importModel(a, probe);
             const auto manifest = bytes(lib.manifest());
             const auto alias = temp / "Outro Nome.GLB";
             write(alias, bytes(a));
             const auto second = lib.importModel(alias, probe);
             require(second.reused && second.model.id == first.model.id &&
                         second.model.file == first.model.file && modelsOnDisk(p.file.parent_path()) == 1 &&
                         calls == 1 && bytes(lib.manifest()) == manifest,
                     "Importacao repetida duplicou recurso.");
         }},
        {"nomes iguais e arquivo de destino ocupado nunca sao sobrescritos",
         [&] {
             const auto p = project("Conflitos");
             const auto root = p.file.parent_path();
             auto lib = engine::AssetLibrary::open(root);
             const auto occupied = root / "Assets/Models" /
                                   fs::u8path("pedra-" + engine::modelFileHash(a).substr(0, 12) + ".glb");
             write(occupied, "arquivo preexistente");
             const auto first = lib.importModel(a, inspect), second = lib.importModel(b, inspect);
             require(first.model.id != second.model.id && first.model.file != second.model.file &&
                         bytes(first.model.file) == bytes(a) && bytes(second.model.file) == bytes(b) &&
                         bytes(occupied) == "arquivo preexistente",
                     "Conflito sobrescreveu dados.");
             require(engine::AssetLibrary::open(root).models().size() == 2, "Registros nao coexistem.");
         }},
        {"falhas de validacao e de inspecao nao publicam modelos",
         [&] {
             const auto p = project("Invalidos");
             const auto root = p.file.parent_path();
             auto lib = engine::AssetLibrary::open(root);
             write(temp / "ruim.glb", "nao e GLB");
             rejects([&] { lib.importModel(temp / "ruim.glb", inspect); });
             rejects([&] {
                 lib.importModel(
                     a, [](const auto &) -> BoundingBox { throw std::runtime_error("GPU recusou malha"); });
             });
             rejects([&] {
                 lib.importModel(a, [](const auto &) {
                     return BoundingBox{{std::numeric_limits<float>::quiet_NaN(), 0, 0}, {1, 1, 1}};
                 });
             });
             rejects([&] { lib.importModel(temp / "modelo.fbx", inspect); });
             require(lib.models().empty() && !fs::exists(lib.manifest()) && modelsOnDisk(root) == 0,
                     "Falha publicou recurso ou deixou snapshot.");
         }},
        {"registro invalido e caminhos externos sao rejeitados sem substituicao",
         [&] {
             const auto p = project("Registro");
             auto lib = engine::AssetLibrary::open(p.file.parent_path());
             lib.importModel(a, inspect);
             const auto previous = bytes(lib.manifest());
             auto data = Json::parse(previous);
             data["models"][0]["file"] = "../../fora.glb";
             write(lib.manifest(), data.dump());
             rejects([&] { engine::AssetLibrary::open(p.file.parent_path()); });
             require(bytes(lib.manifest()) == data.dump(), "Registro invalido foi sobrescrito.");
             data = Json::parse(previous);
             data["version"] = 999;
             write(lib.manifest(), data.dump());
             rejects([&] { engine::AssetLibrary::open(p.file.parent_path()); });
             write(lib.manifest(), previous);
         }},
        {"falha ao salvar registro remove apenas o novo modelo",
         [&] {
#ifdef _WIN32
             const auto p = project("Permissoes");
             const auto root = p.file.parent_path();
             auto lib = engine::AssetLibrary::open(root);
             const auto first = lib.importModel(a, inspect);
             const auto previous = bytes(lib.manifest());
             {
                 ReadOnly guard(lib.manifest());
                 rejects([&] { lib.importModel(b, inspect); });
             }
             require(bytes(lib.manifest()) == previous && bytes(first.model.file) == bytes(a) &&
                         modelsOnDisk(root) == 1 && lib.models().size() == 1,
                     "Falha perdeu registro antigo ou deixou novo modelo publicado.");
#endif
         }},
        {"reimportar restaura arquivo ausente mas nao sobrescreve arquivo alterado",
         [&] {
             const auto p = project("Restaurar");
             auto lib = engine::AssetLibrary::open(p.file.parent_path());
             const auto first = lib.importModel(a, inspect);
             fs::remove(first.model.file);
             const auto restored = lib.importModel(a, inspect);
             require(restored.restored && restored.model.id == first.model.id &&
                         bytes(restored.model.file) == bytes(a),
                     "Restauro mudou identidade.");
             write(restored.model.file, bytes(b));
             rejects([&] { lib.importModel(a, inspect); });
             require(bytes(restored.model.file) == bytes(b),
                     "Arquivo alterado foi substituido silenciosamente.");
         }},
        {"instancias compartilham recurso e projeto movido exporta sem registro",
         [&] {
             auto p = project("Portatil");
             const auto root = p.file.parent_path();
             auto lib = engine::AssetLibrary::open(root);
             const auto imported = lib.importModel(a, inspect);
             auto scene = engine::SceneDocument::load(p.startScene);
             const auto first = engine::addLibraryModel(scene, imported.model),
                        second = engine::addLibraryModel(scene, imported.model);
             require(first != second && scene.objects.size() == 3 && scene.assets.size() == 2,
                     "Instancias duplicaram recurso.");
             scene.save(p.startScene);
             const auto moved = temp / "Movido";
             require(engine::pathInside(root, temp) && engine::pathInside(moved, temp),
                     "Movimento de teste fora da pasta.");
             fs::rename(root, moved);
             p = engine::ProjectDocument::load(moved / "Projeto.engine.json");
             const auto loaded = engine::SceneDocument::load(p.startScene);
             const auto reopened = engine::AssetLibrary::open(moved);
             require(loaded.asset(imported.model.id) && fs::exists(loaded.asset(imported.model.id)->file) &&
                         reopened.models()[0].id == imported.model.id,
                     "Projeto movido perdeu referencias.");
             write(temp / "runtime.exe", "runtime"); prepareRuntimeFixture(temp / "runtime.exe");
             engine::exportProject(p, temp / "runtime.exe", temp / "Build");
             const auto game = engine::ProjectDocument::load(temp / "Build/game.json");
             require(engine::SceneDocument::load(game.startScene).asset(imported.model.id) &&
                         !fs::exists(temp / "Build/.engine"),
                     "Runtime depende do catalogo do editor.");
         }},
        {"reimportacao Blender preserva objetos locais e importadores veem registros recentes", [&] {
             const auto p = project("Blender");
             const auto root = p.file.parent_path();
             auto first = engine::AssetLibrary::open(root), second = engine::AssetLibrary::open(root);
             const auto imported = first.importModel(a, inspect);
             second.importModel(b, inspect);
             require(second.models().size() == 2, "Instancia antiga apagou importacao recente.");
             const auto incoming = engine::SceneDocument::load(p.startScene);
             auto scene = incoming;
             const auto id = engine::addLibraryModel(scene, imported.model);
             scene.objects.back().position.x = 7;
             const auto result = scene.reimport(incoming);
             require(result.asset(imported.model.id) && result.objects.back().id == id &&
                         result.objects.back().position.x == 7,
                     "Reimportar Blender perdeu modelo local.");
         }}};
    int failures = 0;
    for (const auto &test : cases)
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    require(engine::pathInside(temp, fs::temp_directory_path()) &&
                temp.filename().u8string().rfind("engine-assets-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(temp);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de recursos passaram.\n";
    return failures ? 1 : 0;
}
