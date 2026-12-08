#include "engine_next/editor/ViewportCanvas.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace nova::editor {
namespace {
struct Vec3 { double x, y, z; };
Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
Vec3 normalized(Vec3 a) {
    const auto length = std::sqrt(dot(a, a));
    return length > 1.0e-9 ? a * (1.0 / length) : Vec3{0, 0, -1};
}

struct CameraProjection {
    ImVec2 center;
    float width{};
    float height{};
    Vec3 position;
    Vec3 forward;
    Vec3 right;
    Vec3 up;
    double focal{};

    double depth(Vec3 point) const { return dot(point - position, forward); }

    bool project(Vec3 point, ImVec2& result) const {
        const auto relative = point - position;
        const double pointDepth = dot(relative, forward);
        if (pointDepth < 0.25) return false;
        result.x = center.x + static_cast<float>(dot(relative, right) * focal / pointDepth);
        result.y = center.y - static_cast<float>(dot(relative, up) * focal / pointDepth);
        return std::isfinite(result.x) && std::isfinite(result.y);
    }
};

CameraProjection makeProjection(const Viewport3DState& state, ImVec2 minimum, ImVec2 size) {
    const Vec3 target{state.targetX, state.targetY, state.targetZ};
    const double cp = std::cos(state.pitch);
    const Vec3 offset{std::sin(state.yaw) * cp, std::sin(state.pitch), std::cos(state.yaw) * cp};
    const Vec3 position = target + offset * state.distance;
    const Vec3 forward = normalized(target - position);
    const Vec3 right = normalized(cross(forward, {0, 1, 0}));
    const Vec3 up = normalized(cross(right, forward));
    const double fov = 55.0 * 3.14159265358979323846 / 180.0;
    const double focal = (size.y * 0.5) / std::tan(fov * 0.5);
    return {{minimum.x + size.x * 0.5f, minimum.y + size.y * 0.5f}, size.x, size.y,
            position, forward, right, up, focal};
}

void drawProjectedLine(ImDrawList* draw, const CameraProjection& camera, Vec3 a, Vec3 b,
                       ImU32 color, float thickness = 1.0f) {
    constexpr double nearPlane = 0.25;
    double depthA = camera.depth(a);
    double depthB = camera.depth(b);
    if (depthA < nearPlane && depthB < nearPlane) return;
    if (depthA < nearPlane) {
        const double t = (nearPlane - depthA) / (depthB - depthA);
        a = a + (b - a) * t;
    } else if (depthB < nearPlane) {
        const double t = (nearPlane - depthA) / (depthB - depthA);
        b = a + (b - a) * t;
    }
    ImVec2 pa, pb;
    if (camera.project(a, pa) && camera.project(b, pb)) draw->AddLine(pa, pb, color, thickness);
}

void drawGrid3D(ImDrawList* draw, const CameraProjection& camera, ImVec2 minimum, ImVec2 maximum) {
    draw->PushClipRect(minimum, maximum, true);
    const auto minor = IM_COL32(101, 111, 118, 72);
    const auto major = IM_COL32(132, 143, 151, 112);
    for (int i = -30; i <= 30; ++i) {
        if (i == 0) continue;
        const auto color = (i % 5 == 0) ? major : minor;
        const auto width = (i % 5 == 0) ? 1.25f : 1.0f;
        drawProjectedLine(draw, camera, {static_cast<double>(i), 0, -30}, {static_cast<double>(i), 0, 30}, color, width);
        drawProjectedLine(draw, camera, {-30, 0, static_cast<double>(i)}, {30, 0, static_cast<double>(i)}, color, width);
    }
    drawProjectedLine(draw, camera, {-30, 0, 0}, {30, 0, 0}, IM_COL32(216, 79, 78, 225), 2.0f);
    drawProjectedLine(draw, camera, {0, 0, -30}, {0, 0, 30}, IM_COL32(79, 145, 222, 225), 2.0f);
    drawProjectedLine(draw, camera, {0, 0, 0}, {0, 4, 0}, IM_COL32(92, 186, 125, 230), 2.0f);
    ImVec2 label;
    if (camera.project({3.2, 0, 0}, label)) draw->AddText(label, IM_COL32(235, 127, 122, 240), "X");
    if (camera.project({0, 0, 3.2}, label)) draw->AddText(label, IM_COL32(122, 174, 238, 240), "Z");
    if (camera.project({0, 4, 0}, label)) draw->AddText(label, IM_COL32(139, 217, 157, 240), "Y");
    draw->PopClipRect();
}

void drawMaterialSphere(ImDrawList* draw, ImVec2 center, float radius,
                        const world::Material* material, const world::WorldLighting& lighting) {
    const world::Color4 base = material ? material->baseColor : world::Color4{0.62, 0.67, 0.70, 1.0};
    const world::Color4 emission = material ? material->emissiveColor : world::Color4{0, 0, 0, 1};
    const double metallic = material ? material->metallic : 0.0;
    const double roughness = material ? std::clamp(material->roughness, 0.04, 1.0) : 0.72;
    const double emissionStrength = material ? material->emissiveStrength : 0.0;
    const double azimuth = lighting.sunAzimuth * 3.14159265358979323846 / 180.0;
    const double elevation = lighting.sunElevation * 3.14159265358979323846 / 180.0;
    const Vec3 light{std::cos(elevation) * std::sin(azimuth), std::sin(elevation), std::cos(elevation) * std::cos(azimuth)};
    const double ambient = lighting.ambientIntensity *
        (lighting.ambientColor.r + lighting.ambientColor.g + lighting.ambientColor.b) / 3.0;
    const double sun = lighting.sunIntensity *
        (lighting.sunColor.r + lighting.sunColor.g + lighting.sunColor.b) / 3.0;
    const float step = std::clamp(radius / 12.0f, 1.25f, 3.0f);
    for (float y = -radius; y < radius; y += step) {
        for (float x = -radius; x < radius; x += step) {
            const double nx = x / radius, ny = -y / radius;
            const double r2 = nx * nx + ny * ny;
            if (r2 > 1.0) continue;
            const double nz = std::sqrt(1.0 - r2);
            const double diffuseLight = ambient + sun * std::max(0.0, nx*light.x + ny*light.y + nz*light.z) * (1.0 - metallic);
            const double reflected = std::max(0.0, nx*light.x + ny*light.y + nz*light.z);
            const double specularPower = 2.0 + (1.0 - roughness) * 96.0;
            const double specularColor = (0.04 * (1.0 - metallic) + metallic * (base.r + base.g + base.b) / 3.0) *
                std::pow(reflected, specularPower) * sun;
            const auto channel = [&](double value, double glow) {
                return static_cast<int>(std::clamp(value * diffuseLight + specularColor + glow * emissionStrength, 0.0, 1.0) * 255.0);
            };
            const ImU32 color = IM_COL32(channel(base.r, emission.r), channel(base.g, emission.g),
                                         channel(base.b, emission.b), 255);
            draw->AddRectFilled({center.x + x, center.y + y},
                                {center.x + x + step + 0.5f, center.y + y + step + 0.5f}, color);
        }
    }
    draw->AddCircle(center, radius, IM_COL32(225, 231, 233, 150), 32, 1.0f);
}

ImVec2 canvasSize(ImVec2 available) {
    const float w = std::max(40.0f, available.x);
    const float h = std::max(40.0f, available.y);
    return {w, h};
}

double distanceToSegment(ImVec2 point, ImVec2 start, ImVec2 end) {
    const double dx = end.x - start.x, dy = end.y - start.y;
    const double lengthSquared = dx * dx + dy * dy;
    if (lengthSquared < 1.0) return std::hypot(point.x - start.x, point.y - start.y);
    const double t = std::clamp(((point.x - start.x) * dx + (point.y - start.y) * dy) / lengthSquared, 0.0, 1.0);
    return std::hypot(point.x - (start.x + t * dx), point.y - (start.y + t * dy));
}

world::Quaternion multiply(world::Quaternion a, world::Quaternion b) {
    return {a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z,
            a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
            a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
            a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w};
}

world::Quaternion normalized(world::Quaternion q) {
    const double length = std::sqrt(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
    return length > 1.0e-9 ? world::Quaternion{q.w/length, q.x/length, q.y/length, q.z/length} : world::Quaternion{};
}
}

void drawViewport3D(Viewport3DState& state) {
    ImGui::TextDisabled("MMB orbita  |  Shift+MMB move  |  scroll aproxima/afasta");
    const ImVec2 available = canvasSize(ImGui::GetContentRegionAvail());
    ImGui::InvisibleButton("##viewport-3d-input", available,
                           ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonLeft);
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    const ImVec2 size{maximum.x - minimum.x, maximum.y - minimum.y};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(minimum, maximum, IM_COL32(43, 49, 53, 255));

    const bool hovered = ImGui::IsItemHovered();
    if (hovered && std::abs(ImGui::GetIO().MouseWheel) > 0.0f)
        state.distance = std::clamp(state.distance * std::exp(-ImGui::GetIO().MouseWheel * 0.12), 2.0, 120.0);
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        if (ImGui::GetIO().KeyShift) {
            const auto camera = makeProjection(state, minimum, size);
            const double scale = state.distance / std::max(1.0f, size.y) * 1.35;
            const auto pan = camera.right * (-delta.x * scale) + camera.up * (delta.y * scale);
            state.targetX += pan.x; state.targetY += pan.y; state.targetZ += pan.z;
        } else {
            state.yaw -= delta.x * 0.008;
            state.pitch = std::clamp(state.pitch + delta.y * 0.008, -1.48, 1.48);
        }
    }
    drawGrid3D(draw, makeProjection(state, minimum, size), minimum, maximum);
    draw->AddText({minimum.x + 12.0f, minimum.y + 10.0f}, IM_COL32(223, 228, 230, 190), "Vista 3D  |  mundo vazio");
}

