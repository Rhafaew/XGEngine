#pragma once
#include "raylib.h"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
namespace character_fixture {
// Test-only GLB variant: same real skin/clips, a different material with an embedded PNG.
inline void textured(const std::filesystem::path &source, const std::filesystem::path &target,
                     Color color = RED) {
    std::ifstream in(source, std::ios::binary);
    const std::string original{std::istreambuf_iterator<char>(in), {}};
    unsigned jsonSize = 0, binSize = 0;
    std::memcpy(&jsonSize, original.data() + 12, 4);
    std::memcpy(&binSize, original.data() + 20 + jsonSize, 4);
    auto doc = nlohmann::json::parse(original.substr(20, jsonSize));
    auto binary = original.substr(28 + jsonSize, binSize);
    auto image = GenImageColor(4, 4, color);
    int pngSize = 0;
    auto png = ExportImageToMemory(image, ".png", &pngSize);
    UnloadImage(image);
    if (!png || pngSize <= 0)
        throw std::runtime_error("PNG de teste nao gerado.");
    const auto view = doc["bufferViews"].size();
    doc["bufferViews"].push_back({{"buffer", 0}, {"byteOffset", binary.size()}, {"byteLength", pngSize}});
    binary.append(reinterpret_cast<const char *>(png), pngSize);
    MemFree(png);
    binary.append((4 - binary.size() % 4) % 4, '\0');
    doc["buffers"][0]["byteLength"] = binary.size();
    doc["images"] = {{{"bufferView", view}, {"mimeType", "image/png"}}};
    doc["textures"] = {{{"source", 0}}};
    for (auto &m : doc["materials"])
        m["pbrMetallicRoughness"]["baseColorTexture"] = {{"index", 0}};
    auto text = doc.dump();
    text.append((4 - text.size() % 4) % 4, ' ');
    std::string out;
    const auto put = [&](unsigned value) { out.append(reinterpret_cast<const char *>(&value), 4); };
    put(0x46546c67);
    put(2);
    put(unsigned(28 + text.size() + binary.size()));
    put(unsigned(text.size()));
    put(0x4e4f534a);
    out += text;
    put(unsigned(binary.size()));
    put(0x004e4942);
    out += binary;
    std::ofstream file(target, std::ios::binary);
    file << out;
    if (!file)
        throw std::runtime_error("GLB de teste nao gravado.");
}
} // namespace character_fixture
