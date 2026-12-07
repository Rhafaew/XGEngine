#pragma once

#include "engine/Scene.hpp"
#include "engine/WaterSurface.hpp"

namespace engine {
class CapsuleMotor;

struct MovementInput {
    Vector3 direction{}; // Direcao horizontal em coordenadas do mundo.
    bool sprint = false;
    bool jumpPressed = false;
    bool swimUp = false;
    bool crouch = false;
    bool jumpReleased = false; // Evento de soltar Espaco: encurta apenas a subida.
};

struct CharacterConfig {
    float radius = 0.30f;
    float height = 1.80f;
    float eyeHeight = 1.62f;
    float walkSpeed = 4.0f;
    float sprintSpeed = 7.0f;
    float jumpHeight = 1.50f;                  // Metros; folga para superar as plataformas de 1,25 m.
    float gravity = 9.80665f;                  // m/s², gravidade terrestre padrao.
    float terminalFallSpeed = 55.0f;           // m/s, parametro simplificado de arrasto; zero desativa.
    float jumpBufferTime = 0.12f;              // Aceita Espaco pouco antes do contato com o solo.
    float coyoteTime = 0.08f;                  // Pequena tolerancia ao sair de uma borda.
    float airAcceleration = 12.0f;             // m/s², correcao progressiva de direcao no ar.
    float airBraking = 2.0f;                   // m/s², desaceleracao suave ao soltar WASD.
    float fallGravityMultiplier = 1.25f;       // Descida um pouco mais firme.
    float jumpReleaseGravityMultiplier = 2.4f; // Toque curto produz salto menor.
    float stepHeight = 0.50f;
    float maxSlopeDegrees = 48.0f;
    float crouchHeight = 1.30f;
    float crouchEyeHeight = 1.12f;
    float crouchSpeed = 1.8f;
};

struct CharacterState {
    Vector3 position{};
    float verticalVelocity = 0;
    bool grounded = false;
    WaterState waterState = WaterState::Dry;
    bool crouched = false;
    Vector3 horizontalVelocity{};
    float airSpeedLimit = 0; // Zero em saves antigos: inferir da velocidade atual.
    bool jumpCut = false;
};

class CharacterController {
  public:
    explicit CharacterController(CharacterConfig config = {});
    ~CharacterController();
    CharacterController(CharacterController &&) noexcept;
    CharacterController &operator=(CharacterController &&) noexcept;
    CharacterController(const CharacterController &);
    CharacterController &operator=(const CharacterController &);
    void reset(Vector3 feetPosition);
    void update(const MovementInput &input, float deltaTime, const std::vector<Solid> &solids,
                const HeightField *terrain = nullptr, const WaterSurface *water = nullptr,
                std::shared_ptr<const CollisionWorld> world = {});
    Vector3 position() const { return feetPosition_; }
    Vector3 eyePosition() const;
    bool grounded() const { return grounded_; }
    float verticalVelocity() const { return verticalVelocity_; }
    Vector3 horizontalVelocity() const { return horizontalVelocity_; }
    WaterState waterState() const { return waterState_; }
    bool crouched() const { return crouched_; }
    float crouchAmount() const { return crouchBlend_; }
    BoundingBox bounds() const;
    CharacterState state() const {
        return {feetPosition_, verticalVelocity_,   grounded_,      waterState_,
                crouched_,     horizontalVelocity_, airSpeedLimit_, jumpCut_};
    }
    bool restore(const CharacterState &state);

  private:
    CharacterConfig config_;
    std::unique_ptr<CapsuleMotor> motor_;
    Vector3 feetPosition_{};
    float verticalVelocity_ = 0.0f;
    Vector3 horizontalVelocity_{};
    float jumpBufferRemaining_ = 0;
    float coyoteRemaining_ = 0;
    float airSpeedLimit_ = 0;
    bool jumpCut_ = false;
    bool bufferedJumpReleased_ = false;
    bool grounded_ = false;
    WaterState waterState_ = WaterState::Dry;
    bool crouched_ = false;
    float crouchBlend_ = 0;
    float eyeCeiling_ = 1000000;
    bool canStand(const std::vector<Solid> &solids) const;

    float moveAxis(int axis, float distance, const std::vector<Solid> &solids);
    Vector3 moveHorizontal(Vector3 displacement, const std::vector<Solid> &solids);
    bool followTerrain(Vector3 previousPosition, bool wasGrounded, const HeightField &terrain,
                       const std::vector<Solid> &solids);
    float terrainSupport(const HeightField &terrain) const;
};

} // namespace engine