void drawWorldViewport3D(Viewport3DState& state, world::WorldDocument& world,
                         const std::vector<world::Material>& materials,
                         const world::WorldLighting& lighting,
                         std::optional<world::EntityId>& selected, TransformTool tool,
                         const std::function<void()>& beginEdit,
                         const std::function<void()>& endEdit) {
    ImGui::TextDisabled("MMB orbita | Shift+MMB move | scroll zoom | gizmo no objeto selecionado");
    const ImVec2 available = canvasSize(ImGui::GetContentRegionAvail());
    ImGui::InvisibleButton("##world-viewport-input", available,
                           ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonLeft);
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    const ImVec2 size{maximum.x - minimum.x, maximum.y - minimum.y};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(minimum, maximum, IM_COL32(43, 49, 53, 255));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && std::abs(ImGui::GetIO().MouseWheel) > 0.0f)
        state.distance = std::clamp(state.distance * std::exp(-ImGui::GetIO().MouseWheel * 0.12), 2.0, 120.0);
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        const ImVec2 delta = ImGui::GetIO().MouseDelta;
        if (ImGui::GetIO().KeyShift) {
            const auto camera = makeProjection(state, minimum, size);
            const double scale = state.distance / std::max(1.0f, size.y) * 1.35;
            const auto pan = camera.right * (-delta.x * scale) + camera.up * (delta.y * scale);
            state.targetX += pan.x; state.targetY += pan.y; state.targetZ += pan.z;
        } else {
            state.yaw -= delta.x * 0.008;
            state.pitch = std::clamp(state.pitch + delta.y * 0.008, -1.48, 1.48);
        }
    }
    const auto camera = makeProjection(state, minimum, size);
    drawGrid3D(draw, camera, minimum, maximum);
    draw->PushClipRect(minimum, maximum, true);
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    if (lighting.shadowsEnabled && lighting.sunIntensity > 0.01 && lighting.sunElevation > 1.0) {
        const double azimuth = lighting.sunAzimuth * 3.14159265358979323846 / 180.0;
        const double elevation = lighting.sunElevation * 3.14159265358979323846 / 180.0;
        const double lx = std::cos(elevation) * std::sin(azimuth);
        const double ly = std::sin(elevation);
        const double lz = std::cos(elevation) * std::cos(azimuth);
        for (const auto& entity : world.entities()) {
            if (!entity.enabled || entity.transform.position.y <= 0.05) continue;
            const double height = entity.transform.position.y;
            const Vec3 ground{entity.transform.position.x - lx * height / ly, 0.015,
                              entity.transform.position.z - lz * height / ly};
            ImVec2 shadowCenter;
            if (!camera.project(ground, shadowCenter)) continue;
            std::array<ImVec2, 20> ellipse{};
            const double worldRadius = std::clamp(std::max(std::abs(entity.transform.scale.x),
                std::abs(entity.transform.scale.z)) * (0.35 + height * 0.06), 0.12, 2.5);
            bool visible = true;
            for (std::size_t i = 0; i < ellipse.size(); ++i) {
                const double angle = 2.0 * 3.14159265358979323846 * i / ellipse.size();
                const Vec3 edge{ground.x + std::cos(angle) * worldRadius, ground.y,
                                ground.z + std::sin(angle) * worldRadius * 0.65};
                if (!camera.project(edge, ellipse[i])) { visible = false; break; }
            }
            if (!visible) continue;
            draw->PathClear();
            for (const auto& point : ellipse) draw->PathLineTo(point);
            const int alpha = static_cast<int>(std::clamp(54.0 / (1.0 + height * 0.15), 10.0, 54.0));
            draw->PathFillConvex(IM_COL32(15, 19, 21, alpha));
        }
    }

    bool clickedOnSelectedGizmo = false;
    if (selected && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const auto* entity = world.findEntity(*selected);
        if (entity) {
            const Vec3 origin{entity->transform.position.x, entity->transform.position.y, entity->transform.position.z};
            ImVec2 pivot;
            if (camera.project(origin, pivot)) {
                const std::array<Vec3, 3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
                for (const auto& axis : axes) {
                    ImVec2 projected;
                    if (!camera.project(origin + axis, projected)) continue;
                    const double dx = projected.x - pivot.x, dy = projected.y - pivot.y;
                    const double length = std::hypot(dx, dy);
                    if (length < 1.0) continue;
                    const ImVec2 endpoint{pivot.x + static_cast<float>(dx / length * 62.0),
                                          pivot.y + static_cast<float>(dy / length * 62.0)};
                    if (distanceToSegment(mouse, pivot, endpoint) < 8.0) { clickedOnSelectedGizmo = true; break; }
                }
            }
        }
    }
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && state.activeGizmoAxis < 0 && !clickedOnSelectedGizmo) {
        const world::Entity* nearest = nullptr;
        double nearestDepth = std::numeric_limits<double>::max();
        double nearestDistance = 12.0;
        for (const auto& entity : world.entities()) {
            ImVec2 screen;
            const Vec3 point{entity.transform.position.x, entity.transform.position.y, entity.transform.position.z};
            const double depth = camera.depth(point);
            if (depth <= 0.25 || !camera.project(point, screen)) continue;
            const double distance = std::hypot(mouse.x - screen.x, mouse.y - screen.y);
            if (distance <= nearestDistance && depth < nearestDepth) {
                nearest = &entity; nearestDepth = depth; nearestDistance = distance;
            }
        }
        if (nearest) selected = nearest->id;
        else selected.reset();
    }

    for (const auto& entity : world.entities()) {
        ImVec2 screen;
        const Vec3 position{entity.transform.position.x, entity.transform.position.y, entity.transform.position.z};
        const double depth = camera.depth(position);
        if (!camera.project(position, screen)) continue;
        const bool isSelected = selected && *selected == entity.id;
        const auto foundMaterial = std::find_if(materials.begin(), materials.end(), [&](const auto& material) {
            return material.id == entity.materialId;
        });
        const world::Material* material = foundMaterial == materials.end() ? nullptr : &*foundMaterial;
        const double maxScale = std::max({std::abs(entity.transform.scale.x), std::abs(entity.transform.scale.y),
                                          std::abs(entity.transform.scale.z), 0.1});
        const float radius = static_cast<float>(std::clamp(camera.focal * maxScale * 0.38 / std::max(0.25, depth), 8.0, 42.0));
        const ImU32 tint = !entity.enabled ? IM_COL32(150, 155, 158, 150) :
                           isSelected ? IM_COL32(255, 235, 185, 255) : IM_COL32(255, 255, 255, 255);
        if (entity.enabled) drawMaterialSphere(draw, screen, radius, material, lighting);
        else draw->AddCircleFilled(screen, radius * 0.72f, tint, 20);
        if (isSelected) draw->AddCircle(screen, radius + 2.0f, IM_COL32(246, 187, 77, 255), 32, 2.0f);
        draw->AddText({screen.x + radius + 4.0f, screen.y - 7.0f}, tint, entity.name.c_str());
    }

    if (selected) {
        auto* entity = world.findEntity(*selected);
        if (entity) {
            const Vec3 origin{entity->transform.position.x, entity->transform.position.y, entity->transform.position.z};
            ImVec2 pivot;
            if (camera.project(origin, pivot)) {
                const std::array<Vec3, 3> axes{{{1,0,0},{0,1,0},{0,0,1}}};
                const std::array<ImU32, 3> colors{{IM_COL32(232,82,82,255), IM_COL32(87,203,121,255), IM_COL32(85,151,242,255)}};
                std::array<ImVec2, 3> ends{};
                for (int i = 0; i < 3; ++i) {
                    ImVec2 projected;
                    if (!camera.project(origin + axes[static_cast<std::size_t>(i)], projected)) continue;
                    const double dx = projected.x - pivot.x, dy = projected.y - pivot.y;
                    const double length = std::hypot(dx, dy);
                    if (length < 1.0) continue;
                    ends[static_cast<std::size_t>(i)] = {pivot.x + static_cast<float>(dx / length * 62.0),
                                                         pivot.y + static_cast<float>(dy / length * 62.0)};
                    draw->AddLine(pivot, ends[static_cast<std::size_t>(i)], colors[static_cast<std::size_t>(i)], 3.0f);
                    draw->AddCircleFilled(ends[static_cast<std::size_t>(i)], 5.0f, colors[static_cast<std::size_t>(i)]);
                    draw->AddText({ends[static_cast<std::size_t>(i)].x + 5.0f, ends[static_cast<std::size_t>(i)].y - 6.0f},
                                  colors[static_cast<std::size_t>(i)], i == 0 ? "X" : i == 1 ? "Y" : "Z");
                }
                if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && state.activeGizmoAxis < 0) {
                    for (int i = 0; i < 3; ++i) if (distanceToSegment(mouse, pivot, ends[static_cast<std::size_t>(i)]) < 8.0) {
                        state.activeGizmoAxis = i; beginEdit(); break;
                    }
                }
                if (state.activeGizmoAxis >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    const auto i = static_cast<std::size_t>(state.activeGizmoAxis);
                    const double axisX = ends[i].x - pivot.x, axisY = ends[i].y - pivot.y;
                    const double axisLengthSquared = axisX * axisX + axisY * axisY;
                    if (axisLengthSquared > 1.0) {
                        const ImVec2 delta = ImGui::GetIO().MouseDelta;
                        const double amount = (delta.x * axisX + delta.y * axisY) / axisLengthSquared;
                        if (tool == TransformTool::Move) {
                            entity->transform.position.x += axes[i].x * amount;
                            entity->transform.position.y += axes[i].y * amount;
                            entity->transform.position.z += axes[i].z * amount;
                        } else if (tool == TransformTool::Scale) {
                            const double factor = std::max(0.01, 1.0 + amount);
                            entity->transform.scale.x *= axes[i].x != 0 ? factor : 1.0;
                            entity->transform.scale.y *= axes[i].y != 0 ? factor : 1.0;
                            entity->transform.scale.z *= axes[i].z != 0 ? factor : 1.0;
                        } else {
                            const double halfAngle = amount;
                            const world::Quaternion rotation{std::cos(halfAngle), axes[i].x * std::sin(halfAngle),
                                                             axes[i].y * std::sin(halfAngle), axes[i].z * std::sin(halfAngle)};
                            entity->transform.rotation = normalized(multiply(rotation, entity->transform.rotation));
                        }
                    }
                }
            }
        }
    }
    if (state.activeGizmoAxis >= 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        state.activeGizmoAxis = -1; endEdit();
    }
    draw->AddText({minimum.x + 12.0f, minimum.y + 10.0f}, IM_COL32(223, 228, 230, 190),
                  world.entities().empty() ? "Cena vazia | use + Entidade no painel Mundo" :
                                             "Prévia esférica e sombras aproximadas no plano | X vermelho, Y verde, Z azul");
    draw->PopClipRect();
}

