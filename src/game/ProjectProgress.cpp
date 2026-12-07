#include "engine/DocumentJson.hpp"
#include "game/ProjectProgress.hpp"
#include "engine/ContentHash.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/SceneMaterials.hpp"
#include "raymath.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace game {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
std::string digest(const std::string &text) {
  const auto words = engine::sha256Words(reinterpret_cast<const unsigned char *>(text.data()), int(text.size()));
  const auto *value = reinterpret_cast<const unsigned char *>(words.data());
  std::string out;
  const char *hex = "0123456789abcdef";
  for (int n = 0; n < 32; ++n) {
    out += hex[value[n] >> 4];
    out += hex[value[n] & 15];
  }
  return out;
}
bool idValid(const std::string &id) {
  return !id.empty() && id.size() <= 80 &&
         id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUV"
                              "WXYZ0123456789-_") == std::string::npos;
}
bool slotValid(const std::string &id) {
  return id.rfind("partida-", 0) == 0 && id.size() >= 24 && id.size() <= 40 &&
         id.substr(8).find_first_not_of("0123456789abcdef") ==
             std::string::npos;
}
bool finite(Vector3 v, float max = 2000000) {
  return std::isfinite(Vector3Length(v)) && Vector3Length(v) < max;
}
bool rotation(Quaternion q) {
  return std::isfinite(QuaternionLength(q)) &&
         std::abs(QuaternionLength(q) - 1) < .001f;
}
Json vec(Vector3 v) { return {v.x, v.y, v.z}; }
Vector3 vec(const Json &j) {
  check(j.is_array() && j.size() == 3, "Vetor salvo invalido.");
  return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}
