#include "engine_next/project/AssetCatalog.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <fstream>
#include <random>
#include <system_error>
#include <unordered_set>

namespace nova::project {
namespace {
using Json = nlohmann::json;
constexpr const char* catalogRelativePath = ".nova/AssetCatalog.json";
AssetResult failure(std::string error) { return {{}, std::move(error)}; }

std::string newId() {
    std::array<unsigned char, 16> bytes{};
    std::random_device random;
    for (auto& byte : bytes) byte = static_cast<unsigned char>(random());
    bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0f) | 0x40);
    bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3f) | 0x80);
    constexpr char hex[] = "0123456789abcdef";
    std::string id;
    id.reserve(36);
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) id.push_back('-');
        id.push_back(hex[bytes[i] >> 4]); id.push_back(hex[bytes[i] & 0x0f]);
    }
    return id;
}

std::string fingerprint(const std::filesystem::path& path, std::string& error) {
    std::ifstream input(path, std::ios::binary);
    if (!input) { error = "Não foi possível ler o arquivo: " + path.string(); return {}; }
    std::uint64_t hash = 14695981039346656037ull;
    std::array<char, 64 * 1024> buffer{};
    while (input) {
        input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        for (std::streamsize i = 0; i < input.gcount(); ++i) {
            hash ^= static_cast<unsigned char>(buffer[static_cast<std::size_t>(i)]);
            hash *= 1099511628211ull;
        }
    }
    if (!input.eof()) { error = "Falha durante a leitura do arquivo: " + path.string(); return {}; }
    constexpr char hex[] = "0123456789abcdef";
    std::string result(16, '0');
    for (int i = 15; i >= 0; --i) { result[static_cast<std::size_t>(i)] = hex[hash & 0xf]; hash >>= 4; }
    return result;
}

std::string typeFor(const std::filesystem::path& path) {
    auto ext = path.extension().string();
    for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (ext == ".glb" || ext == ".gltf" || ext == ".obj" || ext == ".fbx") return "Modelo 3D";
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga") return "Textura";
    if (ext == ".wav" || ext == ".ogg" || ext == ".mp3" || ext == ".flac") return "Áudio";
    if (ext == ".vert" || ext == ".frag" || ext == ".glsl" || ext == ".hlsl" || ext == ".shader") return "Shader";
    if (ext == ".lua" || ext == ".cpp" || ext == ".h" || ext == ".hpp") return "Script";
    return "Arquivo";
}

bool readCatalog(const std::filesystem::path& root, Json& catalog, std::string& error) {
    const auto path = root / catalogRelativePath;
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) { catalog = {{"version", 1}, {"assets", Json::array()}}; return true; }
        error = "Não foi possível abrir o catálogo de assets."; return false;
    }
    try { input >> catalog; }
    catch (const std::exception& e) { error = std::string("Catálogo de assets inválido: ") + e.what(); return false; }
    if (!catalog.is_object() || catalog.value("version", 0) != 1 || !catalog.contains("assets") || !catalog["assets"].is_array()) {
        error = "Versão ou estrutura do catálogo de assets não é compatível."; return false;
    }
    return true;
}

bool writeCatalog(const std::filesystem::path& root, const Json& catalog, std::string& error) {
    const auto path = root / catalogRelativePath;
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) { error = "Não foi possível criar a pasta do catálogo: " + ec.message(); return false; }
    auto temporary = path; temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) { error = "Não foi possível escrever o catálogo temporário."; return false; }
        output << catalog.dump(2) << '\n';
        if (!output) { error = "Falha ao gravar o catálogo de assets."; return false; }
    }
    auto backup = path; backup += ".previous";
    const bool hadCatalog = std::filesystem::exists(path, ec);
    if (ec) { error = "Não foi possível verificar o catálogo anterior: " + ec.message(); return false; }
    if (hadCatalog) {
        std::filesystem::remove(backup, ec); ec.clear();
        std::filesystem::rename(path, backup, ec);
        if (ec) { error = "Não foi possível preservar o catálogo anterior: " + ec.message(); return false; }
    }
    std::filesystem::rename(temporary, path, ec);
    if (ec && hadCatalog) {
        std::error_code restoreError; std::filesystem::rename(backup, path, restoreError);
        if (restoreError) error = "Falha ao substituir catálogo e restaurar a cópia anterior: " + restoreError.message();
    }
    if (ec) { error = "Não foi possível substituir o catálogo: " + ec.message(); return false; }
    if (hadCatalog) { std::error_code ignored; std::filesystem::remove(backup, ignored); }
    return true;
}