void drawViewport2D(Viewport2DState& state) {
    ImGui::TextDisabled("MMB move a tela  |  scroll aproxima/afasta");
    const ImVec2 available = canvasSize(ImGui::GetContentRegionAvail());
    ImGui::InvisibleButton("##viewport-2d-input", available, ImGuiButtonFlags_MouseButtonMiddle);
    const ImVec2 minimum = ImGui::GetItemRectMin();
    const ImVec2 maximum = ImGui::GetItemRectMax();
    const ImVec2 size{maximum.x - minimum.x, maximum.y - minimum.y};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(minimum, maximum, IM_COL32(37, 42, 45, 255));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered && std::abs(ImGui::GetIO().MouseWheel) > 0.0f)
        state.zoom = std::clamp(state.zoom * std::exp(ImGui::GetIO().MouseWheel * 0.12), 0.2, 6.0);
    if (hovered && ImGui::IsMouseDragging(ImGuiMouseButton_Middle)) {
        state.panX += ImGui::GetIO().MouseDelta.x;
        state.panY += ImGui::GetIO().MouseDelta.y;
    }

    const double fit = std::min((size.x - 36.0) / 1280.0, (size.y - 36.0) / 720.0);
    const float scale = static_cast<float>(std::max(0.03, fit * state.zoom));
    const ImVec2 canvas{minimum.x + size.x * 0.5f + static_cast<float>(state.panX),
                        minimum.y + size.y * 0.5f + static_cast<float>(state.panY)};
    const ImVec2 canvasMin{canvas.x - 640.0f * scale, canvas.y - 360.0f * scale};
    const ImVec2 canvasMax{canvas.x + 640.0f * scale, canvas.y + 360.0f * scale};
    draw->PushClipRect(minimum, maximum, true);
    draw->AddRectFilled(canvasMin, canvasMax, IM_COL32(47, 57, 61, 255));
    const float gridStep = 64.0f * scale;
    if (gridStep >= 8.0f) {
        for (float x = canvasMin.x; x <= canvasMax.x; x += gridStep)
            draw->AddLine({x, canvasMin.y}, {x, canvasMax.y}, IM_COL32(119, 131, 137, 62));
        for (float y = canvasMin.y; y <= canvasMax.y; y += gridStep)
            draw->AddLine({canvasMin.x, y}, {canvasMax.x, y}, IM_COL32(119, 131, 137, 62));
    }
    draw->AddLine({canvas.x, canvasMin.y}, {canvas.x, canvasMax.y}, IM_COL32(214, 83, 83, 220), 1.5f);
    draw->AddLine({canvasMin.x, canvas.y}, {canvasMax.x, canvas.y}, IM_COL32(90, 175, 120, 220), 1.5f);
    draw->AddRect(canvasMin, canvasMax, IM_COL32(182, 192, 195, 220));
    draw->AddText({canvasMin.x + 8, canvasMin.y + 8}, IM_COL32(228, 232, 233, 210), "Canvas 2D  |  1280 x 720");
    draw->PopClipRect();
}

} // namespace nova::editor
