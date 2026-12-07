#include "RuntimeFixture.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/CharacterResource.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
namespace fs = std::filesystem;
using namespace engine;
using Json = nlohmann::json;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> bool fails(F fn) {
    try {
        fn();
    } catch (const std::exception &) {
        return true;
    }
    return false;
}
std::string bytes(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}
void write(const fs::path &p, const std::string &s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
}
void modifyGlb(const fs::path &source, const fs::path &target, const std::function<void(Json &)> &edit) {
    auto data = bytes(source);
    unsigned jsonSize = 0;
    std::memcpy(&jsonSize, data.data() + 12, 4);
    auto j = Json::parse(data.substr(20, jsonSize));
    edit(j);
    auto text = j.dump();
    text.append((4 - text.size() % 4) % 4, ' ');
    std::string out;
    const auto put = [&](unsigned n) { out.append(reinterpret_cast<const char *>(&n), 4); };
    put(0x46546c67);
    put(2);
    put(unsigned(20 + text.size() + data.size() - 20 - jsonSize));
    put(unsigned(text.size()));
    put(0x4e4f534a);
    out += text;
    out += data.substr(20 + jsonSize);
    write(target, out);
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / ("engine-character-data-" + newSceneId());
    fs::create_directory(root);
    const auto glb =
        fs::path(__FILE__).parent_path().parent_path() / "assets/character/editable-mannequin.character.glb";
    const auto info = inspectCharacter(glb);
    const auto settings = defaultCharacterSettings(glb, info);
    int failures = 0;
    const std::vector<std::pair<const char *, std::function<void()>>> cases{
        {"preflight le humanoide e clipes sem contexto grafico",
         [&] {
             require(info.bones.size() == 20 && info.clips.size() == 7 && info.vertices == 31604 &&
                         info.hips == 0 && info.head == 5,
                     "Metadados incorretos.");
             validateCharacterBindings(settings, info);
         }},
        {"cena v7 preserva personagem junto a materiais e iluminacao",
         [&] {
             auto s = basicScene(root / "MixedAssets");
             s.character = settings;
             s.lighting.emplace();
             s.materials.push_back({"surface", "Superficie", {}});
             s.objects[0].materials = {{0, "surface", {}}};
             s.save(root / "Mixed.json");
             auto t = SceneDocument::load(root / "Mixed.json");
             require(t.serialize(root / "Mixed.json") == s.serialize(root / "Mixed.json") &&
                         Json::parse(bytes(root / "Mixed.json"))["version"] == 7,
                     "v7 perdeu dados.");
         }},
        {"documentos sem personagem mantem o formato anterior",
         [&] {
             SceneDocument s;
             require(Json::parse(s.serialize(root / "old.json"))["version"] == 3,
                     "Formato antigo promovido.");
         }},
        {"personagem nao pode ser ignorado por versao anterior",
         [&] {
             SceneDocument s;
             s.character = settings;
             auto j = Json::parse(s.serialize(root / "bad.json"));
             j["version"] = 6;
             write(root / "bad.json", j.dump());
             require(fails([&] { SceneDocument::load(root / "bad.json"); }),
                     "v6 ignorou dados de personagem.");
         }},
        {"configuracoes invalidas recusam NaN escala ritmo e fases do salto",
         [&] {
             auto s = settings;
             s.height = std::numeric_limits<float>::quiet_NaN();
             require(fails([&] { validateCharacterSettings(s); }), "NaN aceito.");
             s = settings;
             s.states[0].rate = 0;
             require(fails([&] { validateCharacterSettings(s); }), "Ritmo zero aceito.");
             s = settings;
             s.jumpTakeoff = .8f;
             require(fails([&] { validateCharacterSettings(s); }), "Fases sobrepostas aceitas.");
             s = settings;
             s.states[0].clip = "Ausente";
             require(fails([&] { validateCharacterBindings(s, info); }), "Clip ausente aceito.");
         }},
        {"GLB estatico incompleto e excesso de tamanho sao recusados",
         [&] {
             auto scene = basicScene(root / "Static");
             require(fails([&] { inspectCharacter(scene.assets[0].file); }),
                     "Malha estatica aceita como humanoide.");
             write(root / "truncated.glb", bytes(glb).substr(0, 50));
             require(fails([&] { inspectCharacter(root / "truncated.glb"); }), "GLB truncado aceito.");
             write(root / "large.glb", "");
             fs::resize_file(root / "large.glb", 33 * 1024 * 1024);
             require(fails([&] { inspectCharacter(root / "large.glb"); }), "Tamanho excessivo aceito.");
         }},
        {"buffers externos extensoes e nomes ambiguos sao recusados",
         [&] {
             modifyGlb(glb, root / "external.glb", [](Json &j) { j["buffers"][0]["uri"] = "outside.bin"; });
             require(fails([&] { inspectCharacter(root / "external.glb"); }), "Buffer externo aceito.");
             modifyGlb(glb, root / "compressed.glb",
                       [](Json &j) { j["extensionsRequired"] = {"KHR_draco_mesh_compression"}; });
             require(fails([&] { inspectCharacter(root / "compressed.glb"); }), "Compressao aceita.");
             modifyGlb(glb, root / "names.glb",
                       [](Json &j) { j["animations"][1]["name"] = j["animations"][0]["name"]; });
             require(fails([&] { inspectCharacter(root / "names.glb"); }), "Nomes duplicados aceitos.");
         }},
        {"canal cubico e humanoide sem osso necessario nao passam silenciosamente",
         [&] {
             modifyGlb(glb, root / "cubic.glb",
                       [](Json &j) { j["animations"][0]["samplers"][0]["interpolation"] = "CUBICSPLINE"; });
             require(fails([&] { inspectCharacter(root / "cubic.glb"); }), "Canal nao suportado aceito.");
             modifyGlb(glb, root / "rig.glb", [](Json &j) { j["nodes"][11]["name"] = "OtherFoot"; });
             require(fails([&] { inspectCharacter(root / "rig.glb"); }), "Pe ausente ignorado.");
         }},
        {"copia portatil dispensa arquivo de origem e preserva configuracao",
         [&] {
             auto external = root / "Source.character.glb";
             fs::copy_file(glb, external);
             auto s = basicScene(root / "PortableAssets");
             s.character = settings;
             s.character->model = external;
             s.character->transition = .3f;
             savePortableScene(s, root / "Portable/Scene.json");
             fs::remove(external);
             auto t = SceneDocument::load(root / "Portable/Scene.json");
             require(t.character->transition == .3f && pathInside(t.character->model, root / "Portable") &&
                         inspectCharacter(t.character->model).clips.size() == 7,
                     "Copia perdeu recurso ou ajuste.");
         }},
        {"recuperacao mantem personagem sem substituir cena salva",
         [&] {
             auto p = createProject(root / "RecoveryProject", "Personagem");
             const auto before = bytes(p.startScene);
             auto s = SceneDocument::load(p.startScene);
             s.character = settings;
             editor::RecoveryStore store(root / "Recovery");
             store.write({s, p.startScene, p, false, 0, {}, {}});
             require(store.read().scene.character && bytes(p.startScene) == before,
                     "Recuperacao perdeu dados ou alterou original.");
         }},
        {"reimportacao conserva personagem e prefab nao impoe jogador global",
         [&] {
             auto s = basicScene(root / "ReimportAssets");
             s.character = settings;
             s.character->states[1].rate = .8f;
             auto incoming = s;
             incoming.character.reset();
             auto t = s.reimport(incoming);
             require(t.character && t.character->states[1].rate == .8f, "Reimportacao perdeu personagem.");
             auto prefab = makePrefab(s, {s.objects[0].id}, "Conjunto");
             require(!prefab.character, "Prefab impoe personagem global.");
         }},
        {"exportacao inclui GLB completo e configuracao sem origem externa",
         [&] {
             auto p = createProject(root / "ExportProject", "Personagem");
             auto s = SceneDocument::load(p.startScene);
             s.character = settings;
             s.character->states[2].rate = 1.2f;
             s.save(p.startScene);
             write(root / "Runtime.exe", "runtime fixture"); prepareRuntimeFixture(root / "Runtime.exe");
             exportProject(p, root / "Runtime.exe", root / "Export");
             auto t = SceneDocument::load(root / "Export/Data/Inicial.scene.json");
             require(t.character && t.character->states[2].rate == 1.2f &&
                         pathInside(t.character->model, root / "Export") &&
                         modelFileHash(t.character->model) == modelFileHash(glb),
                     "Exportacao perdeu recurso ou estado.");
         }},
        {"biblioteca classifica filtra e consulta personagem sem GPU", [&] {
             fs::create_directories(root / "Library");
             fs::copy_file(glb, root / "Library/Humanoid.character.glb");
             editor::ProjectBrowser browser;
             browser.setRoot(root / "Library");
             const auto entries = browser.visible("Humanoid", editor::ResourceFilter::Characters);
             require(entries.size() == 1 && entries[0]->kind == editor::ResourceKind::Character &&
                         browser.details(*entries[0]).objects == 20 &&
                         browser.details(*entries[0]).assets == 7,
                     "Biblioteca nao identificou personagem.");
         }}};
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    std::cout << cases.size() - failures << '/' << cases.size()
              << " verificacoes de recursos de personagem passaram.\n";
    require(pathInside(root, fs::temp_directory_path()) &&
                root.filename().u8string().rfind("engine-character-data-", 0) == 0,
            "Pasta invalida.");
    fs::remove_all(root);
    return failures ? 1 : 0;
}
