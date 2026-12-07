#include "engine/CharacterController.hpp"
#include "engine/Scene.hpp"
#include "engine/PlayerCamera.hpp"
#include "game/Inventory.hpp"
#include "game/SandboxLevel.hpp"
#include "game/ExplorerAnimator.hpp"
#include "game/NeutralIdle.hpp"
#include "game/ExplorerAssets.hpp"
#include "game/GameMenu.hpp"
#include "game/SaveGame.hpp"

#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstring>
#include <array>
#include <fstream>
#include <limits>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

bool near(float a, float b, float tolerance = 0.002f) {
    return std::abs(a - b) <= tolerance;
}

std::vector<engine::Solid> floorOnly() {
    return {{{{-100.0f, -1.0f, -100.0f}, {100.0f, 0.0f, 100.0f}}, GRAY}};
}

engine::CharacterConfig ballisticConfig() {
    engine::CharacterConfig config;
    config.airAcceleration = config.airBraking = 0;
    config.fallGravityMultiplier = config.jumpReleaseGravityMultiplier = 1;
    return config;
}

engine::CharacterController standingPlayer(const std::vector<engine::Solid>& solids, engine::CharacterConfig config = {}) {
    engine::CharacterController player(config);
    player.reset({0.0f, 0.0f, 0.0f});
    player.update({}, 1.0f / 60.0f, solids);
    require(player.grounded(), "O jogador deveria estar apoiado no chao.");
    return player;
}

void simulate(engine::CharacterController& player, const engine::MovementInput& input,
    const std::vector<engine::Solid>& solids, int frames, float dt, const engine::HeightField* terrain = nullptr) {
    for (int i = 0; i < frames; ++i) player.update(input, dt, solids, terrain);
}

void frameIndependentWalking() {
    const auto solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        auto player = standingPlayer(solids);
        simulate(player, {{1.0f, 0.0f, 0.0f}, false, false}, solids, fps, 1.0f / fps);
        require(near(player.position().x, 4.0f), "Caminhada depende do FPS.");
        require(near(player.position().y, 0.0f) && player.grounded(), "O jogador atravessou o chao.");
    }
}

void diagonalAndSprint() {
    const auto solids = floorOnly();
    auto diagonal = standingPlayer(solids);
    simulate(diagonal, {{1.0f, 0.0f, 1.0f}, false, false}, solids, 60, 1.0f / 60.0f);
    const auto pos = diagonal.position();
    require(near(std::sqrt(pos.x * pos.x + pos.z * pos.z), 4.0f), "Diagonal ficou mais rapida.");
    auto runner = standingPlayer(solids);
    simulate(runner, {{1.0f, 0.0f, 0.0f}, true, false}, solids, 60, 1.0f / 60.0f);
    require(near(runner.position().x, 7.0f), "Velocidade de corrida incorreta.");
}

void jumpAndLanding() {
    const auto solids = floorOnly();
    auto player = standingPlayer(solids);
    player.update({{}, false, true}, 1.0f / 120.0f, solids);
    require(!player.grounded() && player.position().y > 0.0f, "Pulo nao saiu do chao.");
    float apex = player.position().y;
    for (int i = 0; i < 180; ++i) {
        player.update({}, 1.0f / 120.0f, solids);
        apex = std::max(apex, player.position().y);
    }
    require(apex > 1.48f && apex < 1.52f, "Altura do pulo fora do esperado.");
    require(player.grounded() && near(player.position().y, 0.0f), "O jogador nao aterrissou.");
}

void noAirJump() {
    const auto solids = floorOnly();
    auto player = standingPlayer(solids);
    player.update({{}, false, true}, 0.1f, solids);
    auto reference = player;
    player.update({{}, false, true}, 0.1f, solids);
    reference.update({}, 0.1f, solids);
    require(near(player.position().y, reference.position().y), "Foi permitido pular no ar.");
}

void jumpBufferAcceptsEarlyLandingInputOnce() {
    const auto floor = floorOnly();
    for (int fps : {30, 60, 144, 240}) {
        const float dt = 1.0f / fps;
        engine::CharacterController player;
        // Approximately 60 ms before contact, with no previous ground grace.
        require(player.restore({{0,.14f,0},-2,false,engine::WaterState::Dry}), "Nao preparou aterrissagem.");
        player.update({{1,0,0},false,true}, dt, floor);
        bool launched = player.verticalVelocity() > 0;
        float apex = 0;
        int takeoffs = launched ? 1 : 0;
        float previous = player.verticalVelocity();
        for (int frame = 0; frame < fps * 2; ++frame) {
            player.update({{1,0,0}}, dt, floor);
            if (previous <= 0 && player.verticalVelocity() > 0) ++takeoffs;
            launched = launched || player.verticalVelocity() > 0;
            apex = std::max(apex, player.position().y);
            previous = player.verticalVelocity();
        }
        require(launched && takeoffs == 1 && apex > 1.48f && apex < 1.52f && player.grounded(),
            "Comando antes do contato foi perdido, repetido ou mudou a altura: FPS=" + std::to_string(fps));
        require(player.position().x > 7.5f, "Pulo pendente perdeu a direcao pressionada ao aterrissar.");
    }
}

void jumpBufferExpiresWithoutAnAirJump() {
    const auto floor = floorOnly();
    for (int fps : {30,60,144}) {
        const float dt = 1.0f / fps;
        engine::CharacterController player;
        player.reset({0,2,0});
        player.update({{},false,true},dt,floor);
        float maximumVelocity = player.verticalVelocity();
        for (int frame=0;frame<fps*2;++frame) {
            player.update({},dt,floor);
            maximumVelocity = std::max(maximumVelocity,player.verticalVelocity());
        }
        require(maximumVelocity <= 0 && player.grounded(), "Comando antigo virou salto no ar ou ao tocar o solo.");
    }
}

void jumpGraceAfterLeavingALedgeIsShortAndConsumed() {
    const std::vector<engine::Solid> ledge{{{{-10,-1,-5},{0,0,5}},GRAY}};
    for (int fps : {30,60,144,240}) for (bool late : {false,true}) {
        const float dt = 1.0f / fps;
        engine::CharacterController player;
        player.reset({.29f,0,0});
        player.update({},dt,ledge);
        require(player.grounded(), "Nao preparou apoio na borda.");
        while (player.grounded()) player.update({{1,0,0}},dt,ledge);
        const int waitFrames = static_cast<int>((late ? .14f : .02f) / dt);
        simulate(player, {{1,0,0}},ledge,waitFrames,dt);
        player.update({{0,0,-1},false,true},dt,ledge);
        if (late) require(player.verticalVelocity() < 0, "Tolerancia longa permitiu pulo durante a queda.");
        else {
            require(player.verticalVelocity() > 4 && player.horizontalVelocity().z < -3.9f &&
                std::abs(player.horizontalVelocity().x) < .001f, "Perdeu o pulo ou a direcao na saida da borda.");
            const auto before = player;
            player.update({{},false,true},dt,ledge);
            auto reference = before;
            reference.update({},dt,ledge);
            require(near(player.verticalVelocity(),reference.verticalVelocity(),.00001f), "Tolerancia permitiu um segundo impulso no ar.");
        }
    }
}

void pendingJumpIsClearedByPostureResetAndRestore() {
    const auto floor = floorOnly();
    for (int operation=0;operation<3;++operation) {
        engine::CharacterController player;
        player.restore({{0,.14f,0},-2,false,engine::WaterState::Dry});
        player.update({{},false,true},1.0f/240,floor);
        if (operation==0) player.reset({0,.14f,0});
        if (operation==1) require(player.restore(player.state()), "Restore rejeitou movimento valido.");
        if (operation==2) {
            engine::MovementInput crouch; crouch.crouch=true;
            player.update(crouch,1.0f/240,floor);
        }
        for (int frame=0;frame<120;++frame) {
            player.update({},1.0f/120,floor);
            require(player.verticalVelocity()<=0, "Comando anterior sobreviveu ao agachar, reset ou carregamento.");
        }
        require(player.grounded(), "Nao terminou a queda.");
    }
}

void ceilingCollision() {
    auto solids = floorOnly();
    solids.push_back({{{-2.0f, 2.1f, -2.0f}, {2.0f, 2.2f, 2.0f}}, GRAY});
    auto player = standingPlayer(solids);
    player.update({{}, false, true}, 1.0f / 120.0f, solids);
    for (int i = 0; i < 120; ++i) {
        player.update({}, 1.0f / 120.0f, solids);
        require(player.bounds().max.y <= 2.1001f, "A cabeca atravessou o teto.");
    }
    require(player.grounded(), "O jogador nao voltou ao chao depois de bater no teto.");
}

void thinWallAndSliding() {
    auto solids = floorOnly();
    solids.push_back({{{1.0f, 0.0f, -20.0f}, {1.01f, 4.0f, 20.0f}}, GRAY});
    auto player = standingPlayer(solids);
    simulate(player, {{1.0f, 0.0f, 1.0f}, true, false}, solids, 60, 1.0f / 60.0f);
    require(near(player.position().x, 0.7f), "O jogador atravessou a parede fina.");
    require(player.position().z > 4.8f, "O jogador nao deslizou pela parede.");

    // Um deslocamento maior que a espessura da parede ainda deve colidir.
    engine::CharacterConfig fast;
    fast.sprintSpeed = 1000.0f;
    engine::CharacterController fastPlayer(fast);
    fastPlayer.reset({0.0f, 0.0f, 0.0f});
    fastPlayer.update({{1.0f, 0.0f, 0.0f}, true, false}, 0.1f, solids);
    require(near(fastPlayer.position().x, 0.7f), "A varredura deixou atravessar a parede.");
}

void negativeAxisWall() {
    auto solids = floorOnly();
    solids.push_back({{{-1.02f, 0.0f, -10.0f}, {-1.0f, 4.0f, 10.0f}}, GRAY});
    auto player = standingPlayer(solids);
    simulate(player, {{-1.0f, 0.0f, 0.0f}, true, false}, solids, 60, 1.0f / 60.0f);
    require(near(player.position().x, -0.7f), "Colisao falhou no sentido negativo.");
}

void platformLandingAndFall() {
    auto solids = floorOnly();
    solids.push_back({{{-1.0f, 0.0f, -1.0f}, {1.0f, 1.0f, 1.0f}}, GRAY});
    engine::CharacterController player;
    player.reset({0.0f, 3.0f, 0.0f});
    simulate(player, {}, solids, 120, 1.0f / 120.0f);
    require(player.grounded() && near(player.position().y, 1.0f), "Nao aterrissou na plataforma.");
    simulate(player, {{1.0f, 0.0f, 0.0f}, false, false}, solids, 120, 1.0f / 60.0f);
    require(player.grounded() && near(player.position().y, 0.0f), "Nao caiu da plataforma para o chao.");
}

