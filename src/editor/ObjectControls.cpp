#include "editor/EditorApp.hpp"
#include "imgui.h"
#include "raymath.h"
#include <algorithm>
#include <stdexcept>
namespace editor {
void EditorApp::selectObject(const std::string &id, bool toggle, bool range) {
    stopAudioPreview();
    selection_.click(document_, id, toggle, range, range ? &hierarchyRows_ : nullptr);
    selectionMove_ = selectionRotation_ = {};
    selectionScale_ = 1;
}
void EditorApp::objectAction(ObjectAction action) {
    if (simulation_.active() || transformDrag_.active() || modelDrag_)
        return;
    try {
        if (edits_.apply(action, document_, selection_)) {
            dirty_ = true;
            selectionMove_ = selectionRotation_ = {};
            selectionScale_ = 1;
            const char *message =
                action == ObjectAction::Duplicate ? "Conjunto duplicado. Ctrl+Z desfaz tudo."
                : action == ObjectAction::Delete  ? "Objetos excluidos. Ctrl+Z restaura o conjunto."
                : action == ObjectAction::Hide    ? "Ocultos apenas na edicao; continuam presentes no jogo."
                : action == ObjectAction::Lock
                    ? "Objetos bloqueados para edicao. Use a lista para desbloquear."
                    : "Estado de edicao atualizado. Ctrl+Z desfaz a operacao.";
            notify(message);
        }
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Objetos");
    }
}
void EditorApp::transformSelection(TransformMode mode) {
    try {
        if (!selectionEditable(document_, selection_.ids()))
            throw std::runtime_error("Mostre e desbloqueie todos os objetos selecionados para editar.");
        engine::SceneObject pivot;
        MatrixDecompose(selectionMatrix(document_, selection_.ids(), localAxes_), &pivot.position,
                        &pivot.rotation, &pivot.scale);
        if (mode == TransformMode::Move)
            pivot.position = Vector3Add(pivot.position, selectionMove_);
        else if (mode == TransformMode::Rotate) {
            const auto angles = Vector3Scale(selectionRotation_, DEG2RAD);
            const auto delta = QuaternionFromEuler(angles.x, angles.y, angles.z);
            pivot.rotation = QuaternionNormalize(QuaternionMultiply(delta, pivot.rotation));
        } else
            pivot.scale = Vector3Scale(pivot.scale, selectionScale_);
        TransformDrag drag;
        drag.begin(document_, selection_.ids(), localAxes_);
        drag.apply(document_, engine::objectMatrix(pivot), mode);
        if (auto before = drag.finish(document_, false))
            history(*before);
        selectionMove_ = selectionRotation_ = {};
        selectionScale_ = 1;
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Transformar conjunto");
    }
}
void EditorApp::selectionControls() {
    ImGui::Text("%zu selecionado(s)", selection_.size());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Ctrl+clique adiciona/remove. Shift+clique seleciona um intervalo na lista.\n"
                          "Na visao 3D, Ctrl/Shift+clique alterna objetos.");
    ImGui::BeginDisabled(!selectionEditable(document_, selection_.ids()));
    if (ImGui::Button("Duplicar"))
        objectAction(ObjectAction::Duplicate);
    ImGui::SameLine();
    if (ImGui::Button("Excluir"))
        objectAction(ObjectAction::Delete);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Mais")) ImGui::OpenPopup("AcoesSelecao");
    if (ImGui::BeginPopup("AcoesSelecao")) {
    ImGui::BeginDisabled(selection_.size() == 0);
    if (ImGui::MenuItem("Ocultar"))
        objectAction(ObjectAction::Hide);
    if (ImGui::MenuItem("Mostrar"))
        objectAction(ObjectAction::Show);
    if (ImGui::MenuItem("Bloquear"))
        objectAction(ObjectAction::Lock);
    if (ImGui::MenuItem("Desbloquear"))
        objectAction(ObjectAction::Unlock);
    ImGui::EndDisabled();
    ImGui::Separator();
    if (ImGui::MenuItem("Mostrar todos"))
        objectAction(ObjectAction::ShowAll);
    if (ImGui::MenuItem("Desbloquear todos"))
        objectAction(ObjectAction::UnlockAll);
    ImGui::TextDisabled("Ocultar/bloquear: so na edicao.");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Teste e jogo exportado mantem os objetos, inclusive sua colisao.");
    ImGui::EndPopup();
    }
}
} // namespace editor
