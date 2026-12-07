#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "engine/SceneMaterials.hpp"
#include "imgui.h"
#include "engine/SceneGraph.hpp"
#include "raymath.h"
#include "rlImGui.h"
#include "rlgl.h"
#include <algorithm>
#include <cstring>
namespace editor {
namespace {
struct MaterialPanelScope {
    explicit MaterialPanelScope(const char *name, bool border = false) {
        ImGui::BeginChild(name, {0, 0},
                          (border ? ImGuiChildFlags_Borders : 0) | ImGuiChildFlags_AutoResizeY |
                              ImGuiChildFlags_AlwaysAutoResize);
    }
    ~MaterialPanelScope() { ImGui::EndChild(); }
};
} // namespace
void EditorApp::captureMaterialPreview(Camera3D camera) {
    const int w = viewport_.texture.width, h = viewport_.texture.height;
    const auto center = *materialPreviewCenter_;
    materialPreviewObject_.clear();
    if (Vector3DotProduct(Vector3Subtract(center, camera.position),
                          Vector3Subtract(camera.target, camera.position)) <= 0) return;
    const auto screen = GetWorldToScreenEx(center, camera, w, h);
    if (!(screen.x >= 0 && screen.x < w && screen.y >= 0 && screen.y < h)) return;
    const int side = std::min({96, w, h});
    const int x = std::clamp(int(screen.x) - side / 2, 0, w - side);
    const int y = std::clamp(h - int(screen.y) - side / 2, 0, h - side);
    if (!materialPreview_.id) materialPreview_ = LoadRenderTexture(160, 160);
    if (!materialPreview_.id) return;
    rlDrawRenderBatchActive();
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, materialPreview_.id);
    constexpr int colorBufferBit = 0x4000; // GL_COLOR_BUFFER_BIT
    rlBlitFramebuffer(x, y, x + side, y + side, 0, 0, 160, 160, colorBufferBit);
    rlBindFramebuffer(RL_DRAW_FRAMEBUFFER, viewport_.id);
    materialPreviewObject_ = selection_.active();
}

