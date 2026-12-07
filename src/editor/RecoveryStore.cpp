#include "engine/JsonNumbers.hpp"
#include "engine/DocumentJson.hpp"
#include "editor/RecoveryStore.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define NOGDI
#define NOUSER
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool validId(const std::string &id) {
    return !id.empty() && id.size() <= 64 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}
void validate(const RecoverySnapshot &s) {
    s.scene.validate();
    check(s.scenePath.is_absolute() && s.scenePath.extension() == ".json" &&
              s.scenePath.u8string().size() < 32768 && s.time >= 0,
          "Destino de recuperacao invalido.");
    check(s.scenePath != s.scene.source &&
              s.scenePath.filename().u8string().find(".engine.json") == std::string::npos &&
              s.scenePath.filename().u8string().find(".blender.json") == std::string::npos,
          "A recuperacao precisa apontar para uma cena editavel.");
    if (s.project) {
        s.project->validate();
        check(s.scenePath != s.project->file, "Destino de cena igual ao manifesto do projeto.");
    }
}
Json readJson(const fs::path &file) {
    check(fs::is_regular_file(file) && !fs::is_symlink(file) &&
              fs::file_size(file) <= engine::SceneDocument::maxFileBytes,
          "Copia de recuperacao ausente, invalida ou maior que 16 MiB.");
    return engine::readDocumentJson(file, engine::SceneDocument::maxFileBytes);
}
RecoverySnapshot readSnapshot(const fs::path &file, const std::string &id) {
    const auto data = readJson(file);
    const auto &meta = data.at("recovery");
    check(meta.at("type") == "first-engine-recovery" && engine::jsonInteger(meta.at("version"),1,1,"Versao de recuperacao invalida.")==1 && meta.at("id") == id,
          "Formato ou versao de recuperacao invalida.");
    RecoverySnapshot s;
    s.scenePath = fs::u8path(meta.at("scene").get<std::string>());
    s.needsLocation = meta.at("needs_location");
    s.time = meta.at("time");
    const auto revision = [&](const char *key) -> std::optional<FileRevision> {
        if (!meta.contains(key) || meta.at(key).is_null())
            return {};
        const auto &value = meta.at(key);
        FileRevision result{value.at("exists"), value.at("hash")};
        check((!result.exists && result.hash.empty()) ||
                  (result.exists && result.hash.size() == 64 &&
                   std::all_of(result.hash.begin(), result.hash.end(),
                               [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); })),
              "Revisao de recuperacao invalida.");
        return result;
    };
    s.sceneRevision = revision("scene_revision");
    s.projectRevision = revision("project_revision");
    if (!meta.at("project").is_null()) {
        const auto &p = meta.at("project");
        s.project = engine::ProjectDocument{p.at("title"), p.at("version"),
                                            fs::u8path(p.at("file").get<std::string>()),
                                            fs::u8path(p.at("start_scene").get<std::string>())};
        s.project->projectId=p.value("project_id",std::string{});
        if(p.contains("controls")) s.project->controls.keys=p.at("controls").get<decltype(s.project->controls.keys)>();
        s.project->controls.validate();
        if(p.contains("scene_names"))for(const auto &e:p.at("scene_names").items())s.project->sceneNames[e.key()]=fs::u8path(e.value().get<std::string>());
    }
    auto sceneData = data;
    sceneData.erase("recovery");
    s.scene = engine::SceneDocument::parse(sceneData.dump(), file);
    validate(s);
    return s;
}
} // namespace
struct RecoveryStore::Lease {
    fs::path file;
#ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE;
    explicit Lease(const fs::path &path) : file(path) {
        check(!fs::is_symlink(path), "Trava de recuperacao invalida.");
        handle = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        check(handle != INVALID_HANDLE_VALUE,
              "Esta copia pertence a outro editor aberto ou esta inacessivel.");
    }
    ~Lease() {
        if (handle != INVALID_HANDLE_VALUE) {
            // Delete while still exclusively owned; another process cannot acquire
            // the same file between releasing the lock and removing its pathname.
            FILE_DISPOSITION_INFO disposition{TRUE};
            SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition));
            CloseHandle(handle);
        }
    }
#else
    int handle = -1;
    explicit Lease(const fs::path &path) : file(path) {
        check(!fs::is_symlink(path), "Trava de recuperacao invalida.");
        handle = ::open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
        if (handle < 0 || flock(handle, LOCK_EX | LOCK_NB) != 0) {
            if (handle >= 0)
                ::close(handle);
            throw std::runtime_error("Esta copia pertence a outro editor aberto ou esta inacessivel.");
        }
    }
    ~Lease() {
        if (handle >= 0)
            ::close(handle);
    }
