#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "engine/SceneLighting.hpp"
#include "imgui.h"
namespace editor {
bool EditorApp::lightingProperties() {
    bool changed = false;
    ImGui::BeginChild("IluminacaoCena", {0, 0},
                      ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                          ImGuiChildFlags_AlwaysAutoResize);
    if (ImGui::CollapsingHeader("Iluminacao e sombras", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (!document_.lighting) {
            ImGui::TextWrapped(
                "Iluminacao legada, sem sombras. Ative os controles para configurar o ambiente.");
            if (ImGui::Button("Ativar iluminacao editavel")) {
                document_.lighting.emplace();
                changed = true;
            }
        }
        if (document_.lighting) {
            auto &l = *document_.lighting;
            changed |= ImGui::Checkbox("Sol ativo", &l.sunEnabled);
            const auto color = [&](const char *label, Color &c) {
                float rgb[]{c.r / 255.f, c.g / 255.f, c.b / 255.f};
                if (!ImGui::ColorEdit3(label, rgb, ImGuiColorEditFlags_NoInputs))
                    return false;
                c = ColorFromNormalized({rgb[0], rgb[1], rgb[2], 1});
                return true;
            };
            changed |= color("Cor do sol", l.sunColor);
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::SliderFloat("##IntensidadeSol", &l.sunIntensity, 0, 8, "Sol %.2f");
            changed |= color("Cor ambiente", l.ambientColor);
            ImGui::SetNextItemWidth(-1);
            changed |=
                numeric::SliderFloat("##IntensidadeAmbiente", &l.ambientIntensity, 0, 4, "Ambiente %.2f");
            ImGui::TextUnformatted("Qualidade das sombras do sol");
            ImGui::SetNextItemWidth(-1);
            changed |= ImGui::Combo("##QualidadeSombras", &l.shadowQuality,
                                    "Desativadas\0Baixa - 1024\0Media - 2048\0Alta - 4096\0");
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::drag("##DistanciaSombras", &l.shadowDistance, .5f, 8, 200,
                                        "Cobertura %.1f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::SliderFloat("##ForcaSombras", &l.shadowStrength, 0, 1, "Forca %.2f");
            if (ImGui::TreeNode("Ajustes de contato")) {
                ImGui::SetNextItemWidth(-1);
                changed |= numeric::drag("##BiasSombras", &l.shadowBias, .00001f, .00001f, .01f,
                                            "Bias %.5f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetNextItemWidth(-1);
                changed |= numeric::drag("##NormalBiasSombras", &l.shadowNormalBias, .001f, 0, .2f,
                                            "Afastamento %.3f m", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TextWrapped(
                    "Aumentar reduz marcas na superficie, mas pode afastar a sombra do contato.");
                ImGui::TreePop();
            }
            if (ImGui::Button("Restaurar iluminacao legada")) {
                document_.lighting.reset();
                changed = true;
            }
        }
        ImGui::TextWrapped("Direcao da luz acima aponta para o sol. Luz pontual: adicione o componente a um "
                           "objeto e mova-o na cena.");
        ImGui::TextWrapped("Sombras apenas do sol, em uma regiao em torno do alvo da camera; cobertura maior "
                           "reduz detalhe. Luzes pontuais nao projetam sombras.");
        const auto &stats = renderer_.lightingStats();
        ImGui::TextWrapped("Ultimo passe: %d px | %d malhas | CPU %.2f ms (nao mede GPU).", stats.resolution,
                           stats.shadowMeshes, stats.shadowCpuMs);
        if (!stats.warning.empty())
            ImGui::TextWrapped("%s", stats.warning.c_str());
    }
    ImGui::EndChild();
    return changed;
}
} // namespace editor
