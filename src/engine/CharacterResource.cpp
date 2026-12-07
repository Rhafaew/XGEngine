#include "engine/CharacterResource.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/SceneDocument.hpp"
#include "raymath.h"
// Use the cgltf implementation compiled by the pinned raylib, with its matching header.
#include "cgltf.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <memory>
#include <set>
#include <stdexcept>
namespace engine {
namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
bool range(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}
std::string boneName(std::string s) {
    s = lower(s);
    const auto p = s.find_last_of(':');
    return p == s.npos ? s : s.substr(p + 1);
}
} // namespace
const char *characterStateName(int state) {
    static const char *names[]{"Repouso", "Caminhada",       "Corrida",
                               "Salto",   "Agachado parado", "Agachado andando"};
    return state >= 0 && state < characterStateCount ? names[state] : "Desconhecido";
}
void validateCharacterSettings(const CharacterSettings &s) {
    check(!s.model.empty() && s.model.is_absolute() && lower(s.model.extension().u8string()) == ".glb",
          "Personagem exige GLB com caminho resolvido.");
    check(range(s.height, 1.5f, 2.1f) && range(s.yaw, -180, 180) && range(s.groundOffset, -.2f, .2f) &&
              range(s.transition, .02f, 1) && range(s.walkSpeed, .1f, 10) && range(s.runSpeed, .1f, 16),
          "Configuracao do personagem fora dos limites.");
    check(range(s.jumpTakeoff, 0, 1) && s.jumpTakeoff < s.jumpApex && s.jumpApex < s.jumpLanding &&
              s.jumpLanding <= 1,
          "Marcadores do salto invalidos.");
    for (const auto &b : s.states)
        check(!b.clip.empty() && b.clip.size() < 32 && range(b.rate, .1f, 3),
              "Vinculo de animacao invalido.");
}
CharacterInfo inspectCharacter(const std::filesystem::path &file) {
    check(std::filesystem::is_regular_file(file) && std::filesystem::file_size(file) <= 32 * 1024 * 1024,
          "Personagem ausente ou maior que 32 MiB.");
    std::ifstream input(file, std::ios::binary);
    std::vector<unsigned char> bytes(std::filesystem::file_size(file));
    input.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
    check(bool(input), "Falha ao ler personagem.");
    cgltf_options options{};
    cgltf_data *raw = nullptr;
    const auto result = cgltf_parse(&options, bytes.data(), bytes.size(), &raw);
    std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, cgltf_free);
    check(result == cgltf_result_success && raw && raw->file_type == cgltf_file_type_glb,
          "Personagem deve ser GLB 2.0 valido.");
    check(raw->buffers_count == 1 && raw->buffers[0].uri == nullptr && raw->bin &&
              raw->buffers[0].size <= raw->bin_size,
          "GLB deve conter todos os buffers embutidos.");
    check(raw->extensions_required_count == 0,
          "Exporte sem extensoes obrigatorias, compressao ou quantizacao.");
    check(raw->skins_count == 1 && raw->skins[0].joints_count >= 8 && raw->skins[0].joints_count <= 128 &&
              raw->nodes_count <= 512,
          "Use um esqueleto humanoide com 8 a 128 ossos.");
    check(raw->animations_count >= 1 && raw->animations_count <= 24, "Inclua de 1 a 24 clipes no mesmo GLB.");
    check(raw->meshes_count >= 1 && raw->meshes_count <= 16 && raw->materials_count <= 16 &&
              raw->images_count <= 8,
          "Personagem excede limite de partes ou materiais.");
    for (cgltf_size i = 0; i < raw->images_count; ++i)
        check(raw->images[i].buffer_view && raw->images[i].uri == nullptr && raw->images[i].mime_type &&
                  std::string(raw->images[i].mime_type) == "image/png",
              "Imagens do personagem devem ser PNG embutidas.");
    check(cgltf_load_buffers(&options, raw, file.u8string().c_str()) == cgltf_result_success &&
              cgltf_validate(raw) == cgltf_result_success,
          "Buffers ou indices do GLB invalidos.");
    std::size_t textureBytes = 0;
    for (cgltf_size n = 0; n < raw->images_count; ++n) {
        const auto *view = raw->images[n].buffer_view;
        const auto *p = cgltf_buffer_view_data(view);
        check(p && view->size >= 24 && view->size <= 16 * 1024 * 1024,
              "PNG embutido ausente ou maior que 16 MiB.");
        const unsigned char signature[]{137, 80, 78, 71, 13, 10, 26, 10};
        check(std::equal(std::begin(signature), std::end(signature), p) && p[12] == 'I' && p[13] == 'H' &&
                  p[14] == 'D' && p[15] == 'R',
              "Cabecalho PNG embutido invalido.");
        const auto dimension = [&](int i) {
            return (unsigned(p[i]) << 24) | (unsigned(p[i + 1]) << 16) | (unsigned(p[i + 2]) << 8) |
                   unsigned(p[i + 3]);
        };
        check(dimension(16) > 0 && dimension(16) <= 4096 && dimension(20) > 0 && dimension(20) <= 4096,
              "PNG embutido excede 4096 pixels por dimensao.");
        textureBytes += std::size_t(dimension(16)) * dimension(20) * 4;
        check(textureBytes <= 128 * 1024 * 1024, "Texturas do personagem excedem 128 MiB descomprimidos.");
        auto image = LoadImageFromMemory(".png", p, int(view->size));
        const bool valid = IsImageValid(image);
        UnloadImage(image);
        check(valid, "PNG embutido nao pode ser decodificado.");
    }
    CharacterInfo info;
    const auto &skin = raw->skins[0];
    std::set<std::string> names;
    for (cgltf_size i = 0; i < skin.joints_count; ++i) {
        const auto *node = skin.joints[i];
        check(node->name && std::string(node->name).size() < 32 && names.insert(node->name).second,
              "Ossos precisam de nomes unicos com ate 31 bytes.");
        check(!node->has_matrix, "Aplique matrizes dos ossos como TRS antes de exportar.");
        for (int axis = 0; axis < 3; ++axis)
            check(std::isfinite(node->translation[axis]) && std::abs(node->scale[axis] - 1) < .001f,
                  "Aplique escala dos ossos e use posicoes finitas.");
        check(std::abs(QuaternionLength(
                           {node->rotation[0], node->rotation[1], node->rotation[2], node->rotation[3]}) -
                       1) < .01f,
              "Orientacao de repouso invalida.");
        info.bones.emplace_back(node->name);
        int parent = -1;
        const auto *n = node->parent;
        for (int depth = 0; n; n = n->parent) {
            check(++depth <= 128, "Hierarquia do personagem invalida.");
            for (cgltf_size k = 0; k < skin.joints_count; ++k)
                if (skin.joints[k] == n) {
                    parent = int(k);
                    break;
                }
            if (parent >= 0)
                break;
        }
        info.parents.push_back(parent);
        const auto name = boneName(node->name);
        if (name == "hips") {
            check(info.hips < 0, "Mapeamento Hips ambiguo.");
            info.hips = int(i);
        }
        if (name == "head") {
            check(info.head < 0, "Mapeamento Head ambiguo.");
            info.head = int(i);
        }
        const char *legNames[2][3]{{"rightupleg", "rightleg", "rightfoot"},
                                   {"leftupleg", "leftleg", "leftfoot"}};
        for (int side = 0; side < 2; ++side)
            for (int joint = 0; joint < 3; ++joint)
                if (name == legNames[side][joint]) {
                    check(info.leg[side][joint] < 0, "Mapeamento de perna ambiguo.");
                    info.leg[side][joint] = int(i);
                }
    }
    check(info.hips >= 0 && info.head >= 0, "Use nomes humanoides Mixamo: Hips e Head.");
    for (int side = 0; side < 2; ++side)
        for (int joint = 0; joint < 3; ++joint)
            check(info.leg[side][joint] >= 0, "Faltam ossos Mixamo UpLeg/Leg/Foot de cada lado.");
    const auto descendant = [&](int child, int parent) {
        for (int n = 0; child >= 0 && n < 128; ++n) {
            if (child == parent)
                return true;
            child = info.parents[child];
        }
        return false;
    };
    check(descendant(info.head, info.hips), "Head deve descender de Hips.");
    for (int side = 0; side < 2; ++side)
        check(descendant(info.leg[side][0], info.hips) && descendant(info.leg[side][1], info.leg[side][0]) &&
                  descendant(info.leg[side][2], info.leg[side][1]),
              "Hierarquia de perna incompativel.");
    for (cgltf_size n = 0; n < raw->nodes_count; ++n)
        if (raw->nodes[n].mesh)
            check(raw->nodes[n].skin == &raw->skins[0], "Todas as malhas precisam usar o mesmo esqueleto.");
    int parts = 0;
    for (cgltf_size m = 0; m < raw->meshes_count; ++m)
        for (cgltf_size p = 0; p < raw->meshes[m].primitives_count; ++p) {
            check(++parts <= 16, "Limite de 16 partes de malha por personagem.");
            const auto &primitive = raw->meshes[m].primitives[p];
            check(primitive.type == cgltf_primitive_type_triangles && primitive.targets_count == 0 &&
                      !primitive.has_draco_mesh_compression,
                  "Use triangulos sem morph targets ou compressao.");
            const cgltf_accessor *position = nullptr, *normal = nullptr, *weights = nullptr,
                                 *joints = nullptr;
            for (cgltf_size a = 0; a < primitive.attributes_count; ++a) {
                const auto &attr = primitive.attributes[a];
                if (attr.type == cgltf_attribute_type_position)
                    position = attr.data;
                if (attr.type == cgltf_attribute_type_normal)
                    normal = attr.data;
                if (attr.type == cgltf_attribute_type_weights && attr.index == 0)
                    weights = attr.data;
                if (attr.type == cgltf_attribute_type_joints && attr.index == 0)
                    joints = attr.data;
            }
            check(position && normal && weights && joints && position->count <= 65535 &&
                      position->count == normal->count && position->count == weights->count &&
                      position->count == joints->count,
                  "Malha exige posicoes, normais e quatro pesos/ossos por vertice; ate 65535 vertices por "
                  "parte.");
            check(weights->type == cgltf_type_vec4 && joints->type == cgltf_type_vec4,
                  "Use quatro influencias por vertice.");
            for (cgltf_size v = 0; v < position->count; ++v) {
                float pos[3]{}, nrm[3]{}, w[4]{}, j[4]{};
                check(cgltf_accessor_read_float(position, v, pos, 3) &&
                          cgltf_accessor_read_float(normal, v, nrm, 3) &&
                          cgltf_accessor_read_float(weights, v, w, 4) &&
                          cgltf_accessor_read_float(joints, v, j, 4),
                      "Dados de vertice invalidos.");
                float sum = 0;
                for (int k = 0; k < 3; ++k)
                    check(std::isfinite(pos[k]) && std::abs(pos[k]) < 10000 && std::isfinite(nrm[k]),
                          "Posicao/normal invalida.");
                for (int k = 0; k < 4; ++k) {
                    check(range(w[k], 0, 1) && range(j[k], 0, float(skin.joints_count - 1)) &&
                              std::floor(j[k]) == j[k],
                          "Pesos ou indices de osso invalidos.");
                    sum += w[k];
                }
                check(std::abs(sum - 1) < .02f, "Normalize os pesos dos vertices antes de exportar.");
            }
            info.vertices += int(position->count);
            info.triangles += int(primitive.indices ? primitive.indices->count / 3 : position->count / 3);
        }
    check(info.vertices > 0 && info.vertices <= 100000 && info.triangles <= 150000,
          "Limite de 100 mil vertices e 150 mil triangulos por personagem.");
    names.clear();
    double bakedBytes = 0;
    for (cgltf_size a = 0; a < raw->animations_count; ++a) {
        const auto &clip = raw->animations[a];
        check(clip.name && std::string(clip.name).size() < 32 && std::string(clip.name).size() > 0 &&
                  names.insert(clip.name).second,
              "Clipes precisam de nomes unicos com ate 31 bytes.");
        float duration = 0;
        for (cgltf_size c = 0; c < clip.channels_count; ++c) {
            const auto &ch = clip.channels[c];
            const auto &sampler = *ch.sampler;
            check(std::find(skin.joints, skin.joints + skin.joints_count, ch.target_node) !=
                      skin.joints + skin.joints_count,
                  "Asse canais de animacao nos ossos; objetos externos animados nao sao suportados.");
            check(ch.target_path != cgltf_animation_path_type_weights &&
                      (sampler.interpolation == cgltf_interpolation_type_linear ||
                       sampler.interpolation == cgltf_interpolation_type_step),
                  "Asse animacoes TRS em LINEAR/STEP no Blender.");
            check(sampler.input->count >= 2 && sampler.input->count <= 7201,
                  "Clip precisa de 2 a 7201 amostras por canal.");
            check(sampler.input->type == cgltf_type_scalar &&
                      sampler.input->component_type == cgltf_component_type_r_32f &&
                      sampler.output->count == sampler.input->count,
                  "Canal de animacao precisa de tempos e poses correspondentes.");
            float prev = -1;
            for (cgltf_size t = 0; t < sampler.input->count; ++t) {
                float time = 0;
                check(cgltf_accessor_read_float(sampler.input, t, &time, 1) && range(time, 0, 120) &&
                          time > prev,
                      "Tempos do clip invalidos.");
                prev = time;
            }
            duration = std::max(duration, prev);
            float values[4]{};
            const int size = ch.target_path == cgltf_animation_path_type_rotation ? 4 : 3;
            for (cgltf_size k = 0; k < sampler.output->count; ++k) {
                check(cgltf_accessor_read_float(sampler.output, k, values, size),
                      "Canal de animacao invalido.");
                for (int j = 0; j < size; ++j)
                    check(std::isfinite(values[j]) && std::abs(values[j]) < 10000,
                          "Animacao contem NaN ou valores excessivos.");
                if (ch.target_path == cgltf_animation_path_type_scale)
                    for (int j = 0; j < 3; ++j)
                        check(std::abs(values[j] - 1) < .001f, "Asse escala constante unitária nos ossos.");
                if (size == 4)
                    check(std::abs(QuaternionLength({values[0], values[1], values[2], values[3]}) - 1) < .01f,
                          "Rotacao de osso invalida.");
            }
        }
        check(duration > 0, "Clip vazio.");
        bakedBytes += (std::floor(duration * 60) + 1) * skin.joints_count * sizeof(Transform);
        info.clips.push_back({clip.name, duration});
    }
    check(bakedBytes <= 64 * 1024 * 1024, "Clipes reamostrados excedem 64 MiB; reduza duracao/quantidade.");
    return info;
}
void validateCharacterBindings(const CharacterSettings &s, const CharacterInfo &info) {
    validateCharacterSettings(s);
    for (const auto &b : s.states)
        check(std::any_of(info.clips.begin(), info.clips.end(),
                          [&](const auto &c) { return c.name == b.clip; }),
              "Clip configurado nao existe no personagem.");
}
CharacterSettings defaultCharacterSettings(const std::filesystem::path &file, const CharacterInfo &info) {
    CharacterSettings s;
    s.model = std::filesystem::absolute(file);
    const char *hints[]{"idle", "walk", "run", "jump", "crouchidle", "walk"};
    for (int n = 0; n < characterStateCount; ++n) {
        s.states[n].clip = info.clips.front().name;
        for (const auto &c : info.clips)
            if (lower(c.name).find(hints[n]) != std::string::npos) {
                s.states[n].clip = c.name;
                break;
            }
    }
    return s;
}
void copyCharacterResource(CharacterSettings &s, const std::filesystem::path &folder) {
    validateCharacterBindings(s, inspectCharacter(s.model));
    std::filesystem::create_directories(folder);
    const auto target = folder / (newSceneId() + ".character.glb");
    std::filesystem::copy_file(s.model, target);
    s.model = std::filesystem::absolute(target);
}
} // namespace engine