#endif
};
RecoveryStore::RecoveryStore(fs::path root, std::string claim)
    : root_(root.empty() ? fs::path{} : fs::absolute(root).lexically_normal()),
      id_(claim.empty() ? engine::newSceneId() : claim) {
    check(validId(id_), "Identificador de recuperacao invalido.");
    if (!claim.empty()) {
        check(!root_.empty() && fs::is_regular_file(file()), "Copia de recuperacao nao encontrada.");
        lock();
    }
}
RecoveryStore::~RecoveryStore() = default;
fs::path RecoveryStore::file() const { return root_.empty() ? fs::path{} : root_ / (id_ + ".recovery.json"); }
void RecoveryStore::lock() {
    if (!lease_ && !root_.empty()) {
        fs::create_directories(root_);
        lease_ = std::make_unique<Lease>(root_ / (id_ + ".lock"));
    }
}
void RecoveryStore::write(const RecoverySnapshot &snapshot) {
    if (root_.empty())
        return;
    validate(snapshot);
    lock();
    const auto stage = root_ / (".recovery-" + engine::newSceneId() + ".tmp");
    try {
        snapshot.scene.save(stage);
        auto data = readJson(stage);
        Json project = nullptr;
        if (snapshot.project) {
            const auto &p = *snapshot.project;
            project = {{"file", p.file.u8string()},
                       {"title", p.title},
                       {"version", p.version},
                       {"start_scene", p.startScene.u8string()}, {"project_id",p.projectId}, {"scene_names",Json::object()}};
            project["controls"]=p.controls.keys;
            for(const auto &e:p.sceneNames)project["scene_names"][e.first]=e.second.u8string();
        }
        const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                             std::chrono::system_clock::now().time_since_epoch())
                             .count();
        data["recovery"] = {{"type", "first-engine-recovery"},
                            {"version", 1},
                            {"id", id_},
                            {"scene", snapshot.scenePath.u8string()},
                            {"needs_location", snapshot.needsLocation},
                            {"time", now},
                            {"project", project}};
        const auto revision = [](const std::optional<FileRevision> &value) -> Json {
            return value ? Json{{"exists", value->exists}, {"hash", value->hash}} : Json(nullptr);
        };
        data["recovery"]["scene_revision"] = revision(snapshot.sceneRevision);
        data["recovery"]["project_revision"] = revision(snapshot.projectRevision);
        const auto text = data.dump(2);
        check(text.size() + 1 <= engine::SceneDocument::maxFileBytes,
              "Copia de recuperacao maior que 16 MiB, incluindo metadados. "
              "Reduza o conteudo da cena; a copia anterior foi preservada.");
        std::ofstream output(stage, std::ios::binary | std::ios::trunc);
        output << text << '\n';
        output.close();
        check(bool(output), "Falha ao gravar copia de recuperacao. A anterior foi preservada.");
#ifdef _WIN32
        check(MoveFileExW(stage.c_str(), file().c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0,
              "Falha ao publicar copia de recuperacao. A anterior foi preservada.");
#else
        fs::rename(stage, file());
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(stage, ignored);
        fs::remove(fs::path(stage).concat(".tmp"), ignored);
        throw;
    }
}
RecoverySnapshot RecoveryStore::read() const { return readSnapshot(file(), id_); }
void RecoveryStore::discard() {
    if (root_.empty())
        return;
    lock();
    check(!fs::is_symlink(file()), "Copia de recuperacao invalida.");
    fs::remove(file());
}
void RecoveryStore::ignore(const fs::path &root, const std::string &id) {
    RecoveryStore store(root, id);
    store.discard();
}
RecoveryList RecoveryStore::scan(const fs::path &root) {
    RecoveryList result;
    if (root.empty())
        return result;
    try {
        if (!fs::exists(root))
            return result;
        std::size_t visited = 0;
        for (const auto &entry : fs::directory_iterator(root)) {
            if (++visited > 4096) {
                result.warning = "Lista de recuperacao parcial: mais de 4096 entradas na pasta.";
                break;
            }
            const auto name = entry.path().filename().u8string();
            const std::string suffix = ".recovery.json";
            if (name.size() <= suffix.size() ||
                name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0 || entry.is_symlink() ||
                !entry.is_regular_file())
                continue;
            const auto id = name.substr(0, name.size() - suffix.size());
            if (!validId(id))
                continue;
            std::unique_ptr<Lease> probe;
            try {
                probe = std::make_unique<Lease>(root / (id + ".lock"));
            } catch (const std::exception &) {
                continue;
            } // Active editor, or inaccessible lock: never interfere.
            RecoveryEntry row;
            row.id = id;
            try {
                const auto s = readSnapshot(entry.path(), id);
                row.name = s.scene.name;
                row.scenePath = s.scenePath;
                row.project = s.project ? s.project->title : "Cena avulsa";
                row.time = s.time;
            } catch (const std::exception &e) {
                row.name = "Copia invalida";
                row.error = e.what();
            }
            result.entries.push_back(std::move(row));
        }
        std::sort(result.entries.begin(), result.entries.end(), [](const auto &a, const auto &b) {
            return a.time == b.time ? a.id < b.id : a.time > b.time;
        });
    } catch (const std::exception &e) {
        result.warning = "Nao foi possivel listar copias de recuperacao: " + std::string(e.what());
    }
    return result;
}
} // namespace editor
