#include "editor/ProjectHealth.hpp"
#include "editor/DistributionBuild.hpp"
#include "editor/ProjectBrowser.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/ContentHash.hpp"
#include "engine/DocumentJson.hpp"
#include "engine/Prefab.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneConnections.hpp"
#include "engine/SceneJsonCoverage.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneResources.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
namespace editor {
namespace fs = std::filesystem;
using Json = nlohmann::json;
namespace {
void require(bool ok, const std::string &message) {
  if (!ok)
    throw std::runtime_error(message);
}
fs::path relativeInProject(const fs::path &file, const fs::path &root) {
  require(engine::pathInside(file, root),
          "Referencia fora do projeto: " + file.u8string());
  const auto path = fs::weakly_canonical(file),
             base = fs::weakly_canonical(root);
  auto it = path.begin();
  for (auto part = base.begin(); part != base.end(); ++part) {
    require(it != path.end(), "Referencia relativa invalida.");
    ++it;
  }
  fs::path result;
  for (; it != path.end(); ++it)
    result /= *it;
  require(!result.empty() && !result.is_absolute(),
          "Referencia nao pode ser tornada relativa.");
  return result;
}
// A bounded content fingerprint for arbitrary authoring files, including large
// .blend sources. Hash fixed-size chunks, then their lengths/hashes; this is an
// internal comparison fingerprint, not the runtime's standard file SHA-256.
std::string copyFingerprint(const fs::path &file,
                            const HealthControl &control) {
  const auto size = fs::file_size(file);
  require(size <= 512 * 1024 * 1024,
          "Arquivo excede o limite de copia de 512 MiB.");
  std::ifstream in(file, std::ios::binary);
  require(bool(in), "Falha ao ler: " + file.u8string());
  std::vector<unsigned char> buffer(1024 * 1024);
  std::string parts = std::to_string(size) + ":";
  std::uintmax_t read = 0;
  while (read < size) {
    control.check();
    const auto n =
        std::size_t(std::min<std::uintmax_t>(buffer.size(), size - read));
    in.read(reinterpret_cast<char *>(buffer.data()), std::streamsize(n));
    require(bool(in), "Arquivo mudou durante a leitura: " + file.u8string());
    const auto hash = engine::sha256Words(buffer.data(), int(n));
    parts.append(reinterpret_cast<const char *>(hash.data()), sizeof(hash));
    read += n;
  }
  require(in.peek() == std::char_traits<char>::eof(),
          "Arquivo cresceu durante a leitura: " + file.u8string());
  const auto hash = engine::sha256Words(
      reinterpret_cast<const unsigned char *>(parts.data()), int(parts.size()));
  const auto *bytes = reinterpret_cast<const char *>(hash.data());
  return std::string(bytes, sizeof(hash));
}
bool excluded(const fs::path &relative) {
  auto name = relative.begin()->u8string();
  std::transform(name.begin(), name.end(), name.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  return name == ".engine" || name == ".git" || name == ".tools" ||
         name == ".cache" || name == "build" || name == "dist";
}
std::vector<fs::path> projectFiles(const fs::path &root,
                                   const HealthControl &control) {
  std::vector<fs::path> files;
  fs::recursive_directory_iterator it(root), end;
  std::size_t count = 0;
  for (; it != end; ++it) {
    control.check();
    require(++count <= 20000,
            "Projeto excede 20.000 entradas; divida a pasta do projeto.");
    const auto relative = it->path().lexically_relative(root);
    if (excluded(relative)) {
      if (it->is_directory())
        it.disable_recursion_pending();
      continue;
    }
    require(!it->is_symlink() && engine::pathInside(it->path(), root),
            "Link ou caminho externo encontrado: " + it->path().u8string());
    require(it.depth() <= 32, "Projeto excede 32 niveis de pastas.");
    if (it->is_regular_file())
      files.push_back(it->path());
  }
  std::sort(files.begin(), files.end());
  return files;
}
void issue(HealthReport &report, HealthLevel level, const char *code,
           const fs::path &file, const std::string &detail) {
  require(report.issues.size() < 2000, "Diagnostico excede 2.000 mensagens; "
                                       "corrija os primeiros erros e repita.");
  report.issues.push_back({level, code, file, detail});
}
bool sceneFile(const fs::path &file, const Json &j) {
  const auto name = file.filename().u8string();
  return name.find(".scene.json") != std::string::npos ||
         name.find(".prefab.json") != std::string::npos ||
         name.find(".blender.json") != std::string::npos ||
         (j.contains("objects") && j.contains("assets"));
}
void upgradeCoverage(const Json &raw, const engine::SceneDocument &scene,
                     const fs::path &file) {
  engine::verifySceneJsonCoverage(raw, Json::parse(scene.serialize(file)),
                                  file.u8string());
}
std::vector<fs::path> authoringPaths(const engine::SceneDocument &scene) {
  std::vector<fs::path> paths{scene.source, scene.blender};
  for (const auto &p : scene.prefabs)
    paths.push_back(p.file);
  return paths;
}
void remapPaths(engine::SceneDocument &scene, const fs::path &from,
                const fs::path &to) {
  const auto remap = [&](fs::path &p) {
    if (p.empty())
      return;
    require(engine::pathInside(p, from),
            "Dependencia externa impede copia portatil: " + p.u8string());
    p = to / relativeInProject(p, from);
  };
  for (auto &a : scene.assets)
    remap(a.file);
  engine::visitMaterialTextures(scene, remap);
  if (scene.character)
    remap(scene.character->model);
  if (scene.audio)
    for (auto &c : scene.audio->cues)
      remap(c.file);
  const auto object = [&](engine::SceneObject &o) {
    if (o.audioSource)
      remap(o.audioSource->file);
    if (o.behavior)
      for (auto &r : o.behavior->rules)
        for (auto &a : r.actions)
          remap(a.scene);
  };
  for (auto &o : scene.objects)
    object(o);
  for (auto &p : scene.prefabs) {
    remap(p.file);
    for (auto &b : p.bindings)
      object(b.base);
  }
  remap(scene.source);
  remap(scene.blender);
}
} // namespace
void HealthControl::check() const {
  if (cancelled && cancelled())
    throw std::runtime_error("Operacao de verificacao/copia cancelada; projeto "
                             "original preservado.");
}
std::size_t HealthReport::count(HealthLevel level) const {
  return std::count_if(issues.begin(), issues.end(),
                       [&](const auto &i) { return i.level == level; });
}
void saveHealthReport(const HealthReport &report, const fs::path &file) {
  auto ext = file.extension().u8string();
  std::transform(ext.begin(), ext.end(), ext.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  require(ext == ".txt",
          "Escolha um arquivo .txt para preservar cenas, projetos e recursos.");
  require(fs::is_directory(fs::absolute(file).parent_path()),
          "Pasta do relatorio nao existe.");
  const auto root = report.project.parent_path();
  require(!engine::pathInside(file, root / "Assets") &&
              !engine::pathInside(file, root / ".engine"),
          "Salve o relatorio fora das pastas Assets e .engine.");
  engine::atomicWriteText(file, report.text(), 4 * 1024 * 1024);
}
std::string HealthReport::text() const {
  std::ostringstream out;
  out << "FIRST ENGINE " << engine::engineVersion
      << " - VERIFICACAO DE PROJETO\n"
      << project.u8string() << "\n"
      << scenes << " cenas | " << prefabs << " prefabs | " << resources
      << " recursos distintos\n"
      << count(HealthLevel::Error) << " erros | " << count(HealthLevel::Warning)
      << " avisos\n\n";
  for (const auto &i : issues)
    out << (i.level == HealthLevel::Error     ? "ERRO"
            : i.level == HealthLevel::Warning ? "AVISO"
                                              : "INFO")
        << " [" << i.code << "] " << i.file.u8string() << "\n"
        << i.detail << "\n\n";
  out << "Verificacao CPU, em disco. Nao substitui validacao grafica, teste do "
         "jogo ou conferenca humana das licencas de recursos externos. Nenhum "
         "arquivo do projeto foi alterado.\n";
  return out.str();
}
HealthReport checkProject(const fs::path &file, const fs::path &runtime,
                          const HealthControl &control) {
  HealthReport report;
  report.project = fs::absolute(file).lexically_normal();
  std::optional<engine::ProjectDocument> project;
  try {
    project = engine::ProjectDocument::load(report.project);
    const auto raw = engine::readDocumentJson(report.project, 1024 * 1024);
    issue(report, HealthLevel::Info, "formato-projeto", file,
          "Projeto v" + raw.at("version").dump() +
              "; leitura v1-v2. Identidade: " + project->identity());
    if (raw.at("version") == 1)
      issue(report, HealthLevel::Warning, "projeto-legado", file,
            "A copia atualizada grava projeto v2 preservando a identidade "
            "derivada e a biblioteca de partidas.");
  } catch (const std::exception &e) {
    issue(report, HealthLevel::Error, "projeto", file, e.what());
    return report;
  }
  const auto root = project->file.parent_path();
  std::vector<fs::path> files;
  try {
    files = projectFiles(root, control);
  } catch (const std::exception &e) {
    control.check();
    issue(report, HealthLevel::Error, "catalogo", root, e.what());
    return report;
  }
  std::set<std::pair<engine::ResourceType, fs::path>> inspected;
  std::map<fs::path, engine::SceneDocument> scenes;
  for (std::size_t i = 0; i < files.size(); ++i) {
    control.check();
    if (control.progress)
      control.progress(float(i) / std::max<std::size_t>(1, files.size()));
    const auto &path = files[i];
    if (path.extension() != ".json" || path == project->file)
      continue;
    Json raw;
    try {
      raw = engine::readDocumentJson(path, engine::SceneDocument::maxFileBytes);
    } catch (const std::exception &e) {
      const auto name = path.filename().u8string();
      if (name.find(".scene.json") != std::string::npos ||
          name.find(".prefab.json") != std::string::npos ||
          path == project->startScene)
        issue(report, HealthLevel::Error, "json", path, e.what());
      continue;
    }
    if (!sceneFile(path, raw))
      continue;
    try {
      auto scene = engine::SceneDocument::load(path);
      if (scene.prefabId.empty())
        ++report.scenes;
      else
        ++report.prefabs;
      try {
        upgradeCoverage(raw, scene, path);
      } catch (const std::exception &e) {
        issue(report, HealthLevel::Warning, "dados-nao-conversiveis", path,
              e.what());
      }
      const auto version = raw.at("version").get<int>();
      const auto written =
          Json::parse(scene.serialize(path)).at("version").get<int>();
      issue(report, HealthLevel::Info, "formato-cena", path,
            "Lido v" + std::to_string(version) + "; gravador atual gera v" +
                std::to_string(written) + " conforme os componentes.");
      for (const auto &r : engine::sceneResources(scene)) {
        if (!engine::pathInside(r.file, root))
          issue(report, HealthLevel::Warning, "recurso-externo", path,
                r.references.front().origin + ": " + r.file.u8string() +
                    ". Importar/copiar para dentro do projeto antes de criar "
                    "copia atualizada.");
        if (!inspected.emplace(r.type, fs::weakly_canonical(r.file)).second)
          continue;
        try {
          switch (r.type) {
          case engine::ResourceType::Model:
            engine::validateStaticGlb(r.file);
            break;
          case engine::ResourceType::Texture:
            engine::validateTextureImage(r.file);
            break;
          case engine::ResourceType::Character:
            (void)engine::inspectCharacter(r.file);
            break;
          case engine::ResourceType::Audio:
            (void)engine::readAudioClip(r.file);
            break;
          }
        } catch (const std::exception &e) {
          issue(report, HealthLevel::Error, "recurso", path,
                std::string(engine::resourceTypeName(r.type)) + " | " +
                    r.references.front().origin + " | " + r.file.u8string() +
                    ": " + e.what());
        }
      }
      if (scene.character)
        try {
          engine::validateCharacterBindings(
              *scene.character,
              engine::inspectCharacter(scene.character->model));
        } catch (const std::exception &e) {
          issue(report, HealthLevel::Error, "animacao", path, e.what());
        }
      try {
        (void)engine::loadSceneAudio(scene, true);
      } catch (const std::exception &e) {
        issue(report, HealthLevel::Error, "banco-audio", path, e.what());
      }
      const auto problems = engine::behaviorProblems(scene);
      for (const auto &p : problems)
        issue(report, HealthLevel::Error, "comportamento", path, p);
      for (const auto &p : authoringPaths(scene))
        if (!p.empty()) {
          if (!fs::is_regular_file(p))
            issue(report, HealthLevel::Warning, "origem-ausente", path,
                  "Origem de autoria ausente: " + p.u8string() +
                      ". Instancias expandidas podem continuar utilizaveis.");
          else if (!engine::pathInside(p, root))
            issue(report, HealthLevel::Warning, "origem-externa", path,
                  "Origem de autoria fora do projeto: " + p.u8string());
        }
      for (const auto &p : scene.prefabs)
        if (fs::is_regular_file(p.file))
          try {
            const auto prefab = engine::loadPrefab(p.file);
            require(prefab.prefabId == p.resource,
                    "Identidade do prefab difere do vinculo.");
            if (engine::modelFileHash(p.file) != p.revision)
              issue(report, HealthLevel::Warning, "prefab-atualizado", path,
                    "Prefab de origem mudou; revisar ajustes antes de "
                    "atualizar a instancia: " +
                        p.file.u8string());
          } catch (const std::exception &e) {
            issue(report, HealthLevel::Error, "prefab", path, e.what());
          }
      scenes.emplace(fs::weakly_canonical(path), std::move(scene));
    } catch (const std::exception &e) {
      issue(report, HealthLevel::Error, "cena", path, e.what());
    }
  }
  report.resources = inspected.size();
  try {
    const auto initial = engine::SceneDocument::load(project->startScene);
    require(initial.prefabId.empty(), "Cena inicial e um prefab.");
    const auto connected =
        engine::connectedScenes(initial, project->startScene, root);
    issue(report, HealthLevel::Info, "cenas-jogaveis", project->startScene,
          std::to_string(connected.size()) +
              " cenas alcancaveis a partir da inicial.");
  } catch (const std::exception &e) {
    issue(report, HealthLevel::Error, "cenas-jogaveis", project->startScene,
          e.what());
  }
  for (const auto &n : project->sceneNames)
    try {
      const auto d = engine::SceneDocument::load(n.second);
      require(d.prefabId.empty(), "Nome logico aponta para um prefab.");
    } catch (const std::exception &e) {
      issue(report, HealthLevel::Error, "nome-cena", n.second, e.what());
    }
  // Inspect inactive/unreachable transitions too; they do not block runtime
  // export.
  for (const auto &entry : scenes)
    for (const auto &o : entry.second.objects)
      if (o.behavior)
        for (const auto &rule : o.behavior->rules)
          for (const auto &a : rule.actions)
            if (a.type == engine::BehaviorActionType::ChangeScene)
              try {
                const auto target = engine::sceneConnectionPath(a.scene, root);
                const auto next = engine::SceneDocument::load(target);
                require(next.prefabId.empty(), "Destino e prefab.");
                (void)engine::sceneArrival(next, a.entry);
              } catch (const std::exception &e) {
                issue(report,
                      o.behavior->enabled && rule.enabled
                          ? HealthLevel::Error
                          : HealthLevel::Warning,
                      "transicao", entry.first, o.name + ": " + e.what());
              }
  try {
    if (fs::exists(root / ".engine/asset-library.json")) {
      const auto library = engine::AssetLibrary::open(root);
      for (const auto &model : library.models()) {
        require(fs::is_regular_file(model.file) &&
                    fs::file_size(model.file) == model.bytes,
                "Modelo do catalogo ausente ou com tamanho diferente: " +
                    model.file.u8string());
        require(engine::modelFileHash(model.file) == model.hash,
                "Modelo do catalogo mudou. Reimporte/restaure o recurso: " +
                    model.file.u8string());
      }
    }
  } catch (const std::exception &e) {
    issue(report, HealthLevel::Error, "biblioteca",
          root / ".engine/asset-library.json", e.what());
  }
  if (fs::exists(root / ".engine/compiled-runtime.json"))
    try {
      (void)lastBuiltRuntime(project->file);
      issue(report, HealthLevel::Info, "runtime-projeto",
            root / ".engine/compiled-runtime.json",
            "Ultima compilacao privada compativel e integra.");
    } catch (const std::exception &e) {
      issue(report, HealthLevel::Warning, "runtime-projeto",
            root / ".engine/compiled-runtime.json",
            std::string(e.what()) + " Compile novamente antes de distribuir. A "
                                    "copia atualizada nao leva esse binario.");
    }
  if (!runtime.empty())
    try {
      engine::validateRuntimeContract(runtime);
      issue(report, HealthLevel::Info, "runtime", runtime,
            "Contrato compativel e hashes das seis licencas obrigatorias "
            "conferidos.");
    } catch (const std::exception &e) {
      issue(report, HealthLevel::Error, "runtime", runtime, e.what());
    }
  else
    issue(report, HealthLevel::Info, "runtime", {},
          "Contrato do runtime nao solicitado nesta verificacao de dados.");
  issue(report, HealthLevel::Info, "creditos", root,
        "Licencas do runtime nao cobrem automaticamente os "
        "modelos/texturas/sons do autor. Preserve os creditos e licencas "
        "desses recursos; esta verificacao nao comprova seus direitos de uso.");
  if (control.progress)
    control.progress(1);
  control.check();
  return report;
}
fs::path copyUpdatedProject(const fs::path &file, const fs::path &destination,
                            const HealthControl &control) {
  control.check();
  const auto project = engine::ProjectDocument::load(file);
  const auto root = project.file.parent_path();
  const auto target = fs::absolute(destination).lexically_normal();
  require(!fs::exists(target) && !engine::pathInside(target, root) &&
              !engine::pathInside(root, target),
          "Escolha uma pasta nova, fora do projeto e que nao contenha o "
          "projeto original.");
  auto report = checkProject(file, {}, control);
  require(!report.count(HealthLevel::Error),
          "Corrija os erros do projeto antes de criar a copia. " +
              report.text());
  for (const auto &i : report.issues)
    require(i.code != "dados-nao-conversiveis" && i.code != "recurso-externo" &&
                i.code != "origem-externa" && i.code != "origem-ausente",
            "Resolva a dependencia antes de copiar: " + i.detail);
  const auto files = projectFiles(root, control);
  std::map<fs::path, std::string> hashes;
  std::uintmax_t bytes = 0;
  for (const auto &f : files) {
    control.check();
    bytes += fs::file_size(f);
    require(bytes <= 512 * 1024 * 1024,
            "Copia excede 512 MiB no conjunto. Preserve arquivos grandes "
            "separadamente.");
    hashes.emplace(f, copyFingerprint(f, control));
  }
  fs::create_directories(target.parent_path());
  const auto stage = target.parent_path() /
                     fs::u8path(".engine-upgrade-" + engine::newSceneId());
  require(fs::create_directory(stage),
          "Nao foi possivel reservar a pasta temporaria.");
  try {
    for (std::size_t i = 0; i < files.size(); ++i) {
      control.check();
      const auto &source = files[i];
      const auto out = stage / source.lexically_relative(root);
      fs::create_directories(out.parent_path());
      fs::copy_file(source, out);
      require(copyFingerprint(out, control) == hashes.at(source),
              "Arquivo mudou durante a copia: " + source.u8string());
      if (control.progress)
        control.progress(float(i + 1) / std::max<std::size_t>(1, files.size()));
    }
    std::vector<std::pair<fs::path, engine::SceneDocument>> documents;
    for (const auto &source : files)
      if (source.extension() == ".json") {
        Json raw;
        try {
          raw = engine::readDocumentJson(source,
                                         engine::SceneDocument::maxFileBytes);
        } catch (const std::exception &) {
          continue;
        }
        if (!sceneFile(source, raw))
          continue;
        auto doc = engine::SceneDocument::load(source);
        upgradeCoverage(raw, doc, source);
        remapPaths(doc, root, stage);
        documents.emplace_back(source, std::move(doc));
      }
    // Prefabs have no nested links. Write their normalized bytes before
    // updating only those instance revisions that matched the original.
    for (auto &entry : documents)
      if (!entry.second.prefabId.empty())
        entry.second.save(stage / entry.first.lexically_relative(root));
    for (auto &entry : documents)
      if (entry.second.prefabId.empty()) {
        auto &doc = entry.second;
        for (auto &p : doc.prefabs) {
          const auto original = root / p.file.lexically_relative(stage);
          if (p.revision == engine::modelFileHash(original))
            p.revision = engine::modelFileHash(p.file);
        }
        doc.save(stage / entry.first.lexically_relative(root));
      }
    auto next = project;
    next.projectId = project.identity();
    next.file = stage / project.file.filename();
    next.startScene = stage / relativeInProject(project.startScene, root);
    for (auto &n : next.sceneNames)
      n.second = stage / relativeInProject(n.second, root);
    next.save();
    if (fs::exists(buildSettingsFile(project.file))) {
      auto settings = loadBuildSettings(project.file);
      if (!settings.icon.empty()) {
        require(engine::pathInside(settings.icon, root),
                "Icone externo impede copia.");
        settings.icon = stage / relativeInProject(settings.icon, root);
      }
      saveBuildSettings(next.file, settings, {});
    }
    const auto catalog = root / ".engine/asset-library.json";
    if (fs::exists(catalog)) {
      const auto text = engine::readDocumentText(catalog, 16 * 1024 * 1024);
      engine::atomicWriteText(stage / ".engine/asset-library.json", text,
                              16 * 1024 * 1024);
      (void)engine::AssetLibrary::open(stage);
    }
    control.check();
    const auto verified = checkProject(next.file, {}, control);
    require(!verified.count(HealthLevel::Error),
            "Copia nao passou na verificacao final: " + verified.text());
    for (const auto &i : verified.issues)
      require(i.code != "recurso-externo" && i.code != "origem-externa",
              "Copia reteve referencia externa: " + i.detail);
    require(engine::ProjectDocument::load(next.file).identity() ==
                project.identity(),
            "Identidade mudou durante a atualizacao.");
    const auto now = projectFiles(root, control);
    require(now == files,
            "Arquivos do projeto mudaram durante a copia; repita a operacao.");
    for (const auto &f : files) {
      control.check();
      require((copyFingerprint(f, control)) == hashes.at(f),
              "Origem mudou durante a verificacao: " + f.u8string());
    }
    // Keep a diagnostic log inside local development data; runtime export
    // ignores it. No progress files or compiled runtime pointers copied.
    engine::atomicWriteText(stage / ".engine/upgrade-report.txt",
                            "Atualizado com First Engine " +
                                std::string(engine::engineVersion) +
                                "\nOrigem: " + root.u8string() +
                                "\nIdentidade preservada: " + next.projectId +
                                "\nProjeto original nao foi alterado. "
                                "Caches/recuperacoes nao copiados.\n",
                            1024 * 1024);
    require(!fs::exists(target),
            "Destino apareceu durante a copia; nada foi substituido.");
    control.check();
    fs::rename(stage, target);
    return target / project.file.filename();
  } catch (...) {
    if (stage.parent_path() == target.parent_path() &&
        stage.filename().u8string().rfind(".engine-upgrade-", 0) == 0) {
      std::error_code ignored;
      fs::remove_all(stage, ignored);
    }
    throw;
  }
}
} // namespace editor