void collectibleRangeAndInventory() {
    engine::Scene scene;
    scene.items = {{{0.0f, 1.0f, 2.0f}, "perto", GOLD}, {{0.0f, 1.0f, -1.0f}, "longe", BLUE}};
    const Ray ray{{0.0f, 1.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    require(scene.findCollectible(ray, 2.0f) == -1, "Interacao ignorou o alcance.");
    require(scene.findCollectible(ray, 3.0f) == 0, "O item mais proximo nao foi encontrado.");
    require(scene.collect(0) && !scene.collect(0), "Item foi coletado mais de uma vez.");
    require(!scene.collect(-1) && !scene.collect(100), "Indice invalido foi aceito.");
    require(scene.collectedCount() == 1, "Contagem de coletados incorreta.");
    require(scene.findCollectible(ray, 3.0f) == -1, "Item coletado continua selecionavel.");
    require(scene.findCollectible(ray, 10.0f) == 1, "Segundo item nao foi encontrado.");
}

void interactionOcclusion() {
    engine::Scene scene;
    scene.items = {{{0.0f, 1.0f, 2.0f}, "oculto", GOLD}};
    scene.solids = {{{{-1.0f, 0.0f, 3.0f}, {1.0f, 2.0f, 3.1f}}, GRAY}};
    const Ray ray{{0.0f, 1.0f, 5.0f}, {0.0f, 0.0f, -1.0f}};
    require(scene.findCollectible(ray, 10.0f) == -1, "Foi possivel coletar atraves da parede.");
    scene.solids.clear();
    require(scene.findCollectible(ray, 10.0f) == 0, "O item nao ficou acessivel sem a parede.");
    const Ray miss{{0.0f, 1.0f, 5.0f}, {1.0f, 0.0f, 0.0f}};
    require(scene.findCollectible(miss, 10.0f) == -1, "O raio selecionou um item fora da mira.");
}

void zeroTimeDoesNotMove() {
    const auto solids = floorOnly();
    auto player = standingPlayer(solids);
    player.update({{1.0f, 0.0f, 0.0f}, true, true}, 0.0f, solids);
    require(near(player.position().x, 0.0f) && near(player.position().y, 0.0f), "Tempo zero moveu o jogador.");
    require(player.grounded(), "Tempo zero alterou o apoio.");
}

void stepAtFiftyCentimeters() {
    for (int fps : {30, 60, 144}) {
        for (const Vector3 direction : {Vector3{1, 0, 0}, Vector3{-1, 0, 0}, Vector3{0, 0, 1}, Vector3{0, 0, -1}}) {
            auto solids = floorOnly();
            BoundingBox step{{-3.0f, 0.0f, -3.0f}, {3.0f, 0.5f, 3.0f}};
            if (direction.x > 0) step.min.x = 1.0f;
            if (direction.x < 0) step.max.x = -1.0f;
            if (direction.z > 0) step.min.z = 1.0f;
            if (direction.z < 0) step.max.z = -1.0f;
            solids.push_back({step, GRAY});
            auto player = standingPlayer(solids);
            simulate(player, {direction, false, false}, solids, fps / 2, 1.0f / fps);
            require(near(player.position().y, 0.5f) && player.grounded(), "Nao subiu degrau de exatamente 50 cm.");
            require(Vector3DotProduct(player.position(), direction) > 1.8f, "Degrau bloqueou o avanco horizontal.");
        }
    }
}

void stepRejectsHigherObstacles() {
    for (float height : {0.501f, 0.65f}) {
        auto solids = floorOnly();
        solids.push_back({{{1.0f, 0.0f, -2.0f}, {3.0f, height, 2.0f}}, GRAY});
        auto player = standingPlayer(solids);
        simulate(player, {{1.0f, 0.0f, 0.0f}, true, false}, solids, 60, 1.0f / 60.0f);
        require(near(player.position().x, 0.7f) && near(player.position().y, 0.0f), "Subiu obstaculo acima de 50 cm.");
    }
}

void stairSequence() {
    auto solids = floorOnly();
    solids.push_back({{{1.0f, 0.0f, -1.0f}, {2.0f, 0.45f, 1.0f}}, GRAY});
    solids.push_back({{{2.0f, 0.0f, -1.0f}, {3.0f, 0.90f, 1.0f}}, GRAY});
    solids.push_back({{{3.0f, 0.0f, -1.0f}, {5.0f, 1.35f, 1.0f}}, GRAY});
    auto player = standingPlayer(solids);
    simulate(player, {{1.0f, 0.0f, 0.0f}, false, false}, solids, 60, 1.0f / 60.0f);
    require(near(player.position().x, 4.0f) && near(player.position().y, 1.35f), "Falhou ao subir degraus consecutivos.");
    require(player.grounded(), "Perdeu apoio no topo da escada.");
}

void stepChecksHeadroom() {
    for (float stepHeight : {0.1f, 0.25f}) {
        auto solids = floorOnly();
        solids.push_back({{{1.0f, 0.0f, -1.0f}, {3.0f, stepHeight, 1.0f}}, GRAY});
        solids.push_back({{{-1.0f, 1.95f, -2.0f}, {4.0f, 2.1f, 2.0f}}, GRAY});
        auto player = standingPlayer(solids);
        simulate(player, {{1.0f, 0.0f, 0.0f}, false, false}, solids, 30, 1.0f / 60.0f);
        require(player.bounds().max.y <= 1.95001f, "A subida atravessou o teto.");
        if (stepHeight < 0.15f) {
            require(near(player.position().y, stepHeight) && player.position().x > 1.8f,
                "Recusou degrau baixo com espaco suficiente.");
        } else {
            require(near(player.position().y, 0.0f) && near(player.position().x, 0.7f),
                "Subiu sem espaco para a cabeca.");
        }
    }
}

void stepRequiresGroundContact() {
    auto solids = floorOnly();
    solids.push_back({{{1.0f, 0.0f, -2.0f}, {3.0f, 0.5f, 2.0f}}, GRAY});
    engine::CharacterController player;
    player.reset({0.69f, 0.10f, 0.0f});
    auto falling = player.state(); falling.horizontalVelocity = {4,0,0};
    player.restore(falling);
    player.update({{1.0f, 0.0f, 0.0f}, false, false}, 1.0f / 120.0f, solids);
    require(player.position().y < 0.1f && !player.grounded(), "Subiu degrau enquanto estava no ar.");
    require(near(player.position().x, 0.7f), "Colisao lateral falhou durante a queda.");
}

void cameraModesAndZoom() {
    engine::PlayerCamera controller;
    const Vector3 eye{0.0f, 1.62f, 0.0f};
    require(!controller.thirdPerson(), "Camera deveria iniciar em primeira pessoa.");
    require(Vector3Distance(controller.view(eye, {}).position, eye) < 0.0001f, "Primeira pessoa saiu dos olhos.");
    controller.zoom(10.0f);
    require(near(controller.distance(), 4.0f), "Scroll alterou zoom em primeira pessoa.");
    controller.toggleMode();
    require(controller.thirdPerson() && Vector3Distance(controller.view(eye, {}).position, eye) > 4.0f,
        "Terceira pessoa nao afastou a camera.");
    controller.zoom(100.0f);
    require(near(controller.distance(), 1.5f), "Zoom ultrapassou distancia minima.");
    controller.zoom(-100.0f);
    require(near(controller.distance(), 8.0f), "Zoom ultrapassou distancia maxima.");
    controller.toggleMode();
    controller.toggleMode();
    require(near(controller.distance(), 8.0f), "Trocar camera perdeu o zoom escolhido.");
    controller.rotate({0.0f, -100000.0f});
    require(near(Vector3Length(controller.forward()), 1.0f) && controller.forward().y < 1.0f,
        "Rotacao deixou a direcao da camera invalida.");
}

void cameraAvoidsWallsAndFloor() {
    engine::PlayerCamera controller;
    controller.toggleMode();
    const Vector3 eye{0.0f, 1.62f, 0.0f};
    auto solids = floorOnly();
    solids.push_back({{{-4.0f, 0.0f, 2.0f}, {4.0f, 5.0f, 2.1f}}, GRAY});
    const auto nearWall = controller.view(eye, solids);
    require(nearWall.position.z < 1.82f && nearWall.position.z > 0.5f, "Camera atravessou a parede traseira.");
    const auto awayFromWall = controller.view(eye, floorOnly());
    require(awayFromWall.position.z > 3.0f, "Camera nao recuperou distancia sem obstaculo.");
    controller.rotate({0.0f, -10000.0f});
    require(controller.view(eye, floorOnly()).position.y >= 0.18f, "Camera atravessou o piso ao olhar para cima.");
}

void thirdPersonInteractionReach() {
    engine::Scene scene;
    const Vector3 eye{0.0f, 1.0f, 0.0f};
    const Ray sight{{0.0f, 1.0f, 8.0f}, {0.0f, 0.0f, -1.0f}};
    scene.items = {{{0.0f, 1.0f, 2.0f}, "proximo do jogador", GOLD}};
    require(scene.findReachableCollectible(sight, eye, 3.0f) == 0,
        "Distancia da camera impediu coleta proxima do jogador.");
    scene.items[0].position.z = 4.0f;
    require(scene.findReachableCollectible(sight, eye, 3.0f) == -1,
        "Camera distante aumentou o alcance do jogador.");
}

void thirdPersonCannotCollectAroundCorner() {
    engine::Scene scene;
    scene.items = {{{2.0f, 1.0f, 2.0f}, "atras da esquina", GOLD}};
    scene.solids = {{{{0.7f, 0.0f, 0.7f}, {1.3f, 2.0f, 1.3f}}, GRAY}};
    const Ray sight{{2.0f, 1.0f, 4.0f}, {0.0f, 0.0f, -1.0f}};
    require(scene.findCollectible(sight, 3.0f) == 0, "O item de teste deveria estar visivel para a camera.");
    require(scene.findReachableCollectible(sight, {0.0f, 1.0f, 0.0f}, 3.0f) == -1,
        "Coletou item que a camera ve mas a parede bloqueia para o jogador.");
}

void jumpHeightAcrossFrameRates() {
    const auto solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        auto player = standingPlayer(solids);
        player.update({{}, false, true}, 1.0f / fps, solids);
        float apex = player.position().y;
        for (int i = 0; i < fps * 2; ++i) {
            player.update({}, 1.0f / fps, solids);
            apex = std::max(apex, player.position().y);
        }
        require(apex > 1.48f && apex < 1.52f, "Pulo nao atingiu aproximadamente 1.5 m em todos os FPS.");
        require(player.grounded(), "Pulo nao retornou ao chao.");
    }
    engine::CharacterConfig upgraded;
    upgraded.jumpHeight = 2.0f;
    engine::CharacterController player(upgraded);
    player.reset({});
    player.update({}, 1.0f / 120.0f, solids);
    player.update({{}, false, true}, 1.0f / 120.0f, solids);
    float apex = 0;
    for (int i = 0; i < 240; ++i) {
        player.update({}, 1.0f / 120.0f, solids);
        apex = std::max(apex, player.position().y);
    }
    require(apex > 1.9f, "Configuracao da altura nao permite evoluir o pulo.");
}

void jumpHeightFollowsButtonRelease() {
    const auto floor = floorOnly();
    for (int fps : {30,60,144,240}) {
        std::vector<float> heights;
        for (float release : {0.0f,.06f,.18f,2.0f}) {
            auto player = standingPlayer(floor);
            float peak=0;
            bool released=false;
            for (int frame=0;frame<fps*2;++frame) {
                engine::MovementInput input;
                input.jumpPressed=frame==0;
                input.jumpReleased=!released && static_cast<float>(frame)/fps>=release;
                released=released||input.jumpReleased;
                player.update(input,1.0f/fps,floor);
                peak=std::max(peak,player.position().y);
            }
            require(player.grounded(), "Salto de altura variavel nao terminou no solo.");
            heights.push_back(peak);
        }
        require(heights[0]>.60f && heights[0]<.65f && heights[1]>heights[0]+.10f &&
            heights[2]>heights[1]+.15f && heights[3]>heights[2]+.12f && heights[3]>1.48f && heights[3]<1.52f,
            "Toque, meia pressao e salto completo nao produzem alturas progressivas: FPS="+std::to_string(fps));
    }
}

void airSteeringAndBrakingAreProgressive() {
    const auto floor = floorOnly();
    const engine::CharacterConfig config;
    for (int fps : {30,60,144,240}) {
        const float dt=1.0f/fps;
        auto player=standingPlayer(floor);
        player.update({{1,0,0},false,true},dt,floor);
        require(player.horizontalVelocity().x>3.9f, "Salto perdeu o impulso inicial.");
        const auto initial=player.horizontalVelocity();
        player.update({{0,0,1}},dt,floor);
        require(player.horizontalVelocity().x>3 && player.horizontalVelocity().z>0 &&
            Vector3Distance(initial,player.horizontalVelocity())<=config.airAcceleration*dt+.015f,
            "Controle no ar troca a direcao instantaneamente ou ignora o comando.");
        simulate(player,{{0,0,1}},floor,static_cast<int>(.25f*fps),dt);
        require(!player.grounded() && player.horizontalVelocity().z>2 && player.horizontalVelocity().x<2,
            "Nao conseguiu corrigir a direcao no voo.");
        const auto before=player.horizontalVelocity();
        player.update({},dt,floor);
        require(Vector3Length(player.horizontalVelocity())<Vector3Length(before) &&
            Vector3Length(player.horizontalVelocity())>Vector3Length(before)-config.airBraking*dt-.015f &&
            Vector3DotProduct(before,player.horizontalVelocity())>0, "Soltar WASD freia de forma brusca ou inverte o movimento.");
        auto vertical=standingPlayer(floor);
        vertical.update({{},false,true},dt,floor);
        simulate(vertical,{{-1,0,0}},floor,static_cast<int>(.20f*fps),dt);
        require(vertical.position().x<-.15f && vertical.horizontalVelocity().x<-2 && !vertical.grounded(),
            "Salto vertical ainda impede escolher uma direcao no ar.");
    }
}

void airControlCannotBoostTheSpeedByTogglingSprintOrDiagonals() {
    const auto floor=floorOnly();
    for (int fps : {30,60,144}) for (bool sprint : {false,true}) {
        auto player=standingPlayer(floor);
        player.update({{1,0,1},sprint,true},1.0f/fps,floor);
        const float limit=sprint?7.0f:4.0f;
        require(near(player.state().airSpeedLimit,limit), "Nao registrou o limite de decolagem.");
        for (int frame=0;frame<fps;++frame) {
            const Vector3 direction=frame<fps/3?Vector3{1,0,1}:frame<fps*2/3?Vector3{-1,0,-1}:Vector3{1,0,-1};
            player.update({direction,frame%2==0,false},1.0f/fps,floor);
            if (player.grounded()) break;
            require(Vector3Length(player.horizontalVelocity())<=limit+.002f && near(player.state().airSpeedLimit,limit),
                "Alternar Shift, virar ou usar diagonal aumentou o limite durante o voo.");
        }
    }
}

void shortBufferedJumpAndRepeatedPressCannotAddLift() {
    const auto floor=floorOnly();
    for (int fps : {30,60,144}) {
        const float dt=1.0f/fps;
        engine::CharacterController player;
        player.restore({{0,.14f,0},-2,false,engine::WaterState::Dry});
        engine::MovementInput tap;tap.jumpPressed=tap.jumpReleased=true;
        player.update(tap,dt,floor);
        float peak=player.position().y;
        int launches=player.verticalVelocity()>0?1:0;
        float previous=player.verticalVelocity();
        for (int frame=0;frame<fps*2;++frame) {
            player.update({},dt,floor);
            if (previous<=0 && player.verticalVelocity()>0) ++launches;
            previous=player.verticalVelocity();
            peak=std::max(peak,player.position().y);
        }
        require(launches==1 && peak>.60f && peak<.66f && player.grounded(),
            "Toque curto armazenado virou salto alto, foi perdido ou repetido.");
        player=standingPlayer(floor);
        player.update(tap,dt,floor);
        auto reference=player;
        player.update({{},false,true},dt,floor);
        reference.update({},dt,floor);
        require(near(player.verticalVelocity(),reference.verticalVelocity(),.00001f) &&
            near(player.position().y,reference.position().y,.00001f), "Apertar novamente reabriu a sustentacao ou aplicou pulo duplo.");
    }
}

void fasterDescentKeepsFullJumpHeightAndTerminalSpeed() {
    const auto floor=floorOnly();
    for (int fps : {30,60,144,240}) {
        auto config=ballisticConfig();config.terminalFallSpeed=0;
        auto tuned=config;tuned.fallGravityMultiplier=1.25f;
        float durations[2]{};
        for (int mode=0;mode<2;++mode) {
            auto player=standingPlayer(floor,mode?tuned:config);
            float peak=0;
            for (int frame=0;frame<fps*2;++frame) {
                engine::MovementInput input;input.jumpPressed=frame==0;
                player.update(input,1.0f/fps,floor);
                peak=std::max(peak,player.position().y);
                if (player.grounded()) {durations[mode]=static_cast<float>(frame+1)/fps;break;}
            }
            require(peak>1.48f && peak<1.52f,"Ajustar a descida alterou a altura maxima do salto.");
        }
        require(durations[1]<durations[0]-.02f,"Descida ajustada continua com o mesmo tempo de voo.");
        engine::CharacterConfig falling;
        engine::CharacterController player(falling);player.reset({0,3000,0});
        simulate(player,{}, {},fps*30,1.0f/fps);
        require(std::abs(player.verticalVelocity()+falling.terminalFallSpeed)<.01f,
            "Multiplicador de queda alterou a velocidade terminal configurada.");
    }
}

void airControlAgainstWallsKeepsTheSkeletonStable() {
    engine::Scene scene;scene.solids=floorOnly();
    scene.solids.push_back({{{1,0,-20},{1.01f,5,20}},GRAY});
    for (int fps : {30,60,144}) {
        auto player=standingPlayer(scene.solids);
        game::ExplorerAnimator animator;
        animator.update(player.position(),{1,0,0},{},true,false,0,scene);
        float furthestZ=0;
        for (int frame=0;frame<fps;++frame) {
            const auto previous=player.position();
            player.update({{1,0,1},true,frame==0},1.0f/fps,scene.solids);
            const auto velocity=Vector3Subtract(player.position(),previous);
            animator.update(player.position(),{1,0,0},{velocity.x*fps,player.verticalVelocity(),velocity.z*fps},
                player.grounded(),false,1.0f/fps,scene);
            for (const auto& foot : animator.pose().foot) {
                require(near(Vector3Distance(foot.hip,foot.knee),game::explorerThighLength,.001f) &&
                    near(Vector3Distance(foot.knee,foot.ankle),game::explorerShinLength,.001f), "Correcao no ar esticou as pernas.");
            }
            require(player.position().x<=.7001f && player.position().y<=1.52f,
                "Comando sustentado atravessou parede ou criou impulso vertical.");
            furthestZ=std::max(furthestZ,player.position().z);
        }
        require(furthestZ>2,"Parede bloqueou tambem o movimento tangencial.");
    }
}

void jumpOntoPlatforms() {
    for (int fps : {30,60,144}) for (float height : {1.0f, 1.25f, 1.75f}) for (bool sprint : {false,true}) {
        auto solids = floorOnly();
        // Take off far enough away for the feet to clear the face. Hitting
        // the wall first cancels forward momentum instead of climbing in air.
        solids.push_back({{{2.0f, 0.0f, -1.0f}, {9.0f, height, 1.0f}}, GRAY});
        auto player = standingPlayer(solids);
        if (sprint) {
            // At 7 m/s the takeoff must be farther back to clear the face
            // without a directional command after launch.
            player.reset({-1.3f,0,0});player.update({},1.0f/fps,solids);
        }
        player.update({{1,0,0},sprint,true},1.0f/fps,solids);
        simulate(player,{},solids,fps*2,1.0f/fps);
        if (height<=1.25f) require(player.position().x>2 && near(player.position().y,height) && player.grounded(),
            "Nao aterrissou na plataforma: altura="+std::to_string(height)+" FPS="+std::to_string(fps)+
            " corrida="+std::to_string(sprint)+" x="+std::to_string(player.position().x)+" y="+std::to_string(player.position().y));
        else {
            require(player.position().x<2 && near(player.position().y,0), "Salto base de 1.5 m subiu em plataforma de 1.75 m.");
            engine::CharacterConfig upgraded; upgraded.jumpHeight=2.0f;
            engine::CharacterController stronger(upgraded); stronger.reset({sprint?-1.3f:0,0,0});
            stronger.update({},1.0f/fps,solids);
            stronger.update({{1,0,0},sprint,true},1.0f/fps,solids);
            simulate(stronger,{},solids,fps*2,1.0f/fps);
            require(stronger.position().x>2 && near(stronger.position().y,height) && stronger.grounded(),
                "Aumentar a habilidade de salto nao permite subir em 1.75 m.");
        }
    }
}

void ascentClearsTheLedgeBeforeTestingForwardCollision() {
    auto solids=floorOnly();
    solids.push_back({{{1,0,-2},{4,1.25f,2}},GRAY});
    for (int fps : {30,60,144,240}) {
        engine::CharacterController player;
        engine::CharacterState state{{.7f,1.24f,0},4,false,engine::WaterState::Dry};
        state.horizontalVelocity={4,0,0};state.airSpeedLimit=4;
        require(player.restore(state),"Nao preparou cruzamento da borda.");
        player.update({{1,0,0}},1.0f/fps,solids);
        require(player.position().x>.7f+3.9f/fps && player.horizontalVelocity().x>3.9f && player.position().y>1.25f,
            "Colisao lateral usou a altura antiga dos pes e freou o salto ao liberar a borda.");
    }
}

void actualOneMeterTwentyFiveBlockCanBeReached() {
    game::SandboxLevel level;level.build();
    const auto platform=std::find_if(level.scene.solids.begin(),level.scene.solids.end(),[](const auto& solid) {
        return near(solid.bounds.min.x,13.1f) && near(solid.bounds.max.y,1.25f);
    });
    require(platform!=level.scene.solids.end(),"Bloco real de 1.25 m nao foi encontrado.");
    const auto box=platform->bounds;
    for (int fps : {30,60,144,240}) for (bool sprint : {false,true}) {
        const float x=(box.min.x+box.max.x)*.5f;
        const float startZ=box.max.z+(sprint?1.65f:.85f);
        engine::CharacterController player;
        player.reset({x,level.groundHeight(x,startZ),startZ});
        player.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        // Short approach retains actual running/walking speed at takeoff.
        for (int frame=0;frame<fps/10;++frame)
            player.update({{0,0,-1},sprint,false},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        require(player.horizontalVelocity().z<-(sprint?6.8f:3.8f),"Aproximacao foi bloqueada antes do pulo.");
        player.update({{0,0,-1},sprint,true},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        bool landed=false;
        for (int frame=0;frame<fps*2;++frame) {
            player.update({{0,0,-1},sprint,false},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
            if (player.grounded() && near(player.position().y,1.25f)) {landed=true;break;}
        }
        require(landed && player.position().z<box.max.z && player.position().z>box.min.z-.3f,
            "Nao subiu no bloco real de 1.25 m andando/correndo: FPS="+std::to_string(fps));
    }
}

void ballisticFlightMatchesAnalyticalTrajectory() {
    const auto floor=floorOnly();
    auto config=ballisticConfig(); config.terminalFallSpeed=0;
    const float launch=std::sqrt(2*config.gravity*config.jumpHeight);
    const float duration=2*launch/config.gravity;
    for (int fps : {24,30,60,144,240}) {
        engine::CharacterController player(config);
        player.reset({}); player.update({},1.0f/fps,floor);
        bool landed=false;
        for (int frame=1;frame<=fps*2;++frame) {
            player.update(frame==1 ? engine::MovementInput{{1,0,0},false,true} : engine::MovementInput{},1.0f/fps,floor);
            const float t=static_cast<float>(frame)/fps;
            if (player.grounded()) {
                require(std::abs(t-duration)<1.0f/fps+.002f,"Tempo de voo diverge da trajetoria balistica.");
                require(std::abs(player.position().x-config.walkSpeed*duration)<config.walkSpeed/fps+.01f,"Alcance horizontal incorreto.");
                landed=true;break;
            }
            require(near(player.position().x,config.walkSpeed*t,.001f) &&
                near(player.position().y,launch*t-.5f*config.gravity*t*t,.001f) &&
                near(player.verticalVelocity(),launch-config.gravity*t,.001f),
                "Trajetoria sem arrasto nao corresponde a x=vx*t, y=v0*t-g*t²/2 em FPS="+std::to_string(fps));
        }
        require(landed,"Trajetoria balistica nao terminou no solo.");
    }
}

void airborneInputCannotBrakeSteerOrBoost() {
    const auto floor=floorOnly();
    for (int fps : {30,60,144}) {
        auto approach=standingPlayer(floor,ballisticConfig());
        simulate(approach,{{1,0,0},true,false},floor,fps/4,1.0f/fps);
        auto held=approach,released=approach;
        held.update({{1,0,0},true,true},1.0f/fps,floor);
        released.update({{},false,true},1.0f/fps,floor);
        require(Vector3Distance(held.position(),released.position())<.00001f &&
            Vector3Distance(held.horizontalVelocity(),released.horizontalVelocity())<.00001f && released.horizontalVelocity().x>6.9f,
            "Soltar movimento/Shift no instante da decolagem apagou o impulso da corrida.");
        auto player=standingPlayer(floor,ballisticConfig());
        player.update({{1,0,1},true,true},1.0f/fps,floor);
        for (int frame=0;frame<fps/5;++frame) player.update({},1.0f/fps,floor);
        const auto referenceStart=player;
        for (int control=0;control<4;++control) {
            auto reference=referenceStart, controlled=referenceStart;
            engine::MovementInput input{};
            if(control==1) input={{-1,0,-1},true,false};
            if(control==2) input={{-1,0,1},false,true};
            if(control==3) input={{1,0,0},true,false,false,true};
            for(int frame=0;frame<fps/5;++frame) {
                reference.update({},1.0f/fps,floor); controlled.update(input,1.0f/fps,floor);
                require(!controlled.grounded() && Vector3Distance(reference.position(),controlled.position())<.00001f &&
                    Vector3Distance(reference.horizontalVelocity(),controlled.horizontalVelocity())<.00001f &&
                    near(reference.verticalVelocity(),controlled.verticalVelocity(),.00001f),
                    "Teclas aplicaram freio, motor, giro ou segundo pulo em voo.");
            }
        }
        auto vertical=standingPlayer(floor,ballisticConfig());
        vertical.update({{},false,true},1.0f/fps,floor);
        simulate(vertical,{{1,0,0},true,false},floor,fps/3,1.0f/fps);
        require(near(vertical.position().x,0,.00001f),"Personagem parado passou a voar horizontalmente pelo teclado.");
    }
}

void jumpUsesThePressedDirectionAtTakeoff() {
    const auto floor=floorOnly();
    const std::vector<Vector3> directions{{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{1,0,1},{-1,0,-1}};
    for(int fps : {30,60,144}) for(bool sprint : {false,true}) for(const auto inputDirection : directions) {
        const auto direction=Vector3Normalize(inputDirection);
        for(bool moving : {false,true}) {
            auto player=standingPlayer(floor);
            if(moving) simulate(player,{{-direction.z,0,direction.x},sprint,false},floor,fps/5,1.0f/fps);
            const auto start=player.position();
            player.update({inputDirection,sprint,true},1.0f/fps,floor);
            const auto velocity=player.horizontalVelocity();
            const float intendedSpeed=sprint?7.0f:4.0f;
            require(!player.grounded() && Vector3DotProduct(Vector3Normalize(velocity),direction)>.999f &&
                Vector3Length(velocity)>intendedSpeed*.98f && Vector3Length(velocity)<=intendedSpeed+.001f &&
                Vector3DotProduct(Vector3Subtract(player.position(),start),direction)>0,
                "Impulso do salto nao respeita a tecla pressionada ao decolar, parado ou mudando de direcao.");
        }
    }
}

void jumpingAgainstLowObstaclesCanClearTheEdge() {
    for(int fps : {30,60,144}) for(bool sprint : {false,true}) for(int axis : {0,2}) for(float sign : {-1.0f,1.0f})
    for(float height : {.65f,1.0f,1.25f}) {
        auto solids=floorOnly();
        Vector3 low{-5,0,-5},high{5,height,5},root{},direction{};
        if(axis==0) { low.x=sign>0?1:-8;high.x=sign>0?8:-1;root.x=sign*.7f;direction.x=sign; }
        else { low.z=sign>0?1:-8;high.z=sign>0?8:-1;root.z=sign*.7f;direction.z=sign; }
        solids.push_back({{low,high},GRAY});
        engine::CharacterController player;player.reset(root);player.update({},1.0f/fps,solids);
        // Simulate holding movement into the face before jumping: collision
        // has removed the approach speed, which must not disable this jump.
        simulate(player,{direction,sprint,false},solids,fps/5,1.0f/fps);
        require(Vector3Length(player.horizontalVelocity())<.001f,"Nao preparou apoio encostado no obstaculo.");
        player.update({direction,sprint,true},1.0f/fps,solids);
        bool landedOnTop=false;
        for(int frame=0;frame<fps*2;++frame) {
            player.update({direction,sprint,false},1.0f/fps,solids);
            require(player.position().y<=1.52f,"Assistencia de borda elevou artificialmente o salto.");
            if(player.grounded()&&near(player.position().y,height)) {landedOnTop=true;break;}
        }
        require(landedOnTop,"Pulo encostado em obstaculo baixo nao recuperou avanco apos os pes passarem da borda.");
    }
}

void airControlRespectsClearanceAndCanCorrectALanding() {
    for(int fps : {30,60,144}) for(int scenario=0;scenario<4;++scenario) {
        auto solids=floorOnly();
        const float height=scenario==0?1.75f:1.0f;
        solids.push_back({{{1,0,-5},{8,height,5}},GRAY});
        if(scenario==1) solids.push_back({{{-1,2,-5},{8,2.1f,5}},GRAY});
        engine::CharacterController player;
        player.reset({.7f,scenario==3?1.12f:0,0});
        if(scenario==3) {auto state=player.state();state.verticalVelocity=-.1f;player.restore(state);}
        else {player.update({},1.0f/fps,solids);player.update({{1,0,0},false,true},1.0f/fps,solids);}
        bool assisted=false;
        for(int frame=0;frame<fps*2;++frame) {
            const auto input=scenario==2?engine::MovementInput{}:engine::MovementInput{{1,0,0}};
            player.update(input,1.0f/fps,solids);
            if(player.position().x>.701f) assisted=true;
            if(player.grounded()) break;
        }
        if (scenario==3) require(assisted && near(player.position().y,1) && player.grounded(),
            "Controle no ar nao permite corrigir a aterrissagem sobre uma plataforma livre.");
        else require(!assisted,"Controle no ar atravessou parede alta/teto ou avancou sem comando apos o contato.");
    }
}

void diagonalJumpEdgesKeepTheirSpeedLimit() {
    for(int fps : {30,60,144}) for(bool sprint : {false,true}) for(float sx : {-1.0f,1.0f}) for(float sz : {-1.0f,1.0f}) {
        auto solids=floorOnly();
        solids.push_back({{{sx>0?1.0f:-8.0f,0,sz>0?1.0f:-8.0f},{sx>0?8.0f:-1.0f,1,sz>0?8.0f:-1.0f}},GRAY});
        engine::CharacterController player;player.reset({sx*.7f,0,sz*.7f});player.update({},1.0f/fps,solids);
        player.update({{sx,0,sz},sprint,true},1.0f/fps,solids);
        bool landed=false;
        for(int frame=0;frame<fps*2;++frame) {
            player.update({{sx,0,sz},sprint,false},1.0f/fps,solids);
            require(Vector3Length(player.horizontalVelocity())<=(sprint?7.0f:4.0f)+.001f,"Assistencia na quina acelerou a diagonal.");
            if(player.grounded()&&near(player.position().y,1)) {landed=true;break;}
        }
        require(landed,"Pulo diagonal ficou preso na quina mesmo apos superar a altura da borda.");
    }
}

void walkingOffLedgesConservesMomentum() {
    auto solids=floorOnly();
    solids.push_back({{{-2,0,-2},{1,2,2}},GRAY});
    auto config=ballisticConfig();config.terminalFallSpeed=0;
    for(int fps : {30,60,144}) {
        engine::CharacterController player(config);player.reset({0,2,0});player.update({},1.0f/fps,solids);
        int frames=0;
        do {player.update({{1,0,0}},1.0f/fps,solids);++frames;} while(player.grounded()&&frames<fps);
        require(!player.grounded() && near(player.horizontalVelocity().x,4),"Sair da borda perdeu o impulso da caminhada.");
        const auto start=player.position();
        simulate(player,{{-1,0,0},true,false},solids,fps/5,1.0f/fps);
        require(player.position().x>start.x+.7f && player.position().y<start.y && near(player.horizontalVelocity().x,4),
            "Trocar de direcao durante a queda reverteu o impulso recebido no solo.");
    }
}

void quadraticDragMatchesTerminalFallSolution() {
    auto config=ballisticConfig();
    const double g=config.gravity,terminal=config.terminalFallSpeed;
    for(int fps : {30,60,144,240}) {
        engine::CharacterController player(config);player.reset({0,3000,0});
        float previous=0;
        for(int frame=1;frame<=fps*30;++frame) {
            player.update({},1.0f/fps,{});
            require(player.verticalVelocity()<=previous+.00001f && player.verticalVelocity()>=-terminal-.003,
                "Queda nao converge suavemente para a velocidade terminal.");
            previous=player.verticalVelocity();
            if(frame%fps==0) {
                const double t=static_cast<double>(frame)/fps;
                const double expectedV=-terminal*std::tanh(g*t/terminal);
                const double expectedY=3000-terminal*terminal/g*std::log(std::cosh(g*t/terminal));
                require(std::abs(player.verticalVelocity()-expectedV)<.003 && std::abs(player.position().y-expectedY)<.12,
                    "Queda com arrasto diverge da solucao analitica em FPS="+std::to_string(fps));
            }
        }
        require(std::abs(player.verticalVelocity()+terminal)<.01f,"Queda longa continua acelerando sem limite.");
    }
}

void airborneWallContactPreservesTangentialMomentum() {
    auto solids=floorOnly();
    solids.push_back({{{2,0,-100},{2.01f,10,100}},GRAY});
    for(int fps : {30,60,144}) {
        auto player=standingPlayer(solids,ballisticConfig());
        player.update({{1,0,1},true,true},1.0f/fps,solids);
        simulate(player,{{-1,0,0},true,false},solids,fps/2,1.0f/fps);
        require(!player.grounded() && near(player.position().x,1.7f) && near(player.horizontalVelocity().x,0) &&
            player.horizontalVelocity().z>4.7f && player.position().z>2,
            "Impacto aereo atravessou a parede, refletiu ou apagou o movimento tangente.");
    }
}

void fastFallsCannotTunnelThroughThinPlatforms() {
    const std::vector<engine::Solid> thinFloor{{{{-100,-.01f,-100},{100,0,100}},GRAY}};
    for(int fps : {10,30,60,144}) {
        engine::CharacterController player;
        engine::CharacterState state{{0,20,0},-90,false,engine::WaterState::Dry};
        state.horizontalVelocity={7,0,0};player.restore(state);
        for(int frame=0;frame<fps;++frame) {
            player.update({},1.0f/fps,thinFloor);
            require(player.position().y>=-.0001f,"Queda rapida atravessou plataforma de 1 cm.");
        }
        require(player.grounded() && near(player.position().y,0) && near(player.verticalVelocity(),0),
            "Queda rapida nao terminou em apoio estavel.");
    }
}

void inventoryCapacityAndFullCollection() {
    game::Inventory inventory;
    require(inventory.capacity() == 16 && inventory.usedSlots() == 0, "Inventario nao iniciou com 16 slots vazios.");
    for (int i = 0; i < 16; ++i) {
        require(inventory.add({"item " + std::to_string(i), GOLD, engine::ItemKind::Crystal}), "Slot livre foi recusado.");
    }
    require(inventory.usedSlots() == 16 && !inventory.add({"extra", BLUE}), "Inventario aceitou o decimo setimo item.");
    engine::Scene scene;
    scene.items = {{{0, 1, 0}, "deve ficar no mundo", GOLD}};
    require(!inventory.collect(scene, 0) && !scene.items[0].collected,
        "Inventario cheio removeu um item do mundo.");
}

void inventoryMovingAndSwapping() {
    game::Inventory inventory;
    inventory.add({"madeira", BROWN, engine::ItemKind::Wood});
    inventory.add({"erva", GREEN, engine::ItemKind::Herb});
    require(inventory.move(0, 15) && !inventory.slot(0) && inventory.slot(15)->name == "madeira",
        "Mover para slot vazio perdeu o item.");
    require(inventory.move(15, 1) && inventory.slot(1)->name == "madeira" && inventory.slot(15)->name == "erva",
        "Troca de slots nao preservou os dois itens.");
    require(inventory.slot(15)->kind == engine::ItemKind::Herb && inventory.usedSlots() == 2,
        "A movimentacao alterou o tipo ou a contagem.");
    require(!inventory.move(0, 3) && !inventory.move(20, 1) && !inventory.move(1, 20),
        "Slot vazio ou indice invalido foi aceito.");
}

void inventoryCollectionAndReset() {
    game::Inventory inventory;
    engine::Scene scene;
    scene.items = {{{0, 1, 0}, "cristal", SKYBLUE, false, engine::ItemKind::Crystal}};
    require(inventory.collect(scene, 0) && scene.items[0].collected && inventory.slot(0)->name == "cristal",
        "Coleta nao foi transferida para o primeiro slot livre.");
    require(!inventory.collect(scene, 0) && !inventory.collect(scene, -1) && !inventory.collect(scene, 10),
        "Coleta duplicada ou invalida foi aceita.");
    inventory.clear();
    require(inventory.capacity() == 16 && inventory.usedSlots() == 0, "Reiniciar alterou capacidade ou reteve itens.");
    require(inventory.add({"novo", GOLD}) && inventory.slot(0)->name == "novo", "Slot nao foi reutilizado depois de limpar.");
}

void levelTerrainAndItemPlacement() {
    game::SandboxLevel level;
    level.build();
    require(level.scene.items.size() == 12 && level.scene.items.size() <= game::Inventory{}.capacity(),
        "Itens de teste nao cabem no inventario inicial.");
    require(level.groundHeight(-15, -12) > 2.0f && level.groundHeight(6, -6) < 0,
        "O cenario nao possui colina e ravina reais.");
    auto player = engine::CharacterController{};
    player.reset(level.spawn());
    player.update({}, 1.0f / 60.0f, level.scene.solids, level.scene.terrain.get());
    require(player.grounded(), "Posicao inicial nao possui chao.");
    for (const auto& item : level.scene.items) {
        const auto bounds = item.bounds();
        bool supported = near(level.groundHeight(item.position.x, item.position.z), bounds.min.y);
        for (const auto& solid : level.scene.solids) {
            const auto& box = solid.bounds;
            const bool insideX = item.position.x >= box.min.x && item.position.x <= box.max.x;
            const bool insideZ = item.position.z >= box.min.z && item.position.z <= box.max.z;
            if (insideX && insideZ && near(box.max.y, bounds.min.y)) supported = true;
            const bool penetration = bounds.max.x > box.min.x + 0.001f && bounds.min.x < box.max.x - 0.001f &&
                bounds.max.y > box.min.y + 0.001f && bounds.min.y < box.max.y - 0.001f &&
                bounds.max.z > box.min.z + 0.001f && bounds.min.z < box.max.z - 0.001f;
            require(!penetration, "Item dentro de um solido: " + item.name);
        }
        require(supported, "Item flutuando sem apoio: " + item.name);
    }
}

void walkAcrossBridgeToRuins() {
    game::SandboxLevel level;
    level.build();
    engine::CharacterController player;
    player.reset(level.spawn());
    player.update({}, 1.0f / 60.0f, level.scene.solids, level.scene.terrain.get());
    simulate(player, {{0, 0, -1}, false, false}, level.scene.solids, 400, 1.0f / 60.0f, level.scene.terrain.get());
    require(player.position().z < -14.0f && near(player.position().y, 1.2f) && player.grounded(),
        "Rota do acampamento pela ponte e escada das ruinas ficou bloqueada.");
}

engine::HeightField slopingTerrain(float gradient) {
    engine::HeightField terrain(32, 16, 0.5f, {-4, -4});
    for (int z = 0; z <= terrain.rows(); ++z) for (int x = 0; x <= terrain.columns(); ++x) {
        terrain.setSample(x, z, terrain.vertex(x, z).x * gradient);
    }
    return terrain;
}

void takeoffKeepsRunningMomentumWhenSprintIsReleased() {
    const auto floor = floorOnly();
    for (int fps : {30,60,144,240}) {
        auto player = standingPlayer(floor);
        simulate(player,{{1,0,0},true,false},floor,fps/4,1.0f/fps);
        const auto before = player.position();
        player.update({{1,0,0},false,true},1.0f/fps,floor);
        require(!player.grounded() && player.horizontalVelocity().x>6.8f &&
            player.position().x-before.x>6.8f/fps && player.state().airSpeedLimit>6.9f,
            "Soltar Shift junto ao pulo reduziu instantaneamente o impulso da corrida.");
    }
}

void uphillTakeoffDoesNotFreezeHorizontalMovement() {
    for (float gradient : {.25f,.45f,.60f}) for (int fps : {30,60,144,240}) {
        auto terrain = slopingTerrain(gradient);
        engine::CharacterController player;
        player.reset({0,0,0});player.update({},1.0f/fps,{},&terrain);
        simulate(player,{{1,0,0},true,false},{},fps/4,1.0f/fps,&terrain);
        const auto before = player.position();
        player.update({{1,0,0},true,true},1.0f/fps,{},&terrain);
        require(!player.grounded() && player.position().x-before.x>6.8f/fps && player.horizontalVelocity().x>6.8f,
            "Decolagem na encosta cancelou o avanco: inclinacao="+std::to_string(gradient)+" FPS="+std::to_string(fps));
        for (int frame=0;frame<fps/10;++frame) {
            const auto previous = player.position();
            player.update({{1,0,0},true,false},1.0f/fps,{},&terrain);
            require(player.position().x-previous.x>6.7f/fps && player.horizontalVelocity().x>6.7f,
                "Corrida perdeu continuidade durante a subida do salto na encosta.");
        }
    }
    game::SandboxLevel level;level.build();
    for (int fps : {30,60,144}) {
        engine::CharacterController player;
        player.reset({-19,level.groundHeight(-19,-12),-12});
        player.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get());
        simulate(player,{{1,0,0},true,false},level.scene.solids,fps*3/10,1.0f/fps,level.scene.terrain.get());
        const auto before=player.position();
        player.update({{1,0,0},false,true},1.0f/fps,level.scene.solids,level.scene.terrain.get());
        require(!player.grounded() && player.verticalVelocity()>4 && player.position().x-before.x>6.8f/fps,
            "Salto na colina real nao decolou com continuidade: FPS="+std::to_string(fps)+" vy="+std::to_string(player.verticalVelocity()));
    }
}

void terrainInterpolationAndRaycast() {
    engine::HeightField terrain(1, 1, 1, {});
    terrain.setSample(0, 0, 0); terrain.setSample(1, 0, 1);
    terrain.setSample(0, 1, 2); terrain.setSample(1, 1, 4);
    require(near(terrain.heightAt(0.25f, 0.25f), 0.75f) && near(terrain.heightAt(0.75f, 0.75f), 2.75f),
        "Altura nao coincide com os dois triangulos da malha.");
    const auto hit = terrain.raycast({{0.75f, 8, 0.75f}, {0, -2, 0}}, 10);
    require(hit.hit && near(hit.point.y, 2.75f) && near(hit.distance, 5.25f), "Raio vertical nao encontrou a superficie real.");
    require(!terrain.raycast({{2, 8, 2}, {0, -1, 0}}, 10).hit, "Raio fora dos limites atingiu o terreno.");
    require(!terrain.raycast({{0.5f, 8, 0.5f}, {0, 1, 0}}, 10).hit, "Raio apontando ao ceu encontrou chao.");
}

void terrainObliqueRaysAndChanges() {
    auto terrain = slopingTerrain(0.3f);
    for (int i = 0; i < 12; ++i) {
        const Vector3 destination{-1.0f + i * 0.3f, 0, -1.1f + i * 0.17f};
        const Vector3 target{destination.x, terrain.heightAt(destination.x, destination.z), destination.z};
        const Vector3 origin{-3.5f, 6, -3.5f};
        const Vector3 direction = Vector3Subtract(target, origin);
        const auto hit = terrain.raycast({origin, direction}, 20);
        require(hit.hit && Vector3Distance(hit.point, target) < 0.003f, "DDA errou um raio obliquo atravessando celulas.");
    }
    const auto revision = terrain.revision();
    terrain.setSample(8, 8, 2.0f);
    require(terrain.revision() > revision && near(terrain.heightAt(0, 0), 2), "Alteracao de altura nao atualizou consultas/revisao.");
    const auto hit = terrain.raycast({{0, 5, 0}, {0, -1, 0}}, 10);
    require(hit.hit && near(hit.point.y, 2), "Raio continuou usando o terreno anterior a alteracao.");
}

void walkingSmoothSlopes() {
    const auto terrain = slopingTerrain(0.4f);
    for (int fps : {30, 60, 144}) {
        engine::CharacterController player;
        player.reset({0, 0, 0});
        player.update({}, 1.0f / fps, {}, &terrain);
        for (int i = 0; i < fps; ++i) {
            player.update({{1, 0, 0}, false, false}, 1.0f / fps, {}, &terrain);
            require(player.grounded(), "Perdeu contato ao subir uma encosta suave.");
        }
        require(near(player.position().x, 4) && std::abs(player.position().y - 1.678f) < 0.01f,
            "Caminhada nao acompanhou a altura da encosta.");
        for (int i = 0; i < fps; ++i) {
            player.update({{-1, 0, 0}, false, false}, 1.0f / fps, {}, &terrain);
            require(player.grounded(), "Perdeu contato ao descer uma encosta suave.");
        }
        require(near(player.position().x, 0), "Descida ficou bloqueada.");
    }
}

void slopeHeadroomAndCamera() {
    const auto terrain = slopingTerrain(0.2f);
    const std::vector<engine::Solid> ceiling{{{{-2, 1.95f, -2}, {10, 2.2f, 2}}, GRAY}};
    engine::CharacterController player;
    player.reset({});
    player.update({}, 1.0f / 60, ceiling, &terrain);
    simulate(player, {{1, 0, 0}, false, false}, ceiling, 120, 1.0f / 60, &terrain);
    require(player.bounds().max.y <= 1.951f && player.position().x < 1, "Acompanhou encosta atraves de um teto.");
    engine::PlayerCamera camera;
    camera.toggleMode();
    camera.rotate({0, -10000});
    const auto view = camera.view({0, 1.62f, 0}, {}, &terrain);
    require(view.position.y >= terrain.heightAt(view.position.x, view.position.z) + 0.18f,
        "Camera em terceira pessoa atravessou a superficie suave.");
}

void terrainOccludesCollection() {
    engine::Scene scene;
    scene.terrain = std::make_shared<engine::HeightField>(20, 20, 0.5f, Vector2{-5, -5});
    for (int z = 0; z <= 20; ++z) for (int x = 0; x <= 20; ++x) {
        const auto p = scene.terrain->vertex(x, z);
        scene.terrain->setSample(x, z, 2.0f * std::exp(-p.z * p.z));
    }
    scene.items = {{{0, 1.5f, -3}, "atras da colina", GOLD}};
    require(scene.findCollectible({{0, 1.5f, 3}, {0, 0, -1}}, 10) == -1, "Foi possivel selecionar item atravessando a colina.");
}

void waterDepthAndMovement() {
    engine::WaterSurface water;
    water.level = 0;
    for (int fps : {30, 60, 144}) {
        const auto dryFloor = floorOnly();
        auto dry = standingPlayer(dryFloor);
        for (int i = 0; i < fps; ++i) dry.update({{1, 0, 0}}, 1.0f / fps, dryFloor, nullptr, &water);
        require(dry.waterState() == engine::WaterState::Dry && near(dry.position().x, 4), "Agua alterou a caminhada em solo seco.");
        auto shallow = floorOnly();
        shallow[0].bounds.max.y = -0.6f;
        engine::CharacterController wader;
        wader.reset({0, -0.6f, 0});
        for (int i = 0; i < fps; ++i) wader.update({{1, 0, 0}}, 1.0f / fps, shallow, nullptr, &water);
        require(wader.waterState() == engine::WaterState::Wading && wader.grounded(), "Agua rasa nao manteve apoio no fundo.");
        require(wader.position().x > 2.5f && wader.position().x < 3.1f, "Agua rasa nao reduziu a velocidade.");
    }
}

void swimmingBuoyancyAndSurface() {
    engine::WaterSurface water;
    water.level = 0;
    for (int fps : {30, 60, 144}) {
        engine::CharacterController player;
        player.reset({0, 4, 0});
        for (int i = 0; i < fps * 6; ++i) player.update({}, 1.0f / fps, {}, nullptr, &water);
        require(player.waterState() == engine::WaterState::Swimming && !player.grounded(), "Queda na agua nao iniciou natacao.");
        require(std::abs(player.position().y + water.floatDepth) < 0.015f && player.eyePosition().y > 0.4f,
            "Flutuacao nao estabilizou com a cabeca acima da agua.");
        const float x = player.position().x;
        for (int i = 0; i < fps; ++i) player.update({{1, 0, 0}}, 1.0f / fps, {}, nullptr, &water);
        require(near(player.position().x - x, water.swimSpeed), "Velocidade de natacao depende do FPS.");
        const float slowX = player.position().x;
        for (int i = 0; i < fps; ++i) player.update({{1, 0, 0}, true, false, true}, 1.0f / fps, {}, nullptr, &water);
        require(near(player.position().x - slowX, water.fastSwimSpeed), "Shift nao acelera a natacao.");
        require(player.position().y > -1 && player.position().y < -0.7f, "Espaco nao respeita a superficie da agua.");
    }
}

void beachEntryAndExit() {
    engine::WaterSurface water;
    water.level = 0;
    auto terrain = slopingTerrain(-0.25f);
    for (int fps : {30, 60, 144}) {
        engine::CharacterController player;
        player.reset({-2, terrain.heightAt(-2, 0), 0});
        for (int i = 0; i < fps * 8; ++i) player.update({{1, 0, 0}}, 1.0f / fps, {}, &terrain, &water);
        require(player.position().x > 12 && player.waterState() == engine::WaterState::Swimming,
            "Praia bloqueou a entrada no mar.");
        for (int i = 0; i < fps * 10; ++i) player.update({{-1, 0, 0}}, 1.0f / fps, {}, &terrain, &water);
        require(player.position().x < -1 && player.grounded() && player.waterState() == engine::WaterState::Dry,
            "Nadador ficou preso ao tentar voltar para a praia: x=" + std::to_string(player.position().x) + " y=" + std::to_string(player.position().y));
    }
}

void swimmingCollisionsAndBridge() {
    engine::WaterSurface water;
    water.level = 0;
    engine::CharacterController swimmer;
    swimmer.reset({0, -1.08f, 0});
    const std::vector<engine::Solid> wall{{{{2, -5, -3}, {2.1f, 3, 3}}, GRAY}};
    for (int i = 0; i < 300; ++i) swimmer.update({{1, 0, 0}}, 1.0f / 60, wall, nullptr, &water);
    require(swimmer.position().x <= 1.701f, "Nadador atravessou uma parede.");
    game::SandboxLevel level;
    level.build();
    engine::CharacterController walker;
    walker.reset(level.spawn());
    for (int i = 0; i < 400; ++i) {
        walker.update({{0, 0, -1}}, 1.0f / 60, level.scene.solids, level.scene.terrain.get(), &level.water);
        require(walker.waterState() == engine::WaterState::Dry, "Agua debaixo da ponte iniciou natacao em cima dela.");
    }
    require(walker.position().z < -14 && walker.grounded(), "Agua impediu acesso as ruinas pela ponte.");
}

void islandHasOpenCoast() {
    game::SandboxLevel level;
    level.build();
    for (Vector2 p : {Vector2{40, 0}, {-40, 0}, {0, 40}, {0, -40}})
        require(level.groundHeight(p.x, p.y) < level.water.level - 1.5f, "A ilha nao esta cercada por agua profunda.");
    engine::CharacterController player;
    player.reset(level.spawn());
    for (int i = 0; i < 1800; ++i)
        player.update({{0, 0, 1}}, 1.0f / 60, level.scene.solids, level.scene.terrain.get(), &level.water);
    require(player.position().z > 65 && player.waterState() == engine::WaterState::Swimming,
        "Uma barreira invisivel ainda bloqueia o litoral ou o fim da malha.");
}

void feetGroundAndSteps() {
    engine::Scene scene;
    scene.terrain = std::make_shared<engine::HeightField>(slopingTerrain(0.4f));
    game::ExplorerAnimator animator;
    animator.update({0, 0.078f, 0}, {0, 0, 1}, {}, true, false, 0, scene);
    const auto& pose = animator.pose();
    for (const auto& foot : pose.foot) {
        require(near(foot.sole.y, scene.terrain->heightAt(foot.sole.x, foot.sole.z) + 0.012f), "Pe nao apoiou na altura do terreno.");
        require(Vector3DotProduct(foot.normal, scene.terrain->normalAt(foot.sole.x, foot.sole.z)) > 0.999f,
            "Sola nao acompanhou a inclinacao do chao.");
    }
    require(pose.foot[1].sole.y > pose.foot[0].sole.y + 0.09f, "Os dois pes ainda usam uma unica altura.");
    scene.terrain.reset();
    scene.solids = floorOnly();
    scene.solids.push_back({{{0.02f, 0, -1}, {1, 0.4f, 1}}, GRAY});
    animator.reset();
    animator.update({0, 0.4f, 0}, {0, 0, 1}, {}, true, false, 0, scene);
    require(near(animator.pose().foot[0].sole.y, 0.012f) && near(animator.pose().foot[1].sole.y, 0.412f),
        "Apoio independente nao encontrou o topo do degrau.");
}

void feetPlantingAndAirbornePose() {
    engine::Scene scene;
    scene.solids = floorOnly();
    game::ExplorerAnimator animator;
    animator.update({}, {0, 0, 1}, {}, true, false, 0, scene);
    const auto initial = animator.pose().foot[0].sole;
    for (int i = 1; i <= 4; ++i) {
        animator.update({0, 0, i * 4.0f / 60}, {0, 0, 1}, {0, 0, 4}, true, false, 1.0f / 60, scene);
        require(animator.pose().foot[0].planted && Vector3Distance(animator.pose().foot[0].sole, initial) < 0.001f,
            "Pe de apoio patina junto com o corpo.");
    }
    for (int i = 0; i < 30; ++i) animator.update({0, 1, 1}, {0, 0, 1}, {0, 3, 4}, false, false, 1.0f / 60, scene);
    for (const auto& foot : animator.pose().foot)
        require(!foot.planted && foot.sole.y > 1.10f, "Pulo nao recolheu os pes ou manteve apoio no chao.");
    animator.reset();
    animator.update({}, {0, 0, 1}, {}, true, false, 0, scene);
    require(near(animator.pose().foot[0].sole.y, 0.012f), "Reset manteve os pes da animacao anterior.");
}

struct BakedNeutralMesh {
    struct Vertex { Vector3 position; std::array<unsigned char,4> joints; std::array<float,4> weights; };
    std::array<Vector3,20> rest{};
    std::vector<Vertex> vertices;
    BakedNeutralMesh() {
        const auto* cursor=game::assets::explorerMesh;
        const auto* end=cursor+game::assets::explorerMeshSize;
        const auto read=[&](void* dst,std::size_t n) {
            require(n<=static_cast<std::size_t>(end-cursor),"Malha Mixamo truncada.");
            std::memcpy(dst,cursor,n);cursor+=n;
        };
        const auto number=[&]() { unsigned int n;read(&n,4);return n; };
        char magic[8];read(magic,8);
        require(std::memcmp(magic,"VALEXP01",8)==0 && number()==20,"Esqueleto Mixamo invalido.");
        require(number()==2,"Manequim deve manter as duas superficies originais.");
        read(rest.data(),sizeof(rest));
        unsigned int triangles=0;
        for(int part=0;part<2;++part) {
            require(number()==static_cast<unsigned int>(part),"Material Mixamo incorreto.");
            const auto count=number(),indices=number();
            require(count>0 && count<65536 && indices%3==0,"Contagens Mixamo invalidas.");
            triangles+=indices/3;
            std::vector<Vector3> positions(count),normals(count);
            std::vector<Vector2> uv(count);
            std::vector<std::array<unsigned char,4>> joints(count);
            std::vector<std::array<float,4>> weights(count);
            read(positions.data(),count*sizeof(Vector3));read(normals.data(),count*sizeof(Vector3));
            read(uv.data(),count*sizeof(Vector2));read(joints.data(),count*4);read(weights.data(),count*4*sizeof(float));
            for(unsigned int i=0;i<count;++i) {
                require(std::isfinite(Vector3Length(positions[i])) && near(Vector3Length(normals[i]),1,.001f),"Vertice ou normal invalido.");
                float total=0;
                for(int w=0;w<4;++w) {
                    require(joints[i][w]<20 && std::isfinite(weights[i][w]) && weights[i][w]>=0,"Influencia de osso invalida.");
                    total+=weights[i][w];
                }
                require(near(total,1,.00001f),"Pesos de deformacao nao somam um.");
                vertices.push_back({positions[i],joints[i],weights[i]});
            }
            for(unsigned int i=0;i<indices;++i) { unsigned short index;read(&index,2);require(index<count,"Indice fora da malha."); }
        }
        require(cursor==end && triangles==55320 && vertices.size()==31604,"Malha difere do FBX convertido.");
        float low=100,high=-100;
        for(const auto& v:vertices) {low=std::min(low,v.position.y);high=std::max(high,v.position.y);}
        require(near(low,0,.0001f) && near(high,1.8f,.0001f),"Modelo nao esta em metros ou apoiado no solo.");
        require(near(Vector3Distance(rest[9],rest[10]),game::explorerThighLength,.00001f),"Animador usa anatomia diferente da malha.");
        require(near(Vector3Distance(rest[10],rest[11]),game::explorerShinLength,.00001f),"Canela da malha difere do animador.");
    }
    BoundingBox deform(const game::CharacterSkinPose& skin) const {
        BoundingBox bounds{{100,100,100},{-100,-100,-100}};
        for(const auto& vertex:vertices) {
            Vector3 result{};
            for(int w=0;w<4;++w) {
                const auto joint=vertex.joints[w];
                const auto p=Vector3Add(skin[joint].position,Vector3RotateByQuaternion(Vector3Subtract(vertex.position,rest[joint]),skin[joint].rotation));
                result=Vector3Add(result,Vector3Scale(p,vertex.weights[w]));
            }
            require(std::isfinite(Vector3Length(result)),"Deformacao Mixamo nao finita.");
            bounds.min=Vector3Min(bounds.min,result);bounds.max=Vector3Max(bounds.max,result);
        }
        return bounds;
    }
};

void mixamoIdleClipLoopsAndInterpolates() {
    const auto& clip=game::neutralIdle();
    require(clip.frameCount()==264 && near(clip.duration(),263.0f/30,.00001f),"Clip original foi perdido ou acelerado.");
    const auto first=clip.sample(0), middle=clip.sample(clip.duration()*.5f);
    float motion=0;
    for(int i=0;i<20;++i) motion+=Vector3Distance(first[i].position,middle[i].position);
    require(motion>.01f,"Repouso Mixamo esta congelado.");
    for(float time : {-.01f,0.0f,.5f,4.0f,8.766f,1000.0f}) {
        const auto pose=clip.sample(time),wrapped=clip.sample(time+clip.duration());
        for(int i=0;i<20;++i) {
            require(near(QuaternionLength(pose[i].rotation),1,.0001f),"Interpolacao altera escala do osso.");
            require(Vector3Distance(pose[i].position,wrapped[i].position)<.0001f,"Clip nao repete corretamente.");
        }
    }
    const auto before=clip.sample(clip.duration()-.0001f),after=clip.sample(.0001f),invalid=clip.sample(std::numeric_limits<float>::quiet_NaN());
    for(int i=0;i<20;++i) {
        require(Vector3Distance(before[i].position,after[i].position)<.001f,"Emenda do repouso salta.");
        require(QuaternionLength(QuaternionSubtract(before[i].rotation,after[i].rotation))<.001f,"Rotacao salta na emenda.");
        require(Vector3Distance(invalid[i].position,first[i].position)<.00001f,"Tempo invalido corrompe a pose.");
    }
}

void mixamoSkinPreservesAnatomyAcrossStates() {
    const BakedNeutralMesh mesh;
    engine::Scene scene;scene.solids=floorOnly();
    game::ExplorerAnimator animator;
    Vector3 root{};
    for(int frame=0;frame<600;++frame) {
        const int state=frame/100;
        const float speed=state==0 || state==5 ? 0 : state==1 ? 4 : state==2 ? 7 : state==3 ? 1.8f : 2;
        const Vector3 forward{std::sin(frame*.01f),0,std::cos(frame*.01f)};
        const auto velocity=Vector3Scale(forward,speed);
        root=Vector3Add(root,Vector3Scale(velocity,1.0f/60));
        animator.update(root,forward,velocity,state!=4,false,1.0f/60,scene,state==3?1.0f:0.0f);
        const auto skin=game::characterSkinPose(animator.pose(),mesh.rest);
        for(int joint : {0,1,2,3,4,6,7,9,10,13,14,16,17}) {
            const int child=joint+1;
            require(near(Vector3Distance(skin[joint].position,skin[child].position),Vector3Distance(mesh.rest[joint],mesh.rest[child]),.0001f),"Retarget altera o comprimento de um osso.");
        }
        for(int i=0;i<20;++i) require(near(QuaternionLength(skin[i].rotation),1,.001f),"Retarget gera rotacao invalida.");
        if(frame%30==0) {
            const auto bounds=mesh.deform(skin);
            require(bounds.max.y-root.y<1.95f && bounds.min.y-root.y>-.15f,"Modelo deformou fora da altura humana.");
            require(bounds.max.x-bounds.min.x<2.0f && bounds.max.z-bounds.min.z<2.0f,"Membros esticaram durante o movimento.");
        }
    }
    auto solids=floorOnly();solids.push_back({{{1,1.4f,-1},{4,2.1f,1}},GRAY});scene.solids=solids;
    for(int fps : {30,60,144}) {
        auto player=standingPlayer(solids);
        simulate(player,{{1,0,0}},solids,fps,1.0f/fps);
        player.update({{1,0,0},false,false,false,true},1.0f/fps,solids);
        animator.reset();
        animator.update(player.position(),{1,0,0},{1.8f,0,0},true,false,1.0f/fps,scene,player.crouchAmount());
        const auto bounds=mesh.deform(game::characterSkinPose(animator.pose(),mesh.rest));
        require(bounds.max.y<1.4f,"Malha real do manequim atravessa o teto na entrada agachada: "+std::to_string(bounds.max.y));
    }
}

void mixamoMotionLibraryMatchesSourcesAndPlayback() {
    const std::size_t expected[]{63,44,131,401,39,155};
    for(int motion=0;motion<6;++motion) {
        const auto& clip=game::mixamoClip(static_cast<game::MixamoMotion>(motion));
        require(clip.frames.size()==expected[motion] && near(clip.fps,60),"Clip Mixamo perdido ou reamostrado incorretamente.");
        for(const auto& frame:clip.frames) {
            require(std::abs(frame[0].position.x)<.00001f && std::abs(frame[0].position.z)<.00001f,"Movimento do arquivo duplicaria a locomocao fisica.");
            for(const auto& joint:frame) require(near(QuaternionLength(joint.rotation),1,.001f),"Clip contem rotacao invalida.");
        }
        const auto first=clip.sample(0),last=clip.sample(clip.duration());
        const auto negative=clip.sample(-100),beyond=clip.sample(clip.duration()+100);
        for(int i=0;i<20;++i) {
            if(clip.looping) {
                const auto before=clip.sample(clip.duration()-.0001f),after=clip.sample(.0001f);
                require(Vector3Distance(before[i].position,after[i].position)<.002f,"Ciclo de movimento salta na emenda.");
                const auto a=before[i].rotation,b=after[i].rotation;
                require(std::abs(a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w)>.999f,"Ciclo torce um osso na emenda.");
            } else {
                require(Vector3Distance(negative[i].position,first[i].position)<.00001f &&
                    Vector3Distance(beyond[i].position,last[i].position)<.00001f,"Transicao ou pulo repetiu em vez de parar no final.");
            }
            require(std::isfinite(Vector3Length(negative[i].position)),"Tempo negativo gera pose invalida.");
        }
        const auto& jump=game::mixamoClip(game::MixamoMotion::Jump);
        require(jump.takeoff>0 && jump.takeoff<jump.apex && jump.apex<jump.landing && jump.landing<jump.duration(),"Fases do pulo fora de ordem.");
    }
}

void mixamoTurnsAndCrouchTransitionsKeepRealSkeleton() {
    const BakedNeutralMesh mesh;
    for(int fps : {30,60,144}) for(bool slope : {false,true}) {
        engine::Scene scene;scene.solids=floorOnly();
        if(slope) {scene.solids.clear();scene.terrain=std::make_shared<engine::HeightField>(slopingTerrain(.6f));}
        game::ExplorerAnimator animator;
        Vector3 root{};game::CharacterSkinPose previous{};
        for(int frame=0;frame<fps*6;++frame) {
            const float time=static_cast<float>(frame)/fps;
            const float speed=time<1?4:time<3?7:time<4?0:1.8f;
            const Vector3 f{std::sin(time*2.6f),0,std::cos(time*2.6f)};
            const auto velocity=Vector3Scale(f,speed);
            root=Vector3Add(root,Vector3Scale(velocity,1.0f/fps));
            root.y=scene.terrain?scene.terrain->heightAt(root.x,root.z):0;
            const float crouch=time<3?0:time<3.4f?(time-3)/.4f:time<5?1:std::max(0.0f,1-(time-5)/.4f);
            animator.update(root,f,velocity,true,false,1.0f/fps,scene,crouch);
            const auto& p=animator.pose();const auto skin=game::characterSkinPose(p,mesh.rest);
            require(p.nativeValid,"Locomocao nao usa o novo animador.");
            for(int joint : {0,1,2,3,4,6,7,9,10,13,14,16,17})
                require(near(Vector3Distance(skin[joint].position,skin[joint+1].position),Vector3Distance(mesh.rest[joint],mesh.rest[joint+1]),.0001f),"Curva ou transicao esticou um osso real da malha.");
            for(int leg : {9,16}) {
                const auto ankle=skin[leg+2].position;
                require(Vector3Distance(skin[leg].position,ankle)<game::explorerThighLength+game::explorerShinLength,"Pe ficou preso fora do alcance.");
                if(frame>0) {
                    const auto relative=Vector3Subtract(ankle,root),oldRelative=Vector3Subtract(previous[leg+2].position,Vector3Subtract(root,Vector3Scale(velocity,1.0f/fps)));
                    require(Vector3Distance(relative,oldRelative)<.65f,"Troca de apoio causa teletransporte visual.");
                }
            }
            if(!slope && frame%(fps/3)==0) {
                const auto bounds=mesh.deform(skin);
                require(bounds.min.y>-.07f,"Nova animacao enterra a malha dos pes no chao: "+std::to_string(bounds.min.y));
                require(bounds.max.y<1.95f,"Nova animacao desloca corpo para fora da altura humana.");
            }
            previous=skin;
        }
    }
}

void mixamoJumpFollowsPhysicsWithoutAnticipationOrExtraTravel() {
    const BakedNeutralMesh mesh;
    engine::Scene scene;scene.solids=floorOnly();
    for(int fps : {30,60,144}) for(bool cut : {false,true}) {
        auto player=standingPlayer(scene.solids);
        game::ExplorerAnimator animator;
        animator.update(player.position(),{0,0,1},{},true,false,0,scene);
        player.update({{0,0,1},true,true},1.0f/fps,scene.solids);
        require(player.position().y>0 && !player.grounded(),"Clip adicionou espera antes da decolagem.");
        float height=0;bool landed=false;
        for(int frame=0;frame<fps*3;++frame) {
            const Vector3 velocity{player.horizontalVelocity().x,player.verticalVelocity(),player.horizontalVelocity().z};
            animator.update(player.position(),{0,0,1},velocity,player.grounded(),false,1.0f/fps,scene);
            const auto skin=game::characterSkinPose(animator.pose(),mesh.rest);
            height=std::max(height,player.position().y);
            require(skin[0].position.y-player.position().y<1.08f,"Deslocamento vertical do clipe somou outro salto ao fisico.");
            if(frame>fps/2 && player.grounded()) landed=true;
            engine::MovementInput input{{0,0,1},true};
            input.jumpReleased=cut && frame==fps/10;
            player.update(input,1.0f/fps,scene.solids);
        }
        require(landed && height> (cut?.5f:1.48f) && height<1.52f,"Integracao alterou o arco ou a aterrissagem.");
    }
}

void kneeLengthsAndAnimationContinuity() {
    const Vector3 hip{0, 0.8f, 0}, ankle{0, 0.105f, 0.25f};
    const auto knee = game::solveLeg(hip, ankle, {0, 0, 1}).knee;
    require(near(Vector3Distance(hip, knee), game::explorerThighLength) && near(Vector3Distance(knee, ankle), game::explorerShinLength),
        "Cinematica inversa alterou o comprimento da perna.");
    engine::Scene scene;
    scene.solids = floorOnly();
    for (float speed : {4.0f, 7.0f}) {
        game::ExplorerAnimator animator;
        animator.update({}, {0, 0, 1}, {}, true, false, 0, scene);
        auto previous = animator.pose();
        for (int i = 1; i < 180; ++i) {
            animator.update({0, 0, i * speed / 60}, {0, 0, 1}, {0, 0, speed}, true, false, 1.0f / 60, scene);
            for (int j = 0; j < 2; ++j) {
                const auto& foot = animator.pose().foot[j];
                require(foot.sole.y >= 0.011f && std::isfinite(foot.knee.y), "Passada enterrou o pe ou gerou uma pose invalida.");
                const auto anklePoint = Vector3Add(foot.sole, Vector3Scale(foot.normal, game::explorerAnkleHeight));
                require(std::abs(Vector3Distance(foot.knee, anklePoint) - game::explorerShinLength) < 0.025f,
                    "Passada esticou a canela alem do comprimento do esqueleto.");
                require(Vector3Distance(foot.sole, previous.foot[j].sole) < 0.42f,
                    "Animacao deu um salto brusco: velocidade=" + std::to_string(speed) + " frame=" + std::to_string(i) + " pe=" + std::to_string(j) + " distancia=" + std::to_string(Vector3Distance(foot.sole, previous.foot[j].sole)));
            }
            previous = animator.pose();
        }
    }
}

void requireLegLengths(const game::ExplorerPose& pose, const std::string& context) {
    for (const auto& foot : pose.foot) {
        const auto ankle = Vector3Add(foot.sole, Vector3Scale(foot.normal, game::explorerAnkleHeight));
        require(near(Vector3Distance(foot.hip, foot.knee), game::explorerThighLength, 0.001f), "Coxa mudou de comprimento: " + context);
        require(near(Vector3Distance(foot.knee, ankle), game::explorerShinLength, 0.001f),
            "Canela esticou para " + std::to_string(Vector3Distance(foot.knee, ankle)) + " m: " + context);
    }
}

void runningTurnsPreserveSkeleton() {
    for (bool slope : {false, true}) for (int fps : {30, 60, 144}) {
        engine::Scene scene;
        if (slope) scene.terrain = std::make_shared<engine::HeightField>(slopingTerrain(0.6f));
        else scene.solids = floorOnly();
        engine::CharacterController player;
        player.reset({2, slope ? scene.terrain->heightAt(2, 0) : 0, 0});
        player.update({}, 1.0f / fps, scene.solids, scene.terrain.get());
        game::ExplorerAnimator animator;
        float heading = 0;
        int plantedSamples = 0, unplantedOnGround = 0;
        animator.update(player.position(), {0, 0, 1}, {}, true, false, 0, scene);
        for (int i = 0; i < fps * 8; ++i) {
            const float target = i * 2.6f / fps;
            const Vector3 direction{std::sin(target), 0, std::cos(target)};
            const auto before = player.position();
            player.update({direction, true}, 1.0f / fps, scene.solids, scene.terrain.get());
            const auto velocity = Vector3Scale(Vector3Subtract(player.position(), before), static_cast<float>(fps));
            heading += std::remainder(target - heading, 2 * PI) * (1 - std::exp(-12.0f / fps));
            animator.update(player.position(), {std::sin(heading), 0, std::cos(heading)}, velocity,
                player.grounded(), false, 1.0f / fps, scene);
            requireLegLengths(animator.pose(), "curva " + std::to_string(i) + (slope ? " em encosta" : " no plano") + " FPS=" + std::to_string(fps));
            for (const auto& foot : animator.pose().foot) {
                const auto offset = Vector3Subtract(foot.sole, player.position());
                require(offset.x * offset.x + offset.z * offset.z < 0.75f * 0.75f, "Pe ficou preso longe do corpo na curva.");
                const float floor = slope ? scene.terrain->heightAt(foot.sole.x, foot.sole.z) : 0;
                require(foot.sole.y >= floor - 0.025f, "Correcao de alcance enterrou o pe na encosta.");
                if (foot.planted) {
                    ++plantedSamples;
                    require(std::abs(foot.sole.y - floor - 0.012f) < 0.015f, "Pe indicado como apoiado nao toca a superficie.");
                } else if (std::abs(foot.sole.y-floor-.012f)<.015f) ++unplantedOnGround;
            }
        }
        require(plantedSamples > fps * 4, "Correcao eliminou o apoio dos pes em vez de recuperar a passada: FPS=" +
            std::to_string(fps) + " encosta=" + std::to_string(slope) + " apoios=" + std::to_string(plantedSamples) +
            " sem apoio no solo=" + std::to_string(unplantedOnGround));
    }
}

void descendingAndReversingPreservesSkeleton() {
    for (int fps : {30, 60, 144}) {
        engine::Scene scene;
        scene.terrain = std::make_shared<engine::HeightField>(slopingTerrain(0.65f));
        engine::CharacterController player;
        player.reset({8, scene.terrain->heightAt(8, 0), 0});
        player.update({}, 1.0f / fps, {}, scene.terrain.get());
        game::ExplorerAnimator animator;
        animator.update(player.position(), {-1, 0, 0}, {}, true, false, 0, scene);
        for (int i = 0; i < fps * 6; ++i) {
            const float x = (i / fps) % 2 == 0 ? -1.0f : 1.0f;
            const Vector3 direction{x, 0, 0};
            const auto before = player.position();
            player.update({direction, true}, 1.0f / fps, {}, scene.terrain.get());
            animator.update(player.position(), direction, Vector3Scale(Vector3Subtract(player.position(), before), static_cast<float>(fps)),
                player.grounded(), false, 1.0f / fps, scene);
            requireLegLengths(animator.pose(), "descida e inversao frame=" + std::to_string(i) + " FPS=" + std::to_string(fps));
        }
    }
}

void legReachAndSingularTargets() {
    const Vector3 hip{2, 4, -3};
    for (Vector3 target : {hip, Vector3Add(hip, {0, -100, 0}), Vector3Add(hip, {100, 0, 0}),
            Vector3Add(hip, {0, 0, 100}), Vector3Add(hip, {0.2f, -0.7f, 0.1f})}) {
        const auto leg = game::solveLeg(hip, target, {0, 0, 1});
        require(near(Vector3Distance(hip, leg.knee), game::explorerThighLength, 0.0001f) &&
            near(Vector3Distance(leg.knee, leg.ankle), game::explorerShinLength, 0.0001f),
            "Alvo fora do alcance ou singular esticou um osso.");
        require(Vector3Distance(hip, leg.ankle) <= game::explorerThighLength + game::explorerShinLength,
            "Solver devolveu tornozelo alem do alcance.");
    }
}

void skeletonDuringLandingsAndWaterTransitions() {
    engine::Scene scene;
    scene.terrain = std::make_shared<engine::HeightField>(slopingTerrain(-0.5f));
    engine::WaterSurface water;
    water.level = 0;
    for (int fps : {30, 60, 144}) {
        engine::CharacterController player;
        game::ExplorerAnimator animator;
        player.reset({-2, 3, 0});
        for (int i = 0; i < fps * 10; ++i) {
            const Vector3 direction = i < fps * 5 ? Vector3{1, 0, 0} : Vector3{-1, 0, 0};
            const auto before = player.position();
            player.update({direction, true}, 1.0f / fps, {}, scene.terrain.get(), &water);
            animator.update(player.position(), direction, Vector3Scale(Vector3Subtract(player.position(), before), static_cast<float>(fps)),
                player.grounded(), player.waterState() == engine::WaterState::Swimming, 1.0f / fps, scene);
            requireLegLengths(animator.pose(), "queda, agua e retorno frame=" + std::to_string(i));
        }
    }
}

void walkingAndRunningKeepAlternatingFeet() {
    engine::Scene scene;
    scene.solids = floorOnly();
    for (int fps : {30, 60, 144}) for (float speed : {4.0f, 7.0f}) for (bool turning : {false, true}) {
        game::ExplorerAnimator animator;
        Vector3 root{};
        animator.update(root, {0, 0, 1}, {}, true, false, 0, scene);
        int leftLead = 0, rightLead = 0, oppositeArms = 0, leadSamples = 0;
        for (int frame = 0; frame < fps * 8; ++frame) {
            const float yaw = turning ? frame * 2.6f / fps : 0;
            const Vector3 forward{std::sin(yaw), 0, std::cos(yaw)};
            const auto velocity = Vector3Scale(forward, speed);
            root = Vector3Add(root, Vector3Scale(velocity, 1.0f / fps));
            animator.update(root, forward, velocity, true, false, 1.0f / fps, scene);
            if (frame < fps) continue;
            const auto& pose = animator.pose();
            const float feet = Vector3DotProduct(Vector3Subtract(pose.foot[0].sole, pose.foot[1].sole), forward);
            const float hands = Vector3DotProduct(Vector3Subtract(pose.hand[0], pose.hand[1]), forward);
            if (feet > 0.12f) ++leftLead;
            if (feet < -0.12f) ++rightLead;
            if (std::abs(feet) > 0.12f) { ++leadSamples; if (feet * hands < 0) ++oppositeArms; }
        }
        const std::string context = " FPS=" + std::to_string(fps) + " velocidade=" + std::to_string(speed) + (turning ? " curva" : " reta");
        require(leftLead > fps && rightLead > fps, "Os pes perderam a alternancia e passaram a se mover juntos:" + context +
            " esquerda=" + std::to_string(leftLead) + " direita=" + std::to_string(rightLead));
        require(oppositeArms > leadSamples * 0.75f, "Bracos nao acompanham a perna oposta:" + context + " proporcao=" + std::to_string(static_cast<float>(oppositeArms)/leadSamples));
    }
}

void sharpTurnsKeepFeetAlignedAndOnTheirOwnSide() {
    for (int fps : {30,60,144}) for (float speed : {1.8f,4.0f,7.0f}) for (int surface : {0,1,2}) {
        const bool slope=surface==1;
        engine::Scene scene;
        if (slope) scene.terrain=std::make_shared<engine::HeightField>(slopingTerrain(.45f));
        else scene.solids=floorOnly();
        if (surface==2) scene.solids.push_back({{{1,0,1},{3,1,8}},GRAY});
        engine::CharacterController player;
        player.reset({0,slope?scene.terrain->heightAt(0,0):0,0});
        player.update({},1.0f/fps,scene.solids,scene.terrain.get());
        game::ExplorerAnimator animator;
        Vector3 forward{0,0,1};
        float heading=0;
        animator.update(player.position(),forward,{},true,false,0,scene);
        for (int frame=0;frame<fps*6;++frame) {
            // Includes abrupt 90/180-degree input reversals and a stop, with
            // exactly the body's heading smoothing used by the playable game.
            const int section=frame*2/fps;
            const float target=section<2?0:section<4?PI*.5f:section<6?-PI*.5f:section<8?PI:0;
            engine::MovementInput input{};
            if (section!=8) input.direction={std::sin(target),0,std::cos(target)};
            input.sprint=speed>4;
            input.crouch=speed<2;
            const auto before=player.position();
            player.update(input,1.0f/fps,scene.solids,scene.terrain.get());
            const auto velocity=Vector3Scale(Vector3Subtract(player.position(),before),static_cast<float>(fps));
            if (velocity.x*velocity.x+velocity.z*velocity.z>.0001f) {
                const float actual=std::atan2(velocity.x,velocity.z);
                heading+=std::remainder(actual-heading,2*PI)*(1-std::exp(-12.0f/fps));
            }
            forward={std::sin(heading),0,std::cos(heading)};
            animator.update(player.position(),forward,velocity,player.grounded(),false,1.0f/fps,scene,player.crouchAmount());
            const auto& pose=animator.pose();
            requireLegLengths(pose,"mudanca brusca de direcao");
            auto hips=Vector3RotateByQuaternion({0,0,1},pose.pelvisRotation);hips.y=0;hips=Vector3Normalize(hips);
            const Vector3 right{forward.z,0,-forward.x};
            for (int side=0;side<2;++side) {
                const auto& foot=pose.foot[side];
                const float angle=std::abs(std::atan2(Vector3CrossProduct(hips,foot.forward).y,Vector3DotProduct(hips,foot.forward)));
                const std::string context=" FPS="+std::to_string(fps)+" velocidade="+std::to_string(speed)+" frame="+std::to_string(frame)+" superficie="+std::to_string(surface);
                require(angle<30.1f*DEG2RAD,"Pe ficou preso na direcao anterior, torcendo a perna em "+std::to_string(angle*RAD2DEG)+" graus:"+context);
                const float kneeAngle=std::abs(std::atan2(Vector3CrossProduct(foot.forward,foot.bendForward).y,Vector3DotProduct(foot.forward,foot.bendForward)));
                require(kneeAngle<17*DEG2RAD,"Joelho e tornozelo torcem em direcoes opostas:"+context);
                if (player.grounded()) {
                    const float lateral=Vector3DotProduct(Vector3Subtract(foot.sole,player.position()),right)*(side==0?-1:1);
                    require(lateral>.014f && lateral<.36f,"Pe cruzou a outra perna ou abriu demais na curva:"+context);
                }
            }
        }
    }
}

void legSkinningPreservesTheKneePlane() {
    for (const Vector3 rest : {Vector3{0,-.44f,0},Vector3{0,-.43f,-.05f}})
    for (const Vector3 axis : {Vector3{0,-1,0},Vector3{.3f,-.8f,.4f},Vector3{-.3f,-.7f,-.4f},Vector3{0,0,1},Vector3{0,-.001f,1}})
    for (const Vector3 pole : {Vector3{0,0,1},Vector3{.5f,0,.866f},Vector3{-.7f,0,.714f}}) {
        const auto rotation=game::legRotation(rest,axis,pole);
        require(near(QuaternionLength(rotation),1,.0001f),"Rotacao da malha da perna nao e finita e unitaria.");
        const auto direction=Vector3Normalize(axis);
        const auto rotatedAxis=Vector3RotateByQuaternion(Vector3Normalize(rest),rotation);
        require(Vector3DotProduct(direction,rotatedAxis)>.9999f,"Malha da perna nao acompanha o eixo do osso.");
        const auto restAxis=Vector3Normalize(rest);
        const auto restFront=Vector3Normalize(Vector3Subtract({0,0,1},Vector3Scale(restAxis,restAxis.z)));
        auto expected=Vector3Subtract(pole,Vector3Scale(direction,Vector3DotProduct(pole,direction)));
        if (Vector3LengthSqr(expected)>=.0001f) {
            expected=Vector3Normalize(expected);
            const auto actual=Vector3RotateByQuaternion(restFront,rotation);
            require(Vector3DotProduct(actual,expected)>.9999f,"A malha torce em torno da coxa/canela apesar do joelho estar correto.");
        }
    }
}

void runningMovesTheWholeTorso() {
    engine::Scene scene;scene.solids=floorOnly();
    for (int fps : {30,60,144}) {
        game::ExplorerAnimator animator;
        Vector3 root{};
        float minPitch=100,maxPitch=-100,minHeight=100,maxHeight=-100;
        animator.update(root,{0,0,1},{},true,false,0,scene);
        for (int frame=0;frame<fps*4;++frame) {
            root.z+=7.0f/fps;
            animator.update(root,{0,0,1},{0,0,7},true,false,1.0f/fps,scene);
            const auto& p=animator.pose();
            if (frame<fps)continue;
            const auto up=Vector3RotateByQuaternion({0,1,0},p.chestRotation);
            const float pitch=std::atan2(up.z,up.y);
            minPitch=std::min(minPitch,pitch);maxPitch=std::max(maxPitch,pitch);
            minHeight=std::min(minHeight,p.pelvis.y-root.y);maxHeight=std::max(maxHeight,p.pelvis.y-root.y);
        }
        require(maxPitch-minPitch>4*DEG2RAD,"Corrida mantem o peito rigido, sem flexao ao longo da passada.");
        require(maxHeight-minHeight>.035f,"Corrida nao transfere peso verticalmente pelo quadril.");
    }
}

void jumpFlexesTheTorsoAndAbsorbsLanding() {
    engine::Scene scene;scene.solids=floorOnly();
    for (int fps : {30,60,144}) {
        auto player=standingPlayer(scene.solids);
        game::ExplorerAnimator animator;
        animator.update(player.position(),{0,0,1},{},true,false,0,scene);
        const float standingHeight=animator.pose().pelvis.y-player.position().y;
        float risingPitch=0,apexPitch=0,minLandingHeight=100,recoveredHeight=0;
        bool landed=false;
        for (int frame=0;frame<fps*2;++frame) {
            engine::MovementInput input{};input.jumpPressed=frame==0;
            player.update(input,1.0f/fps,scene.solids);
            animator.update(player.position(),{0,0,1},{0,player.verticalVelocity(),0},player.grounded(),false,1.0f/fps,scene);
            const auto& p=animator.pose();
            const auto up=Vector3RotateByQuaternion({0,1,0},p.chestRotation);
            if (player.verticalVelocity()>.65f*std::sqrt(2*engine::CharacterConfig{}.gravity*engine::CharacterConfig{}.jumpHeight))
                risingPitch=std::atan2(up.z,up.y);
            if (std::abs(player.verticalVelocity())<.6f&&!player.grounded())apexPitch=std::atan2(up.z,up.y);
            if (frame>fps/2&&player.grounded()) {
                landed=true;minLandingHeight=std::min(minLandingHeight,p.pelvis.y-player.position().y);
            }
            recoveredHeight=p.pelvis.y-player.position().y;
            requireLegLengths(p,"flexao do corpo no salto");
        }
        require(std::abs(apexPitch-risingPitch)>.08f,"Subida e apice do salto usam o mesmo tronco rigido.");
        require(landed&&standingHeight-minLandingHeight>.045f,"Aterrissagem nao amortece o salto de 1.5 m pelo quadril e tronco.");
        require(std::abs(recoveredHeight-standingHeight)<.015f,"Corpo nao recupera a postura apos aterrissar.");
    }
}

void spineFlexesWithoutStretching() {
    engine::Scene scene; scene.solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        game::ExplorerAnimator animator;
        Vector3 root{};
        float maxCurve = 0;
        for (int frame = 0; frame < fps * 5; ++frame) {
            const int state = frame / fps;
            const Vector3 velocity{0, state == 2 ? 3.0f : 0, state == 0 ? 4.0f : 7.0f};
            root = Vector3Add(root, Vector3Scale(velocity, 1.0f / fps));
            animator.update(root, {0,0,1}, velocity, state != 2 && state != 4,
                state == 4, 1.0f / fps, scene, state == 3 ? 1.0f : 0.0f);
            const auto& p = animator.pose();
            require(near(Vector3Distance(p.pelvis,p.lumbar),Vector3Length(game::explorerSpineOffsets[0]),.0001f) &&
                near(Vector3Distance(p.lumbar,p.thorax),Vector3Length(game::explorerSpineOffsets[1]),.0001f) &&
                near(Vector3Distance(p.thorax,p.chest),Vector3Length(game::explorerSpineOffsets[2]),.0001f) &&
                near(Vector3Distance(p.chest,p.neck),Vector3Length(game::explorerSpineOffsets[3]),.0001f) &&
                near(Vector3Distance(p.neck,p.head),Vector3Length(game::explorerSpineOffsets[4]),.0001f),
                "Flexionar a coluna altera o comprimento de seus segmentos.");
            if (state == 1) {
                const auto waist = Vector3RotateByQuaternion({0,0,1},p.lumbarRotation);
                const auto chest = Vector3RotateByQuaternion({0,0,1},p.chestRotation);
                maxCurve = std::max(maxCurve, Vector3Distance(waist,chest));
            }
        }
        require(maxCurve > .10f, "Cintura e peito continuam orientados como uma unica peca.");
    }
}

void armsKeepTheirLengthsAcrossPostures() {
    engine::Scene scene; scene.solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        game::ExplorerAnimator animator;
        Vector3 root{};
        for (int frame = 0; frame < fps * 8; ++frame) {
            const int state = frame / fps;
            const float speed = state == 0 || state == 7 ? 0 : state == 1 ? 4 : state == 2 ? 7 : 1.8f;
            const Vector3 forward{std::sin(frame * 1.7f / fps), 0, std::cos(frame * 1.7f / fps)};
            const auto velocity = Vector3Scale(forward, speed);
            root = Vector3Add(root, Vector3Scale(velocity, 1.0f / fps));
            animator.update(root, forward, velocity, state != 4 && state != 5, state == 5,
                1.0f / fps, scene, state == 3 ? 1.0f : 0.0f);
            const auto& pose = animator.pose();
            for (int arm = 0; arm < 2; ++arm) {
                require(near(Vector3Distance(pose.shoulder[arm], pose.elbow[arm]), game::explorerUpperArmLength, .0001f),
                    "Braco muda de comprimento ao caminhar, correr ou mudar de postura.");
                require(near(Vector3Distance(pose.elbow[arm], pose.hand[arm]), game::explorerForearmLength, .0001f),
                    "Antebraco muda de comprimento durante a animacao.");
            }
        }
    }
}

void torsoCounterRotationAndSmoothRunTransition() {
    engine::Scene scene; scene.solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        game::ExplorerAnimator animator;
        animator.update({}, {0,0,1}, {}, true, false, 0, scene);
        auto previous = animator.pose();
        Vector3 root{};
        int counterRotation = 0;
        float maxTwist = 0;
        for (int frame = 0; frame < fps * 4; ++frame) {
            const float speed = frame < fps || frame >= fps * 3 ? 0 : frame < fps * 2 ? 4 : 7;
            root.z += speed / fps;
            animator.update(root, {0,0,1}, {0,0,speed}, true, false, 1.0f / fps, scene);
            const auto& pose = animator.pose();
            const auto hip = Vector3RotateByQuaternion({0,0,1}, pose.pelvisRotation);
            const auto chest = Vector3RotateByQuaternion({0,0,1}, pose.chestRotation);
            if (speed > 0 && hip.x * chest.x < -.0001f) ++counterRotation;
            maxTwist = std::max(maxTwist, std::abs(hip.x - chest.x));
            if (frame == fps || frame == fps * 2 || frame == fps * 3) {
                for (int arm = 0; arm < 2; ++arm) {
                    const auto before = Vector3Subtract(previous.hand[arm], previous.shoulder[arm]);
                    const auto after = Vector3Subtract(pose.hand[arm], pose.shoulder[arm]);
                    require(Vector3Distance(before, after) < .16f, "Trocar caminhada/corrida/parada produz um salto no braco: FPS=" +
                        std::to_string(fps) + " frame=" + std::to_string(frame) + " distancia=" + std::to_string(Vector3Distance(before, after)));
                }
            }
            previous = pose;
        }
        require(counterRotation > fps && maxTwist > .09f, "Peito e quadril continuam girando como um bloco rigido.");
    }
}

struct SaveTestDirectory {
    std::filesystem::path root;
    SaveTestDirectory() {
        static int index = 0;
        root = std::filesystem::temp_directory_path() / ("vale-test-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string(index++));
        std::filesystem::create_directories(root);
    }
    ~SaveTestDirectory() {
        std::error_code error;
        // Apenas o diretorio temporario exclusivo criado por este teste.
        if (root.parent_path() == std::filesystem::temp_directory_path() && root.filename().string().rfind("vale-test-", 0) == 0)
            std::filesystem::remove_all(root, error);
    }
};

game::GameSave saveAtSpawn(const game::SandboxLevel& level) {
    game::GameSave data;
    data.player = {level.spawn(), 0, true, engine::WaterState::Dry};
    data.savedAt = 1700000000;
    data.elapsed = 123.25f;
    return data;
}

void menuNavigationAndDisabledChoices() {
    game::GameMenu menu;
    menu.open(false, false);
    require(menu.selected() == game::MenuAction::NewGame, "Menu sem save nao comeca em Novo jogo.");
    require(!menu.select(1) && !menu.select(2) && !menu.select(3), "Menu ativou Continuar/Carregar/Salvar sem partida.");
    menu.move(1);
    require(menu.selected() == game::MenuAction::Camera, "Seta nao pulou as opcoes desativadas.");
    menu.move(1);
    require(menu.selected() == game::MenuAction::Quit, "Seta nao selecionou Sair.");
    menu.move(1);
    require(menu.selected() == game::MenuAction::NewGame, "Navegacao nao voltou ao inicio da lista.");
    menu.move(-1);
    require(menu.selected() == game::MenuAction::Quit, "Seta para cima nao retornou ao fim da lista.");
    require(!menu.select(-1) && !menu.select(6), "Selecao aceitou indice fora da lista.");
}

void menuSessionAndSavedGameAvailability() {
    game::GameMenu menu;
    menu.open(false, true);
    require(menu.selected() == game::MenuAction::Continue && menu.enabled(game::MenuAction::Load) && !menu.enabled(game::MenuAction::Save),
        "Menu inicial nao oferece a ultima viagem salva.");
    menu.open(true, false);
    require(menu.selected() == game::MenuAction::Continue && menu.enabled(game::MenuAction::Save) && !menu.enabled(game::MenuAction::Load),
        "Menu de pausa nao diferencia sessao atual de save existente.");
    menu.refresh(true, true);
    for (int i = 0; i < game::GameMenu::size; ++i) require(menu.select(i), "Opcao ativa nao pode ser selecionada.");
    menu.select(static_cast<int>(game::MenuAction::Load));
    menu.refresh(false, false);
    require(menu.selected() == game::MenuAction::NewGame, "Seletor ficou em opcao que deixou de estar disponivel.");
}

void saveRoundTripWithSlotsAndStableIds() {
    SaveTestDirectory directory;
    game::SandboxLevel level;
    level.build();
    auto data = saveAtSpawn(level);
    data.collected = {level.scene.items[0].id, level.scene.items[5].id};
    data.slots[3] = data.collected[1];
    data.slots[15] = data.collected[0];
    data.camera = {1.25f, -0.4f, 6.5f, true};
    data.forward = {1, 0, 0};
    game::SaveStore store(directory.root / "viagem.v1");
    std::string error;
    require(store.save(data, level.scene, error), "Nao salvou a partida: " + error);
    // Novo objeto representa outra abertura; a ordem dos objetos no cenario
    // muda para comprovar que a identidade nao depende do indice no vetor.
    game::SandboxLevel reopened;
    reopened.build();
    std::reverse(reopened.scene.items.begin(), reopened.scene.items.end());
    game::GameSave loaded;
    game::SaveStore reopenedStore(store.path());
    require(reopenedStore.load(loaded, reopened.scene, error), "Nao carregou o arquivo persistente: " + error);
    game::Inventory inventory;
    require(game::restoreProgress(loaded, reopened.scene, inventory, error), "Nao restaurou o progresso: " + error);
    require(reopened.scene.collectedCount() == 2 && inventory.usedSlots() == 2 && !inventory.slot(0), "Coleta ou slots vazios foram alterados.");
    require(inventory.slot(3)->id == data.slots[3] && inventory.slot(15)->id == data.slots[15], "Itens perderam as posicoes dos slots.");
    require(near(loaded.player.position.z, level.spawn().z) && near(loaded.elapsed, data.elapsed) &&
        near(loaded.camera.yaw, 1.25f) && near(loaded.camera.pitch, -0.4f) && near(loaded.camera.distance, 6.5f) && loaded.camera.thirdPerson &&
        near(loaded.forward.x, 1) && loaded.savedAt == data.savedAt, "Posicao, camera, orientacao ou tempo nao sobreviveram ao save.");
    for (std::size_t i = 0; i < reopened.scene.items.size(); ++i)
        if (reopened.scene.items[i].collected) require(!inventory.collect(reopened.scene, static_cast<int>(i)), "Carregar permitiu coletar o mesmo item novamente.");
}

void saveRestoresJumpAndSwimming() {
    SaveTestDirectory directory;
    game::SandboxLevel level;
    level.build();
    game::SaveStore store(directory.root / "motion.v1");
    for (bool swimming : {false, true}) {
        auto data = saveAtSpawn(level);
        data.player = swimming ? engine::CharacterState{{0, level.water.level - level.water.floatDepth, 34}, 0.15f, false, engine::WaterState::Swimming} :
            engine::CharacterState{{0, 1, 12}, 3.75f, false, engine::WaterState::Dry};
        data.player.horizontalVelocity = {3,0,1};
        std::string error;
        require(store.save(data, level.scene, error), "Nao salvou estado em movimento: " + error);
        game::GameSave loaded;
        require(store.load(loaded, level.scene, error), "Nao carregou estado em movimento.");
        engine::CharacterController original, restored;
        require(original.restore(data.player) && restored.restore(loaded.player), "Controlador rejeitou estado salvo valido.");
        for (int i = 0; i < 120; ++i) {
            original.update({}, 1.0f / 60, level.scene.solids, level.scene.terrain.get(), &level.water);
            restored.update({}, 1.0f / 60, level.scene.solids, level.scene.terrain.get(), &level.water);
        }
        require(Vector3Distance(original.position(), restored.position()) < 0.0001f && original.waterState() == restored.waterState(),
            "Carregar mudou a continuacao da queda ou da natacao.");
    }
}

void savingMidflightPreservesHorizontalMomentum() {
    SaveTestDirectory directory;
    game::SandboxLevel level;level.build();
    game::SaveStore store(directory.root/"flight.v1");
    for(int fps : {30,60,144}) {
        engine::CharacterController original;
        original.reset(level.spawn());
        original.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        original.update({{1,0,-1},true,true},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        for(int frame=0;frame<fps/5;++frame)
            original.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        auto data=saveAtSpawn(level);data.player=original.state();
        require(!original.grounded() && Vector3Length(data.player.horizontalVelocity)>6.5f,"Nao preparou salto com impulso horizontal.");
        std::string error;game::GameSave loaded;
        require(store.save(data,level.scene,error) && store.load(loaded,level.scene,error),"Nao persistiu salto em andamento: "+error);
        engine::CharacterController restored;
        require(restored.restore(loaded.player),"Controlador rejeitou salto salvo.");
        for(int frame=0;frame<fps*2;++frame) {
            original.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
            restored.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
            require(Vector3Distance(original.position(),restored.position())<.00001f &&
                Vector3Distance(original.horizontalVelocity(),restored.horizontalVelocity())<.00001f &&
                near(original.verticalVelocity(),restored.verticalVelocity(),.00001f) && original.grounded()==restored.grounded(),
                "Carregar alterou o arco ou o ponto de aterrissagem da partida.");
        }
    }
}

void savingVariableJumpPreservesCutAndAirControlLimit() {
    SaveTestDirectory directory;
    game::SandboxLevel level;level.build();
    game::SaveStore store(directory.root/"variable-jump.v1");
    for (int fps : {30,60,144}) {
        engine::CharacterController original;
        original.reset(level.spawn());
        original.update({},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        original.update({{1,0,-1},true,true},1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        engine::MovementInput release;release.direction={-1,0,0};release.jumpReleased=true;
        original.update(release,1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
        auto data=saveAtSpawn(level);data.player=original.state();
        require(data.player.jumpCut && near(data.player.airSpeedLimit,7), "Nao preparou salto curto com impulso de corrida.");
        std::string error;game::GameSave loaded;
        require(store.save(data,level.scene,error) && store.load(loaded,level.scene,error) &&
            loaded.player.jumpCut && near(loaded.player.airSpeedLimit,7), "Save v4 perdeu o corte ou o limite do salto: "+error);
        engine::CharacterController restored;
        require(restored.restore(loaded.player), "Restore rejeitou salto variavel.");
        for (int frame=0;frame<fps*2;++frame) {
            const Vector3 direction=frame<fps/4?Vector3{0,0,-1}:Vector3{-1,0,0};
            engine::MovementInput input;input.direction=direction;
            original.update(input,1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
            restored.update(input,1.0f/fps,level.scene.solids,level.scene.terrain.get(),&level.water);
            require(Vector3Distance(original.position(),restored.position())<.00001f &&
                Vector3Distance(original.horizontalVelocity(),restored.horizontalVelocity())<.00001f &&
                near(original.verticalVelocity(),restored.verticalVelocity(),.00001f),
                "Salvar/carregar mudou a altura, a correcao de direcao ou a aterrissagem do salto curto.");
        }
    }
}

void corruptAndIncompatibleSavesLeaveSessionUntouched() {
    SaveTestDirectory directory;
    game::SandboxLevel level;
    level.build();
    game::SaveStore store(directory.root / "broken.v1");
    std::string error;
    auto valid = saveAtSpawn(level);
    require(store.save(valid, level.scene, error), "Nao preparou save valido.");
    std::ifstream input(store.path(), std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    input.close();
    for (int failure = 0; failure < 4; ++failure) {
        std::string broken = text;
        if (failure == 0) broken.resize(broken.size() / 2);
        if (failure == 1) broken.replace(broken.find("SAVE " + std::to_string(game::GameSave::version)), 6, "SAVE 99");
        if (failure == 2) broken.replace(broken.find("slots 16"), 8, "slots 999999");
        if (failure == 3) broken += "unexpected trailing data";
        std::ofstream output(store.path(), std::ios::binary | std::ios::trunc);
        output << broken;
        output.close();
        auto loaded = valid;
        loaded.elapsed = 999;
        require(!store.load(loaded, level.scene, error) && !error.empty() && near(loaded.elapsed, 999), "Save corrompido alterou o destino ou foi aceito.");
    }
    game::Inventory inventory;
    require(inventory.collect(level.scene, 0), "Nao preparou progresso em memoria.");
    auto bad = valid;
    bad.collected = {level.scene.items[0].id};
    bad.slots[0] = bad.slots[1] = level.scene.items[0].id;
    require(!game::restoreProgress(bad, level.scene, inventory, error), "Carregamento aceitou item duplicado.");
    require(inventory.usedSlots() == 1 && level.scene.collectedCount() == 1, "Carga invalida modificou a partida atual.");
}

void failedSavePreservesPreviousFile() {
    SaveTestDirectory directory;
    game::SandboxLevel level;
    level.build();
    game::SaveStore store(directory.root / "protected.v1");
    auto data = saveAtSpawn(level);
    std::string error;
    require(store.save(data, level.scene, error), "Nao criou primeiro save.");
    auto temporary = store.path();
    temporary += ".tmp";
    std::filesystem::create_directory(temporary); // Simula falha ao abrir o temporario.
    auto replacement = data;
    replacement.elapsed = 500;
    require(!store.save(replacement, level.scene, error) && !error.empty(), "Falha de gravacao foi ignorada.");
    require(std::filesystem::is_directory(temporary), "Falha apagou um caminho que nao foi criado pela gravacao.");
    game::GameSave loaded;
    require(store.load(loaded, level.scene, error) && near(loaded.elapsed, data.elapsed), "Erro de gravacao perdeu o save anterior.");
    std::filesystem::remove(temporary);
    require(store.save(replacement, level.scene, error) && store.load(loaded, level.scene, error) && near(loaded.elapsed, 500),
        "Nao substituiu o save depois de recuperar o acesso.");
}

void invalidSaveStatesAndMissingFile() {
    SaveTestDirectory directory;
    game::SandboxLevel level;
    level.build();
    game::SaveStore store(directory.root / "missing.v1");
    std::string error;
    game::GameSave loaded;
    require(!store.exists() && !store.load(loaded, level.scene, error) && !error.empty(), "Save ausente nao foi tratado.");
    for (int scenario = 0; scenario < 13; ++scenario) {
        auto data = saveAtSpawn(level);
        if (scenario == 0) data.player.position.x = std::numeric_limits<float>::quiet_NaN();
        if (scenario == 1) data.camera.distance = 100;
        if (scenario == 2) data.collected = {"unknown-item"};
        if (scenario == 3) data.player.position.y = -5;
        if (scenario == 4) data.player.position = {-4.5f, 0.2f, 9}; // Dentro das caixas do acampamento.
        if (scenario == 5) data.slots.resize(15);
        if (scenario == 6) data.player.horizontalVelocity.x=std::numeric_limits<float>::quiet_NaN();
        if (scenario == 7) data.player.horizontalVelocity.y=.1f;
        if (scenario == 8) data.player.horizontalVelocity.z=1000;
        if (scenario == 9) data.player.airSpeedLimit=std::numeric_limits<float>::quiet_NaN();
        if (scenario == 10) data.player.airSpeedLimit=-1;
        if (scenario == 11) data.player.airSpeedLimit=101;
        if (scenario == 12) data.player.jumpCut=true;
        require(!store.save(data, level.scene, error) && !store.exists(), "Estado invalido criou arquivo de save.");
    }
}

void separateGamesSurviveRestartAndUpdateOnlyTheirOwnSlot() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    const auto legacy = directory.root / "session.v1";
    game::SaveLibrary saves(legacy);
    auto first = saveAtSpawn(level), second = first;
    second.elapsed = 456; second.savedAt += 10;
    second.camera = {1.2f, -.3f, 6, true};
    std::string firstId, secondId, error;
    require(saves.save(firstId, first, level.scene, error) && saves.save(secondId, second, level.scene, error),
        "Nao criou partidas independentes: " + error);
    require(!firstId.empty() && firstId != secondId && !std::filesystem::exists(legacy), "Nova partida reutilizou o save anterior.");
    game::SaveLibrary reopened(legacy);
    auto entries = reopened.list(level.scene, error);
    require(error.empty() && entries.size() == 2 && entries[0].id == secondId, "Lista nao persistiu ou nao mostra o save recente primeiro.");
    game::GameSave loaded;
    require(reopened.load(firstId, loaded, level.scene, error) && near(loaded.elapsed, first.elapsed), "Nova partida apagou a anterior.");
    first.elapsed = 789; first.savedAt += 20;
    const auto originalId = firstId;
    require(reopened.save(firstId, first, level.scene, error) && firstId == originalId, "Salvar mudou a identidade da partida.");
    require(reopened.load(secondId, loaded, level.scene, error) && near(loaded.elapsed, second.elapsed) && loaded.camera.thirdPerson && near(loaded.camera.yaw, 1.2f),
        "Salvar uma partida modificou outra.");
    entries = reopened.list(level.scene, error);
    require(entries.size() == 2 && entries[0].id == firstId, "Atualizar criou outro slot ou nao atualizou a ordem.");
}

void previousSingleSaveRemainsAvailableInTheLibrary() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    auto data = saveAtSpawn(level);
    const auto path = directory.root / "old.v1";
    std::string error, newId;
    require(game::SaveStore(path).save(data, level.scene, error), "Nao preparou save da versao anterior.");
    const auto readFile = [](const std::filesystem::path& file) {
        std::ifstream input(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input), {});
    };
    const auto original = readFile(path);
    game::SaveLibrary library(path);
    auto entries = library.list(level.scene, error);
    require(entries.size() == 1 && entries[0].id == "legacy" && entries[0].valid, "Save antigo nao aparece na lista.");
    data.elapsed += 10; data.savedAt += 10;
    require(library.save(newId, data, level.scene, error) && library.list(level.scene, error).size() == 2 && readFile(path) == original,
        "Criar outra partida substituiu ou moveu o save antigo.");
    game::GameSave loaded;
    require(library.load("legacy", loaded, level.scene, error) && near(loaded.elapsed, 123.25f), "Nao retomou a partida antiga.");
}

void choosingASaveRestoresItsExactState() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    game::SaveLibrary library(directory.root / "motion.v1");
    std::string error;
    std::vector<std::string> ids;
    std::vector<game::GameSave> states;
    for (int i = 0; i < 3; ++i) {
        auto data = saveAtSpawn(level);
        if (i == 0) data.player = {{0,1,12},3.75f,false,engine::WaterState::Dry};
        if (i == 1) data.player = {{0,level.water.level-level.water.floatDepth,34},.15f,false,engine::WaterState::Swimming};
        if (i == 2) data.player.crouched = true;
        data.collected = {level.scene.items[i].id}; data.slots[15-i] = data.collected[0];
        data.camera = {.3f*i,-.2f,4.0f+i,i!=0};
        data.forward = {1,0,0}; data.elapsed += i*100; data.savedAt += i;
        std::string id;
        require(library.save(id,data,level.scene,error), "Nao preparou estados de partidas: " + error);
        ids.push_back(id); states.push_back(data);
    }
    for (int index : {1,0,2,0}) {
        game::SandboxLevel world; world.build();
        game::Inventory inventory;
        game::GameSave loaded;
        game::SaveLibrary reopened(directory.root / "motion.v1");
        require(reopened.load(ids[index],loaded,world.scene,error) && game::restoreProgress(loaded,world.scene,inventory,error),
            "Nao carregou o slot escolhido.");
        const auto& expected = states[index];
        require(Vector3Distance(loaded.player.position,expected.player.position)<.00001f &&
            near(loaded.player.verticalVelocity,expected.player.verticalVelocity) && loaded.player.crouched==expected.player.crouched &&
            near(loaded.camera.yaw,expected.camera.yaw) && near(loaded.camera.distance,expected.camera.distance) &&
            loaded.camera.thirdPerson==expected.camera.thirdPerson && near(loaded.elapsed,expected.elapsed) &&
            inventory.slot(15-index) && inventory.slot(15-index)->id==expected.collected[0] && inventory.usedSlots()==1,
            "Carregar misturou a posicao, camera, postura ou inventario de outra partida.");
        engine::CharacterController original, restored;
        original.restore(expected.player); restored.restore(loaded.player);
        for (int frame=0;frame<120;++frame) {
            engine::MovementInput input{}; input.crouch = expected.player.crouched;
            original.update(input,1.0f/60,world.scene.solids,world.scene.terrain.get(),&world.water);
            restored.update(input,1.0f/60,world.scene.solids,world.scene.terrain.get(),&world.water);
        }
        require(Vector3Distance(original.position(),restored.position())<.0001f && original.waterState()==restored.waterState(),
            "A continuacao do movimento difere da partida salva escolhida.");
    }
}

void corruptSlotsAndWriteFailuresPreserveOtherGames() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    game::SaveLibrary library(directory.root / "games.v1");
    auto data = saveAtSpawn(level);
    std::string first,second,third,error;
    require(library.save(first,data,level.scene,error) && library.save(second,data,level.scene,error), "Nao preparou saves.");
    { std::ofstream output(library.directory()/(first+".v1")); output<<"broken"; }
    auto entries = library.list(level.scene,error);
    require(error.empty() && entries.size()==2 && entries[0].id==second && entries[0].valid && !entries[1].valid && !entries[1].error.empty(),
        "Um slot corrompido ocultou os outros ou parece valido.");
    game::GameSave loaded; loaded.elapsed=999;
    require(!library.load(first,loaded,level.scene,error) && near(loaded.elapsed,999), "Carga corrompida modificou o destino.");
    require(library.save(third,data,level.scene,error) && third!=first && third!=second, "Nova partida substituiu um slot corrompido.");
    std::filesystem::create_directory(library.directory()/(second+".v1.tmp"));
    auto replacement=data;replacement.elapsed=800;
    require(!library.save(second,replacement,level.scene,error) && !error.empty(), "Falha de gravacao foi ignorada.");
    require(library.load(second,loaded,level.scene,error) && near(loaded.elapsed,data.elapsed) &&
        library.load(third,loaded,level.scene,error), "Falha em um slot apagou uma partida.");
    std::string invalid="../escape";
    require(!library.save(invalid,data,level.scene,error) && !library.load(invalid,loaded,level.scene,error), "Identificador fora da biblioteca foi aceito.");
    game::SaveLibrary blocked(directory.root/"blocked.v1");
    { std::ofstream file(blocked.directory()); file<<"not a directory"; }
    std::string unassigned;
    require(!blocked.save(unassigned,data,level.scene,error) && unassigned.empty() && !error.empty(), "Falha ao criar save atribuiu um slot ou ocultou erro.");
}

void loadListKeyboardScrollingAndBack() {
    game::LoadMenu menu;
    menu.open(0);
    require(menu.backSelected(), "Lista vazia nao seleciona Voltar.");
    menu.move(1); menu.move(-1);
    require(menu.backSelected() && !menu.select(-1) && !menu.select(1), "Lista vazia aceitou indice inexistente.");
    menu.open(12);
    require(menu.selected()==0 && menu.firstVisible()==0 && !menu.backSelected(), "Lista nao inicia no save mais recente.");
    for (int i=0;i<12;++i) {
        require(menu.selected()==i && i>=menu.firstVisible() && i<menu.firstVisible()+game::LoadMenu::visibleRows,
            "Setas deixaram o save selecionado fora da area visivel.");
        menu.move(1);
    }
    require(menu.backSelected(), "Setas nao alcancam Voltar apos o ultimo save.");
    menu.move(1);
    require(menu.selected()==0 && menu.firstVisible()==0, "Lista nao volta ao inicio.");
    menu.move(-1);menu.move(-1);
    require(menu.selected()==11 && menu.firstVisible()==7, "Navegacao inversa nao alcanca a ultima pagina.");
    require(menu.select(2) && menu.firstVisible()==2 && !menu.select(13), "Selecao pelo mouse nao ajusta a janela ou aceita indice invalido.");
}

void saveLibrariesAreIsolatedAndIgnoreTemporaryFiles() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    game::SaveLibrary first(directory.root/"first.v1"),second(directory.root/"second.v1");
    auto data=saveAtSpawn(level);
    std::string id,error;
    require(first.save(id,data,level.scene,error), "Nao preparou biblioteca isolada.");
    std::filesystem::copy_file(first.directory()/(id+".v1"),first.directory()/"partida-999999.v1.tmp");
    std::filesystem::copy_file(first.directory()/(id+".v1"),first.directory()/"notes.v1");
    require(first.list(level.scene,error).size()==1 && second.list(level.scene,error).empty(), "Biblioteca misturou outros caminhos ou arquivos temporarios.");
    std::string next;
    require(first.save(next,data,level.scene,error) && next=="partida-000002", "Arquivo temporario alterou a numeracao.");
}

void deletingASlotPreservesOtherGamesAndDoesNotReturnOnReopen() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    const auto path = directory.root / "delete.v1";
    game::SaveLibrary library(path);
    auto data = saveAtSpawn(level);
    std::string first, second, error;
    require(library.save(first,data,level.scene,error), "Nao preparou primeiro save.");
    data.elapsed=789;
    require(library.save(second,data,level.scene,error), "Nao preparou segundo save.");
    require(library.remove(first,error) && error.empty(), "Nao excluiu slot selecionado: " + error);
    require(!std::filesystem::exists(library.directory()/(first+".v1")), "Arquivo excluido ainda existe.");
    game::SaveLibrary reopened(path);
    const auto entries = reopened.list(level.scene,error);
    game::GameSave loaded;
    require(entries.size()==1 && entries[0].id==second && reopened.load(second,loaded,level.scene,error) && near(loaded.elapsed,789),
        "Excluir afetou a outra partida ou a lista persistida.");
    require(!reopened.load(first,loaded,level.scene,error), "Partida excluida voltou a carregar.");
    require(reopened.remove(second,error) && reopened.list(level.scene,error).empty(), "Nao removeu o ultimo save.");
    std::string next;
    require(reopened.save(next,data,level.scene,error) && reopened.list(level.scene,error).size()==1,
        "Nao criou uma nova partida apos esvaziar a biblioteca.");
}

void deletingCorruptAndLegacySavesDoesNotRequireLoading() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    const auto path = directory.root / "old.v1";
    game::SaveLibrary library(path);
    auto data=saveAtSpawn(level);
    std::string id,error;
    require(game::SaveStore(path).save(data,level.scene,error) && library.save(id,data,level.scene,error), "Nao preparou biblioteca.");
    { std::ofstream corrupt(library.directory()/(id+".v1")); corrupt<<"broken"; }
    require(library.remove(id,error), "Nao permitiu excluir save corrompido.");
    require(std::filesystem::is_regular_file(path) && library.list(level.scene,error).size()==1, "Excluir corrompido afetou o antigo.");
    require(library.remove("legacy",error) && !std::filesystem::exists(path) && library.list(level.scene,error).empty(),
        "Nao excluiu o save antigo separadamente.");
}

