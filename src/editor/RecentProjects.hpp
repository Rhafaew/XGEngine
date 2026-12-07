#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <cstdint>
namespace editor {
struct RecentProject {
    std::filesystem::path file;
    std::string title;
    std::int64_t opened = 0;
};
struct RecentProjects {
    static constexpr std::size_t limit = 20;
    std::vector<RecentProject> entries;
    std::string warning;
    static RecentProjects load(const std::filesystem::path &file);
    void remember(const std::filesystem::path &file, const std::string &title);
    void forget(const std::filesystem::path &file);
    void save(const std::filesystem::path &file) const;
};
bool sameProjectPath(const std::filesystem::path &a, const std::filesystem::path &b);
} // namespace editor
