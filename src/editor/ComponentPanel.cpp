#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/Prefab.hpp"
#include "editor/ComponentCommands.hpp"
#include "imgui.h"
#include "raymath.h"
namespace editor {
bool EditorApp::componentProperties(engine::SceneObject &object) {
    bool changed = false;
    ImGui::BeginChild("ComponentesObjeto", {0, 0},
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysAutoResize);
    if (!ImGui::CollapsingHeader("Componentes", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::EndChild();
        return false;
    }
    ImGui::TextWrapped("Transformacao obrigatoria. Modelo, colisao, fisica, luz e som "
                       "sao opcionais.");
    const auto action = [&](engine::ComponentType type, bool add) {
        try {
            if (add)
                addEditorComponent(document_, object.id, type);
            else
                engine::removeComponent(document_, object.id, type);
            changed = true;
            notify(add ? "Componente adicionado." : "Componente removido.", MessageLevel::Info,
                   "Componentes");
        } catch (const std::exception &e) {
            notify(e.what(), MessageLevel::Error, "Componentes");
        }
    };
    ImGui::TextUnformatted("Adicionar componente");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##AdicionarComponente", "Escolher...", ImGuiComboFlags_HeightLarge)) {
        const auto *prefab = engine::prefabFor(document_, object.id);
        const bool linkedRoot = prefab && prefab->root == object.id;
        for (const auto &entry : engine::componentCatalog()) {
            const auto reason=componentAddRestriction(document_,object,entry.type,linkedRoot);
            ImGui::BeginDisabled(reason!=nullptr);
            if (ImGui::Selectable(entry.name, false))
                action(entry.type, true);
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s",
                                  reason ? reason : "Adicionar uma unica instancia desse componente.");
        }
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Visualizar colisoes", &showBounds_);
    if (!object.asset.empty()) {
        ImGui::BeginChild("ModeloObjeto", {0, 0},
                          ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
        ImGui::SeparatorText("Modelo");
        if (ImGui::Checkbox("Modelo ativo", &object.modelEnabled)) {
            object.assetOverride = true;
            changed = true;
        }
        const auto *current = document_.asset(object.asset);
        ImGui::TextDisabled("Recurso da cena");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##RecursoModelo",
                              current ? current->file.filename().u8string().c_str() : "Ausente")) {
            for (const auto &asset : document_.assets) {
                const auto label = asset.file.filename().u8string() + "##" + asset.id;
                if (ImGui::Selectable(label.c_str(), asset.id == object.asset)) {
                    object.asset = asset.id;
                    object.materialOverride |= !object.materials.empty();
                    object.materials.clear();
                    object.assetOverride = true;
                    changed = true;
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", asset.file.u8string().c_str());
            }
            ImGui::EndCombo();
        }
        ImGui::TextWrapped("Desativar oculta a malha tambem no jogo. A colisao e independente.");
        if (ImGui::Button("Remover Modelo"))
            action(engine::ComponentType::Model, false);
        ImGui::EndChild();
    }
    if (object.collision) {
        ImGui::BeginChild("CaixaObjeto", {0, 0},
                          ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
        ImGui::SeparatorText("Colisao estatica");
        auto &box = object.boxCollider;
        bool boxChanged = ImGui::Checkbox("Colisao ativa", &box.enabled);
        ImGui::TextUnformatted("Forma da colisao");
        ImGui::SetNextItemWidth(-1);
        const char *shapes[]{"Caixa alinhada (legado)", "Caixa orientada", "Malha estatica (triangulos)"};
        int shape = int(box.shape);
        if (ImGui::BeginCombo("##FormaColisao", shapes[shape])) {
            for (int i = 0; i < 3; ++i) {
                ImGui::BeginDisabled(i == 2 && object.asset.empty());
                ImGui::BeginDisabled(object.rigidBody && i != 1);
                if (ImGui::Selectable(shapes[i], shape == i)) {
                    box.shape = engine::ColliderShape(i);
                    if (i == 2)
                        box.fitModel = true;
                    boxChanged = true;
                }
                ImGui::EndDisabled();
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        ImGui::BeginDisabled(object.asset.empty() || box.shape == engine::ColliderShape::StaticMesh);
        if (ImGui::Checkbox("Ajustar ao modelo", &box.fitModel)) {
            if (!box.fitModel) {
                const auto *asset = document_.asset(object.asset);
                if (asset) {
                    box.center = Vector3Scale(Vector3Add(asset->bounds.min, asset->bounds.max), .5f);
                    box.size = Vector3Subtract(asset->bounds.max, asset->bounds.min);
                    box.size = Vector3Max(box.size, {.001f, .001f, .001f});
                }
            }
            boxChanged = true;
        }
        ImGui::EndDisabled();
        ImGui::BeginDisabled(box.fitModel);
        ImGui::TextDisabled("Centro local (m)");
        ImGui::SetNextItemWidth(-1);
        boxChanged |= numeric::drag<3>("##CentroCaixa", &box.center.x, .02f);
        ImGui::TextDisabled("Dimensoes locais (m)");
        ImGui::SetNextItemWidth(-1);
        boxChanged |= numeric::drag<3>("##DimensoesCaixa", &box.size.x, .02f, .001f, 1000, "%.3f",
                                        ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        if (boxChanged) {
            object.collisionOverride = true;
            changed = true;
        }
        ImGui::TextWrapped(box.shape == engine::ColliderShape::StaticMesh
                               ? "Superficie real do modelo, inclusive rampas e curvas. Corpo "
                                 "estatico; limite de 250 mil triangulos por recurso e 1 milhao "
                                 "por cena."
                           : box.shape == engine::ColliderShape::OrientedBox
                               ? "A caixa acompanha rotacao e escala do objeto e dos pais. "
                                 "Ajustar ao modelo usa seus limites, sem copiar curvas."
                               : "Compatibilidade: caixa ampliada e alinhada ao mundo. Escolha "
                                 "Caixa orientada ou Malha estatica para contato mais preciso.");
        if (ImGui::Button("Remover Colisao"))
            action(engine::ComponentType::BoxCollider, false);
        ImGui::EndChild();
    }
    changed |= physicsProperties(object);
    if (object.pointLight) {
        ImGui::BeginChild("LuzPontualObjeto", {0, 0},
                          ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
        ImGui::SeparatorText("Luz pontual");
        auto &l = *object.pointLight;
        bool edited = ImGui::Checkbox("Luz ativa", &l.enabled);
        float rgb[]{l.color.r / 255.f, l.color.g / 255.f, l.color.b / 255.f};
        if (ImGui::ColorEdit3("Cor da luz", rgb, ImGuiColorEditFlags_NoInputs)) {
            l.color = ColorFromNormalized({rgb[0], rgb[1], rgb[2], 1});
            edited = true;
        }
        ImGui::SetNextItemWidth(-1);
        edited |= numeric::SliderFloat("##IntensidadePontual", &l.intensity, 0, 16, "Intensidade %.2f");
        ImGui::SetNextItemWidth(-1);
        edited |= numeric::drag("##AlcancePontual", &l.range, .1f, .1f, 100, "Alcance %.1f m",
                                   ImGuiSliderFlags_AlwaysClamp);
        if (edited) {
            object.lightOverride = true;
            changed = true;
        }
        ImGui::TextWrapped("Centro na origem do objeto. Alcance em metros, "
                           "independente da escala. Sem "
                           "sombra propria; limite de 16 por cena.");
        if (ImGui::Button("Remover Luz pontual"))
            action(engine::ComponentType::PointLight, false);
        ImGui::EndChild();
    }
    changed |= audioSourceProperties(object);
    changed |= behaviorProperties(object);
    changed |= entryProperties(object);
    changed |= collectibleProperties(object);
    ImGui::TextWrapped("Ajustes e remocoes locais sao preservados ao reimportar. "
                       "Testar nao altera estes dados.");
    ImGui::EndChild();
    return changed;
}
} // namespace editor