void deletionRejectsInvalidTargetsAndFilesystemFailures() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    game::SaveLibrary library(directory.root / "delete.v1");
    auto data=saveAtSpawn(level);
    std::string id,error;
    require(library.save(id,data,level.scene,error), "Nao preparou save.");
    const auto outside=directory.root/"outside.v1";
    { std::ofstream file(outside); file<<"preserve"; }
    for (const std::string target : {"", "../outside", "partida-000001.v1", "partida-000002/../outside", "partida-000000"})
        require(!library.remove(target,error) && !error.empty(), "Exclusao aceitou identificador invalido.");
    require(!library.remove("partida-999999",error) && !error.empty(), "Save ausente parece excluido com sucesso.");
    const auto blocked=library.directory()/"partida-000002.v1";
    std::filesystem::create_directory(blocked);
    { std::ofstream child(blocked/"preserve.txt"); child<<"preserve"; }
    require(!library.remove("partida-000002",error) && !error.empty() && std::filesystem::exists(blocked/"preserve.txt"),
        "Exclusao removeu diretorio ou ocultou erro.");
    game::GameSave loaded;
    require(std::filesystem::exists(outside) && library.load(id,loaded,level.scene,error), "Falha de exclusao afetou outro arquivo.");
    require(library.remove(id,error) && !library.remove(id,error) && !error.empty(), "Segunda exclusao de arquivo ausente nao foi tratada.");
}

