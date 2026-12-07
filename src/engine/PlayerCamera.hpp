#pragma once

#include "engine/Scene.hpp"

namespace engine {

struct PlayerCameraState {
    float yaw = 3.14159265f;
    float pitch = -0.15f;
    float distance = 4.0f;
    bool thirdPerson = false;
};

// Nao le teclado/mouse: o jogo entrega os comandos e pode testar a camera sem
// janela.
class PlayerCamera {
  public:
    void resetOrientation();
    void rotate(Vector2 mouseDelta);
    void toggleMode() { thirdPerson_ = !thirdPerson_; }
    void zoom(float wheelMovement);
    bool thirdPerson() const { return thirdPerson_; }
    float distance() const { return distance_; }
    Vector3 forward() const;
    Vector3 horizontalForward() const;
    Vector3 horizontalRight() const;
    Camera3D view(Vector3 eyePosition, const std::vector<Solid> &solids, const HeightField *terrain = nullptr,
                  const CollisionWorld *world = nullptr) const;
    PlayerCameraState state() const { return {yaw_, pitch_, distance_, thirdPerson_}; }
    bool restore(const PlayerCameraState &state);

  private:
    bool thirdPerson_ = false;
    float distance_ = 4.0f;
    float yaw_ = 3.14159265f;
    float pitch_ = -0.15f;
};

} // namespace engine
