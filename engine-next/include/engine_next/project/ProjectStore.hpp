#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace nova::project {

struct Project {
    std::filesystem::path root;
    std::string name;
    std::string startupWorld;
    std::size_t entityCount{};
};

struct Result {
    std::optional<Project> project;
    std::string error;
    explicit operator bool() const noexcept { return project.has_value(); }
};

Result createEmptyProject(const std::filesystem::path& root, const std::string& name);
Result openProject(const std::filesystem::path& root);

} // namespace nova::project