void deleteConfirmationDefaultsToCancelAndKeepsItsTarget() {
    game::SaveDeleteMenu confirm;
    require(!confirm.isOpen(), "Confirmacao iniciou aberta.");
    confirm.open("partida-000001","Partida 1",true);
    require(confirm.isOpen() && !confirm.confirmSelected() && confirm.activeSession(), "Confirmacao nao inicia em Cancelar.");
    game::LoadMenu list; list.open(8); list.select(0); list.move(1);
    confirm.move(1);
    require(confirm.confirmSelected() && confirm.id()=="partida-000001" && confirm.name()=="Partida 1",
        "Confirmacao trocou o alvo apos a selecao original.");
    confirm.move(-1);
    require(!confirm.confirmSelected(), "Setas nao retornam para Cancelar.");
    confirm.select(true); confirm.close();
    require(!confirm.isOpen() && !confirm.confirmSelected() && !confirm.activeSession(), "Cancelar deixou exclusao pendente.");
    confirm.open("partida-000002","Partida 2",false);
    require(!confirm.confirmSelected() && !confirm.activeSession(), "Reabrir manteve a selecao destrutiva ou sessao anterior.");
    game::GameMenu menu; menu.open(false,false,true);
    require(menu.enabled(game::MenuAction::Load) && !menu.enabled(game::MenuAction::Continue) && !menu.enabled(game::MenuAction::Save),
        "Biblioteca so com saves corrompidos nao permite acessa-los para excluir.");
    menu.refresh(false,false,false);
    require(!menu.enabled(game::MenuAction::Load), "Carregar continuou habilitado apos excluir o ultimo save.");
    list.select(7); list.open(7); list.select(6);
    require(list.selected()==6 && list.firstVisible()==2, "Selecao nao acompanha a lista menor apos exclusao.");
    list.open(0);
    require(list.backSelected(), "Excluir a ultima entrada nao seleciona Voltar.");
}