AssetRecord recordFromJson(const Json& item, const std::filesystem::path& root, std::string& error) {
    AssetRecord record;
    try {
        record.id = item.at("id").get<std::string>();
        record.relativePath = item.at("path").get<std::string>();
        record.type = item.at("type").get<std::string>();
        record.byteSize = item.at("size").get<std::uint64_t>();
        record.fingerprint = item.at("fingerprint").get<std::string>();
    } catch (const std::exception& e) { error = std::string("Registro de asset inválido: ") + e.what(); return {}; }
    if (record.id.empty() || record.relativePath.empty() || record.relativePath.is_absolute()) {
        error = "O catálogo contém ID ou caminho inválido."; return {};
    }
    for (const auto& part : record.relativePath) if (part == "..") {
        error = "O catálogo contém caminho que sai da pasta do projeto."; return {};
    }
    const auto absolute = root / record.relativePath;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(absolute, ec)) record.missing = true;
    else {
        const auto size = std::filesystem::file_size(absolute, ec);
        if (!ec) record.modified = size != record.byteSize;
        std::string hashError;
        const auto currentFingerprint = fingerprint(absolute, hashError);
        if (!hashError.empty()) { error = hashError; return {}; }
        record.modified = record.modified || currentFingerprint != record.fingerprint;
    }
    return record;
}

AssetResult listInternal(const std::filesystem::path& root, Json& catalog) {
    std::string error;
    if (!readCatalog(root, catalog, error)) return failure(error);
    AssetResult result;
    std::unordered_set<std::string> ids;
    std::unordered_set<std::string> paths;
    for (const auto& item : catalog["assets"]) {
        auto record = recordFromJson(item, root, error);
        if (!error.empty()) return failure(error);
        if (!ids.insert(record.id).second || !paths.insert(record.relativePath.generic_string()).second)
            return failure("O catálogo tem GUIDs ou caminhos repetidos.");
        result.assets.push_back(std::move(record));
    }
    return result;
}

Json toJson(const AssetRecord& record) {
    return {{"id", record.id}, {"path", record.relativePath.generic_string()}, {"type", record.type},
            {"size", record.byteSize}, {"fingerprint", record.fingerprint}};
}

