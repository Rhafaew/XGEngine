#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace nova::editor {

struct ShaderCompileResult {
    std::vector<std::filesystem::path> outputs;
    std::string diagnostics;
    std::string error;
    explicit operator bool() const noexcept { return error.empty() && outputs.size() == 4; }
};

ShaderCompileResult compileHlslForSdlGpu(const std::filesystem::path& compiler,
                                         const std::filesystem::path& source,
                                         const std::filesystem::path& outputDirectory);

} // namespace nova::editor