void crouchMovementAndCamera() {
    const auto solids = floorOnly();
    for (int fps : {30, 60, 144}) {
        auto player = standingPlayer(solids);
        engine::MovementInput input{{1, 0, 0}, true, false, false, true};
        player.update(input, 1.0f / fps, solids);
        require(player.eyePosition().y < 1.62f && player.eyePosition().y > 1.12f, "Camera de agachar deve transicionar gradualmente.");
        simulate(player, input, solids, fps * 2 - 1, 1.0f / fps);
        require(near(player.position().x, 3.6f) && player.grounded(), "Agachado deve ignorar corrida e andar a 1.8 m/s.");
        require(player.crouched() && near(player.bounds().max.y, 1.30f) && near(player.eyePosition().y, 1.12f), "Altura agachada/camera incorreta.");
        simulate(player, {}, solids, fps, 1.0f / fps);
        require(!player.crouched() && near(player.bounds().max.y, 1.8f) && near(player.eyePosition().y, 1.62f), "Nao levantou em area livre.");
    }
}

void crouchTunnelAndHeadroom() {
    auto solids = floorOnly();
    solids.push_back({{{1, 1.4f, -1}, {4, 2.1f, 1}}, GRAY});
    for (int fps : {30, 60, 144}) {
        auto player = standingPlayer(solids);
        simulate(player, {{1, 0, 0}}, solids, fps, 1.0f / fps);
        require(near(player.position().x, .7f), "Em pe atravessou passagem baixa.");
        player.update({{1, 0, 0}, false, false, false, true}, 1.0f / fps, solids);
        game::ExplorerAnimator animator;
        engine::Scene scene; scene.solids = solids;
        animator.update(player.position(), {1,0,0}, {1.8f,0,0}, true, false, 1.0f/fps, scene, player.crouchAmount());
        require(animator.pose().head.y + game::explorerHeadTopOffset < 1.4f, "A transicao visual atravessou o teto ao entrar.");
        simulate(player, {{1, 0, 0}, false, false, false, true}, solids, fps-1, 1.0f / fps);
        require(player.position().x > 2 && player.crouched(), "Nao entrou agachado na passagem.");
        simulate(player, {}, solids, fps / 2, 1.0f / fps);
        require(player.crouched() && player.bounds().max.y < 1.4f && player.eyePosition().y < 1.4f, "Levantou ou atravessou teto ao soltar Ctrl.");
        player.update({{}, false, true}, 1.0f / fps, solids);
        require(player.grounded() && near(player.verticalVelocity(), 0), "Pulou sob o teto enquanto agachado.");
        simulate(player, {{1, 0, 0}}, solids, fps * 2, 1.0f / fps);
        require(player.position().x > 4.4f && !player.crouched() && player.grounded(), "Nao levantou ao sair da passagem.");
    }
}

