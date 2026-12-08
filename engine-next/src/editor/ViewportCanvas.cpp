#include "engine_next/editor/ViewportCanvas.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>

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

ImVec2 canvasSize(ImVec2 available) {
    const float w = std::max(40.0f, available.x);
    const float h = std::max(40.0f, available.y);
    return {w, h};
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
