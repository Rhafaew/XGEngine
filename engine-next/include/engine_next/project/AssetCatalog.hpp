#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace nova::project {

struct AssetRecord {
    std::string id;
    std::filesystem::path relativePath;
    std::string type;
    std::uint64_t byteSize{};
    std::string fingerprint;
    bool missing{};
    bool modified{};
};

struct AssetResult {
    std::vector<AssetRecord> assets;
    std::string error;
    explicit operator bool() const noexcept { return error.empty(); }
};

AssetResult listAssets(const std::filesystem::path& projectRoot);
AssetResult importAsset(const std::filesystem::path& projectRoot,
                        const std::filesystem::path& sourceFile);
AssetResult reimportAsset(const std::filesystem::path& projectRoot,
                          const std::string& assetId,
                          const std::filesystem::path& sourceFile);

} // namespace nova::project