void crouchStepAndSlopes() {
    auto solids = floorOnly();
    solids.push_back({{{1, 0, -1}, {3, .5f, 1}}, GRAY});
    auto player = standingPlayer(solids);
    simulate(player, {{1,0,0}, false,false,false,true}, solids, 90, 1.0f/60);
    require(player.position().x > 2 && near(player.position().y, .5f) && player.crouched(), "Agachado nao subiu degrau de 50 cm.");
    engine::HeightField ramp(40, 20, .5f, {-5,-5});
    for (int z=0;z<=ramp.rows();++z) for (int x=0;x<=ramp.columns();++x) ramp.setSample(x,z,ramp.vertex(x,z).x*.2f);
    player.reset({0, ramp.heightAt(0,0), 0});
    player.update({},1.0f/60,{},&ramp);
    simulate(player,{{1,0,0},false,false,false,true},{},120,1.0f/60,&ramp);
    require(player.crouched() && player.grounded() && player.position().x > 3.5f, "Agachar perdeu apoio na encosta.");
}

void crouchPoseLegLengths() {
    game::SandboxLevel level; level.build();
    for (int fps : {30,60,144}) {
        game::ExplorerAnimator animator;
        Vector3 root=level.spawn();
        for (int frame=0; frame<fps*3; ++frame) {
            root.z -= 1.8f / fps;
            animator.update(root,{0,0,-1},{0,0,-1.8f},true,false,1.0f/fps,level.scene,1);
            const auto& pose=animator.pose();
            require(pose.head.y < root.y+1.12f && pose.pelvis.y < root.y+.6f, "Pose agachada nao abaixa o corpo.");
            for (const auto& foot : pose.foot) {
                require(near(Vector3Distance(foot.hip,foot.knee),game::explorerThighLength,.001f), "Coxa esticou ao agachar.");
                require(near(Vector3Distance(foot.knee,foot.ankle),game::explorerShinLength,.001f), "Canela esticou ao agachar.");
            }
        }
    }
}

