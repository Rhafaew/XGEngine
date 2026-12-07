#include "engine/SceneResources.hpp"
#include "editor/EditorPersistence.hpp"
#include "engine/ContentHash.hpp"
#include "engine/SceneMaterials.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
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
void check(bool value, const std::string &message) {
    if (!value)
        throw std::runtime_error(message);
}
std::string lower(std::string value) {
    for (auto &c : value)
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    return value;
}
void publish(const fs::path &source, const fs::path &target) {
#ifdef _WIN32
    check(MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) !=
              0,
          "Nao foi possivel publicar o arquivo: " + target.u8string());
#else
    fs::rename(source, target);
#endif
}
void cleanupFile(const fs::path &file) {
    if (!file.empty()) {
        std::error_code ignored;
        fs::remove(file, ignored);
    }
}
} // namespace
OpenedScene readSceneForEditing(const fs::path &file) {
    const auto sourceRevision = fileRevision(file);
    auto candidate = engine::SceneDocument::load(file);
    if (!candidate.prefabId.empty())
        throw std::runtime_error(
            "Use a biblioteca do projeto para instanciar prefabs; eles nao sao cenas jogaveis.");
    auto target = std::filesystem::absolute(file);
    if (candidate.source.empty() && file.filename().u8string().find(".blender.json") != std::string::npos) {
        candidate.source = target;
        auto name = target.filename().u8string();
        const auto suffix = name.find(".blender.json");
        if (suffix != std::string::npos)
            name.replace(suffix, std::string::npos, ".scene.json");
        else
            name = target.stem().u8string() + ".scene.json";
        target = target.parent_path() / std::filesystem::u8path(name);
    }
    requireRevision(file, sourceRevision);
    const auto nextRevision = sameEditorPath(target, file) ? sourceRevision : fileRevision(target);
    return {std::move(candidate), std::move(target), nextRevision};
}
OpenedProject readProjectForEditing(const fs::path &file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec))
        throw std::runtime_error("Projeto ausente ou inacessivel. Use Abrir projeto para localiza-lo: " +
                                 file.u8string());
    const auto revision = fileRevision(file);
    auto next = engine::ProjectDocument::load(file);
    requireRevision(file, revision);
    return {std::move(next), revision};
}
bool sameEditorPath(const fs::path &a, const fs::path &b) {
    if (a.empty() || b.empty())
        return false;
    std::error_code ec;
    if (fs::equivalent(a, b, ec) && !ec)
        return true;
    const auto x = fs::weakly_canonical(fs::absolute(a)), y = fs::weakly_canonical(fs::absolute(b));
#ifdef _WIN32
    return CompareStringOrdinal(x.c_str(), -1, y.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return x == y;
#endif
}
FileRevision fileRevision(const fs::path &file) {
    if (file.empty() || !fs::exists(file))
        return {};
    check(fs::is_regular_file(file) && fs::file_size(file) <= engine::SceneDocument::maxFileBytes,
          "Arquivo de edicao invalido ou maior que 16 MiB: " + file.u8string());
    std::string data(static_cast<std::size_t>(fs::file_size(file)), '\0');
    std::ifstream input(file, std::ios::binary);
    if (!data.empty())
        input.read(reinterpret_cast<char *>(data.data()), std::streamsize(data.size()));
    check(bool(input) && input.peek() == std::char_traits<char>::eof(),
          "Arquivo mudou durante a leitura: " + file.u8string());
    return textRevision(data);
}
FileRevision textRevision(const std::string &data) {
    check(data.size()<=engine::SceneDocument::maxFileBytes,"Documento excede o limite de tamanho.");
    const auto hash=engine::sha256Words(reinterpret_cast<const unsigned char*>(data.c_str()),int(data.size()));
    std::ostringstream text;
    text << std::hex << std::setfill('0');
    for (int i = 0; i < 8; ++i)
        text << std::setw(8) << hash[i];
    return {true, text.str()};
}
void requireRevision(const fs::path &file, const FileRevision &expected) {
    check(fileRevision(file) == expected,
          "Conflito: o arquivo mudou fora desta edicao. A gravacao foi impedida para preservar a versao do "
          "disco. "
          "Confira a alteracao; a edicao pendente permanece em memoria e na recuperacao: " +
              file.u8string());
}
struct FileLock::Impl {
#ifdef _WIN32
    HANDLE handle = INVALID_HANDLE_VALUE;
    explicit Impl(const fs::path &file) {
        check(!fs::is_symlink(file), "Trava de escrita invalida.");
        handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
        check(handle != INVALID_HANDLE_VALUE,
              "Outro editor esta gravando, ou a pasta nao permite escrita. Tente novamente: " +
                  file.u8string());
    }
    ~Impl() {
        if (handle != INVALID_HANDLE_VALUE) {
            FILE_DISPOSITION_INFO disposition{TRUE};
            SetFileInformationByHandle(handle, FileDispositionInfo, &disposition, sizeof(disposition));
            CloseHandle(handle);
        }
    }
#else
    int handle = -1;
    explicit Impl(const fs::path &file) {
        handle = ::open(file.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
        if (handle < 0 || flock(handle, LOCK_EX | LOCK_NB) != 0) {
            if (handle >= 0)
                ::close(handle);
            throw std::runtime_error("Outro editor esta gravando, ou a pasta nao permite escrita.");
        }
    }
    ~Impl() {
        if (handle >= 0)
            ::close(handle);
    }
#endif
};
FileLock::FileLock(const fs::path &file) {
    fs::create_directories(fs::absolute(file).parent_path());
    impl_ = std::make_unique<Impl>(file);
}
FileLock::~FileLock() = default;
void validateSceneDestination(const fs::path &target, const engine::SceneDocument &scene,
                              const engine::ProjectDocument *project, const fs::path &recoveryRoot) {
    const auto absolute = fs::absolute(target).lexically_normal();
    const auto name = lower(absolute.filename().u8string());
    check(lower(absolute.extension().u8string()) == ".json" &&
              name.find(".engine.json") == std::string::npos &&
              name.find(".blender.json") == std::string::npos &&
              name.find(".recovery.json") == std::string::npos &&
              name.find(".prefab.json") == std::string::npos,
          "Escolha um arquivo de cena JSON; preserve projetos, fontes, modelos e copias de recuperacao.");
    check(!sameEditorPath(absolute, scene.source) && !sameEditorPath(absolute, scene.blender),
          "Preserve os arquivos de origem Blender.");
    check(!fs::is_symlink(absolute), "Nao salve uma cena sobre um link de arquivo.");
    if (!recoveryRoot.empty())
        check(!engine::pathInside(absolute, recoveryRoot),
              "Escolha um destino fora das copias de recuperacao.");
    if (project) {
        check(engine::pathInside(absolute, project->file.parent_path()),
              "Salve a cena dentro da pasta do projeto.");
        check(!sameEditorPath(absolute, project->file), "Preserve o manifesto do projeto.");
        check(!engine::pathInside(absolute, project->file.parent_path() / ".engine"),
              "A pasta .engine e reservada aos dados internos do projeto.");
        const auto relative = absolute.lexically_relative(fs::absolute(project->file.parent_path()));
        for (const auto &part : relative)
            check(lower(part.u8string()) != ".engine",
                  "A pasta .engine e reservada aos dados internos do projeto.");
        check(!engine::pathInside(absolute, project->file.parent_path() / "Assets"),
              "A pasta Assets e reservada aos recursos. Salve a cena em Scenes ou outra pasta de cenas.");
    }
    for (const auto &asset : scene.assets)
        check(!sameEditorPath(absolute, asset.file), "Preserve os modelos utilizados pela cena.");
    if (fs::exists(absolute)) {
        try {
            check(engine::SceneDocument::load(absolute).prefabId.empty(), "Preserve os prefabs.");
        } catch (const std::exception &) {
            throw std::runtime_error("O destino existente nao e uma cena compativel. Escolha outro arquivo "
                                     "para preservar seus dados.");
        }
    }
}
PreparedScene prepareSceneFile(const engine::SceneDocument &scene, const fs::path &stage) {
    scene.save(stage);
    return {engine::SceneDocument::load(stage), fileRevision(stage)};
}
SavedDocuments saveDocuments(const engine::SceneDocument &source, const fs::path &file,
                             const engine::ProjectDocument *project, bool portable,
                             const FileRevision &expectedScene,
                             const std::optional<FileRevision> &expectedProject) {
    const auto target = fs::absolute(file).lexically_normal();
    validateSceneDestination(target, source, project);
    if (project) {
        project->validate();
        check(expectedProject.has_value(),
              "Revisao do projeto desconhecida; reabra o projeto antes de salvar.");
    }
    requireRevision(target, expectedScene);
    if (project)
        requireRevision(project->file, *expectedProject);
    const auto id = engine::newSceneId();
    fs::create_directories(target.parent_path());
    const auto stage = target.parent_path() / (".editor-save-" + id + ".json");
    const auto backup = target.parent_path() / (".editor-backup-" + id + ".json");
    const auto projectStage =
        project ? project->file.parent_path() / (".editor-project-" + id + ".json") : fs::path{};
    const auto projectBackup =
        project ? project->file.parent_path() / (".editor-project-backup-" + id + ".json") : fs::path{};
    const auto resources = target.parent_path() / "resources" / ("save-" + id);
    bool projectPublished = false, scenePublished = false;
    auto candidate = source;
    const auto cleanup = [&] {
        for (const auto &path : {stage, backup, projectStage, projectBackup}) {
            cleanupFile(path);
            if (!path.empty())
                cleanupFile(fs::path(path).concat(".tmp"));
        }
    };
    try {
        if (portable) {
            engine::requireResourceDestination(resources, target.parent_path());
            engine::copySceneResources(candidate, resources);
        }
        auto prepared = prepareSceneFile(candidate, stage);
        SavedDocuments result{std::move(prepared.scene), std::move(prepared.revision), {}};
        if (project) {
            auto staged = *project;
            staged.file = projectStage;
            staged.save();
            result.projectRevision = fileRevision(projectStage);
        }
        requireRevision(target, expectedScene);
        if (project)
            requireRevision(project->file, *expectedProject);
        if (expectedScene.exists)
            fs::copy_file(target, backup);
        if (project && expectedProject->exists)
            fs::copy_file(project->file, projectBackup);
        if (project) {
            publish(projectStage, project->file);
            projectPublished = true;
        }
        publish(stage, target);
        scenePublished = true;
        cleanup();
        return result;
    } catch (const std::exception &error) {
        bool restored = true;
        try {
            if (scenePublished) {
                if (expectedScene.exists)
                    publish(backup, target);
                else
                    fs::remove(target);
            }
        } catch (...) {
            restored = false;
        }
        try {
            if (projectPublished) {
                if (expectedProject->exists)
                    publish(projectBackup, project->file);
                else
                    fs::remove(project->file);
            }
        } catch (...) {
            restored = false;
        }
        if (!restored)
            throw std::runtime_error("A gravacao falhou e a restauracao precisa de verificacao. Copias "
                                     "anteriores preservadas em " +
                                     backup.u8string() + " e " + projectBackup.u8string() + ". " +
                                     error.what());
        cleanup();
        if (portable && engine::pathInside(resources, target.parent_path() / "resources") &&
            resources.filename().u8string() == "save-" + id) {
            std::error_code ignored;
            fs::remove_all(resources, ignored);
        }
        throw;
    }
}
} // namespace editor
