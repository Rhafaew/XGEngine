#include "editor/ProjectBrowser.hpp"
#include "editor/TextSearch.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/Prefab.hpp"
#include "engine/SceneMaterials.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <stdexcept>
namespace editor {
namespace fs = std::filesystem;
namespace {
bool ends(const std::string &name, const char *suffix) {
    const std::string tail = suffix;
    return name.size() >= tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0;
}
ResourceKind jsonKind(const fs::path &file, std::uintmax_t size) {
    const auto name = folded(file.filename().u8string());
    if (ends(name, ".prefab.json"))
        return ResourceKind::Prefab;
    if (ends(name, ".scene.json"))
        return ResourceKind::Scene;
    if (ends(name, ".blender.json"))
        return ResourceKind::BlenderScene;
    if (ends(name, ".engine.json"))
        return ResourceKind::Project;
    if (size > 16 * 1024 * 1024)
        return ResourceKind::Json;
    try {
        std::ifstream in(file, std::ios::binary);
        const auto json = nlohmann::json::parse(in);
        if (json.is_object()) {
            if (json.value("type", std::string{}) == "first-engine-prefab")
                return ResourceKind::Prefab;
            if (json.value("type", std::string{}) == "first-engine-project")
                return ResourceKind::Project;
            if (json.contains("objects") && json.contains("assets") && json.contains("version"))
                return ResourceKind::Scene;
        }
    } catch (const std::exception &) {
    }
    return ResourceKind::Json;
}
} // namespace
const char *resourceKindName(ResourceKind kind) {
    switch (kind) {
    case ResourceKind::Prefab:
        return "Prefab";
    case ResourceKind::Sound: return "Som WAV";
    case ResourceKind::Texture:
        return "Textura PNG";
    case ResourceKind::Character:
        return "Personagem GLB";
    case ResourceKind::Folder:
        return "Pasta";
    case ResourceKind::Scene:
        return "Cena";
    case ResourceKind::BlenderScene:
        return "Cena Blender";
    case ResourceKind::Model:
        return "Modelo GLB";
    case ResourceKind::Project:
        return "Projeto";
    case ResourceKind::BlenderSource:
        return "Fonte Blender";
    default:
        return "JSON";
    }
}
bool opensScene(ResourceKind kind) {
    return kind == ResourceKind::Scene || kind == ResourceKind::BlenderScene;
}
void ProjectBrowser::setRoot(const fs::path &root) {
    root_ = fs::absolute(root).lexically_normal();
    folder_.clear();
    refresh();
}
void ProjectBrowser::refresh(std::size_t limit) {
    entries_.clear();
    warning_.clear();
    std::error_code error;
    if (root_.empty() || !fs::is_directory(root_, error)) {
        folder_.clear();
        warning_ = "Pasta da biblioteca indisponivel.";
        return;
    }
    fs::recursive_directory_iterator it(root_, fs::directory_options::skip_permission_denied, error), end;
    std::size_t visited = 0;
    while (!error && it != end) {
        if (++visited > limit) {
            warning_ = "Limite de entradas atingido; parte da biblioteca nao foi listada.";
            break;
        }
        const auto item = *it;
        std::error_code itemError;
        const auto filename = item.path().filename().u8string();
        const bool hidden = !filename.empty() && filename.front() == '.';
        const bool symlink = item.is_symlink(itemError);
        const bool directory = item.is_directory(itemError);
        if (hidden || symlink || itemError) {
            if (directory)
                it.disable_recursion_pending();
        } else if (directory) {
            if (it.depth() >= 32) {
                it.disable_recursion_pending();
                warning_ = "Algumas pastas excedem o limite de profundidade.";
            }
            entries_.push_back({item.path().lexically_relative(root_), ResourceKind::Folder, 0, {}});
        } else if (item.is_regular_file(itemError)) {
            const auto extension = folded(item.path().extension().u8string());
            if (extension == ".glb" || extension == ".json" || extension == ".blend" || extension == ".png" || extension == ".wav") {
                ProjectEntry entry;
                entry.relative = item.path().lexically_relative(root_);
                entry.bytes = item.file_size(itemError);
                if (itemError) {
                    entry.bytes = 0;
                    entry.error = "Nao foi possivel ler o tamanho do arquivo.";
                }
                entry.kind = extension == ".glb" && ends(folded(item.path().filename().u8string()),".character.glb") ? ResourceKind::Character
                             : extension == ".glb"     ? ResourceKind::Model
                             : extension == ".wav" ? ResourceKind::Sound
                             : extension == ".png" ? ResourceKind::Texture
                             : extension == ".blend" ? ResourceKind::BlenderSource
                                                     : jsonKind(item.path(), entry.bytes);
                entries_.push_back(std::move(entry));
            }
        }
        it.increment(error);
    }
    if (error)
        warning_ = "Leitura parcial da biblioteca: " + error.message();
    std::sort(entries_.begin(), entries_.end(), [](const auto &a, const auto &b) {
        if ((a.kind == ResourceKind::Folder) != (b.kind == ResourceKind::Folder))
            return a.kind == ResourceKind::Folder;
        const auto al = folded(a.relative.generic_u8string()), bl = folded(b.relative.generic_u8string());
        return al == bl ? a.relative.generic_u8string() < b.relative.generic_u8string() : al < bl;
    });
    if (!folder_.empty() && !find(folder_))
        folder_.clear();
}
const ProjectEntry *ProjectBrowser::find(const fs::path &relative) const {
    const auto i =
        std::find_if(entries_.begin(), entries_.end(), [&](const auto &e) { return e.relative == relative; });
    return i == entries_.end() ? nullptr : &*i;
}
bool ProjectBrowser::enter(const fs::path &relative) {
    const auto *entry = find(relative);
    if (!entry || entry->kind != ResourceKind::Folder || !engine::pathInside(root_ / relative, root_))
        return false;
    std::error_code error;
    if (!fs::is_directory(root_ / relative, error) || fs::is_symlink(root_ / relative, error))
        return false;
    folder_ = relative;
    return true;
}
bool ProjectBrowser::up() {
    if (folder_.empty())
        return false;
    folder_ = folder_.parent_path();
    return true;
}
std::vector<const ProjectEntry *> ProjectBrowser::visible(const std::string &search,
                                                          ResourceFilter filter) const {
    std::vector<const ProjectEntry *> result;
    const auto query = folded(search);
    for (const auto &entry : entries_) {
        if (query.empty() && entry.relative.parent_path() != folder_)
            continue;
        if (entry.kind != ResourceKind::Folder &&
            ((filter == ResourceFilter::Scenes && !opensScene(entry.kind)) ||
             (filter == ResourceFilter::Models && entry.kind != ResourceKind::Model) ||
             (filter == ResourceFilter::Prefabs && entry.kind != ResourceKind::Prefab) ||
             (filter == ResourceFilter::Textures && entry.kind != ResourceKind::Texture) ||
             (filter == ResourceFilter::Characters && entry.kind != ResourceKind::Character) ||
             (filter == ResourceFilter::Sounds && entry.kind != ResourceKind::Sound)))
            continue;
        if (!query.empty() && folded(entry.relative.generic_u8string()).find(query) == std::string::npos)
            continue;
        result.push_back(&entry);
    }
    return result;
}
ResourceDetails ProjectBrowser::details(const ProjectEntry &entry) const {
    ResourceDetails result;
    result.error = entry.error;
    try {
        const auto file = root_ / entry.relative;
        if (!find(entry.relative) || !engine::pathInside(file, root_) || fs::is_symlink(file))
            throw std::runtime_error("Recurso fora da biblioteca ou substituido por um link.");
        if (!fs::exists(file))
            throw std::runtime_error("Arquivo ausente. Atualize a biblioteca.");
        if (opensScene(entry.kind) || entry.kind == ResourceKind::Prefab) {
            const auto scene = entry.kind == ResourceKind::Prefab ? engine::loadPrefab(file)
                                                                  : engine::SceneDocument::load(file);
            result.name = scene.name;
            result.objects = scene.objects.size();
            result.dependencies = engine::sceneResources(scene);
            result.assets = result.dependencies.size();
            for (const auto &resource : result.dependencies)
                if (resource.missing) ++result.missing;
        } else if (entry.kind == ResourceKind::Character) {
            const auto info=engine::inspectCharacter(file);result.name=file.filename().u8string();result.objects=info.bones.size();result.assets=info.clips.size();
        } else if(entry.kind==ResourceKind::Sound) {
            const auto clip=engine::readAudioClip(file);
            result.name=file.filename().u8string()+" | "+std::to_string(clip.sampleRate)+" Hz | "+std::to_string(clip.channels)+" canal(is) | "+std::to_string(clip.seconds())+" s";
        } else if (entry.kind == ResourceKind::Texture) {
            engine::validateTexturePng(file);
            result.name = file.filename().u8string();
        } else if (entry.kind == ResourceKind::Project)
            result.name = engine::ProjectDocument::load(file).title;
    } catch (const std::exception &e) {
        result.error = e.what();
    }
    return result;
}
} // namespace editor
