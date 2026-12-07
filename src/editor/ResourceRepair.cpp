#include "editor/ResourceRepair.hpp"
#include "editor/ProjectBrowser.hpp"
#include "editor/TextSearch.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/DocumentJson.hpp"
#include "engine/SceneMaterials.hpp"
#include "engine/SceneRenderer.hpp"
#include <map>

namespace editor {
namespace fs = std::filesystem;
using Type = engine::ResourceType;
using Json = nlohmann::json;
namespace {
void require(bool value, const std::string &message) {
    if (!value)
        throw std::runtime_error(message);
}
struct Users {
    std::string names;
    int maxSlot = -1;
    void add(const std::string &label) {
        if (!names.empty())
            names += ", ";
        names += label;
    }
};

void indexDocument(RepairIndex &index, const fs::path &file, bool blenderSource) {
    const auto rev = fileRevision(file);
    const auto scene = engine::SceneDocument::load(file);
    requireRevision(file, rev);
    std::map<std::pair<Type, fs::path>, std::size_t> rows;
    auto add = [&](Type type, const fs::path &path, std::string key, std::string label,
                   std::string modelId = {}, int maxSlot = -1) {
        if (path.empty())
            return;
        const auto [it, inserted] = rows.emplace(std::make_pair(type, path), index.rows.size());
        if (inserted) {
            std::error_code ec;
            index.rows.push_back({file, path, rev, type, {}, !fs::is_regular_file(path, ec), false, blenderSource});
        }
        index.rows[it->second].uses.push_back({std::move(key), std::move(label), std::move(modelId), maxSlot});
    };
    std::map<std::string, Users> models, materials;
    auto object = [&](const engine::SceneObject &o, const std::string &base, const std::string &name) {
        if (!o.asset.empty())
            models[o.asset].add(name);
        for (std::size_t i = 0; i < o.materials.size(); ++i) {
            const auto &m = o.materials[i];
            models[o.asset].maxSlot = std::max(models[o.asset].maxSlot, m.slot);
            if (!m.overrideValues)
                materials[m.material].add(name);
            if (m.overrideValues)
                for (const auto &ch : engine::materialChannels)
                    add(Type::Texture, (*m.overrideValues).*ch.path,
                        base + "/model/materials/" + std::to_string(i) + "/override/" + ch.field,
                        name + " | Material local, parte " + std::to_string(m.slot) + " | " + ch.label);
        }
        if (o.audioSource)
            add(Type::Audio, o.audioSource->file, base + "/audio_source/file", name + " | Fonte sonora");
    };
    for (std::size_t i = 0; i < scene.objects.size(); ++i) {
        const auto &o = scene.objects[i];
        object(o, "/objects/" + std::to_string(i) + "/components", o.name + " [" + o.id + "]");
    }
    for (std::size_t i = 0; i < scene.prefabs.size(); ++i) {
        const auto &p = scene.prefabs[i];
        for (std::size_t j = 0; j < p.bindings.size(); ++j) {
            const auto &b = p.bindings[j];
            object(b.base,
                   "/prefabs/" + std::to_string(i) + "/bindings/" + std::to_string(j) + "/base/components",
                   "Base de prefab " + p.root + " | " + b.base.name + " [" + b.object + "]");
        }
    }
    for (std::size_t i = 0; i < scene.assets.size(); ++i) {
        const auto &a = scene.assets[i];
        const auto &u = models[a.id];
        add(Type::Model, a.file, "/assets/" + std::to_string(i) + "/file", "Modelo " + a.id + " | " + u.names,
            a.id, u.maxSlot);
    }
    for (std::size_t i = 0; i < scene.materials.size(); ++i) {
        const auto &m = scene.materials[i];
        for (const auto &ch : engine::materialChannels)
            add(Type::Texture, m.values.*ch.path, "/materials/" + std::to_string(i) + "/values/" + ch.field,
                "Material " + m.name + " [" + m.id + "] | " + ch.label + " | " + materials[m.id].names);
    }
    if (scene.character)
        add(Type::Character, scene.character->model, "/character/model", "Personagem");
    if (scene.audio)
        for (int i = 0; i < engine::audioCueCount; ++i)
            add(Type::Audio, scene.audio->cues[i].file, "/audio/cues/" + std::to_string(i) + "/file",
                engine::audioCueName(i));
}
} // namespace
RepairIndex scanRepairResources(const fs::path &manifest) {
    RepairIndex index;
    index.project = engine::ProjectDocument::load(manifest).file;
    ProjectBrowser browser;
    browser.setRoot(index.project.parent_path());
    if (!browser.warning().empty())
        index.warnings.push_back(browser.warning());
    for (const auto &entry : browser.entries()) {
        if (!opensScene(entry.kind) && entry.kind != ResourceKind::Prefab)
            continue;
        const auto file = browser.root() / entry.relative;
        try {
            require(engine::pathInside(file, browser.root()), "Documento fora do projeto.");
            indexDocument(index, file, entry.kind == ResourceKind::BlenderScene);
        } catch (const std::exception &e) {
            index.warnings.push_back(entry.relative.generic_u8string() + " | " + e.what());
        }
    }
    try {
        const auto library = engine::AssetLibrary::open(browser.root());
        const auto rev = fileRevision(library.manifest());
        for (const auto &m : library.models()) {
            if (fs::is_regular_file(m.file))
                continue;
            RepairRow row{library.manifest(), m.file, rev, Type::Model, {}, true};
            std::string users = "Biblioteca | " + m.name + " [" + m.id + "]";
            for (const auto &doc : index.rows)
                if (!doc.catalogue && sameEditorPath(doc.file, m.file)) {
                    users += "\n" + doc.document.lexically_relative(browser.root()).generic_u8string();
                    for (const auto &use : doc.uses)
                        users += "\n" + use.label;
                }
            row.catalogue = true;
            row.uses.push_back({"catalogue", std::move(users), m.id});
            index.rows.push_back(std::move(row));
        }
    } catch (const std::exception &e) {
        index.warnings.push_back(e.what());
    }
    std::stable_sort(index.rows.begin(), index.rows.end(),
                     [](const auto &a, const auto &b) { return a.missing > b.missing; });
    return index;
}
Replacement inspectReplacement(const RepairRow &row, const fs::path &file, const fs::path &root,
                               engine::SceneRenderer &renderer) {
    Replacement out;
    out.source = fs::absolute(file).lexically_normal();
    const auto ext = row.type == Type::Audio ? ".wav" : row.type == Type::Texture ? ".png" : ".glb";
    require(folded(file.extension().u8string()) == ext, "Tipo de arquivo diferente da referencia.");
    require(!sameEditorPath(file, row.file), "Escolha um arquivo diferente do caminho original.");
    out.hash = engine::modelFileHash(file);
    out.destination =
        row.catalogue ? row.file
        : engine::pathInside(out.source, root)
            ? out.source
            : root / "Assets/Reparos" / engine::newSceneId() / file.filename();
    if (row.type == Type::Model) {
        out.bounds = renderer.inspect(file, &out.slots);
        out.description = std::to_string(out.slots) + " parte(s) de material";
    } else if (row.type == Type::Character) {
        const auto info = engine::inspectCharacter(file);
        auto scene = engine::SceneDocument::load(row.document);
        require(scene.character.has_value(), "O personagem mudou. Atualize a consulta.");
        engine::validateCharacterBindings(*scene.character, info);
        out.description =
            std::to_string(info.bones.size()) + " ossos | " + std::to_string(info.clips.size()) + " clipes";
    } else if (row.type == Type::Texture) {
        engine::validateTextureImage(file);
        out.description = "Textura PNG";
    } else {
        const auto clip = engine::readAudioClip(file);
        out.description =
            std::to_string(clip.sampleRate) + " Hz | " + std::to_string(clip.channels) + " canal(is)";
    }
    require(engine::modelFileHash(file) == out.hash, "O substituto mudou durante a leitura.");
    return out;
}
void applyRepair(const RepairRow &row, const std::set<std::string> &selected, const Replacement &r,
                 const fs::path &root, const AcceptRepair &accept) {
    require(!selected.empty(), "Selecione ao menos uma referencia.");
    require(!row.blenderSource, "Origem Blender. Repare a cena editavel ou exporte a origem pelo Blender.");
    engine::requireResourceDestination(row.document, root);
    engine::requireResourceDestination(r.destination, root);
    auto lockFile = root / ".engine/editor-write.lock";
    engine::requireResourceDestination(lockFile, root);
    FileLock lock(lockFile);
    requireRevision(row.document, row.revision);
    require(engine::modelFileHash(r.source) == r.hash,
            "Conflito: o substituto mudou. Escolha o arquivo novamente.");
    require((!fs::is_regular_file(row.file)) == row.missing, "Conflito: o estado do recurso original mudou.");
    if (row.catalogue) {
        const auto &id = row.uses.at(0).expectedModelId;
        require(id == "model-" + r.hash, "A biblioteca exige o conteudo original para preservar o ID.");
        auto library = engine::AssetLibrary::open(root);
        const auto *entry = library.findFile(row.file);
        require(entry && entry->id == id, "O registro do modelo mudou. Atualize a consulta.");
        library.importModel(
            r.source,
            [&](const auto &staged) {
                require(engine::modelFileHash(staged) == r.hash, "O arquivo mudou durante a restauracao.");
                return r.bounds;
            },
            id);
        return;
    }
    auto raw = engine::readDocumentJson(row.document, engine::SceneDocument::maxFileBytes);
    std::size_t count = 0;
    for (const auto &use : row.uses)
        if (selected.count(use.pointer)) {
            ++count;
            auto &value = raw.at(Json::json_pointer(use.pointer));
            require(sameEditorPath(row.document.parent_path() / fs::u8path(value.get<std::string>()), row.file),
                    "A referencia mudou. Atualize a consulta.");
            if (row.type == Type::Model) {
                if (use.expectedModelId.size() == 70 && use.expectedModelId.rfind("model-", 0) == 0)
                    require(use.expectedModelId == "model-" + r.hash,
                            "O ID deste modelo exige o conteudo original da biblioteca.");
                require(use.maxSlot < r.slots,
                        "O modelo substituto nao possui todas as partes de material utilizadas.");
                auto &asset = raw.at(Json::json_pointer(use.pointer).parent_pointer());
                asset["min"] = {r.bounds.min.x, r.bounds.min.y, r.bounds.min.z};
                asset["max"] = {r.bounds.max.x, r.bounds.max.y, r.bounds.max.z};
            }
            value = r.destination.lexically_relative(row.document.parent_path()).generic_u8string();
        }
    require(count == selected.size(), "A selecao nao pertence a este documento.");
    const auto text = raw.dump(2) + "\n";
    auto scene = engine::SceneDocument::parse(text, row.document);
    const bool external = !sameEditorPath(r.destination, r.source);
    bool ownsFolder = false;
    try {
        if (external) {
            fs::create_directories(r.destination.parent_path().parent_path());
            ownsFolder = fs::create_directory(r.destination.parent_path());
            require(ownsFolder, "Conflito: o destino da copia ja existe.");
            engine::requireResourceDestination(r.destination, root);
            fs::copy_file(r.source, r.destination); // unique preview destination, never overwrite
        }
        require(engine::modelFileHash(r.destination) == r.hash, "O substituto mudou durante a aplicacao.");
        requireRevision(row.document, row.revision);
        if (accept)
            accept(std::move(scene));
        else
            engine::atomicWriteText(row.document, text, engine::SceneDocument::maxFileBytes);
    } catch (...) {
        if (ownsFolder) {
            std::error_code ec;
            fs::remove(r.destination, ec);
            fs::remove(r.destination.parent_path(), ec);
        }
        throw;
    }
}
} // namespace editor
