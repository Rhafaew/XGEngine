#include "editor/ModelPlacement.hpp"
#include "editor/TransformTools.hpp"
#include "editor/ViewportControls.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
namespace {
void require(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
bool near(float a, float b) { return std::abs(a - b) < .0001f; }
void rejects(const std::function<void()> &f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception &) {
        rejected = true;
    }
    require(rejected, "Dados invalidos aceitos.");
}
engine::SceneDocument scene() {
    engine::SceneDocument d;
    d.assets.push_back({"box", std::filesystem::absolute("cube.glb"), {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}});
    engine::SceneObject floor;
    floor.id = "floor";
    floor.asset = "box";
    floor.position = {0, -.25f, 0};
    floor.scale = {20, .5f, 20};
    floor.collision = true;
    engine::SceneObject object;
    object.id = "object";
    object.asset = "box";
    object.position = {0, 5, 0};
    d.objects = {floor, object};
    return d;
}
} // namespace
int main() {
    std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"matrizes raylib e gizmo usam a mesma transformacao",
         [] {
             auto o = scene().objects[1];
             o.position = {3, 7, -2};
             o.scale = {2, .3f, 4};
             o.rotation = QuaternionFromEuler(.3f, 1.2f, -.7f);
             const auto m = engine::objectMatrix(o), roundtrip = editor::engineMatrix(editor::gizmoMatrix(m));
             require(Vector3Distance(Vector3Transform({1, 2, 3}, m), Vector3Transform({1, 2, 3}, roundtrip)) <
                         .00001f,
                     "Matriz foi transposta.");
             const auto values = editor::gizmoMatrix(m);
             require(values[12] == 3 && values[13] == 7 && values[14] == -2,
                     "Translacao fora da coluna correta.");
         }},
        {"mover preserva escala e rotacao exatamente",
         [] {
             auto o = scene().objects[1];
             o.scale = {2, 3, 4};
             o.rotation = QuaternionFromEuler(.2f, .7f, .3f);
             const auto original = o;
             auto target = o;
             target.position = {-3, 2, 7};
             require(editor::applyTransform(o, engine::objectMatrix(target), editor::TransformMode::Move),
                     "Movimento ignorado.");
             require(o.rotation.x == original.rotation.x && o.scale.z == original.scale.z &&
                         o.position.z == 7 && o.transformOverride,
                     "Movimento alterou outros componentes.");
         }},
        {"girar objeto com escala nao uniforme preserva anatomia da malha",
         [] {
             auto o = scene().objects[1];
             o.scale = {2, .25f, 4};
             const auto original = o;
             auto target = o;
             target.rotation = QuaternionFromEuler(.4f, 1.3f, .8f);
             editor::applyTransform(o, engine::objectMatrix(target), editor::TransformMode::Rotate);
             require(editor::sameTransform(o, target) && o.scale.x == original.scale.x && o.position.y == 5,
                     "Rotacao mudou escala ou posicao.");
         }},
        {"escala local preserva posicao e orientacao",
         [] {
             auto o = scene().objects[1];
             o.rotation = QuaternionFromEuler(.3f, -.8f, .2f);
             const auto original = o;
             auto target = o;
             target.scale = {.2f, 4, 2};
             editor::applyTransform(o, engine::objectMatrix(target), editor::TransformMode::Scale);
             require(editor::sameTransform(o, target) && o.rotation.y == original.rotation.y &&
                         o.position.y == 5,
                     "Escala alterou orientacao.");
         }},
        {"matrizes invalidas nao corrompem o objeto",
         [] {
             auto o = scene().objects[1];
             const auto original = o;
             auto m = engine::objectMatrix(o);
             m.m0 = std::numeric_limits<float>::quiet_NaN();
             rejects([&] { editor::applyTransform(o, m, editor::TransformMode::Move); });
             rejects([&] { editor::applyTransform(o, MatrixScale(-1, 1, 1), editor::TransformMode::Scale); });
             rejects([&] {
                 editor::applyTransform(o, MatrixTranslate(200000, 0, 0), editor::TransformMode::Move);
             });
             require(editor::sameTransform(o, original) && !o.transformOverride,
                     "Transformacao invalida foi aplicada parcialmente.");
         }},
        {"encaixe na grade trata coordenadas negativas e fracionarias",
         [] {
             auto o = scene().objects[1];
             o.position = {-.36f, 1.37f, .62f};
             editor::alignToGrid(o, .25f);
             require(near(o.position.x, -.25f) && near(o.position.y, 1.25f) && near(o.position.z, .5f),
                     "Grade incorreta.");
             require(!editor::alignToGrid(o, .25f), "Alinhar novamente criou mudanca.");
             rejects([&] { editor::alignToGrid(o, 0); });
         }},
        {"apoiar respeita rotacao e escala do objeto",
         [] {
             auto d = scene();
             auto &o = d.objects[1];
             o.scale = {2, 1, 3};
             o.rotation = QuaternionFromEuler(.3f, .7f, .4f);
             require(editor::dropToGround(d, "object"), "Objeto nao desceu.");
             require(near(engine::objectBounds(o, d.assets[0].bounds).min.y, 0),
                     "Base transformada nao toca o chao.");
             require(!editor::dropToGround(d, "object"), "Objeto apoiado continuou movendo.");
         }},
        {"apoio escolhe superficie mais alta abaixo e ignora decoracao",
         [] {
             auto d = scene();
             auto platform = d.objects[0];
             platform.id = "platform";
             platform.position = {0, .5f, 0};
             platform.scale = {2, 1, 2};
             d.objects.push_back(platform);
             auto ceiling = platform;
             ceiling.id = "ceiling";
             ceiling.position.y = 8;
             d.objects.push_back(ceiling);
             auto decoration = platform;
             decoration.id = "decoration";
             decoration.position.y = 2;
             decoration.collision = false;
             d.objects.push_back(decoration);
             editor::dropToGround(d, "object");
             require(near(d.objects[1].position.y, 1.5f), "Apoio escolheu teto ou decoracao.");
         }},
        {"plano virtual e piso abaixo de zero sao distintos",
         [] {
             auto d = scene();
             d.objects[1].position.x = 50;
             editor::dropToGround(d, "object");
             require(near(d.objects[1].position.y, .5f), "Plano virtual nao usado.");
             d = scene();
             d.objects[0].position.y = -3.25f;
             editor::dropToGround(d, "object");
             require(near(d.objects[1].position.y, -2.5f), "Plano virtual venceu apoio real.");
             d.objects[1].position = {50, -5, 0};
             rejects([&] { editor::dropToGround(d, "object"); });
         }},
        {"arrasto longo gera um unico estado anterior para desfazer",
         [] {
             auto d = scene();
             editor::TransformDrag drag;
             drag.begin(d, "object");
             for (int i = 1; i <= 100; ++i) {
                 auto target = d.objects[1];
                 target.position.x = i * .1f;
                 drag.apply(d, engine::objectMatrix(target), editor::TransformMode::Move);
             }
             auto undo = drag.finish(d, false);
             require(undo && !drag.active() && near(undo->objects[1].position.x, 0) &&
                         near(d.objects[1].position.x, 10),
                     "Historico fragmentado ou incorreto.");
             const auto redo = d;
             d = *undo;
             require(near(d.objects[1].position.x, 0), "Desfazer nao restaurou inicio.");
             d = redo;
             require(near(d.objects[1].position.x, 10), "Refazer perdeu fim.");
             require(!drag.finish(d, false), "Arrasto foi concluido duas vezes.");
         }},
        {"cancelar restaura pose e marcacoes de reimportacao",
         [] {
             auto d = scene();
             editor::TransformDrag drag;
             drag.begin(d, "object");
             auto target = d.objects[1];
             target.position.y = 12;
             drag.apply(d, engine::objectMatrix(target), editor::TransformMode::Move);
             require(!drag.finish(d, true) && near(d.objects[1].position.y, 5) &&
                         !d.objects[1].transformOverride,
                     "Cancelamento gerou historico ou manteve ajustes.");
         }},
        {"arrastar e retornar ao inicio nao marca cena como alterada", [] {
             auto d = scene();
             const auto original = d.objects[1];
             editor::TransformDrag drag;
             drag.begin(d, "object");
             auto target = original;
             target.position.x = 3;
             drag.apply(d, engine::objectMatrix(target), editor::TransformMode::Move);
             drag.apply(d, engine::objectMatrix(original), editor::TransformMode::Move);
             require(!drag.finish(d, false) && !d.objects[1].transformOverride,
                     "Gesto sem efeito deixou alteracoes.");
             auto opposite = original;
             opposite.rotation = QuaternionScale(original.rotation, -1);
             require(editor::sameTransform(original, opposite), "Quaternions equivalentes diferem.");
         }}};
    cases.push_back({"captura da janela nao desativa um manipulador em arrasto", [] {
                         require(!editor::viewportBlocked(false, true, false, true),
                                 "Captura de ImGui interrompeu o arrasto.");
                         require(editor::viewportBlocked(false, true, false, false),
                                 "Campo ativo nao bloqueou uma nova interacao.");
                         require(editor::viewportBlocked(true, false, false, true) &&
                                     editor::viewportBlocked(false, false, true, true),
                                 "Texto ou modal nao bloquearam manipulador.");
                     }});
    const auto defaultCamera = [] {
        return Camera3D{{0, 0, 10}, {0, 0, 0}, {0, 1, 0}, 55, CAMERA_PERSPECTIVE};
    };
    cases.push_back({"orbita preserva centro e distancia sem salto no primeiro frame", [=] {
                         auto c = defaultCamera();
                         editor::ViewportNavigation nav;
                         editor::ViewportInput i;
                         i.hovered = i.middlePressed = i.middleDown = true;
                         i.delta = {300, 200};
                         nav.update(c, i, {800, 600});
                         require(nav.active() && near(c.position.z, 10), "Pressionar causou salto.");
                         i.middlePressed = false;
                         i.delta = {50, 20};
                         nav.update(c, i, {800, 600});
                         require(c.position.x < 0 && c.position.y > 0 &&
                                     near(Vector3Distance(c.position, c.target), 10) &&
                                     Vector3Length(c.target) == 0,
                                 "Orbita alterou centro ou raio.");
                         i.middleDown = false;
                         nav.update(c, i, {800, 600});
                         require(!nav.active(), "Soltar nao encerrou a orbita.");
                     }});
    cases.push_back({"pan desloca camera e centro por pixels nas duas projecoes", [=] {
                         for (int projection : {CAMERA_PERSPECTIVE, CAMERA_ORTHOGRAPHIC}) {
                             auto c = defaultCamera();
                             c.projection = projection;
                             if (projection == CAMERA_ORTHOGRAPHIC)
                                 c.fovy = 10;
                             const auto before = c;
                             const auto screenBefore = GetWorldToScreenEx({0, 0, 0}, c, 800, 600);
                             editor::ViewportNavigation nav;
                             editor::ViewportInput i;
                             i.hovered = i.middlePressed = i.middleDown = i.shift = true;
                             nav.update(c, i, {800, 600});
                             i.middlePressed = false;
                             i.delta = {60, 30};
                             nav.update(c, i, {800, 600});
                             const auto screenAfter = GetWorldToScreenEx({0, 0, 0}, c, 800, 600);
                             require(Vector3Distance(Vector3Subtract(c.position, before.position), c.target) <
                                             .0001f &&
                                         near(Vector3Distance(c.position, c.target), 10),
                                     "Pan mudou a orientacao.");
                             require(std::abs(screenAfter.x - screenBefore.x - 60) < .01f &&
                                         std::abs(screenAfter.y - screenBefore.y - 30) < .01f,
                                     "Pan nao acompanha pixels do mouse.");
                         }
                     }});
    cases.push_back({"scroll e Ctrl meio aproximam proporcionalmente com limites", [=] {
                         auto c = defaultCamera();
                         editor::ViewportNavigation nav;
                         editor::ViewportInput i;
                         i.hovered = true;
                         i.wheel = 1;
                         nav.update(c, i, {800, 600});
                         const float after = c.position.z;
                         require(after < 10 && after > 0, "Scroll invertido.");
                         i.wheel = -1;
                         nav.update(c, i, {800, 600});
                         require(near(c.position.z, 10), "Zoom perdeu reversibilidade.");
                         i.wheel = 0;
                         i.middlePressed = i.middleDown = i.control = true;
                         nav.update(c, i, {800, 600});
                         i.middlePressed = false;
                         i.delta = {0, -30};
                         nav.update(c, i, {800, 600});
                         require(c.position.z < after, "Ctrl meio nao aproximou.");
                         for (int n = 0; n < 200; ++n)
                             nav.update(c, i, {800, 600});
                         require(near(c.position.z, .05f), "Zoom atravessou o centro.");
                         nav.toggleProjection(c);
                         const float height = c.fovy;
                         const auto position = c.position;
                         i.middleDown = false;
                         i.wheel = 1;
                         nav.update(c, i, {800, 600});
                         require(c.fovy < height && Vector3Distance(c.position, position) == 0,
                                 "Zoom ortografico deslocou camera.");
                     }});
    cases.push_back({"texto modal selecao e perda de foco bloqueiam navegacao", [=] {
                         for (int block = 0; block < 4; ++block) {
                             auto c = defaultCamera();
                             const auto before = c;
                             editor::ViewportNavigation nav;
                             editor::ViewportInput i;
                             i.hovered = i.middlePressed = i.middleDown = true;
                             nav.update(c, i, {800, 600});
                             i.middlePressed = false;
                             i.delta = {80, 40};
                             i.wheel = 1;
                             if (block == 0 || block == 1)
                                 i.blocked = true; // text/popup share production's blocked policy
                             if (block == 2)
                                 i.leftDown = true;
                             if (block == 3)
                                 i.focused = false;
                             nav.update(c, i, {800, 600});
                             require(!nav.active() && Vector3Distance(c.position, before.position) == 0,
                                     "Bloqueio moveu camera.");
                             i.blocked = i.leftDown = false;
                             i.focused = true;
                             i.wheel = 0;
                             nav.update(c, i, {800, 600});
                             require(!nav.active() && Vector3Distance(c.position, before.position) == 0,
                                     "Retomou botao ja pressionado.");
                         }
                     }});
    cases.push_back({"arrasto continua fora da imagem mas nao pode comecar fora", [=] {
                         auto c = defaultCamera();
                         editor::ViewportNavigation nav;
                         editor::ViewportInput i;
                         i.middlePressed = i.middleDown = true;
                         i.delta = {30, 0};
                         nav.update(c, i, {800, 600});
                         require(!nav.active() && near(c.position.z, 10), "Iniciou fora da imagem.");
                         i.hovered = true;
                         i.middlePressed = false;
                         nav.update(c, i, {800, 600});
                         require(!nav.active(), "Entrar segurando iniciou orbita.");
                         i.middlePressed = true;
                         nav.update(c, i, {800, 600});
                         i.middlePressed = i.hovered = false;
                         nav.update(c, i, {800, 600});
                         require(nav.active() && c.position.x < 0, "Borda interrompeu gesto.");
                         nav.cancel();
                         i.middleDown = false;
                         i.wheel = 1;
                         const auto before = c;
                         nav.update(c, i, {800, 600});
                         require(Vector3Distance(c.position, before.position) == 0,
                                 "Scroll fora afetou camera.");
                     }});
    cases.push_back({"orbita e pan permanecem finitos nos polos", [=] {
                         for (bool bottom : {false, true}) {
                             auto c = defaultCamera();
                             editor::ViewportNavigation nav;
                             nav.axisView(c, editor::CameraView::Top, bottom);
                             editor::ViewportInput i;
                             i.hovered = i.middlePressed = i.middleDown = i.shift = true;
                             nav.update(c, i, {800, 600});
                             i.middlePressed = false;
                             i.delta = {30, 20};
                             nav.update(c, i, {800, 600});
                             require(std::isfinite(c.position.x) && std::isfinite(c.position.z) &&
                                         Vector3Length(c.target) > .1f,
                                     "Pan singular na vista superior/inferior.");
                             i.middleDown = false;
                             nav.update(c, i, {800, 600});
                             i.shift = false;
                             i.middlePressed = i.middleDown = true;
                             nav.update(c, i, {800, 600});
                             i.middlePressed = false;
                             i.delta = {30, 100000};
                             nav.update(c, i, {800, 600});
                             const auto cross =
                                 Vector3CrossProduct(Vector3Subtract(c.position, c.target), c.up);
                             require(std::isfinite(cross.x) && Vector3Length(cross) > .01f,
                                     "Orbita virou ou ficou singular.");
                         }
                     }});
    cases.push_back(
        {"enquadramento inclui todos os cantos em janelas largas e estreitas", [=] {
             const BoundingBox box{{-4, -2, -1}, {6, 4, 3}};
             for (int projection : {CAMERA_PERSPECTIVE, CAMERA_ORTHOGRAPHIC})
                 for (int width : {240, 1200}) {
                     auto c = defaultCamera();
                     c.position = {7, 9, 11};
                     c.projection = projection;
                     editor::ViewportNavigation nav;
                     nav.frameBounds(c, box, float(width) / 600);
                     require(Vector3Distance(c.target, {1, 1, 1}) < .0001f,
                             "Centro de enquadramento incorreto.");
                     for (int corner = 0; corner < 8; ++corner) {
                         Vector3 point{corner & 1 ? box.max.x : box.min.x, corner & 2 ? box.max.y : box.min.y,
                                       corner & 4 ? box.max.z : box.min.z};
                         const auto pixel = GetWorldToScreenEx(point, c, width, 600);
                         require(pixel.x >= 0 && pixel.x <= width && pixel.y >= 0 && pixel.y <= 600,
                                 "Objeto cortado ao enquadrar.");
                     }
                 }
         }});
    cases.push_back({"alternar projecao preserva tamanho no centro apos zoom", [=] {
                         auto c = defaultCamera();
                         c.fovy = 63;
                         editor::ViewportNavigation nav;
                         const auto original = c;
                         const auto pixel = GetWorldToScreenEx({1, 1, 0}, c, 800, 600);
                         nav.toggleProjection(c);
                         const auto ortho = GetWorldToScreenEx({1, 1, 0}, c, 800, 600);
                         require(c.projection == CAMERA_ORTHOGRAPHIC && Vector2Distance(pixel, ortho) < .001f,
                                 "Troca mudou escala visual.");
                         editor::ViewportInput i;
                         i.hovered = true;
                         i.wheel = 2;
                         nav.update(c, i, {800, 600});
                         const auto zoomed = GetWorldToScreenEx({1, 1, 0}, c, 800, 600);
                         nav.toggleProjection(c);
                         require(c.projection == CAMERA_PERSPECTIVE && near(c.fovy, original.fovy) &&
                                     Vector2Distance(zoomed, GetWorldToScreenEx({1, 1, 0}, c, 800, 600)) <
                                         .001f,
                                 "Volta perdeu zoom/lente.");
                     }});
    cases.push_back(
        {"seis vistas usam eixo vertical da engine e raios selecionam o mesmo objeto", [=] {
             for (auto view : {editor::CameraView::Front, editor::CameraView::Right, editor::CameraView::Top})
                 for (bool opposite : {false, true}) {
                     auto c = defaultCamera();
                     editor::ViewportNavigation nav;
                     nav.axisView(c, view, opposite);
                     const auto direction = Vector3Normalize(Vector3Subtract(c.position, c.target));
                     const float axis = view == editor::CameraView::Top     ? direction.y
                                        : view == editor::CameraView::Right ? direction.x
                                                                            : direction.z;
                     require(near(axis, opposite ? -1.f : 1.f) && c.projection == CAMERA_ORTHOGRAPHIC,
                             "Vista incorreta.");
                     const auto projection = editor::editorProjection(c, 800.0 / 600, rlGetCullDistanceNear(),
                                                                      rlGetCullDistanceFar());
                     const Vector3 origin = Vector3Unproject({0, 0, -1}, projection, GetCameraMatrix(c));
                     const Vector3 far = Vector3Unproject({0, 0, 1}, projection, GetCameraMatrix(c));
                     const auto hit =
                         GetRayCollisionBox({origin, Vector3Normalize(Vector3Subtract(far, origin))},
                                            {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}});
                     require(hit.hit, "Selecao nao acompanha a projecao ortografica.");
                     const auto ray = GetScreenToWorldRayEx({400, 300}, c, 800, 600);
                     require(Vector3Distance(ray.position, origin) < .001f &&
                                 GetRayCollisionBox(ray, {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}}).hit,
                             "Raio da aplicacao diverge da projecao dos manipuladores.");
                 }
         }});
    cases.push_back(
        {"ferramentas M R E e modificadores sao independentes da camera", [] {
             require(editor::editorToolShortcut(true, false, false, false) == editor::TransformMode::Move,
                     "M nao escolheu mover.");
             require(editor::editorToolShortcut(false, true, false, false) == editor::TransformMode::Rotate,
                     "R nao escolheu girar.");
             require(editor::editorToolShortcut(false, false, true, false) == editor::TransformMode::Scale,
                     "E nao escolheu escala.");
             require(!editor::editorToolShortcut(true, true, true, true) &&
                         !editor::editorToolShortcut(false, false, false, false),
                     "Modificadores ativaram ferramenta.");
         }});
    cases.push_back({"insercao centra base de modelo com origem deslocada no plano", [] {
                         const auto p = editor::placeModel({{3, 10, 4}, {0, -1, 0}}, {{2, -2, 4}, {6, 3, 8}});
                         require(p && !p->surface && near(p->position.x, -1) && near(p->position.y, 2) &&
                                     near(p->position.z, -2) && near(p->contact.y, 0),
                                 "Base nao acompanha o contato.");
                     }});
    cases.push_back({"insercao respeita ponto da superficie sem alinhar o corpo a inclinacao", [] {
                         const auto p = editor::placeModel({{0, 10, 0}, {0, -1, 0}},
                                                           {{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}},
                                                           {true, 8, {1, 2, 3}, {0, .8f, .6f}});
                         require(p && p->surface && near(p->position.x, 1) && near(p->position.y, 2.5f) &&
                                     near(p->position.z, 3),
                                 "Superficie ignorada.");
                     }});
    cases.push_back({"insercao rejeita paredes tetos e contatos distantes", [] {
                         const BoundingBox b{{-.5f, -.5f, -.5f}, {.5f, .5f, .5f}};
                         const Ray r{{0, 10, 0}, {0, -1, 0}};
                         for (const auto n : {Vector3{1, 0, 0}, Vector3{0, -1, 0}, Vector3{0, 0, 0}})
                             require(!editor::placeModel(r, b, {true, 8, {0, 2, 0}, n}),
                                     "Parede ou teto aceito como apoio.");
                         require(!editor::placeModel(r, b, {true, 10001, {0, 2, 0}, {0, 1, 0}}),
                                 "Contato distante aceito.");
                     }});
    cases.push_back({"insercao rejeita horizonte e plano atras da camera", [] {
                         const BoundingBox b{{0, 0, 0}, {1, 1, 1}};
                         require(!editor::placeModel({{0, 10, 0}, {1, 0, 0}}, b) &&
                                     !editor::placeModel({{0, 10, 0}, {0, 1, 0}}, b),
                                 "Plano invalido aceito.");
                         const auto below = editor::placeModel({{2, -4, 3}, {0, 1, 0}}, b);
                         require(below && near(below->position.y, 0), "Raio ortografico ascendente falhou.");
                     }});
    cases.push_back(
        {"insercao rejeita dados nao finitos limites invertidos e direcao nula", [] {
             const BoundingBox b{{0, 0, 0}, {1, 1, 1}};
             require(!editor::placeModel({{0, 10, 0}, {}}, b) &&
                         !editor::placeModel({{0, 10, 0}, {0, -1, 0}}, {{1, 1, 1}, {0, 0, 0}}) &&
                         !editor::placeModel({{0, std::numeric_limits<float>::infinity(), 0}, {0, -1, 0}}, b),
                     "Dados invalidos geraram transformacao.");
         }});
    cases.push_back({"T14 apoiar usa plano da caixa inclinada em vez do topo do AABB", [] {
                         auto s = scene();
                         auto &r = s.objects[0];
                         r.scale = {6, .2f, 4};
                         r.position = {0, 0, 0};
                         r.rotation = QuaternionFromAxisAngle({0, 0, 1}, 30 * DEG2RAD);
                         r.boxCollider.shape = engine::ColliderShape::OrientedBox;
                         require(editor::dropSelectionToGround(s, {"object"}), "Apoio nao moveu objeto.");
                         const float expected =
                             .5f * std::tan(30 * DEG2RAD) + .1f / std::cos(30 * DEG2RAD) + .5f;
                         require(std::abs(s.objects[1].position.y - expected) < .012f,
                                 "Objeto flutua no topo da caixa envolvente.");
                     }});
    cases.push_back({"T14 apoiar nao inventa piso no canto vazio de caixa girada", [] {
                         auto s = scene();
                         auto &r = s.objects[0];
                         r.scale = {4, 2, .2f};
                         r.position = {0, 1, 0};
                         r.rotation = QuaternionFromAxisAngle({0, 1, 0}, 45 * DEG2RAD);
                         r.boxCollider.shape = engine::ColliderShape::OrientedBox;
                         s.objects[1].scale = {.2f, .2f, .2f};
                         s.objects[1].position = {1.3f, 5, 1.3f};
                         require(editor::dropSelectionToGround(s, {"object"}) &&
                                     std::abs(s.objects[1].position.y - .1f) < .012f,
                                 "Canto vazio virou apoio.");
                     }});
    int failed = 0;
    for (const auto &c : cases)
        try {
            c.second();
            std::cout << "[OK] " << c.first << '\n';
        } catch (const std::exception &e) {
            ++failed;
            std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
        }
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de transformacao passaram.\n";
    return failed ? 1 : 0;
}
