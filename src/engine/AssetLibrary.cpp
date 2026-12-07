#include "engine/DocumentJson.hpp"
#include "engine/JsonNumbers.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/ContentHash.hpp"
#include "engine/ProjectDocument.hpp"
#include "raymath.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#endif
namespace engine {
namespace fs = std::filesystem;
namespace {
using Json = nlohmann::json;
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
std::vector<unsigned char> readModel(const fs::path &file) {
    check(fs::is_regular_file(file) && fs::file_size(file) > 0 && fs::file_size(file) <= 64 * 1024 * 1024,
          "Modelo ausente, vazio ou maior que 64 MB.");
    std::vector<unsigned char> bytes(std::size_t(fs::file_size(file)));
    std::ifstream in(file, std::ios::binary);
    in.read(reinterpret_cast<char *>(bytes.data()), std::streamsize(bytes.size()));
    check(bool(in) && in.peek() == std::char_traits<char>::eof(), "Falha ao ler o modelo; tente novamente.");
    return bytes;
}
std::string hashBytes(const std::vector<unsigned char> &bytes) {
    const auto hash = sha256Words(bytes.data(), int(bytes.size()));
    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (int i = 0; i < 8; ++i)
        out << std::setw(8) << hash[i];
    return out.str();
}
void publish(const fs::path &staged, const fs::path &target, bool replace) {
#ifdef _WIN32
    check(MoveFileExW(staged.c_str(), target.c_str(),
                      MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)) != 0,
          "Nao foi possivel gravar a biblioteca. Verifique as permissoes.");
#else
    if (replace)
        fs::rename(staged, target);
    else {
        fs::create_hard_link(staged, target);
        fs::remove(staged);
    }
#endif
}
std::string filenameStem(std::string name) {
    for (auto &c : name)
        if (static_cast<unsigned char>(c) < 32 || std::string("<>:\"/\\|?*.").find(c) != std::string::npos)
            c = '_';
    if (name.size() > 48) {
        std::size_t length = 48;
        while (length && (static_cast<unsigned char>(name[length]) & 0xc0) == 0x80)
            --length;
        name.resize(length);
    }
    return name.empty() ? "Modelo" : name;
}
} // namespace
std::string modelFileHash(const fs::path &file) { return hashBytes(readModel(file)); }
AssetLibrary AssetLibrary::open(const fs::path &projectRoot) {
    AssetLibrary library;
    library.root_ = fs::absolute(projectRoot).lexically_normal();
    check(fs::is_directory(library.root_), "Abra um projeto valido para importar modelos.");
    check(pathInside(library.manifest(), library.root_) && !fs::is_symlink(library.manifest()),
          "O registro da biblioteca precisa permanecer dentro do projeto.");
    if (!fs::exists(library.manifest()))
        return library;
    check(fs::file_size(library.manifest()) <= 16 * 1024 * 1024, "Registro da biblioteca muito grande.");
    const auto json=readDocumentJson(library.manifest(),16*1024*1024);
    check(json.at("type") == "first-engine-asset-library" && jsonInteger(json.at("version"),1,1,"Versao da biblioteca invalida.")==1 &&
              json.at("models").is_array() && json.at("models").size() <= 10000,
          "Biblioteca ou versao invalida.");
    for (const auto &item : json.at("models")) {
        LibraryModel model;
        model.id = item.at("id");
        model.name = item.at("name");
        model.hash = item.at("sha256");
        model.bytes = std::uintmax_t(jsonInteger(item.at("bytes"),20,64*1024*1024,"Tamanho de recurso invalido."));
        const auto relative = fs::u8path(item.at("file").get<std::string>());
        check(!relative.is_absolute(), "Caminho de recurso precisa ser relativo ao projeto.");
        model.file = fs::absolute(library.root_ / relative).lexically_normal();
        const auto &lo = item.at("min"), &hi = item.at("max");
        check(lo.is_array() && hi.is_array() && lo.size() == 3 && hi.size() == 3,
              "Limites de modelo invalidos.");
        model.bounds = {{lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}};
        library.models_.push_back(std::move(model));
    }
    library.validate();
    return library;
}
void AssetLibrary::validate() const {
    check(models_.size() <= 10000, "Biblioteca excede dez mil modelos.");
    std::set<std::string> ids, hashes, files;
    for (const auto &model : models_) {
        check(model.hash.size() == 64 &&
                  std::all_of(model.hash.begin(), model.hash.end(),
                              [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }) &&
                  model.id == "model-" + model.hash && ids.insert(model.id).second &&
                  hashes.insert(model.hash).second,
              "Identificador ou assinatura de recurso invalido/duplicado.");
        check(!model.name.empty() && model.name.size() < 512 && model.bytes >= 20 &&
                  model.bytes <= 64 * 1024 * 1024 && pathInside(model.file, root_) &&
                  pathInside(model.file, root_ / "Assets/Models") &&
                  files.insert(model.file.generic_u8string()).second,
              "Registro de modelo invalido ou fora da pasta de modelos.");
        SceneDocument probe;
        probe.assets.push_back({model.id, model.file, model.bounds});
        probe.validate();
    }
}
void AssetLibrary::save() const {
    validate();
    check(pathInside(manifest(), root_) && !fs::is_symlink(manifest()), "Registro fora do projeto.");
    fs::create_directories(manifest().parent_path());
    const auto staged = manifest().parent_path() / fs::u8path(".library-" + newSceneId() + ".tmp");
    Json models = Json::array();
    for (const auto &model : models_)
        models.push_back({{"id", model.id},
                          {"name", model.name},
                          {"sha256", model.hash},
                          {"bytes", model.bytes},
                          {"file", model.file.lexically_relative(root_).generic_u8string()},
                          {"min", {model.bounds.min.x, model.bounds.min.y, model.bounds.min.z}},
                          {"max", {model.bounds.max.x, model.bounds.max.y, model.bounds.max.z}}});
    const auto contents =
        Json{{"type", "first-engine-asset-library"}, {"version", 1}, {"models", models}}.dump(2) + '\n';
    check(contents.size() <= 16 * 1024 * 1024, "Registro da biblioteca muito grande.");
    try {
        std::ofstream out(staged, std::ios::binary);
        out << contents;
        out.close();
        check(bool(out), "Falha ao escrever o registro da biblioteca.");
        publish(staged, manifest(), true);
    } catch (...) {
        std::error_code ignored;
        fs::remove(staged, ignored);
        throw;
    }
}
const LibraryModel *AssetLibrary::findFile(const fs::path &file) const {
    const auto resolved = fs::weakly_canonical(fs::absolute(file));
    for (const auto &model : models_)
        if (fs::weakly_canonical(model.file) == resolved)
            return &model;
    return nullptr;
}
ModelImport AssetLibrary::importModel(const fs::path &source,
                                      const std::function<BoundingBox(const fs::path &)> &inspect,
                                      const std::string &restoreId) {
    *this = AssetLibrary::open(root_); // Pick up imports performed since this instance was opened.
    auto extension = source.extension().u8string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    check(extension == ".glb", "Importe um modelo GLB estatico com recursos embutidos.");
    const auto bytes = readModel(source);
    const auto hash = hashBytes(bytes);
    const auto existing =
        std::find_if(models_.begin(), models_.end(), [&](const auto &m) { return m.hash == hash; });
    if (!restoreId.empty())
        check(existing != models_.end() && existing->id == restoreId,
              "Conflito: o arquivo nao corresponde ao modelo que seria restaurado.");
    if (existing != models_.end() && fs::exists(existing->file)) {
        check(modelFileHash(existing->file) == hash,
              "O modelo registrado foi alterado no disco. Restaure o arquivo original antes de reutilizar.");
        return {*existing, true, false};
    }
    const auto folder = root_ / "Assets/Models";
    check(pathInside(folder, root_), "Pasta de modelos fora do projeto.");
    fs::create_directories(folder);
    const auto staged = folder / fs::u8path(".import-" + newSceneId() + ".glb");
    fs::path published;
    try {
        std::ofstream out(staged, std::ios::binary);
        out.write(reinterpret_cast<const char *>(bytes.data()), std::streamsize(bytes.size()));
        out.close();
        check(bool(out), "Falha ao copiar o modelo para o projeto.");
        validateStaticGlb(staged);
        const auto bounds = inspect(staged);
        if (existing != models_.end()) {
            check(Vector3Distance(bounds.min, existing->bounds.min) < .005f &&
                      Vector3Distance(bounds.max, existing->bounds.max) < .005f,
                  "Os limites do modelo nao correspondem ao registro anterior.");
            publish(staged, existing->file, false);
            return {*existing, true, true};
        }
        LibraryModel model;
        model.hash = hash;
        model.id = "model-" + hash;
        model.name = source.stem().u8string();
        model.bounds = bounds;
        model.bytes = bytes.size();
        const auto stem = filenameStem(model.name) + "-" + hash.substr(0, 12);
        model.file = folder / fs::u8path(stem + ".glb");
        for (unsigned suffix = 2; fs::exists(model.file); ++suffix) {
            check(suffix < 100000, "Nao foi possivel escolher um nome livre para o modelo.");
            model.file = folder / fs::u8path(stem + "-" + std::to_string(suffix) + ".glb");
        }
        models_.push_back(model);
        try {
            validate();
            publish(staged, model.file, false);
            published = model.file;
            save();
        } catch (...) {
            models_.pop_back();
            throw;
        }
        return {model, false, false};
    } catch (...) {
        std::error_code ignored;
        fs::remove(staged, ignored);
        if (!published.empty())
            fs::remove(published, ignored);
        throw;
    }
}
std::string addLibraryModel(SceneDocument &scene, const LibraryModel &model) {
    auto candidate = scene;
    if (const auto *asset = candidate.asset(model.id)) {
        check(modelFileHash(asset->file) == model.hash,
              "O recurso da cena foi alterado e nao corresponde ao modelo da biblioteca.");
    } else
        candidate.assets.push_back({model.id, model.file, model.bounds});
    SceneObject object;
    object.id = newSceneId();
    object.name = model.name;
    object.asset = model.id;
    object.local = true;
    object.position = {0, -model.bounds.min.y, 0};
    candidate.objects.push_back(object);
    candidate.validate();
    scene = std::move(candidate);
    return object.id;
}
} // namespace engine