bool EditorApp::materialProperties(engine::SceneObject &object) {
    if (object.asset.empty())
        return false;
    bool changed = false;
    MaterialPanelScope panel("MateriaisObjeto", true);
    if (!ImGui::CollapsingHeader("Materiais", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    const auto count = renderer_.materialSlots(object.asset);
    if (materialSlot_ < 0 || materialSlot_ >= count)
        materialSlot_ = 0;
    ImGui::TextUnformatted("Parte do modelo");
    ImGui::SetNextItemWidth(-1);
    const auto part = "Parte " + std::to_string(materialSlot_);
    if (ImGui::BeginCombo("##ParteMaterial", part.c_str())) {
        for (int n = 0; n < count; ++n)
            if (ImGui::Selectable(("Parte " + std::to_string(n)).c_str(), materialSlot_ == n))
                materialSlot_ = n;
        ImGui::EndCombo();
    }
    const auto *binding = engine::materialBinding(object, materialSlot_);
    const auto *material = binding ? document_.material(binding->material) : nullptr;
    const auto context = object.id + ":" + object.asset + ":" + std::to_string(materialSlot_) + ":" +
                         (material ? material->id : "");
    if (materialContext_ != context) {
        materialContext_ = context;
        editSharedMaterial_ = false;
        materialChannel_ = 0;
    }
    // Commands validate/load the candidate, then retain references held by inspector().
    const auto commit = [&](engine::SceneDocument next) {
        next.validate();
        const auto text = next.serialize(path_);
        document_.validate();
        try {
            if (text == document_.serialize(path_))
                return;
        } catch (const std::runtime_error &) {
            // Allow a valid, oversized edit to be repaired by a smaller candidate.
        }
        renderer_.load(next);
        const auto index = std::size_t(&object - document_.objects.data());
        document_.materials = std::move(next.materials);
        document_.prefabs = std::move(next.prefabs);
        document_.objects[index] = std::move(next.objects[index]);
        changed = true;
    };
    try {
        ImGui::TextUnformatted("Material da cena");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##MaterialRecurso", material ? material->name.c_str() : "Original do GLB")) {
            std::string assign;
            bool selected = ImGui::Selectable("Original do GLB", !material);
            for (const auto &m : document_.materials)
                if (ImGui::Selectable((m.name + "##" + m.id).c_str(), material && m.id == material->id)) {
                    assign = m.id;
                    selected = true;
                }
            ImGui::EndCombo();
            if (selected) {
                auto next = document_;
                engine::assignMaterial(next, object.id, materialSlot_, assign);
                commit(std::move(next));
                return changed;
            }
        }
        const bool create = ImGui::Button("Criar e atribuir material");
        bool duplicate = false;
        if (material)
            duplicate = ImGui::Button("Duplicar e atribuir");
        if (create || duplicate) {
            auto next = document_;
            engine::SceneMaterial resource;
            resource.id = engine::newSceneId();
            resource.name = duplicate ? material->name.substr(0, 110) + " (copia)"
                                      : "Material " + std::to_string(next.materials.size() + 1);
            if (duplicate)
                resource.values = engine::effectiveMaterial(document_, *binding);
            next.materials.push_back(resource);
            engine::assignMaterial(next, object.id, materialSlot_, resource.id);
            commit(std::move(next));
            return changed;
        }
        if (material && binding) {
            ImGui::Separator();
            {
                MaterialPanelScope scope("EscopoMaterial");
                ImGui::Checkbox("Editar recurso compartilhado", &editSharedMaterial_);
                if (editSharedMaterial_) {
                    int uses = 0;
                    for (const auto &o : document_.objects)
                        for (const auto &b : o.materials)
                            if (b.material == material->id && !b.overrideValues)
                                ++uses;
                    ImGui::TextWrapped("Recurso compartilhado: afeta %d parte(s) sem ajustes locais.", uses);
                    if (binding->overrideValues)
                        ImGui::TextWrapped("Este objeto tem ajustes locais com prioridade sobre o recurso.");
                } else
                    ImGui::TextWrapped("Ajustes somente neste objeto. Outras instancias permanecem iguais.");
                if (binding->overrideValues && ImGui::Button("Restaurar neste objeto")) {
                    auto next = document_;
                    engine::setMaterialOverride(next, object.id, materialSlot_, {});
                    commit(std::move(next));
                    return changed;
                }
            }
            auto values =
                editSharedMaterial_ ? material->values : engine::effectiveMaterial(document_, *binding);
            const auto original = values;
            char name[128]{};
            std::strncpy(name, material->name.c_str(), 127);
            bool edited = false;
            {
                MaterialPanelScope fields("ValoresMaterial");
                if (editSharedMaterial_) {
                    ImGui::SetNextItemWidth(-1);
                    edited |= ImGui::InputText("##NomeMaterial", name, sizeof(name));
                }
                float color[]{values.color.r / 255.f, values.color.g / 255.f, values.color.b / 255.f};
                if (ImGui::ColorEdit3("Cor-base", color)) {
                    values.color =
                        ColorFromNormalized({color[0], color[1], color[2], values.color.a / 255.f});
                    edited = true;
                }
                ImGui::TextUnformatted("Repeticao da textura (U/V)");
                ImGui::SetNextItemWidth(-1);
                edited |= numeric::drag<2>("##RepeticaoMaterial", &values.tiling.x, .05f, .01f, 256, "%.2f",
                                            ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetNextItemWidth(-1);
                edited |= numeric::SliderFloat("##Rugosidade", &values.roughness, .04f, 1, "Rugosidade %.2f");
                ImGui::SetNextItemWidth(-1);
                edited |= numeric::SliderFloat("##Metalicidade", &values.metallic, 0, 1, "Metalicidade %.2f");

            }
            if (edited && (!engine::sameMaterialValues(values, original) || material->name != name)) {
                if (editSharedMaterial_)
                    engine::editSharedMaterial(document_, material->id, values, name);
                else
                    engine::setMaterialOverride(document_, object.id, materialSlot_, values);
                changed = true;
                // Resource edits may have reallocated the catalogue.
                return changed;
            }
            {
            MaterialPanelScope previewControls("DetalheMaterial");
            if (!simulation_.active() && ImGui::TreeNode("Previa da superficie")) {
                if (ImGui::Button("Enquadrar objeto")) frameCamera(false);
                const auto *asset = document_.asset(object.asset);
                const auto &box = asset->bounds;
                materialPreviewCenter_ = Vector3Transform(Vector3Scale(Vector3Add(box.min, box.max), .5f),
                                                            engine::SceneGraph(document_).world(object.id));
                if (materialPreview_.id && materialPreviewObject_ == object.id)
                    rlImGuiImageRenderTexture(&materialPreview_);
                else
                    ImGui::TextDisabled("Enquadre o objeto para ver o detalhe.");
                ImGui::TreePop();
            }
            }
            {
            MaterialPanelScope channelControls("CanalMaterial");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##CanalTextura", engine::materialChannels[materialChannel_].label)) {
                for (int i = 0; i < 3; ++i)
                    if (ImGui::Selectable(engine::materialChannels[i].label, i == materialChannel_)) materialChannel_ = i;
                ImGui::EndCombo();
            }
            if (materialChannel_ == 1) ImGui::TextWrapped("Normal tangente (+Y / OpenGL).");
            if (materialChannel_ == 2) ImGui::TextWrapped("R: oclusao ambiente. G: rugosidade. B: metalicidade. G e B multiplicam os ajustes acima.");
            }
            auto &mapFile = values.*engine::materialChannels[materialChannel_].path;
            MaterialPanelScope texture("TexturaMaterial");
            ImGui::TextWrapped("Textura: %s", mapFile.empty()
                                                  ? "Sem textura"
                                                  : mapFile.filename().u8string().c_str());
            ImGui::TextDisabled("PNG: ate 4096 x 4096 e 16 MiB.");
            ImGui::BeginDisabled(!project_);
            const bool import = ImGui::Button("Importar textura PNG");
            ImGui::EndDisabled();
            if (!project_)
                ImGui::TextWrapped("Abra um projeto para importar texturas.");
            const bool remove = !mapFile.empty() && ImGui::Button("Remover textura");
            if (import || remove) {
                std::filesystem::path created;
                std::unique_ptr<FileLock> importLock;
                try {
                    if (import) {
                        const auto source = chooseFile(
                            false, project_->file.parent_path() / "Assets/Textures", FileKind::Texture);
                        if (source.empty())
                            return changed;
                        engine::validateTextureImage(source);
                        const auto hash = engine::modelFileHash(source);
                        const auto folder = project_->file.parent_path() / "Assets/Textures";
                        if (!engine::pathInside(folder, project_->file.parent_path()))
                            throw std::runtime_error("Pasta de texturas fora do projeto.");
                        std::filesystem::create_directories(folder);
                        importLock = std::make_unique<FileLock>(project_->file.parent_path() /
                                                                ".engine/texture-import.lock");
                        const auto target = folder / (hash + ".png");
                        if (std::filesystem::is_symlink(target))
                            throw std::runtime_error("Destino de textura e um link.");
                        if (!std::filesystem::exists(target)) {
                            created = target;
                            std::filesystem::copy_file(source, target);
                        }
                        engine::validateTextureImage(target);
                        if (engine::modelFileHash(target) != hash)
                            throw std::runtime_error("Textura mudou durante a importacao.");
                        mapFile = target;
                    } else
                        mapFile.clear();
                    auto next = document_;
                    if (editSharedMaterial_)
                        engine::editSharedMaterial(next, material->id, values, name);
                    else
                        engine::setMaterialOverride(next, object.id, materialSlot_, values);
                    commit(std::move(next));
                    browserRefresh_ = true;
                } catch (...) {
                    if (!created.empty()) {
                        std::error_code ignored;
                        std::filesystem::remove(created, ignored);
                    }
                    throw;
                }
            }
        }
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Materiais");
    }
    return changed;
}
} // namespace editor
