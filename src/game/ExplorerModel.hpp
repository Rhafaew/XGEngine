#pragma once

#include "game/ExplorerAnimator.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace game {

class ExplorerModel {
public:
    ExplorerModel() = default;
    ~ExplorerModel();
    ExplorerModel(const ExplorerModel&) = delete;
    ExplorerModel& operator=(const ExplorerModel&) = delete;
    void update(const ExplorerPose& pose) const;
    void draw(Shader shader) const;
private:
    struct Influence { std::array<unsigned char, 4> joints; std::array<float, 4> weights; };
    struct Part {
        int material = 0;
        std::vector<Vector3> restPosition, restNormal;
        std::vector<Influence> influences;
    };
    mutable std::vector<Part> parts_;
    mutable std::array<Vector3, 20> rest_{};
    mutable Model model_{};
    mutable Texture2D normal_{};
    void load() const;
};

} // namespace game