AssetResult copyAsRecord(const std::filesystem::path& root, const std::filesystem::path& source,
                         Json& catalog, std::string id, std::filesystem::path relative) {
    std::error_code ec;
    std::filesystem::create_directories((root / relative).parent_path(), ec);
    if (ec) return failure("Não foi possível criar a pasta do asset: " + ec.message());
    const auto destination = root / relative;
    auto temporary = destination; temporary += ".importing";
    std::filesystem::copy_file(source, temporary, std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return failure("Falha ao copiar asset para o projeto: " + ec.message());
    auto backup = destination; backup += ".previous";
    const bool hadDestination = std::filesystem::exists(destination, ec);
    if (ec) return failure("Não foi possível verificar o arquivo já importado: " + ec.message());
    if (hadDestination) {
        std::filesystem::remove(backup, ec); ec.clear();
        std::filesystem::rename(destination, backup, ec);
        if (ec) return failure("Não foi possível preservar a cópia local antes da reimportação: " + ec.message());
    }
    std::filesystem::rename(temporary, destination, ec);
    if (ec && hadDestination) {
        std::error_code restoreError; std::filesystem::rename(backup, destination, restoreError);
        if (restoreError) return failure("Falha ao finalizar a importação e restaurar a cópia anterior: " + restoreError.message());
    }
    if (ec) return failure("Falha ao finalizar a importação: " + ec.message());
    const auto rollback = [&] {
        std::error_code ignored;
        std::filesystem::remove(destination, ignored);
        if (hadDestination) { ignored.clear(); std::filesystem::rename(backup, destination, ignored); }
    };
    std::string hashError;
    const auto hash = fingerprint(destination, hashError);
    if (!hashError.empty()) { rollback(); return failure(hashError); }
    const auto size = std::filesystem::file_size(destination, ec);
    if (ec) { const auto message = ec.message(); rollback(); return failure("Não foi possível consultar o tamanho do asset: " + message); }
    Json previousCatalog = catalog;
    AssetRecord record{std::move(id), std::move(relative), typeFor(source), size, hash, false, false};
    bool replaced = false;
    for (auto& item : catalog["assets"]) if (item.value("id", std::string{}) == record.id) {
        item = toJson(record); replaced = true; break;
    }
    if (!replaced) catalog["assets"].push_back(toJson(record));
    std::string writeError;
    if (!writeCatalog(root, catalog, writeError)) { catalog = std::move(previousCatalog); rollback(); return failure(writeError); }
    if (hadDestination) { std::error_code ignored; std::filesystem::remove(backup, ignored); }
    return listInternal(root, catalog);
}
} // namespace

AssetResult listAssets(const std::filesystem::path& projectRoot) {
    Json catalog; return listInternal(projectRoot, catalog);
}

AssetResult importAsset(const std::filesystem::path& projectRoot, const std::filesystem::path& sourceFile) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(sourceFile, ec)) return failure("O arquivo de origem não existe ou não é um arquivo regular.");
    Json catalog;
    auto existing = listInternal(projectRoot, catalog);
    if (!existing) return existing;
    if (sourceFile.filename().empty()) return failure("O arquivo não tem nome válido.");
    auto relative = std::filesystem::path("Assets") / typeFor(sourceFile) / sourceFile.filename();
    auto candidate = projectRoot / relative;
    unsigned suffix = 2;
    while (std::filesystem::exists(candidate, ec)) {
        auto found = std::find_if(existing.assets.begin(), existing.assets.end(), [&](const AssetRecord& asset) { return asset.relativePath == relative; });
        if (found != existing.assets.end()) {
            std::string incomingError, storedError;
            const auto incomingFingerprint = fingerprint(sourceFile, incomingError);
            const auto storedFingerprint = fingerprint(projectRoot / found->relativePath, storedError);
            if (incomingError.empty() && storedError.empty() && incomingFingerprint == storedFingerprint) return existing;
        }
        relative = std::filesystem::path("Assets") / typeFor(sourceFile) /
                   (sourceFile.stem().string() + "_" + std::to_string(suffix++) + sourceFile.extension().string());
        candidate = projectRoot / relative;
    }
    return copyAsRecord(projectRoot, sourceFile, catalog, newId(), relative);
}

AssetResult reimportAsset(const std::filesystem::path& projectRoot, const std::string& assetId,
                          const std::filesystem::path& sourceFile) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(sourceFile, ec)) return failure("O arquivo de origem para reimportar não existe.");
    Json catalog;
    auto existing = listInternal(projectRoot, catalog);
    if (!existing) return existing;
    for (const auto& asset : existing.assets) if (asset.id == assetId) {
        if (typeFor(sourceFile) != asset.type) return failure("O tipo do arquivo de origem não corresponde ao asset selecionado; importe-o como um novo asset.");
        return copyAsRecord(projectRoot, sourceFile, catalog, asset.id, asset.relativePath);
    }
    return failure("O asset selecionado não existe no catálogo do projeto.");
}

} // namespace nova::project