Json quat(Quaternion q) { return {q.x, q.y, q.z, q.w}; }
Quaternion quat(const Json &j) {
  check(j.is_array() && j.size() == 4, "Rotacao salva invalida.");
  return {j[0], j[1], j[2], j[3]};
}
std::string signature(engine::SceneDocument scene, const fs::path &file,
                      const ProgressContext &context,
                      std::map<fs::path, std::string> &hashes, std::string &legacy) {
  scene.source.clear();
  scene.blender.clear();
  scene.prefabs.clear();
  scene.prefabId.clear();
  scene.deleted.clear();
  std::set<std::string> used;
  for (const auto &o : scene.objects)
    used.insert(o.asset);
  scene.assets.erase(
      std::remove_if(scene.assets.begin(), scene.assets.end(),
                     [&](const auto &a) { return !used.count(a.id); }),
      scene.assets.end());
  engine::retainUsedMaterials(scene);
  for (auto &o : scene.objects)
    if (o.behavior)
      for (auto &r : o.behavior->rules)
        if (!o.behavior->enabled || !r.enabled)
          for (auto &a : r.actions) {
            a.scene.clear();
            a.entry.clear();
          }
  auto j = Json::parse(scene.serialize(file));
  j.erase("version");
  j.erase("interface"); // Presentation edits do not invalidate world progress.
  std::function<void(Json &)> normalize = [&](Json &node) {
    if (node.is_array()) {
      for (auto &child : node)
        normalize(child);
      return;
    }
    if (!node.is_object())
      return;
    for (auto it = node.begin(); it != node.end();) {
      const auto name = it.key();
      if (name == "editor_hidden" || name == "editor_locked" ||
          name == "local" ||
          (name.size() > 9 && name.substr(name.size() - 9) == "_override")) {
        it = node.erase(it);
        continue;
      }
      if (it->is_string() && !it->get_ref<const std::string &>().empty()) {
        const auto value = it->get<std::string>();
        if (name == "file" || name == "texture") {
          const auto p =
              fs::weakly_canonical(file.parent_path() / fs::u8path(value));
          auto found = hashes.find(p);
          if (found == hashes.end())
            found = hashes.emplace(p, engine::modelFileHash(p)).first;
          *it = found->second;
        } else if (name == "scene")
          *it = context.key(fs::absolute(file.parent_path() / fs::u8path(value))
                                .lexically_normal());
      }
      normalize(*it);
      ++it;
    }
  };
  normalize(j);
  legacy=digest(j.dump());
  // Earlier signatures kept these paths as written. Keep accepting them in
  // their original installation while writing portable content identities.
  bool changed=false;
  const auto portable=[&](auto &&self,Json &node)->void {
    if (node.is_array()) { for (auto &v:node) self(self,v); return; }
    if (!node.is_object()) return;
    for (auto &entry:node.items()) {
      auto &v=entry.value();
      if (v.is_string() && (entry.key()=="model" || entry.key()=="normal_map" || entry.key()=="orm_map")) {
        const auto path=fs::weakly_canonical(file.parent_path()/fs::u8path(v.get<std::string>()));
        auto found=hashes.find(path);
        if(found==hashes.end()) found=hashes.emplace(path,engine::modelFileHash(path)).first;
        v=found->second;
        changed=true;
      } else self(self,v);
    }
  };
  portable(portable,j);
  return changed ? digest(j.dump()) : legacy;
}
std::string read(const fs::path &file) {
  check(fs::is_regular_file(fs::symlink_status(file)),
        "Salvamento ausente ou nao e um arquivo regular.");
  check(fs::file_size(file) <= ProjectProgress::maxBytes,
        "Salvamento excede 16 MiB.");
  std::ifstream in(file, std::ios::binary);
  std::string data((std::istreambuf_iterator<char>(in)), {});
  check(!in.bad(), "Falha ao ler salvamento.");
  return data;
}
struct StoreLock {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
  explicit StoreLock(const fs::path &path) {
    check(!fs::is_symlink(fs::symlink_status(path)),
          "Link de trava nao aceito.");
    const auto attr = GetFileAttributesW(path.c_str());
    check(attr == INVALID_FILE_ATTRIBUTES ||
              !(attr & FILE_ATTRIBUTE_REPARSE_POINT),
          "Trava redirecionada.");
    handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                         OPEN_ALWAYS,
                         FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE |
                             FILE_FLAG_OPEN_REPARSE_POINT,
                         nullptr);
    check(handle != INVALID_HANDLE_VALUE,
          "Biblioteca em uso ou sem permissao de gravacao. Tente novamente.");
  }
  ~StoreLock() {
    if (handle != INVALID_HANDLE_VALUE)
      CloseHandle(handle);
  }
#else
  fs::path path;
  explicit StoreLock(fs::path value) : path(std::move(value)) {
    check(fs::create_directory(path), "Biblioteca em uso.");
  }
  ~StoreLock() {
    std::error_code ignored;
    fs::remove(path, ignored);
  }