void crouchSaveAndLegacyCompatibility() {
    SaveTestDirectory directory;
    game::SandboxLevel level; level.build();
    auto data=saveAtSpawn(level);
    data.player.crouched=true;
    level.scene.solids.push_back({{{-1,1.4f,11},{1,2,13}},GRAY});
    game::SaveStore store(directory.root/"crouch.v1");
    std::string error;
    require(store.save(data,level.scene,error), "Nao salvou agachado sob teto.");
    game::GameSave loaded;
    require(store.load(loaded,level.scene,error) && loaded.player.crouched, "Save perdeu agachamento.");
    engine::CharacterController player;
    require(player.restore(loaded.player) && near(player.bounds().max.y,1.3f), "Estado carregado usou altura em pe.");
    player.update({},1.0f/60,level.scene.solids,level.scene.terrain.get());
    require(player.crouched(), "Retomar sob teto forca o personagem a levantar.");
    data.player.crouched=false;
    require(!game::validateSave(data,level.scene,error), "Save em pe dentro de teto foi aceito.");
    level.scene.solids.pop_back();
    data.player.crouched=true;
    data.player.horizontalVelocity={3,0,1};
    require(store.save(data,level.scene,error), "Nao preparou save para testar formato legado.");
    std::ifstream read(store.path(),std::ios::binary);
    const std::string current((std::istreambuf_iterator<char>(read)),{});read.close();
    for (int version : {1,2,3}) {
        auto legacy=current;
        for (int field=0;field<(version==1?5:version==2?4:2);++field) {
            const auto rowEnd=legacy.find('\n',legacy.find("\nplayer ")+1);
            const auto lastSpace=legacy.rfind(' ',rowEnd);
            legacy.erase(lastSpace,rowEnd-lastSpace);
        }
        legacy.replace(0,std::string("VALE_EXPLORADOR_SAVE "+std::to_string(game::GameSave::version)).size(),"VALE_EXPLORADOR_SAVE "+std::to_string(version));
        {std::ofstream write(store.path(),std::ios::binary);write<<legacy;}
        require(store.load(loaded,level.scene,error) && loaded.player.crouched==(version>=2) &&
            Vector3Distance(loaded.player.horizontalVelocity,version>=3?data.player.horizontalVelocity:Vector3{})<.00001f &&
            loaded.player.airSpeedLimit==0 && !loaded.player.jumpCut,
            "Save v1/v2/v3 nao migrou postura, velocidade ou controle de salto ausente corretamente.");
    }
}

} // namespace

