#include "editor/SceneFiles.hpp"
#include "editor/EditorPersistence.hpp"
#include "editor/ProjectBrowser.hpp"
#include <algorithm>
#include <optional>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
bool sameFile(const fs::path &a, const fs::path &b) {
    std::error_code error;
    return fs::equivalent(a, b, error) && !error;
}
void publishNewScene(const engine::SceneDocument &scene, const fs::path &target) {
    const auto staged = target.parent_path() / fs::u8path(".scene-rename-" + engine::newSceneId());
    try {
        prepareSceneFile(scene, staged);
#ifdef _WIN32
        check(MoveFileExW(staged.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH) != 0,
              "Nao foi possivel criar o novo arquivo. Verifique o nome e as permissoes.");
#else
        fs::create_hard_link(staged, target); // Atomic publication without replacing an existing file.
        fs::remove(staged);
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(staged, ignored);
        fs::remove(fs::path(staged).concat(".tmp"), ignored);
        throw;
    }
}
} // namespace
std::string validSceneName(const std::string &input) {
    const auto first = input.find_first_not_of(" \t\r\n");
    check(first != std::string::npos, "Digite um nome para a cena.");
    const auto name = input.substr(first, input.find_last_not_of(" \t\r\n") - first + 1);
    check(name.size() <= 120, "Nome muito longo (limite de 120 bytes UTF-8).");
    check(name != "." && name != ".." && name.back() != '.', "O nome nao pode terminar em ponto.");
    check(name.find_first_of("<>:\"/\\|?*") == std::string::npos &&
              std::none_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127; }),
          "Nao use barras, caracteres de controle ou os simbolos < > : \" | ? * no nome.");
    auto base = name.substr(0, name.find('.'));
    std::transform(base.begin(), base.end(), base.begin(),
                   [](unsigned char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : char(c); });
    const bool numbered = base.size() == 4 && (base.rfind("COM", 0) == 0 || base.rfind("LPT", 0) == 0) &&
                          base[3] >= '1' && base[3] <= '9';
    check(base != "CON" && base != "PRN" && base != "AUX" && base != "NUL" && !numbered,
          "Esse nome e reservado pelo Windows. Escolha outro.");
    return name;
}
fs::path namedScenePath(const fs::path &folder, const std::string &name) {
    return fs::absolute(folder / fs::u8path(validSceneName(name) + ".scene.json")).lexically_normal();
}
fs::path renameSceneFile(engine::SceneDocument &scene, const fs::path &current, const std::string &name,
                         engine::ProjectDocument *project) {
    const auto original = fs::absolute(current).lexically_normal();
    const auto target = namedScenePath(original.parent_path(), name);
    validateSceneDestination(target, scene, project);
    check(fs::is_regular_file(original), "Salve a cena antes de renomear seu arquivo.");
    check(!sameFile(original, scene.source) &&
              original.filename().u8string().find(".blender.json") == std::string::npos &&
              original.filename().u8string().find(".engine.json") == std::string::npos,
          "Preserve o projeto e a fonte Blender; renomeie apenas a cena editavel.");
    check(original == target || !fs::exists(target),
          "Ja existe um arquivo com esse nome. Escolha outro; para mudar apenas maiusculas, use um nome "
          "intermediario.");
    auto candidate = scene;
    candidate.name = validSceneName(name);
    candidate.validate();
    std::optional<engine::ProjectDocument> next, previousDisk;
    if (project) {
        next = *project;
        check(engine::pathInside(original, project->file.parent_path()),
              "A cena precisa estar dentro do projeto.");
        if (sameFile(project->startScene, original))
            next->startScene = target;
        next->validate();
        previousDisk = engine::ProjectDocument::load(project->file);
    }
    const bool moving = target != original;
    if(moving) {
        ProjectBrowser browser;browser.setRoot(project?project->file.parent_path():original.parent_path());browser.refresh();
        check(browser.warning().empty(),"Atualize/verifique o catalogo antes de renomear uma cena com conexoes.");
        for(const auto *entry:browser.visible(".json",ResourceFilter::Scenes)) {
            const auto file=browser.root()/entry->relative;
            if(sameFile(file,original))continue;
            std::optional<engine::SceneDocument> other;
            try {other=engine::SceneDocument::load(file);}catch(const std::exception&){continue;}
            for(const auto &o:other->objects)if(o.behavior)for(const auto &r:o.behavior->rules)for(const auto &a:r.actions)
                if(a.type==engine::BehaviorActionType::ChangeScene && sameFile(a.scene,original))
                    throw std::runtime_error("Cena referenciada por "+entry->relative.generic_u8string()+". Altere/remova esse destino antes de renomear o arquivo; os arquivos foram preservados.");
        }
        for(auto &o:candidate.objects)if(o.behavior)for(auto &r:o.behavior->rules)for(auto &a:r.actions)
            if(a.type==engine::BehaviorActionType::ChangeScene && sameFile(a.scene,original))a.scene=target;
    }
    if (!moving) {
        auto saved = saveDocuments(candidate, original, project, false, fileRevision(original),
                                   project ? std::optional<FileRevision>{fileRevision(project->file)}
                                           : std::nullopt);
        scene = std::move(saved.scene);
        return target;
    }
    publishNewScene(candidate, target);
    bool projectWritten = false;
    try {
        if (next) {
            next->save();
            projectWritten = true;
        }
        check(fs::remove(original), "Nao foi possivel remover o nome anterior da cena.");
    } catch (const std::exception &failure) {
        // Keep the original until the new scene and project are both durable.
        // If restoring the manifest fails, retain both scenes so neither reference breaks.
        if (projectWritten) {
            try {
                previousDisk->save();
            } catch (...) {
                *project = *next;
                throw std::runtime_error("A cena original e a nova foram preservadas, mas nao foi possivel "
                                         "restaurar o projeto. Confira a cena inicial antes de continuar.");
            }
        }
        std::error_code cleanup;
        if (moving)
            fs::remove(target, cleanup);
        if (cleanup)
            throw std::runtime_error("A cena original foi preservada, mas a copia da tentativa de renomeacao "
                                     "continua no destino. Verifique as permissoes.");
        throw std::runtime_error(failure.what());
    }
    if (project)
        *project = *next;
    scene = std::move(candidate);
    return target;
}
} // namespace editor
