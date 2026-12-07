#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneComponents.hpp"
#include "imgui.h"
namespace editor {
bool EditorApp::physicsProperties(engine::SceneObject &object) {
    bool changed = false;
    if (object.collision) {
        ImGui::BeginChild("FiltroColisaoObjeto", {0, 0},
                          ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
        ImGui::SeparatorText("Gatilhos e camadas");
        auto &c = object.boxCollider;
        ImGui::BeginDisabled(object.rigidBody.has_value() || c.shape == engine::ColliderShape::StaticMesh);
        bool edited = ImGui::Checkbox("Area de deteccao (gatilho)", &c.sensor);
        if (edited) {
            if (c.sensor && c.filter.layer == 0 && c.filter.mask == 255)
                c.filter = {3, 6};
            else if (!c.sensor && c.filter.layer == 3 && c.filter.mask == 6)
                c.filter = {0, 255};
        }
        ImGui::EndDisabled();
        if (c.sensor)
            ImGui::TextWrapped("Registra entrada e saida, sem bloquear movimento. Use F3 durante o teste "
                               "para ver os eventos.");
        else
            ImGui::TextWrapped(
                "Gatilhos exigem caixa sem Corpo fisico. A forma solida permanece no painel acima.");
        ImGui::TextUnformatted("Camada do objeto");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##CamadaColisao", engine::collisionLayerName(c.filter.layer))) {
            for (int i = 0; i < 8; ++i)
                if (ImGui::Selectable(engine::collisionLayerName(i), c.filter.layer == i)) {
                    c.filter.layer = i;
                    edited = true;
                }
            ImGui::EndCombo();
        }
        ImGui::TextUnformatted("Interage com (mascara)");
        ImGui::SetNextItemWidth(-1);
        const char *mask = c.filter.mask == 255 ? "Todas as camadas"
                           : c.filter.mask == 0 ? "Nenhuma camada"
                                                : "Camadas selecionadas";
        if (ImGui::BeginCombo("##MascaraColisao", mask)) {
            for (int i = 0; i < 8; ++i) {
                const bool selected = (c.filter.mask & (1 << i)) != 0;
                if (ImGui::Selectable(engine::collisionLayerName(i), selected,
                                      ImGuiSelectableFlags_NoAutoClosePopups)) {
                    c.filter.mask ^= 1 << i;
                    edited = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::TextWrapped(
            "Os dois objetos precisam permitir a camada um do outro. O personagem usa Jogador.");
        if (edited) {
            object.collisionOverride = true;
            changed = true;
        }
        ImGui::EndChild();
    }
    if (object.rigidBody) {
        ImGui::BeginChild("CorpoFisicoObjeto", {0, 0},
                          ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
        ImGui::SeparatorText("Corpo fisico");
        auto &r = *object.rigidBody;
        bool edited = ImGui::Checkbox("Simular corpo dinamico", &r.enabled);
        ImGui::TextWrapped("Durante o teste o objeto cai e pode ser empurrado. Parar ou reiniciar restaura a "
                           "pose de edicao.");
        const auto number = [&](const char *title, const char *id, float &value, float speed, float lo,
                                float hi, const char *format) {
            ImGui::TextUnformatted(title);
            ImGui::SetNextItemWidth(-1);
            return numeric::drag(id, &value, speed, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
        };
        edited |= number("Massa (kg)", "##MassaCorpo", r.mass, .1f, .05f, 10000, "%.2f kg");
        edited |=
            number("Multiplicador de gravidade", "##GravidadeCorpo", r.gravityScale, .02f, 0, 4, "%.2f");
        edited |= number("Atrito", "##AtritoCorpo", r.friction, .01f, 0, 2, "%.2f");
        edited |= number("Restituicao (quique)", "##RestituicaoCorpo", r.restitution, .01f, 0, 1, "%.2f");
        edited |=
            number("Amortecimento linear", "##AmortecimentoLinear", r.linearDamping, .01f, 0, 10, "%.2f");
        edited |=
            number("Amortecimento angular", "##AmortecimentoAngular", r.angularDamping, .01f, 0, 10, "%.2f");
        ImGui::TextUnformatted("Velocidade inicial no mundo (m/s)");
        ImGui::SetNextItemWidth(-1);
        edited |= numeric::drag<3>("##VelocidadeCorpo", &r.velocity.x, .1f, -100, 100, "%.2f",
                                    ImGuiSliderFlags_AlwaysClamp);
        edited |= ImGui::Checkbox("Travar rotacao", &r.lockRotation);
        if (edited) {
            object.bodyOverride = true;
            changed = true;
        }
        ImGui::TextWrapped("Caixa orientada de 2 cm a 100 m; velocidade inicial ate 100 m/s. Sem malha "
                           "dinamica nem corpos aninhados; filhos visuais acompanham o corpo.");
        if (ImGui::Button("Remover Corpo fisico")) {
            try {
                engine::removeComponent(document_, object.id, engine::ComponentType::RigidBody);
                changed = true;
                notify("Corpo fisico removido; colisao preservada.", MessageLevel::Info, "Fisica");
            } catch (const std::exception &e) {
                notify(e.what(), MessageLevel::Error, "Fisica");
            }
        }
        ImGui::EndChild();
    }
    return changed;
}
} // namespace editor
