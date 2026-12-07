#include "engine/JsonNumbers.hpp"
#include "editor/RecentProjects.hpp"
#include "engine/SceneDocument.hpp"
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
#endif
namespace editor {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
fs::path normalized(const fs::path &file) {
    if (file.empty())
        throw std::runtime_error("Caminho de projeto vazio.");
    std::error_code ec;
    auto result = fs::weakly_canonical(fs::absolute(file), ec);
    return ec ? fs::absolute(file).lexically_normal() : result;
}
void validate(const RecentProject &entry) {
    if (!entry.file.is_absolute() || entry.file.u8string().size() > 32768 || entry.title.empty() ||
        entry.title.size() > 4096 || entry.opened < 0)
        throw std::runtime_error("Entrada de projeto recente invalida.");
}
} // namespace
bool sameProjectPath(const fs::path &a, const fs::path &b) {
    const auto x = normalized(a), y = normalized(b);
#ifdef _WIN32
    return CompareStringOrdinal(x.c_str(), -1, y.c_str(), -1, TRUE) == CSTR_EQUAL;
#else
    return x == y;
#endif
}
RecentProjects RecentProjects::load(const fs::path &file) {
    RecentProjects result;
    if (file.empty())
        return result;
    try {
        if (!fs::exists(file))
            return result;
        if (!fs::is_regular_file(file) || fs::file_size(file) > 1024 * 1024)
            throw std::runtime_error("Arquivo de recentes invalido ou maior que 1 MB.");
        std::ifstream input(file);
        Json data;
        input >> data;
        if (data.at("type") != "first-engine-recent-projects" || engine::jsonInteger(data.at("version"),1,1,"Versao dos recentes invalida.")!=1 ||
            !data.at("projects").is_array() || data.at("projects").size() > limit)
            throw std::runtime_error("Formato ou versao dos recentes invalida.");
        std::vector<RecentProject> entries;
        for (const auto &item : data.at("projects")) {
            RecentProject entry{fs::u8path(item.at("file").get<std::string>()), item.at("title"),
                                item.at("opened")};
            validate(entry);
            entry.file = normalized(entry.file);
            if (std::none_of(entries.begin(), entries.end(),
                             [&](const auto &e) { return sameProjectPath(e.file, entry.file); }))
                entries.push_back(std::move(entry));
        }
        result.entries = std::move(entries);
    } catch (const std::exception &e) {
        result.warning = "Nao foi possivel ler projetos recentes: " + std::string(e.what());
    }
    return result;
}
void RecentProjects::remember(const fs::path &file, const std::string &title) {
    RecentProject entry{
        normalized(file), title,
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
            .count()};
    validate(entry);
    forget(entry.file);
    entries.insert(entries.begin(), std::move(entry));
    if (entries.size() > limit)
        entries.resize(limit);
}
void RecentProjects::forget(const fs::path &file) {
    entries.erase(std::remove_if(entries.begin(), entries.end(),
                                 [&](const auto &entry) { return sameProjectPath(entry.file, file); }),
                  entries.end());
}
void RecentProjects::save(const fs::path &file) const {
    if (file.empty())
        return;
    if (entries.size() > limit)
        throw std::runtime_error("Limite de projetos recentes excedido.");
    Json projects = Json::array();
    for (const auto &entry : entries) {
        validate(entry);
        projects.push_back(
            {{"file", entry.file.u8string()}, {"title", entry.title}, {"opened", entry.opened}});
    }
    const auto target = fs::absolute(file);
    fs::create_directories(target.parent_path());
    const auto stage = target.parent_path() / fs::u8path(".recents-" + engine::newSceneId() + ".tmp");
    try {
        std::ofstream output(stage, std::ios::binary);
        output << Json{{"type", "first-engine-recent-projects"}, {"version", 1}, {"projects", projects}}.dump(
                      2)
               << '\n';
        output.close();
        if (!output)
            throw std::runtime_error("Falha ao gravar projetos recentes.");
#ifdef _WIN32
        if (!MoveFileExW(stage.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::runtime_error("Nao foi possivel salvar projetos recentes. Verifique as permissoes.");
#else
        fs::rename(stage, target);
#endif
    } catch (...) {
        std::error_code ignored;
        fs::remove(stage, ignored);
        throw;
    }
}
} // namespace editor