#endif
};
} // namespace
ProgressContext
ProgressContext::create(const engine::SceneDocument &initial,
                        const fs::path &file, const fs::path &root,
                        const engine::ProjectDocument *project) {
  ProgressContext out;
  out.root = fs::absolute(root).lexically_normal();
  out.projectId =
      project ? project->identity()
              : "scene-" + digest(file.filename().generic_u8string() + ":" +
                                  (initial.objects.empty()
                                       ? std::string{}
                                       : initial.objects.front().id));
  const auto documents = engine::connectedScenes(initial, file, out.root);
  const auto canonicalRoot =
      engine::sceneConnectionPath(out.root / "key.json", out.root)
          .parent_path();
  for (const auto &entry : documents) {
    auto name =
        entry.first.lexically_relative(canonicalRoot).generic_u8string();
    if (project)
      for (const auto &alias : project->sceneNames)
        if (engine::sceneConnectionPath(alias.second, out.root) == entry.first)
          name = alias.first;
    check(out.scenes.emplace(name, ProgressScene{entry.first, entry.second, {}})
              .second,
          "Nome logico de cena duplicado.");
  }
  out.initial = out.key(file);
  std::map<fs::path, std::string> hashes;
  for (auto &entry : out.scenes)
    entry.second.signature =
        signature(entry.second.document, entry.second.file, out, hashes, entry.second.legacySignature);
  out.files = std::move(hashes);
  for (const auto &entry : out.scenes)
    out.files[entry.second.file] =
        fs::is_regular_file(entry.second.file)
            ? engine::modelFileHash(entry.second.file)
            : std::string{};
  return out;
}
void ProgressContext::verifyFiles() const {
  for (const auto &entry : files) {
    const auto hash = fs::is_regular_file(entry.first)
                          ? engine::modelFileHash(entry.first)
                          : std::string{};
    check(hash == entry.second,
          "Arquivos do projeto mudaram durante a sessao. Encerre e reabra o "
          "teste antes de salvar/carregar. Partida atual preservada.");
  }
}
std::string ProgressContext::key(const fs::path &file) const {
  const auto canonical = engine::sceneConnectionPath(file, root);
  for (const auto &entry : scenes)
    if (entry.second.file == canonical)
      return entry.first;
  throw std::runtime_error(
      "Cena salva nao pertence as areas conectadas deste projeto.");
}
void ProgressContext::bind(SceneSession &session, SceneTravel &travel) const {
  std::map<fs::path, std::string> names;
  for (const auto &e : scenes)
    names[e.second.file] = e.first;
  travel.sceneNames(std::move(names));
  session.sceneKey(key(travel.current()));
}
ProjectProgress captureProgress(const ProgressContext &context,
                                const SceneSession &session,
                                const SceneTravel &travel) {
  context.verifyFiles();
  ProjectProgress out;
  out.projectId = context.projectId;
  out.current = context.key(travel.current());
  out.player = session.progress();
  out.savedAt = std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch())
                    .count();
  for (const auto &e : context.scenes)
    out.signatures[e.first] = e.second.signature;
  for (const auto &e : travel.visits(session))
    out.visits[context.key(e.first)] = e.second;
  validateProgress(out, context);
  return out;
}
void validateProgress(const ProjectProgress &save,
                      const ProgressContext &context) {
  check(save.projectId == context.projectId,
        "Este salvamento pertence a outro projeto.");
  check(save.signatures.size() == context.scenes.size(),
        "As cenas do projeto mudaram; inicie uma nova partida.");
  for (const auto &e : context.scenes) {
    const auto found = save.signatures.find(e.first);
    check(found != save.signatures.end() && e.second.acceptsSignature(found->second),
          "O conteudo do projeto mudou; este save e incompativel. Os arquivos "
          "foram preservados.");
  }
  check(save.savedAt >= 0 && save.savedAt <= 4102444800LL &&
            save.visits.size() > 0 && save.visits.size() <= 64 &&
            save.visits.count(save.current) &&
            context.scenes.count(save.current),
        "Cena atual ou data do save invalida.");
  const auto &p = save.player;
  engine::CharacterController player(explorationMovement());
  engine::PlayerCamera camera;
  check(player.restore(p.player) && camera.restore(p.camera) &&
            finite(p.player.position) &&
            finite(p.player.horizontalVelocity, 101) &&
            std::abs(p.player.verticalVelocity) <= 200 &&
            finite(p.forward, 1.01f) && Vector3Length(p.forward) > .99f &&
            std::abs(p.forward.y) < .001f && std::isfinite(p.volume) &&
            p.volume >= 0 && p.volume <= 1 && p.slots.size() == 16,
        "Jogador ou inventario salvo invalido.");
  std::set<std::pair<std::string, std::string>> collected, slotted;
  for (const auto &entry : save.visits) {
    const auto found = context.scenes.find(entry.first);
    check(found != context.scenes.end(),
          "Save faz referencia a uma cena ausente.");
    const auto &doc = found->second.document;
    const engine::SceneGraph graph(doc);
    const auto &v = entry.second;
    check(std::isfinite(v.elapsed) && v.elapsed >= 0 && v.elapsed <= 1e9 &&
              v.collected.size() <= 1024,
          "Tempo ou coleta salvos invalidos.");
    engine::BehaviorRuntime behavior;
    behavior.restoreSnapshot(v.behaviors.snapshot(), doc);
    std::set<std::string> hidden;
    for (const auto &id : v.collected) {
      const auto &o = doc.objects[graph.index(id)];
      check(o.collectible && o.collectible->enabled,
            "Item coletado salvo nao existe.");
      for (const auto &part : graph.subtree({id}))
        hidden.insert(part);
      collected.insert({entry.first, id});
    }
    std::set<std::string> lights, loops, bodies;
    for (const auto &o : doc.objects)
      if (!hidden.count(o.id)) {
        if (o.pointLight)
          lights.insert(o.id);
        if (o.audioSource && o.audioSource->looping)
          loops.insert(o.id);
        if (o.collision && o.boxCollider.enabled && o.rigidBody &&
            o.rigidBody->enabled)
          bodies.insert(o.id);
      }
    check(lights.size() == v.lights.size() && loops.size() == v.loops.size() &&
              bodies.size() == v.bodies.size(),
          "Estado salvo de objetos difere da cena.");
    for (const auto &e : v.lights)
      check(lights.count(e.first) != 0, "Luz salva ausente.");
    for (const auto &e : v.loops)
      check(loops.count(e.first) != 0, "Fonte sonora salva ausente.");
    for (const auto &e : v.bodies) {
      const auto &b = e.second;
      check(bodies.count(e.first) && b.dynamic && !b.sensor &&
                finite(b.position) && finite(b.velocity, 500.01f) &&
                finite(b.angularVelocity, 500.01f) && rotation(b.rotation),
            "Corpo fisico salvo invalido.");
    }
  }
  for (const auto &slot : p.slots)
    if (slot) {
      const auto &i = *slot;
      check(collected.count({i.origin, i.id}) &&
                slotted.insert({i.origin, i.id}).second,
            "Item salvo duplicado, sem origem ou nao coletado.");
      const auto &doc = context.scenes.at(i.origin).document;
      const auto &c =
          *doc.objects[engine::SceneGraph(doc).index(i.id)].collectible;
      check(i.definition == c.definition && i.name == c.name && i.kind == c.kind && i.color.r == c.color.r &&
                i.color.g == c.color.g && i.color.b == c.color.b &&
                i.color.a == c.color.a,
            "Propriedades do item salvo diferem do projeto.");
    }
  check(collected == slotted, "Save perdeu itens coletados ou slots.");
}
void restoreProgress(const ProjectProgress &save,
                     const ProgressContext &context, SceneSession &session,
                     SceneTravel &travel, bool graphics) {
  validateProgress(save, context);
  context.verifyFiles();
  std::map<fs::path, SceneVisit> visits;
  for (const auto &e : save.visits)
    visits[context.scenes.at(e.first).file] = e.second;
  const auto &current = context.scenes.at(save.current);
  travel.restore(session, current.document, current.file, std::move(visits),
                 save.player, graphics);
  context.bind(session, travel);
}
std::string serializeProgress(const ProjectProgress &save,
                              const ProgressContext &context) {
  validateProgress(save, context);
  const auto &p = save.player;
  const auto &s = p.player;
  Json j = {{"type", "first-engine-progress"},
            {"version", 1},
            {"project", save.projectId},
            {"current_scene", save.current},
            {"saved_at", save.savedAt},
            {"signatures", save.signatures},
            {"player",
             {{"position", vec(s.position)},
              {"vertical_velocity", s.verticalVelocity},
              {"horizontal_velocity", vec(s.horizontalVelocity)},
              {"grounded", s.grounded},
              {"water", int(s.waterState)},
              {"crouched", s.crouched},
              {"air_limit", s.airSpeedLimit},
              {"jump_cut", s.jumpCut},
              {"forward", vec(p.forward)},
              {"volume", p.volume}}},
            {"camera",
             {{"yaw", p.camera.yaw},
              {"pitch", p.camera.pitch},
              {"distance", p.camera.distance},
              {"third_person", p.camera.thirdPerson}}},
            {"slots", Json::array()},
            {"visits", Json::object()}};
  for (const auto &slot : p.slots) {
    if (!slot) {
      j["slots"].push_back(nullptr);
      continue;
    }
    const auto &i = *slot;
    j["slots"].push_back(
        {{"origin", i.origin},
         {"id", i.id},
         {"name", i.name},
         {"kind", int(i.kind)},
         {"color", {i.color.r, i.color.g, i.color.b, i.color.a}}});
    if (!i.definition.empty()) j["slots"].back()["definition"]=i.definition;
  }
  for (const auto &entry : save.visits) {
    const auto &v = entry.second;
    const auto behavior = v.behaviors.snapshot();
    Json b = Json::object(), physics = Json::object();
    for (const auto &e : behavior.states)
      b[e.first] = {{"on", e.second.on},
                    {"used", e.second.used},
                    {"ready", e.second.ready}};
    for (const auto &e : v.bodies) {
      const auto &state = e.second;
      physics[e.first] = {{"position", vec(state.position)},
                          {"rotation", quat(state.rotation)},
                          {"velocity", vec(state.velocity)},
                          {"angular_velocity", vec(state.angularVelocity)},
                          {"sleeping", state.sleeping}};
    }
    j["visits"][entry.first] = {{"elapsed", v.elapsed},
                                {"collected", v.collected},
                                {"lights", v.lights},
                                {"loops", v.loops},
                                {"behavior_time", behavior.time},
                                {"behaviors", b},
                                {"bodies", physics}};
  }
  auto text = j.dump(2);
  check(text.size() <= ProjectProgress::maxBytes, "Salvamento excede 16 MiB.");
  return text;
}
ProjectProgress parseProgress(const std::string &text,
                              const ProgressContext &context) {
  check(text.size() <= ProjectProgress::maxBytes, "Salvamento excede 16 MiB.");
  const auto j = engine::parseDocumentJson(text,"Salvamento de progresso",ProjectProgress::maxBytes);
  check(j.at("type") == "first-engine-progress" &&
            engine::jsonInteger(j.at("version"), 1, 1,
                                "Versao de save incompativel.") == 1,
        "Formato de save antigo ou de versao diferente. Arquivo preservado.");
  ProjectProgress out;
  out.projectId = j.at("project");
  out.current = j.at("current_scene");
  check(j.at("saved_at").is_number_integer(), "Data salva invalida.");
  out.savedAt = engine::jsonInteger(j.at("saved_at"), 0, 32503680000LL,
                                    "Data salva invalida.");
  check(j.at("signatures").is_object() && j.at("signatures").size() <= 64 &&
            j.at("visits").is_object() && j.at("visits").size() <= 64,
        "Save com muitas cenas.");
  out.signatures = j.at("signatures").get<std::map<std::string, std::string>>();
  auto &p = out.player;
  auto &s = p.player;
  const auto &player = j.at("player"), &camera = j.at("camera");
  s.position = vec(player.at("position"));
  s.horizontalVelocity = vec(player.at("horizontal_velocity"));
  s.verticalVelocity = player.at("vertical_velocity");
  s.grounded = player.at("grounded");
  s.crouched = player.at("crouched");
  check(player.at("water").is_number_integer(), "Agua salva invalida.");
  s.waterState = engine::WaterState(
      engine::jsonInteger(player.at("water"), 0, 2, "Agua salva invalida."));
  s.airSpeedLimit = player.at("air_limit");
  s.jumpCut = player.at("jump_cut");
  p.forward = vec(player.at("forward"));
  p.volume = player.at("volume");
  p.camera = {camera.at("yaw"), camera.at("pitch"), camera.at("distance"),
              camera.at("third_person")};
  check(j.at("slots").is_array() && j.at("slots").size() == 16,
        "Save exige 16 slots.");
  for (std::size_t n = 0; n < 16; ++n) {
    const auto &i = j.at("slots")[n];
    if (i.is_null())
      continue;
    const auto &c = i.at("color");
    check(c.is_array() && c.size() == 4 && i.at("kind").is_number_integer(),
          "Item salvo invalido.");
    for (const auto &v : c)
      check((engine::jsonInteger(v, 0, 255, "Cor salva invalida."), true),
            "Cor salva invalida.");
    p.slots[n] =
        InventoryItem{i.at("name"),
                      {c[0], c[1], c[2], c[3]},
                      engine::ItemKind(engine::jsonInteger(
                          i.at("kind"), 0, 4, "Tipo de item salvo invalido.")),
                      i.at("id"),
                      i.at("origin"), i.value("definition",std::string{})};
  }
  for (const auto &entry : j.at("visits").items()) {
    const auto &v = entry.value();
    check(context.scenes.count(entry.key()), "Cena salva ausente no projeto.");
    SceneVisit visit;
    check(v.at("collected").is_array() && v.at("collected").size() <= 1024 &&
              v.at("behaviors").is_object() &&
              v.at("behaviors").size() <= 256 && v.at("bodies").is_object() &&
              v.at("bodies").size() <= 256 && v.at("lights").is_object() &&
              v.at("lights").size() <= 16 && v.at("loops").is_object() &&
              v.at("loops").size() <= 256,
          "Estado salvo muito grande.");
    visit.elapsed = v.at("elapsed");
    visit.collected = v.at("collected").get<std::set<std::string>>();
    check(visit.collected.size() == v.at("collected").size(),
          "Coleta salva duplicada.");
    visit.lights = v.at("lights").get<std::map<std::string, bool>>();
    visit.loops = v.at("loops").get<std::map<std::string, bool>>();
    engine::BehaviorRuntime::Snapshot behavior;
    behavior.time = v.at("behavior_time");
    for (const auto &e : v.at("behaviors").items()) {
      const auto &state = e.value();
      check(state.at("ready").is_array() && state.at("ready").size() == 3,
            "Intervalo salvo invalido.");
      behavior.states[e.key()] = {
          state.at("on"), state.at("used"),
          state.at("ready").get<std::array<double, 3>>()};
    }
    visit.behaviors.restoreSnapshot(behavior,
                                    context.scenes.at(entry.key()).document);
    for (const auto &e : v.at("bodies").items()) {
      const auto &b = e.value();
      visit.bodies[e.key()] = {vec(b.at("position")),
                               vec(b.at("velocity")),
                               vec(b.at("angular_velocity")),
                               quat(b.at("rotation")),
                               true,
                               b.at("sleeping"),
                               false};
    }
    out.visits[entry.key()] = std::move(visit);
  }
  validateProgress(out, context);
  return out;
}
fs::path ProjectSaveLibrary::defaultRoot() {
#ifdef _WIN32
  if (const auto *folder = _wgetenv(L"LOCALAPPDATA"))
    return fs::path(folder) / "FirstEngine/Games";
#endif
  if (const auto *folder = std::getenv("HOME"))
    return fs::u8path(folder) / ".local/share/FirstEngine/Games";
  return fs::temp_directory_path() / "FirstEngine/Games";
}
ProjectSaveLibrary::ProjectSaveLibrary(fs::path root, std::string projectId) {
  check(idValid(projectId), "Identidade de biblioteca invalida.");
  root_ = fs::weakly_canonical(fs::absolute(root));
  directory_ = root_ / fs::u8path(projectId) / "Saves";
  guard();
}
void ProjectSaveLibrary::guard() const {
  check(engine::pathInside(directory_, root_),
        "Pasta de saves redirecionada para fora da biblioteca.");
  for (auto file = directory_; file != root_ && file != file.parent_path();
       file = file.parent_path()) {
    std::error_code error;
    const auto status = fs::symlink_status(file, error);
    if (error && error != std::errc::no_such_file_or_directory)
      throw std::runtime_error("Nao foi possivel consultar a pasta de saves.");
    check(!fs::is_symlink(status),
          "Links nao sao aceitos na biblioteca de saves.");
#ifdef _WIN32
    const auto attr = GetFileAttributesW(file.c_str());
    check(attr == INVALID_FILE_ATTRIBUTES ||
              !(attr & FILE_ATTRIBUTE_REPARSE_POINT),
          "Juncao nao aceita na biblioteca de saves.");
#endif
  }
}
fs::path ProjectSaveLibrary::path(const std::string &id) const {
  guard();
  check(slotValid(id), "Identificador de partida invalido.");
  const auto file = directory_ / fs::u8path(id + ".json");
  check(engine::pathInside(file, directory_),
        "Salvamento redirecionado para fora da biblioteca.");
  check(!fs::is_symlink(fs::symlink_status(file)),
        "Link de save nao e aceito.");
  return file;
}
bool ProjectSaveLibrary::largeLibrary() const {
  guard();
  if (!fs::exists(directory_))
    return false;
  unsigned count = 0;
  for (const auto &e : fs::directory_iterator(directory_))
    if (e.path().extension() == ".json" && ++count > 16)
      return true;
  return false;
}
std::vector<ProgressEntry>
ProjectSaveLibrary::list(const ProgressContext &context) const {
  guard();
  check(context.projectId == directory_.parent_path().filename().u8string(),
        "Biblioteca pertence a outro projeto.");
  std::lock_guard<std::mutex> lease(cacheMutex_);
  std::string contextKey = context.projectId;
  for (const auto &e : context.scenes)
    contextKey += e.first + e.second.signature + e.second.legacySignature + e.second.document.name;
  std::set<std::string> seen;
  std::vector<ProgressEntry> out;
  if (!fs::exists(directory_))
    return out;
  for (const auto &file : fs::directory_iterator(directory_))
    if (file.path().extension() == ".json" &&
        slotValid(file.path().stem().string())) {
      check(out.size() < 20000, "Biblioteca excede 20 mil arquivos. Organize a "
                                "pasta de saves externamente.");
      ProgressEntry entry;
      entry.id = file.path().stem().string();
      entry.name = "Partida " + entry.id.substr(8, 8);
      seen.insert(entry.id);
      std::uintmax_t bytes = 0;
      fs::file_time_type modified{};
      try {
        const auto source = path(entry.id);
        bytes = fs::file_size(source);
        modified = fs::last_write_time(source);
        const auto cached = cache_.find(entry.id);
        if (cached != cache_.end() && cached->second.bytes == bytes &&
            cached->second.modified == modified &&
            cached->second.context == contextKey) {
          out.push_back(cached->second.entry);
          continue;
        }
        // Metadata only: no SceneGraph, physics, resource hashing or state
        // restoration.
        const auto j =
            Json::parse(read(source), [](int depth, Json::parse_event_t event,
                                         Json &value) {
              return !(depth == 1 && event == Json::parse_event_t::key &&
                       (value == "visits" || value == "player" ||
                        value == "camera"));
            });
        check(j.at("type") == "first-engine-progress" &&
                  engine::jsonInteger(j.at("version"), 1, 1,
                                      "Versao de save incompativel.") == 1 &&
                  j.at("project") == context.projectId,
              "Save de outro projeto ou formato incompativel.");
        const auto current = j.at("current_scene").get<std::string>();
        check(context.scenes.count(current), "Cena salva ausente no projeto.");
        check(j.at("signatures").is_object() && j.at("signatures").size() <= 64,
              "Assinaturas invalidas.");
        for (const auto &e : j.at("signatures").items())
          check(context.scenes.count(e.key()) &&
                    e.value().is_string() && context.scenes.at(e.key()).acceptsSignature(e.value().get<std::string>()),
                "Save de uma revisao diferente do projeto.");
        entry.savedAt = engine::jsonInteger(j.at("saved_at"), 0, 32503680000LL,
                                            "Data salva invalida.");
        entry.scene = context.scenes.at(current).document.name;
        check(j.at("slots").is_array() && j.at("slots").size() == 16,
              "Metadados de inventario invalidos.");
        for (const auto &slot : j.at("slots"))
          entry.items += !slot.is_null();
        entry.valid = true;
        const auto stamp = std::time_t(entry.savedAt);
        std::tm local{};
#ifdef _WIN32
        localtime_s(&local, &stamp);
#else
        localtime_r(&stamp, &local);
#endif
        std::ostringstream title;
        title << "Partida " << std::put_time(&local, "%d/%m/%Y %H:%M:%S")
              << " [" << entry.id.substr(entry.id.size() - 4) << "]";
        entry.name = title.str();
      } catch (const std::exception &e) {
        entry.error = e.what();
      }
      cache_[entry.id] = {bytes, modified, contextKey, entry};
      out.push_back(std::move(entry));
    }
  for (auto it = cache_.begin(); it != cache_.end();) {
    if (!seen.count(it->first))
      it = cache_.erase(it);
    else
      ++it;
  }
  std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) {
    if (a.valid != b.valid)
      return a.valid > b.valid;
    if (a.savedAt != b.savedAt)
      return a.savedAt > b.savedAt;
    return a.id > b.id;
  });
  return out;
}
ProjectProgress ProjectSaveLibrary::load(const std::string &id,
                                         const ProgressContext &context) const {
  check(context.projectId == directory_.parent_path().filename().u8string(),
        "Biblioteca pertence a outro projeto.");
  try {
    return parseProgress(read(path(id)), context);
  } catch (const Json::exception &) {
    throw std::runtime_error("Salvamento corrompido ou incompleto. Escolha "
                             "outra partida ou exclua este arquivo.");
  }
}
void ProjectSaveLibrary::save(std::string &id, const ProjectProgress &save,
                              const ProgressContext &context) const {
  const auto text = serializeProgress(save, context);
  check(context.projectId == directory_.parent_path().filename().u8string(),
        "Biblioteca pertence a outro projeto.");
  guard();
  fs::create_directories(directory_);
  guard();
  StoreLock lock(directory_ / ".write-lock");
  auto target = id;
  if (target.empty()) {
    check(list(context).size() < 128,
          "Biblioteca cheia; remova uma partida antes de criar outra.");
    do {
      target = "partida-" + engine::newSceneId();
    } while (fs::exists(path(target)));
  }
  const auto file = path(target);
  check(!fs::exists(file) || fs::is_regular_file(fs::symlink_status(file)),
        "Destino de save nao e arquivo.");
  const auto temp =
      directory_ / fs::u8path(".save-" + engine::newSceneId() + ".tmp");
  try {
    std::ofstream out(temp, std::ios::binary);
    out << text;
    out.close();
    check(bool(out), "Falha ao gravar save temporario.");
#ifdef _WIN32
    check(
        MoveFileExW(temp.c_str(), file.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0,
        "Nao foi possivel publicar o save. A versao anterior foi preservada.");
#else
    fs::rename(temp, file);
#endif
    id = target;
  } catch (...) {
    std::error_code ignored;
    fs::remove(temp, ignored);
    throw;
  }
}
void ProjectSaveLibrary::remove(const std::string &id) const {
  const auto file = path(id);
  check(fs::is_regular_file(fs::symlink_status(file)),
        "Save ausente ou nao e arquivo regular.");
  StoreLock lock(directory_ / ".write-lock");
  std::error_code error;
  check(fs::remove(file, error) && !error,
        "Nao foi possivel excluir. Arquivo preservado.");
}
} // namespace game
