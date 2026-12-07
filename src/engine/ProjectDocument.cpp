#include "engine/DocumentJson.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/ContentHash.hpp"
#include "engine/DistributionBranding.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/SceneResources.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneConnections.hpp"
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace engine {
namespace {
using Json = nlohmann::json;
namespace fs = std::filesystem;
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void writeJson(const fs::path &file,const Json &json){atomicWriteText(file,json.dump(2)+'\n',1024*1024);}
Json readJson(const fs::path &file){return readDocumentJson(file,1024*1024);}
// A unit cube with separate normals for each face, authored directly as a GLB.
fs::path boxAsset(const fs::path &folder) {
    fs::create_directories(folder);
    const auto file = folder / "engine-unit-box-v2.glb";
    if (fs::exists(file)) {
        validateStaticGlb(file);
        return fs::absolute(file);
    }
    const float faces[6][4][3] = {
        {{-.5f, -.5f, .5f}, {.5f, -.5f, .5f}, {.5f, .5f, .5f}, {-.5f, .5f, .5f}},
        {{.5f, -.5f, -.5f}, {-.5f, -.5f, -.5f}, {-.5f, .5f, -.5f}, {.5f, .5f, -.5f}},
        {{.5f, -.5f, .5f}, {.5f, -.5f, -.5f}, {.5f, .5f, -.5f}, {.5f, .5f, .5f}},
        {{-.5f, -.5f, -.5f}, {-.5f, -.5f, .5f}, {-.5f, .5f, .5f}, {-.5f, .5f, -.5f}},
        {{-.5f, .5f, .5f}, {.5f, .5f, .5f}, {.5f, .5f, -.5f}, {-.5f, .5f, -.5f}},
        {{-.5f, -.5f, -.5f}, {.5f, -.5f, -.5f}, {.5f, -.5f, .5f}, {-.5f, -.5f, .5f}}};
    const float normals[6][3] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    std::vector<float> data;
    for (const auto &face : faces)
        for (const auto &v : face)
            data.insert(data.end(), v, v + 3);
    for (const auto &n : normals)
        for (int i = 0; i < 4; ++i)
            data.insert(data.end(), n, n + 3);
    for (int f = 0; f < 6; ++f)
        for (const float v : {0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f, 0.f})
            data.push_back(v);
    std::vector<std::uint16_t> indices;
    for (int f = 0; f < 6; ++f)
        for (int i : {0, 1, 2, 0, 2, 3})
            indices.push_back(std::uint16_t(f * 4 + i));
    const std::size_t floatBytes = data.size() * sizeof(float),
                      indexBytes = indices.size() * sizeof(std::uint16_t);
    Json j = {
        {"asset", {{"version", "2.0"}, {"generator", "First Engine"}}},
        {"scene", 0},
        {"scenes", Json::array({{{"nodes", {0}}}})},
        {"nodes", Json::array({{{"mesh", 0}}})},
        {"buffers", Json::array({{{"byteLength", floatBytes + indexBytes}}})},
        {"bufferViews",
         Json::array({{{"buffer", 0}, {"byteOffset", 0}, {"byteLength", 288}, {"target", 34962}},
                      {{"buffer", 0}, {"byteOffset", 288}, {"byteLength", 288}, {"target", 34962}},
                      {{"buffer", 0}, {"byteOffset", 768}, {"byteLength", indexBytes}, {"target", 34963}},
                      {{"buffer", 0}, {"byteOffset", 576}, {"byteLength", 192}, {"target", 34962}}})},
        {"accessors",
         Json::array({{{"bufferView", 0},
                       {"componentType", 5126},
                       {"count", 24},
                       {"type", "VEC3"},
                       {"min", {-.5, -.5, -.5}},
                       {"max", {.5, .5, .5}}},
                      {{"bufferView", 1}, {"componentType", 5126}, {"count", 24}, {"type", "VEC3"}},
                      {{"bufferView", 2}, {"componentType", 5123}, {"count", 36}, {"type", "SCALAR"}},
                      {{"bufferView", 3}, {"componentType", 5126}, {"count", 24}, {"type", "VEC2"}}})},
        {"materials", Json::array({{{"pbrMetallicRoughness",
                                     {{"baseColorFactor", {.52, .63, .55, 1.0}},
                                      {"metallicFactor", 0},
                                      {"roughnessFactor", .9}}}}})},
        {"meshes",
         Json::array({{{"primitives",
                        Json::array({{{"attributes", {{"POSITION", 0}, {"NORMAL", 1}, {"TEXCOORD_0", 3}}},
                                      {"indices", 2},
                                      {"material", 0}}})}}})}};
    auto text = j.dump();
    while (text.size() % 4)
        text += ' ';
    const std::uint32_t header[]{0x46546c67, 2, std::uint32_t(28 + text.size() + floatBytes + indexBytes),
                                 std::uint32_t(text.size()), 0x4e4f534a};
    const std::uint32_t bin[]{std::uint32_t(floatBytes + indexBytes), 0x004e4942};
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char *>(header), sizeof(header));
    out.write(text.data(), text.size());
    out.write(reinterpret_cast<const char *>(bin), sizeof(bin));
    out.write(reinterpret_cast<const char *>(data.data()), floatBytes);
    out.write(reinterpret_cast<const char *>(indices.data()), indexBytes);
    out.close();
    check(bool(out), "Falha ao criar recurso primitivo.");
    return fs::absolute(file);
}
SceneDocument copyResources(SceneDocument scene, const fs::path &folder, bool runtime) {
    scene.validate();
    if (runtime) scene=runtimeResourceDocument(std::move(scene));
    copySceneResources(scene, folder);
    return scene;
}
} // namespace
bool pathInside(const fs::path &file, const fs::path &folder) {
    const auto f = fs::weakly_canonical(fs::absolute(file)),
               root = fs::weakly_canonical(fs::absolute(folder));
    auto fi = f.begin();
    for (auto ri = root.begin(); ri != root.end(); ++ri, ++fi) {
        if (fi == f.end())
            return false;
#ifdef _WIN32
        if (_wcsicmp(fi->c_str(), ri->c_str()) != 0)
            return false;
#else
        if (*fi != *ri)
            return false;
#endif
    }
    return true;
}
std::string ProjectDocument::identity() const {
    if (!projectId.empty()) return projectId;
    // Compatibility for v1 manifests: stable across moves and exports. New
    // projects get an explicit ID, so title/scene edits do not change identity.
    const auto initial = SceneDocument::load(startScene);
    const auto seed = file.filename().generic_u8string() + ":" +
        startScene.lexically_relative(file.parent_path()).generic_u8string() + ":" +
        (initial.objects.empty()?std::string{}:initial.objects.front().id);
    const auto words=sha256Words(reinterpret_cast<const unsigned char*>(seed.data()),int(seed.size()));
    const auto *hash=reinterpret_cast<const unsigned char*>(words.data());
    std::string value="legacy-";const char *hex="0123456789abcdef";
    for(int i=0;i<32;++i){value+=hex[hash[i]>>4];value+=hex[hash[i]&15];}
    return value;
}
void ProjectDocument::validate() const {
    controls.validate();
    check(controls.key(Action::Inventory)!=-1,"Mouse esquerdo esta reservado para os slots do inventario.");
    check(projectId.empty() || (projectId.size()<=80 && projectId.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")==std::string::npos),"Identidade de projeto invalida.");
    check(sceneNames.size()<=64,"Limite de 64 nomes de cenas no manifesto.");
    std::set<fs::path> scenePaths;
    for(const auto &entry:sceneNames) {
        const auto key=fs::u8path(entry.first);
        check(!entry.first.empty() && entry.first.size()<=512 && !key.is_absolute() && key.extension()==".json" && key.lexically_normal()==key && entry.first.find('\\')==std::string::npos,"Nome logico de cena invalido.");
        for(const auto &part:key)check(part!="..","Nome de cena sai do projeto.");
        check(pathInside(entry.second,file.parent_path()) && entry.second.extension()==".json" && scenePaths.insert(sceneConnectionPath(entry.second,file.parent_path())).second,"Mapeamento de cenas invalido.");
    }
    check(!title.empty() && title.size() < 256 &&
              std::none_of(title.begin(), title.end(), [](unsigned char c) { return c < 32; }),
          "Titulo de projeto invalido.");
    check(!version.empty() && version.size() < 64 &&
              std::none_of(version.begin(), version.end(), [](unsigned char c) { return c < 32; }), "Versao invalida.");
    check(file.is_absolute() && startScene.is_absolute() && startScene.extension() == ".json" &&
              pathInside(startScene, file.parent_path()) && startScene != file &&
              startScene.filename().u8string().find(".engine.json") == std::string::npos,
          "A cena inicial precisa estar dentro do projeto.");
}
void ProjectDocument::save() const {
    validate();
    Json data = {{"type", "first-engine-project"},
                     {"version", projectId.empty() && sceneNames.empty()?1:2},
                     {"title", title},
                     {"game_version", version},
                     {"start_scene", startScene.lexically_relative(file.parent_path()).generic_u8string()}};
    if(!projectId.empty())data["project_id"]=projectId;
    if(!sceneNames.empty()){data["scene_names"]=Json::object();for(const auto &e:sceneNames)data["scene_names"][e.first]=e.second.lexically_relative(file.parent_path()).generic_u8string();}
    for (size_t i=0;i<actionSpecs.size();++i)
        if (controls.keys[i]!=actionSpecs[i].key) data["controls"][actionSpecs[i].id]=controls.keys[i];
    writeJson(file,data);
}
ProjectDocument ProjectDocument::load(const fs::path &file) {
    const auto j = readJson(file);
    requireDocumentKeys(j,{"type","version","title","game_version","start_scene","project_id","scene_names","controls"},file.u8string());
    const auto formatVersion=jsonInteger(j.at("version"),1,2,"Versao do projeto incompativel.");
    check(j.at("type") == "first-engine-project", "Projeto ou versao nao suportada.");
    ProjectDocument p;
    p.file = fs::absolute(file).lexically_normal();
    p.title = j.at("title");
    p.version = j.at("game_version");
    p.startScene = fs::absolute(p.file.parent_path() / fs::u8path(j.at("start_scene").get<std::string>()))
                       .lexically_normal();
    if(j.contains("project_id")||j.contains("scene_names"))check(formatVersion==2,"Identidade de progresso exige projeto v2.");
    p.projectId=j.value("project_id",std::string{});
    if(j.contains("scene_names")){check(j.at("scene_names").is_object()&&j.at("scene_names").size()<=64,"Mapa de cenas invalido.");for(const auto &e:j.at("scene_names").items())p.sceneNames[e.key()]=fs::absolute(p.file.parent_path()/fs::u8path(e.value().get<std::string>())).lexically_normal();}
    if(j.contains("controls")) {
        const auto &bindings=j.at("controls");
        check(bindings.is_object(),"Controles do projeto invalidos.");
        for(const auto &entry:bindings.items()) {
            auto it=std::find_if(actionSpecs.begin(),actionSpecs.end(),[&](const auto &spec){return entry.key()==spec.id;});
            check(it!=actionSpecs.end(),"Acao de entrada desconhecida.");
            p.controls.keys[it-actionSpecs.begin()]=int(jsonInteger(entry.value(),-5,511,"Controle invalido."));
        }
    }
    p.validate();
    return p;
}
void savePortableScene(const SceneDocument &scene, const fs::path &target) {
    // New folder for each snapshot: failed writes never invalidate previous
    // scenes.
    auto copied =
        copyResources(scene, fs::absolute(target).parent_path() / "resources" / newSceneId(), false);
    copied.save(target);
}
void addBox(SceneDocument &scene, const fs::path &resourceFolder, bool floor) {
    const auto file = boxAsset(resourceFolder);
    auto a =
        std::find_if(scene.assets.begin(), scene.assets.end(), [&](const auto &a) { return a.file == file; });
    std::string asset;
    if (a == scene.assets.end()) {
        asset = newSceneId();
        scene.assets.push_back({asset, file, {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}});
    } else
        asset = a->id;
    SceneObject o;
    o.id = newSceneId();
    o.name = floor ? "Chao" : "Bloco";
    o.asset = asset;
    o.collision = true;
    o.local = true;
    o.position = floor ? Vector3{0, -.25f, 0} : Vector3{0, .5f, 0};
    if (floor)
        o.scale = {20, .5f, 20};
    scene.objects.push_back(o);
}
SceneDocument basicScene(const fs::path &resourceFolder) {
    SceneDocument scene;
    scene.name = "Cena inicial";
    addBox(scene, resourceFolder, true);
    return scene;
}
ProjectDocument createProject(const fs::path &folder, const std::string &title) {
    check(!fs::exists(folder) || fs::is_empty(folder), "Escolha uma pasta nova ou vazia para o projeto.");
    ProjectDocument p;
    p.title = title;
    p.projectId = newSceneId();
    p.file = fs::absolute(folder) / "Projeto.engine.json";
    p.startScene = p.file.parent_path() / "Scenes/Inicial.scene.json";
    p.validate();
    auto scene = basicScene(p.file.parent_path() / "Assets/Primitives");
    scene.save(p.startScene);
    p.save();
    return p;
}
void validateStaticGlb(const fs::path &file) {
    check(fs::is_regular_file(file), "Arquivo GLB nao encontrado.");
    check(fs::file_size(file) <= 64 * 1024 * 1024, "O GLB excede o limite de 64 MB.");
    check(fs::file_size(file) >= 20, "Arquivo GLB invalido ou incompleto: cabecalho ausente.");
    std::ifstream in(file, std::ios::binary);
    std::uint32_t h[5]{};
    in.read(reinterpret_cast<char *>(h), sizeof(h));
    check(bool(in) && h[0] == 0x46546c67 && h[1] == 2 && h[2] == fs::file_size(file) && h[4] == 0x4e4f534a &&
              h[3] <= h[2] - 20,
          "Arquivo GLB invalido.");
    std::string metadata(h[3], ' ');
    in.read(metadata.data(), metadata.size());
    check(bool(in), "GLB incompleto.");
    const auto j = Json::parse(metadata);
    check(j.at("asset").at("version") == "2.0" && j.contains("meshes") && !j.at("meshes").empty() &&
              (!j.contains("skins") || j.at("skins").empty()),
          "O recurso precisa ser um GLB estatico.");
    for (const auto *key : {"buffers", "images"})
        if (j.contains(key))
            for (const auto &item : j.at(key)) {
                const auto uri = item.value("uri", std::string{});
                check(uri.empty() || uri.rfind("data:", 0) == 0, "O GLB precisa incluir texturas e buffers.");
            }
}
void exportProject(const ProjectDocument &project, const fs::path &runtime,
                   const fs::path &destination, const DistributionOptions &options) {
  const auto checkpoint = [&](float value, const std::string &text) {
    check(!options.cancelled || !options.cancelled(), "Exportacao cancelada.");
    if (options.progress) options.progress(value, text);
  };
  checkpoint(0, "Verificando projeto e runtime");
  project.validate();
  check(fs::is_regular_file(runtime) && fs::file_size(runtime) > 0,
        "Runtime ausente. Compile a engine com scripts/build.ps1.");
  validateRuntimeContract(runtime);
  const auto target = fs::absolute(destination).lexically_normal(),
             root = project.file.parent_path();
  check(!fs::exists(target), "A pasta de exportacao ja existe. Escolha um nome "
                             "novo para preservar a versao anterior.");
  check(!pathInside(root, target) && !pathInside(runtime, target),
        "O destino nao pode conter o projeto ou o runtime.");
  auto scenes = connectedScenes(SceneDocument::load(project.startScene),
                                project.startScene, root);
  for (const auto &entry : scenes) {
    checkpoint(.05f, "Verificando cena: " + entry.second.name);
    const auto &scene = entry.second;
    // Validate before creating any output; renderer performs additional mesh
    // checks in the editor.
    for (const auto &a : scene.assets)
      if (std::any_of(scene.objects.begin(), scene.objects.end(),
                      [&](const auto &o) { return o.asset == a.id; }))
        validateStaticGlb(a.file);
    if (std::any_of(scene.objects.begin(), scene.objects.end(),
                    [](const auto &o) { return o.rigidBody.has_value(); }))
      buildPhysicsWorld(scene);
    else if (scene.terrain ||
             std::any_of(
                 scene.objects.begin(), scene.objects.end(), [](const auto &o) {
                   return o.collision && o.boxCollider.enabled &&
                          (o.boxCollider.shape != ColliderShape::WorldBox ||
                           o.boxCollider.sensor);
                 }))
      buildCollisionWorld(scene);
    preflightBehaviors(scene);
    preflightResources(runtimeResourceDocument(scene));
    (void)loadSceneAudio(scene);
  }
  fs::create_directories(target.parent_path());
  const auto staging =
      target.parent_path() / fs::u8path(".engine-export-" + newSceneId());
  fs::create_directory(staging);
  try {
    std::map<fs::path, fs::path> names;
    const auto initial = sceneConnectionPath(project.startScene, root);
    int sequence = 0;
    for (const auto &entry : scenes)
      names[entry.first] =
          entry.first == initial
              ? staging / "Data/Inicial.scene.json"
              : staging / "Data/Scenes" /
                    ("Cena-" + std::to_string(++sequence) + ".scene.json");
    std::size_t copiedScenes = 0;
    for (auto &entry : scenes) {
      checkpoint(.15f + .55f * float(copiedScenes++) / std::max(std::size_t(1), scenes.size()), "Copiando cena: " + entry.second.name);
      auto scene = copyResources(std::move(entry.second),
                                 staging / "Data/Resources", true);
      for (auto &o : scene.objects)
        if (o.behavior)
          for (auto &r : o.behavior->rules)
            for (auto &a : r.actions)
              if (a.type == BehaviorActionType::ChangeScene) {
                fs::path key;
                try {
                  key = sceneConnectionPath(a.scene, root);
                } catch (...) {
                  if (o.behavior->enabled && r.enabled)
                    throw;
                }
                const auto found = names.find(key);
                if (found != names.end())
                  a.scene = found->second;
                else {
                  a.scene.clear();
                  a.entry.clear();
                }
              }
      scene.save(names.at(entry.first));
    }
    ProjectDocument game = project;
    game.projectId=project.identity();
    game.sceneNames.clear();
    for(const auto &e:names){std::string logical=e.first.lexically_relative(sceneConnectionPath(root/"key.json",root).parent_path()).generic_u8string();
      for(const auto &alias:project.sceneNames)if(sceneConnectionPath(alias.second,root)==e.first)logical=alias.first;
      game.sceneNames[logical]=e.second;
    }
    game.file = staging / "game.json";
    game.startScene = staging / "Data/Inicial.scene.json";
    game.save();
    fs::copy_file(runtime, staging / "Jogar.exe");
    fs::copy_file(runtimeContractPath(runtime), runtimeContractPath(staging/"Jogar.exe"));
    checkpoint(.8f, "Personalizando executavel");
    if (options.windowsMetadata || !options.icon.empty())
      brandDistribution(staging / "Jogar.exe", project.title, project.version, options.icon);
    const auto licenses = runtime.parent_path() / "Licenses";
    if (fs::is_directory(licenses)) {
      fs::create_directory(staging / "Licenses");
      for (const auto &entry : fs::directory_iterator(licenses))
        if (entry.is_regular_file())
          fs::copy_file(entry.path(),
                        staging / "Licenses" / entry.path().filename());
    }
    validateRuntimeContract(staging/"Jogar.exe");
    std::ofstream readme(staging / "LEIA-ME.txt");
    readme << project.title << " - " << project.version
           << "\n\nAbra Jogar.exe. Mantenha game.json e Data junto do "
              "executavel.\n";
    for(size_t i=0;i<actionSpecs.size();++i)
        readme << actionSpecs[i].label << ": " << bindingLabel(project.controls.keys[i]) << '\n';
    readme << "F6 eventos, Esc ou F8 partidas.\nSetas e Enter navegam no menu e movem itens no inventario; mouse tambem funciona.\nNovo jogo nao apaga partidas. Salvar atualiza a ativa; Salvar como cria outra.\nCarregar permite selecionar e excluir (Delete, com confirmacao).\nFechar nao salva automaticamente.\nSaves: %LOCALAPPDATA%/FirstEngine/Games/"
           << game.projectId << "/Saves\n";
    readme.close();
    check(bool(readme), "Falha ao gravar instrucoes.");
    // All generated references are relative, so the completed folder can be
    // moved.
    checkpoint(.99f, "Publicando pasta jogavel");
    fs::rename(staging, target);
  } catch (...) {
    // Only this freshly created, random staging tree is removed.
    std::error_code ignored;
    if (pathInside(staging, target.parent_path()) &&
        staging.filename().u8string().rfind(".engine-export-", 0) == 0)
      fs::remove_all(staging, ignored);
    throw;
  }
}
} // namespace engine
