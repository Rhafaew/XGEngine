#include "editor/TransformTools.hpp"
#include "editor/ViewportControls.hpp"
#include "imgui.h"
#include "ImGuizmo.h"
#include "raymath.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace {
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
class Widget {
  public:
    engine::SceneDocument scene;
    editor::TransformDrag drag;
    std::optional<engine::SceneDocument> undo;
    ImGuizmo::MOVETYPE hovered = ImGuizmo::MT_NONE;
    editor::TransformMode mode;
    float snap;
    bool localAxes = false;
    bool group = false;
    Camera3D camera{{0, 0, 5}, {0, 0, 0}, {0, 1, 0}, 60, CAMERA_PERSPECTIVE};
    bool windowCapturedDuringDrag = false;
    Widget(editor::TransformMode operation, float increment, bool multiple = false)
        : mode(operation), snap(increment), group(multiple) {
        ImGui::CreateContext();
        auto &io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = {800, 600};
        io.DeltaTime = 1.f / 60;
        io.Fonts->AddFontDefaultBitmap();
        unsigned char *pixels;
        int w, h;
        io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
        io.Fonts->SetTexID(1);
        scene.assets.push_back(
            {"box", std::filesystem::absolute("cube.glb"), {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}});
        engine::SceneObject object;
        object.id = "object";
        object.asset = "box";
        scene.objects.push_back(object);
        if (group) {
            scene.objects[0].position.x = -2;
            object.id = "other";
            object.position.x = 2;
            scene.objects.push_back(object);
        }
        frame({0, 0}, false);
    }
    ~Widget() {
        ImGuizmo::PushID("object");
        ImGuizmo::Enable(false);
        ImGuizmo::PopID();
        ImGui::DestroyContext();
    }
    void frame(ImVec2 mouse, bool down, bool cancel = false) {
        auto &io = ImGui::GetIO();
        io.AddMousePosEvent(mouse.x, mouse.y);
        io.AddMouseButtonEvent(0, down);
        ImGui::NewFrame();
        ImGuizmo::BeginFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Canvas", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize);
        ImGui::SetCursorScreenPos({0, 0});
        ImGui::Image(ImTextureID(1), {800, 600});
        const auto view = editor::gizmoMatrix(GetCameraMatrix(camera));
        const auto projection = editor::gizmoMatrix(editor::editorProjection(camera, 800.0 / 600, .01, 1000));
        auto matrix = editor::gizmoMatrix(group ? drag.groupMatrix().value_or(editor::selectionMatrix(
                                                      scene, {"object", "other"}, localAxes))
                                                : engine::objectMatrix(scene.objects[0]));
        const auto op = mode == editor::TransformMode::Move     ? ImGuizmo::TRANSLATE
                        : mode == editor::TransformMode::Rotate ? ImGuizmo::ROTATE
                                                                : ImGuizmo::SCALE;
        ImGuizmo::SetRect(0, 0, 800, 600);
        ImGuizmo::SetOrthographic(camera.projection == CAMERA_ORTHOGRAPHIC);
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::PushID("object");
        windowCapturedDuringDrag |= ImGui::IsAnyItemActive() && drag.active();
        const bool blocked = editor::viewportBlocked(
            io.WantTextInput, ImGui::IsAnyItemActive(),
            ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel),
            drag.active());
        ImGuizmo::Enable(!blocked);
        const float increments[]{snap, snap, snap};
        const bool changed = ImGuizmo::Manipulate(
            view.data(), projection.data(), op,
            localAxes || mode == editor::TransformMode::Scale ? ImGuizmo::LOCAL : ImGuizmo::WORLD,
            matrix.data(), nullptr, snap > 0 ? increments : nullptr);
        hovered = ImGuizmo::GetHoveredHandleType();
        const bool usingGizmo = ImGuizmo::IsUsing();
        if (usingGizmo && !drag.active()) {
            if (group)
                drag.begin(scene, std::vector<std::string>{"object", "other"}, localAxes);
            else
                drag.begin(scene, "object");
        }
        if (changed && drag.active())
            drag.apply(scene, editor::engineMatrix(matrix), mode,
                       mode == editor::TransformMode::Rotate ? snap : 0);
        if (cancel)
            ImGuizmo::Enable(false);
        ImGuizmo::PopID();
        if (drag.active() && (cancel || !usingGizmo))
            undo = drag.finish(scene, cancel);
        ImGui::End();
        ImGui::Render();
    }
    ImVec2 handle(ImGuizmo::MOVETYPE type) {
        for (int y = 240; y <= 360; y += 2)
            for (int x = 340; x <= 460; x += 2) {
                frame({float(x), float(y)}, false);
                if (hovered == type)
                    return {float(x), float(y)};
            }
        throw std::runtime_error("Manipulador nao responde ao cursor.");
    }
};
} // namespace
int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"widget move o conjunto com um undo e cancela restaurando todos",
         [] {
             Widget w(editor::TransformMode::Move, .25f, true);
             const auto initial = w.scene;
             const auto p = w.handle(ImGuizmo::MT_MOVE_X);
             w.frame(p, true);
             for (int i = 1; i <= 12; ++i)
                 w.frame({p.x + i * 4, p.y}, true);
             w.frame({p.x + 48, p.y}, false);
             require(w.undo &&
                         std::abs(w.scene.objects[1].position.x - w.scene.objects[0].position.x - 4) <
                             .001f &&
                         w.scene.objects[0].position.x > -1.75f,
                     "Gizmo nao moveu conjunto.");
             w.scene = initial;
             const auto again = w.handle(ImGuizmo::MT_MOVE_X);
             w.frame(again, true);
             w.frame({again.x + 40, again.y}, true);
             w.frame({again.x + 40, again.y}, false, true);
             require(!w.undo && editor::sameTransform(w.scene.objects[0], initial.objects[0]) &&
                         editor::sameTransform(w.scene.objects[1], initial.objects[1]),
                     "Cancelamento parcial.");
         }},
        {"anel gira o conjunto ao redor do centro com snap",
         [] {
             Widget w(editor::TransformMode::Rotate, 15, true);
             const auto p = w.handle(ImGuizmo::MT_ROTATE_Z);
             const float r = std::hypot(p.x - 400, p.y - 300), a = std::atan2(p.y - 300, p.x - 400);
             w.frame(p, true);
             ImVec2 end = p;
             for (int i = 1; i <= 12; ++i) {
                 const auto angle = a + i * 5 * DEG2RAD;
                 end = {400 + r * std::cos(angle), 300 + r * std::sin(angle)};
                 w.frame(end, true);
             }
             w.frame(end, false);
             require(w.undo && std::abs(w.scene.objects[0].position.y) > .3f &&
                         Vector3Length(Vector3Add(w.scene.objects[0].position, w.scene.objects[1].position)) <
                             .001f &&
                         std::abs(Vector3Distance(w.scene.objects[0].position, w.scene.objects[1].position) -
                                  4) < .001f,
                     "Anel nao orbitou conjunto.");
         }},
        {"alca de escala mantem escala uniforme e distancia proporcional no conjunto",
         [] {
             Widget w(editor::TransformMode::Scale, .1f, true);
             const auto p = w.handle(ImGuizmo::MT_SCALE_X);
             w.frame(p, true);
             for (int i = 1; i <= 12; ++i)
                 w.frame({p.x + i * 3, p.y}, true);
             w.frame({p.x + 36, p.y}, false);
             const auto &o = w.scene.objects[0];
             require(w.undo && o.scale.x > 1.1f && std::abs(o.scale.x - o.scale.y) < .001f &&
                         std::abs(o.scale.x - o.scale.z) < .001f &&
                         std::abs(Vector3Distance(o.position, w.scene.objects[1].position) - 4 * o.scale.x) <
                             .001f,
                     "Alca nao aplicou escala uniforme proporcional.");
         }},
        {"arrasto do widget move em incrementos e produz um unico desfazer",
         [] {
             Widget w(editor::TransformMode::Move, .25f);
             const auto p = w.handle(ImGuizmo::MT_MOVE_X);
             w.frame(p, true);
             require(w.drag.active(), "Clique nao iniciou arrasto.");
             for (int i = 1; i <= 12; ++i)
                 w.frame({p.x + i * 4, p.y}, true);
             w.frame({p.x + 48, p.y}, false);
             const float x = w.scene.objects[0].position.x;
             require(x > .25f && std::abs(x / .25f - std::round(x / .25f)) < .001f,
                     "Encaixe de movimento nao respeitado.");
             require(w.windowCapturedDuringDrag,
                     "Regressao nao exercitou a captura da janela sobre a imagem.");
             require(w.undo && !w.drag.active() && w.undo->objects[0].position.x == 0,
                     "Historico nao preservou inicio do gesto.");
         }},
        {"anel do widget gira em passos de quinze graus",
         [] {
             Widget w(editor::TransformMode::Rotate, 15);
             const auto p = w.handle(ImGuizmo::MT_ROTATE_Z);
             const float radius = std::hypot(p.x - 400, p.y - 300), angle = std::atan2(p.y - 300, p.x - 400);
             w.frame(p, true);
             require(w.drag.active(), "Anel nao iniciou arrasto.");
             ImVec2 end = p;
             for (int i = 1; i <= 12; ++i) {
                 const float a = angle + i * 5 * DEG2RAD;
                 end = {400 + radius * std::cos(a), 300 + radius * std::sin(a)};
                 w.frame(end, true);
             }
             w.frame(end, false);
             const auto e = QuaternionToEuler(w.scene.objects[0].rotation);
             const float degrees = e.z * RAD2DEG;
             require(std::abs(degrees) > 15 && std::abs(degrees / 15 - std::round(degrees / 15)) < .001f,
                     "Rotacao nao encaixou em quinze graus.");
             require(w.undo && w.scene.objects[0].scale.x == 1,
                     "Rotacao alterou escala ou perdeu historico.");
         }},
        {"widget de escala preserva os outros eixos",
         [] {
             Widget w(editor::TransformMode::Scale, .1f);
             const auto p = w.handle(ImGuizmo::MT_SCALE_X);
             w.frame(p, true);
             for (int i = 1; i <= 12; ++i)
                 w.frame({p.x + i * 3, p.y}, true);
             w.frame({p.x + 36, p.y}, false);
             const auto &o = w.scene.objects[0];
             require(o.scale.x > 1.1f && std::abs(o.scale.x / .1f - std::round(o.scale.x / .1f)) < .001f,
                     "Escala nao respeitou incremento.");
             require(o.scale.y == 1 && o.scale.z == 1 && o.position.x == 0 && w.undo,
                     "Escala alterou outros componentes.");
         }},
        {"rotacao local e mundial preservam escala nao uniforme",
         [] {
             for (bool local : {false, true}) {
                 Widget w(editor::TransformMode::Rotate, 15);
                 w.localAxes = local;
                 auto &object = w.scene.objects[0];
                 object.scale = {2, .5f, 3};
                 object.rotation = QuaternionFromEuler(.2f, .5f, .1f);
                 const auto original = object;
                 const auto p = w.handle(ImGuizmo::MT_ROTATE_Z);
                 const float radius = std::hypot(p.x - 400, p.y - 300),
                             angle = std::atan2(p.y - 300, p.x - 400);
                 w.frame(p, true);
                 ImVec2 end = p;
                 for (int i = 1; i <= 12; ++i) {
                     const float a = angle + i * 5 * DEG2RAD;
                     end = {400 + radius * std::cos(a), 300 + radius * std::sin(a)};
                     w.frame(end, true);
                 }
                 w.frame(end, false);
                 Vector3 axis;
                 float delta;
                 QuaternionToAxisAngle(
                     QuaternionMultiply(object.rotation, QuaternionInvert(original.rotation)), &axis, &delta);
                 const float degrees = delta * RAD2DEG;
                 require(degrees > 15 && std::abs(degrees / 15 - std::round(degrees / 15)) < .001f,
                         ("Rotacao combinada perdeu encaixe: graus=" + std::to_string(degrees) +
                          " local=" + std::to_string(local))
                             .c_str());
                 require(object.scale.x == 2 && object.scale.y == .5f && object.scale.z == 3 &&
                             object.position.y == 0 && w.undo,
                         "Girar deformou a escala original.");
             }
         }},
        {"manipuladores movem giram e escalam em vista ortografica",
         [] {
             for (auto mode : {editor::TransformMode::Move, editor::TransformMode::Rotate,
                               editor::TransformMode::Scale}) {
                 Widget w(mode, 0);
                 editor::ViewportNavigation nav;
                 nav.axisView(w.camera, editor::CameraView::Front, false);
                 const auto type = mode == editor::TransformMode::Move     ? ImGuizmo::MT_MOVE_X
                                   : mode == editor::TransformMode::Rotate ? ImGuizmo::MT_ROTATE_Z
                                                                           : ImGuizmo::MT_SCALE_X;
                 const auto p = w.handle(type);
                 w.frame(p, true);
                 require(w.drag.active(), "Clique ortografico nao iniciou gesto.");
                 ImVec2 end = p;
                 for (int n = 1; n <= 10; ++n) {
                     if (mode == editor::TransformMode::Rotate) {
                         const float radius = std::hypot(p.x - 400, p.y - 300);
                         const float angle = std::atan2(p.y - 300, p.x - 400) + n * 4 * DEG2RAD;
                         end = {400 + radius * std::cos(angle), 300 + radius * std::sin(angle)};
                     } else
                         end = {p.x + n * 4, p.y};
                     w.frame(end, true);
                 }
                 w.frame(end, false);
                 require(w.undo && !editor::sameTransform(w.scene.objects[0], w.undo->objects[0]),
                         "Manipulador ortografico nao alterou objeto.");
             }
         }},
        {"cancelamento durante arrasto do widget restaura a cena", [] {
             Widget w(editor::TransformMode::Move, 0);
             const auto p = w.handle(ImGuizmo::MT_MOVE_X);
             w.frame(p, true);
             w.frame({p.x + 40, p.y}, true);
             require(w.scene.objects[0].position.x > .1f, "Arrasto nao mudou objeto.");
             w.frame({p.x + 40, p.y}, true, true);
             require(!w.drag.active() && !w.undo && w.scene.objects[0].position.x == 0 &&
                         !w.scene.objects[0].transformOverride,
                     "Cancelamento deixou alteracao.");
             w.frame({p.x + 40, p.y}, false);
         }}};
    int failures = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes do widget passaram.\n";
    return failures ? 1 : 0;
}
