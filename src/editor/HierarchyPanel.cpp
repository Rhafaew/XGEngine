#include "editor/EditorApp.hpp"
#include "engine/SceneGraph.hpp"
#include "engine/Prefab.hpp"
#include "imgui.h"
#include <algorithm>
namespace editor {
void EditorApp::organizeHierarchy(HierarchyAction action) {
    if (simulation_.active() || transformDrag_.active() || modelDrag_)
        return;
    try {
        const auto before = document_;
        if (action == HierarchyAction::EmptyGroup) {
            auto next = document_;
            engine::SceneObject group;
            group.id = engine::newSceneId();
            group.name = "Grupo";
            group.group = true;
            group.local = true;
            next.objects.push_back(group);
            next.validate();
            document_ = std::move(next);
            selection_.setOnly(group.id);
        } else if (action == HierarchyAction::Group)
            selection_.setOnly(engine::groupObjects(document_, selection_.ids()));
        else if (action == HierarchyAction::Ungroup) {
            if (selection_.size() != 1)
                throw std::runtime_error("Selecione somente o grupo para desagrupar.");
            selection_.set(engine::ungroupObject(document_, selection_.active()));
        } else {
            engine::reparentObjects(document_, selection_.ids(), parentTarget_, keepParentWorld_);
            // Applying the current parent is a no-op, not a dirty/history event.
            bool changed = false;
            for (std::size_t i = 0; i < before.objects.size(); ++i)
                changed |= before.objects[i].parent != document_.objects[i].parent;
            if (!changed)
                return;
        }
        history(before);
        parentSelection_.clear();
        selectionMove_ = selectionRotation_ = {};
        selectionScale_ = 1;
        notify(action == HierarchyAction::EmptyGroup
                   ? "Grupo vazio criado. Use Aplicar pai para acrescentar filhos."
               : action == HierarchyAction::Group ? "Grupo criado mantendo a posicao mundial. Ctrl+Z desfaz."
               : action == HierarchyAction::Ungroup
                   ? "Grupo desfeito; filhos preservados. Ctrl+Z desfaz."
                   : "Parentesco atualizado. Ctrl+Z desfaz a operacao inteira.");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Hierarquia");
    }
}
void EditorApp::drawObjectTree(float height) {
    const engine::SceneGraph graph(document_);
    std::unordered_set<std::string> prefabRoots;
    for (const auto &p : document_.prefabs)
        prefabRoots.insert(p.root);
    std::vector<std::size_t> pending;
    for (std::size_t i = document_.objects.size(); i > 0; --i)
        if (document_.objects[i - 1].parent.empty())
            pending.push_back(i - 1);
    std::vector<std::size_t> rows;
    while (!pending.empty()) {
        const auto i = pending.back();
        pending.pop_back();
        rows.push_back(i);
        if (!collapsedObjects_.count(document_.objects[i].id))
            for (auto it = graph.children(i).rbegin(); it != graph.children(i).rend(); ++it)
                pending.push_back(*it);
    }
    hierarchyRows_.clear();
    for (const auto i : rows)
        hierarchyRows_.push_back(document_.objects[i].id);
    ImGui::BeginChild("ListaObjetos", {0, height}, ImGuiChildFlags_Borders);
    ImGuiListClipper clipper;
    clipper.Begin(int(rows.size()));
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const auto i = rows[std::size_t(row)];
            const auto &o = document_.objects[i];
            const auto label = (prefabRoots.count(o.id) ? "[Prefab] "
                                : o.group               ? "[Grupo] "
                                                        : "") +
                               o.name + (graph.hidden(i) ? " [oculto]" : "") +
                               (graph.locked(i) ? " [bloqueado]" : "") + "##" + o.id;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + graph.depth(i) * 14.f);
            if (!graph.children(i).empty()) {
                ImGui::SetNextItemOpen(!collapsedObjects_.count(o.id), ImGuiCond_Always);
                const auto flags = ImGuiTreeNodeFlags_NoTreePushOnOpen | ImGuiTreeNodeFlags_OpenOnArrow |
                                   ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth |
                                   (selection_.contains(o.id) ? ImGuiTreeNodeFlags_Selected : 0);
                const bool open = ImGui::TreeNodeEx(label.c_str(), flags);
                if (open)
                    collapsedObjects_.erase(o.id);
                else
                    collapsedObjects_.insert(o.id);
                if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen())
                    selectObject(o.id, ImGui::GetIO().KeyCtrl, ImGui::GetIO().KeyShift);
            } else if (ImGui::Selectable(label.c_str(), selection_.contains(o.id)))
                selectObject(o.id, ImGui::GetIO().KeyCtrl, ImGui::GetIO().KeyShift);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip(
                    "%s\n%s%s", o.name.c_str(),
                    o.group ? "Grupo sem malha. Filhos acompanham a transformacao.\n" : "",
                    graph.hidden(i) || graph.locked(i) ? "Ocultacao/bloqueio podem vir dos ancestrais." : "");
        }
    ImGui::EndChild();
}
void EditorApp::hierarchyProperties() {
    if (selection_.size() == 0)
        return;
    const engine::SceneGraph graph(document_);
    const auto &active = document_.objects[graph.index(selection_.active())];
    if (parentSelection_ != active.id) {
        parentTarget_ = active.parent;
        parentSelection_ = active.id;
    }
    const bool editable = selectionEditable(document_, selection_.ids());
    ImGui::BeginChild("HierarquiaObjetos", {0, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY |
                         ImGuiChildFlags_AlwaysAutoResize);
    if (!ImGui::CollapsingHeader("Hierarquia", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::EndChild();
        return;
    }
    ImGui::BeginDisabled(!editable);
    if (ImGui::Button("Agrupar selecao")) {
        organizeHierarchy(HierarchyAction::Group);
        ImGui::EndDisabled();
        ImGui::EndChild();
        return;
    }
    if (ImGui::GetContentRegionAvail().x > 230)
        ImGui::SameLine();
    const bool linked = engine::prefabFor(document_, active.id) != nullptr;
    ImGui::BeginDisabled(selection_.size() != 1 || !active.group || linked);
    if (ImGui::Button("Desagrupar")) {
        organizeHierarchy(HierarchyAction::Ungroup);
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::EndChild();
        return;
    }
    ImGui::EndDisabled();
    if (linked && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Desvincule o prefab antes de desagrupar. Para posicionar, mova a raiz.");
    std::string preview = "(Sem pai)";
    for (const auto &o : document_.objects)
        if (o.id == parentTarget_)
            preview = o.name;
    ImGui::TextDisabled("Pai / novo destino");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##NovoPai", preview.c_str())) {
        if (ImGui::Selectable("(Sem pai)", parentTarget_.empty()))
            parentTarget_.clear();
        const auto affected = graph.subtree(selection_.ids());
        const std::unordered_set<std::string> forbidden(affected.begin(), affected.end());
        for (std::size_t i = 0; i < document_.objects.size(); ++i) {
            const auto &o = document_.objects[i];
            const bool invalid = graph.hidden(i) || graph.locked(i) || forbidden.count(o.id);
            ImGui::BeginDisabled(invalid);
            if (ImGui::Selectable((o.name + "##pai-" + o.id).c_str(), parentTarget_ == o.id))
                parentTarget_ = o.id;
            ImGui::EndDisabled();
        }
        ImGui::EndCombo();
    }
    ImGui::Checkbox("Manter transformacao mundial", &keepParentWorld_);
    if (ImGui::Button("Aplicar pai"))
        organizeHierarchy(HierarchyAction::Reparent);
    ImGui::EndDisabled();
    ImGui::EndChild();
    ImGui::Separator();
}
} // namespace editor