int main() {
    const std::vector<std::pair<std::string, std::function<void()>>> tests{
        {"corrida flexiona o peito e transfere peso pelo quadril", runningMovesTheWholeTorso},
        {"salto muda a postura do tronco e amortece a aterrissagem", jumpFlexesTheTorsoAndAbsorbsLanding},
        {"coluna articulada conserva o comprimento em todas as posturas", spineFlexesWithoutStretching},
        {"viradas de 90/180 graus: orientacao e separacao anatomica dos pes", sharpTurnsKeepFeetAlignedAndOnTheirOwnSide},
        {"rotacao da malha das pernas respeita o plano dos joelhos", legSkinningPreservesTheKneePlane},
        {"bracos e antebracos conservam comprimento em todas as posturas", armsKeepTheirLengthsAcrossPostures},
        {"contrarrotacao do tronco e transicoes de caminhada, corrida e parada", torsoCounterRotationAndSmoothRunTransition},
        {"agachar: velocidade, camera suave e altura em diferentes FPS", crouchMovementAndCamera},
        {"agachar: passagem baixa, teto e retorno a postura em pe", crouchTunnelAndHeadroom},
        {"agachar: degraus e encostas", crouchStepAndSlopes},
        {"agachar: pose e comprimento das pernas", crouchPoseLegLengths},
        {"agachar: save sob teto e compatibilidade com formato anterior", crouchSaveAndLegacyCompatibility},
        {"caminhada em 30, 60 e 144 FPS", frameIndependentWalking},
        {"diagonal e corrida", diagonalAndSprint},
        {"pulo, gravidade e aterrissagem", jumpAndLanding},
        {"decolagem preserva corrida ao soltar Shift junto com o pulo", takeoffKeepsRunningMomentumWhenSprintIsReleased},
        {"decolagem em encostas nao interrompe o movimento horizontal", uphillTakeoffDoesNotFreezeHorizontalMovement},
        {"subida libera a borda antes de testar colisao horizontal", ascentClearsTheLedgeBeforeTestingForwardCollision},
        {"bloco real de 1.25 m e acessivel andando e correndo", actualOneMeterTwentyFiveBlockCanBeReached},
        {"trajetoria balistica e tempo de voo analiticos em 24 a 240 FPS", ballisticFlightMatchesAnalyticalTrajectory},
        {"modo balistico opcional desativa controle no ar e frenagem", airborneInputCannotBrakeSteerOrBoost},
        {"decolagem respeita a direcao pressionada parado ou em movimento", jumpUsesThePressedDirectionAtTakeoff},
        {"pulo encostado em obstaculos: quatro direcoes, corrida e alturas", jumpingAgainstLowObstaclesCanClearTheEdge},
        {"controle no ar respeita obstaculos e corrige a aterrissagem", airControlRespectsClearanceAndCanCorrectALanding},
        {"salto diagonal em quinas conserva o limite de velocidade", diagonalJumpEdgesKeepTheirSpeedLimit},
        {"modo balistico conserva impulso ao sair da borda", walkingOffLedgesConservesMomentum},
        {"arrasto quadratico e velocidade terminal contra solucao analitica", quadraticDragMatchesTerminalFallSolution},
        {"impacto no ar conserva movimento tangente a parede", airborneWallContactPreservesTangentialMomentum},
        {"quedas rapidas respeitam plataformas de 1 cm", fastFallsCannotTunnelThroughThinPlatforms},
        {"bloqueio de pulo no ar", noAirJump},
        {"pulo antecipado antes da aterrissagem e consumido uma unica vez", jumpBufferAcceptsEarlyLandingInputOnce},
        {"comando de pulo antigo expira sem salto no ar", jumpBufferExpiresWithoutAnAirJump},
        {"tolerancia curta na borda respeita direcao e nao permite pulo duplo", jumpGraceAfterLeavingALedgeIsShortAndConsumed},
        {"agachar, reset e restore descartam comandos de pulo pendentes", pendingJumpIsClearedByPostureResetAndRestore},
        {"colisao com teto", ceilingCollision},
        {"parede fina e deslizamento", thinWallAndSliding},
        {"parede no sentido negativo", negativeAxisWall},
        {"plataforma e queda", platformLandingAndFall},
        {"alcance, coleta unica e contagem", collectibleRangeAndInventory},
        {"oclusao de interacao por parede", interactionOcclusion},
        {"tempo zero", zeroTimeDoesNotMove},
        {"degrau de 50 cm em quatro direcoes e tres taxas de FPS", stepAtFiftyCentimeters},
        {"obstaculos acima de 50 cm", stepRejectsHigherObstacles},
        {"escada de degraus consecutivos", stairSequence},
        {"espaco acima da cabeca ao subir", stepChecksHeadroom},
        {"subida exige contato com o chao", stepRequiresGroundContact},
        {"troca de camera e limites de zoom", cameraModesAndZoom},
        {"camera bloqueada por paredes e piso", cameraAvoidsWallsAndFloor},
        {"alcance de coleta em terceira pessoa", thirdPersonInteractionReach},
        {"coleta bloqueada na esquina", thirdPersonCannotCollectAroundCorner},
        {"altura do pulo em diferentes FPS e configuracao", jumpHeightAcrossFrameRates},
        {"altura variavel: toque curto, pressao parcial e salto completo", jumpHeightFollowsButtonRelease},
        {"controle direcional e frenagem no ar sao progressivos", airSteeringAndBrakingAreProgressive},
        {"Shift e diagonais nao aumentam o limite durante o voo", airControlCannotBoostTheSpeedByTogglingSprintOrDiagonals},
        {"toque curto antecipado e novo aperto nao acrescentam sustentacao", shortBufferedJumpAndRepeatedPressCannotAddLift},
        {"descida firme conserva altura maxima e velocidade terminal", fasterDescentKeepsFullJumpHeightAndTerminalSpeed},
        {"controle junto a parede preserva contato e anatomia das pernas", airControlAgainstWallsKeepsTheSkeletonStable},
        {"salto base em 1 m e 1.25 m e habilidade maior em 1.75 m", jumpOntoPlatforms},
        {"16 slots e coleta com inventario cheio", inventoryCapacityAndFullCollection},
        {"mover e trocar itens entre slots", inventoryMovingAndSwapping},
        {"transferencia da coleta e limpeza do inventario", inventoryCollectionAndReset},
        {"relevo e apoio dos itens no cenario", levelTerrainAndItemPlacement},
        {"caminhada pela ponte ate as ruinas", walkAcrossBridgeToRuins},
        {"interpolacao e raios na superficie", terrainInterpolationAndRaycast},
        {"raios obliquos e alteracao das alturas", terrainObliqueRaysAndChanges},
        {"subida e descida de encostas em diferentes FPS", walkingSmoothSlopes},
        {"teto e camera sobre terreno continuo", slopeHeadroomAndCamera},
        {"colina bloqueia selecao de itens", terrainOccludesCollection},
        {"solo seco e caminhada na agua rasa em diferentes FPS", waterDepthAndMovement},
        {"queda, flutuacao, natacao e impulso na superficie", swimmingBuoyancyAndSurface},
        {"entrada no mar e retorno pela praia", beachEntryAndExit},
        {"colisoes na agua e ponte acima da superficie", swimmingCollisionsAndBridge},
        {"costa aberta e natacao alem dos antigos limites", islandHasOpenCoast},
        {"apoio independente dos pes em encostas e degraus", feetGroundAndSteps},
        {"pe plantado, postura no ar e reset", feetPlantingAndAirbornePose},
        {"repouso original Mixamo: interpolacao e repeticao sem salto", mixamoIdleClipLoopsAndInterpolates},
        {"malha Mixamo: pesos, escala, retarget e passagem agachada", mixamoSkinPreservesAnatomyAcrossStates},
        {"biblioteca Mixamo: origem, ciclos, root motion e transicoes", mixamoMotionLibraryMatchesSourcesAndPlayback},
        {"Mixamo: curvas, encostas e transicoes de agachamento", mixamoTurnsAndCrouchTransitionsKeepRealSkeleton},
        {"Mixamo: pulo sem espera ou deslocamento fisico duplicado", mixamoJumpFollowsPhysicsWithoutAnticipationOrExtraTravel},
        {"joelhos e continuidade da caminhada e corrida", kneeLengthsAndAnimationContinuity},
        {"corrida em curva no plano e em encostas", runningTurnsPreserveSkeleton},
        {"descida de encosta e inversao da corrida", descendingAndReversingPreservesSkeleton},
        {"comprimento dos ossos com alvos fora do alcance e singulares", legReachAndSingularTargets},
        {"esqueleto durante quedas, natacao e retorno a terra", skeletonDuringLandingsAndWaterTransitions},
        {"alternancia das pernas e coordenacao dos bracos em retas e curvas", walkingAndRunningKeepAlternatingFeet},
        {"menu em lista, setas e opcoes desativadas", menuNavigationAndDisabledChoices},
        {"continuar sessao e disponibilidade de saves no menu", menuSessionAndSavedGameAvailability},
        {"save persistente, slots e identidade estavel dos itens", saveRoundTripWithSlotsAndStableIds},
        {"continuacao de salto e natacao apos carregar", saveRestoresJumpAndSwimming},
        {"salvar no ar preserva impulso, arco e aterrissagem em diferentes FPS", savingMidflightPreservesHorizontalMomentum},
        {"save v4 preserva corte do salto e limite de controle no ar", savingVariableJumpPreservesCutAndAirControlLimit},
        {"save corrompido preserva a partida em memoria", corruptAndIncompatibleSavesLeaveSessionUntouched},
        {"falha de gravacao preserva o save anterior", failedSavePreservesPreviousFile},
        {"save ausente e rejeicao de estados invalidos", invalidSaveStatesAndMissingFile},
        {"partidas independentes persistem e atualizam apenas o proprio slot", separateGamesSurviveRestartAndUpdateOnlyTheirOwnSlot},
        {"save unico anterior continua disponivel sem ser substituido", previousSingleSaveRemainsAvailableInTheLibrary},
        {"slot escolhido restaura estado e continuacao exatos", choosingASaveRestoresItsExactState},
        {"corrupcao e falha de escrita em um slot preservam as outras partidas", corruptSlotsAndWriteFailuresPreserveOtherGames},
        {"lista de saves: setas, rolagem, limites e voltar", loadListKeyboardScrollingAndBack},
        {"bibliotecas isoladas ignoram arquivos temporarios", saveLibrariesAreIsolatedAndIgnoreTemporaryFiles},
        {"excluir slot preserva outras partidas e persiste ao reabrir", deletingASlotPreservesOtherGamesAndDoesNotReturnOnReopen},
        {"excluir save antigo ou corrompido sem carrega-lo", deletingCorruptAndLegacySavesDoesNotRequireLoading},
        {"exclusao rejeita alvos invalidos e erros de acesso sem afetar outros arquivos", deletionRejectsInvalidTargetsAndFilesystemFailures},
        {"confirmacao inicia em Cancelar e mantem o alvo original", deleteConfirmationDefaultsToCancelAndKeepsItsTarget}
    };
    int failures = 0;
    for (const auto& test : tests) {
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception& error) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << error.what() << '\n';
        }
    }
    std::cout << tests.size() - failures << '/' << tests.size() << " verificacoes passaram.\n";
    return failures == 0 ? 0 : 1;
}
