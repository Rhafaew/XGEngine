#pragma once
#include "engine/CharacterController.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <vector>

namespace engine {
enum class Action { Forward, Back, Left, Right, Jump, Sprint, Crouch, Interact, Camera, Inventory };
struct ActionSpec { const char *id, *label; int key; };
inline constexpr std::array<ActionSpec, 10> actionSpecs{{
    {"forward","Avancar",KEY_W}, {"back","Recuar",KEY_S}, {"left","Esquerda",KEY_A},
    {"right","Direita",KEY_D}, {"jump","Pular / subir na agua",KEY_SPACE},
    {"sprint","Correr",KEY_LEFT_SHIFT}, {"crouch","Agachar",KEY_LEFT_CONTROL},
    {"interact","Interagir",KEY_E}, {"camera","Alternar camera",KEY_C}, {"inventory","Inventario",KEY_TAB}
}};
// Negative codes represent mouse buttons separately from keyboard codes.
inline const std::vector<int>& availableBindings() {
    static const auto values = [] {
        std::vector<int> keys;
        for (int k = KEY_A; k <= KEY_Z; ++k) if (k != KEY_M) keys.push_back(k); // M controls the audio panel.
        for (int k = KEY_ZERO; k <= KEY_NINE; ++k) keys.push_back(k);
        for (int k : {int(KEY_SPACE),int(KEY_LEFT_SHIFT),int(KEY_LEFT_CONTROL),int(KEY_TAB),-1,-2,-3,-4,-5}) keys.push_back(k);
        return keys;
    }();
    return values;
}
inline std::string bindingLabel(int key) {
    switch(key) {
    case KEY_SPACE: return "Espaco";
    case KEY_LEFT_SHIFT: return "Shift esquerdo";
    case KEY_LEFT_CONTROL: return "Ctrl esquerdo";
    case KEY_TAB: return "Tab";
    case -1: return "Mouse esquerdo";
    case -2: return "Mouse direito";
    case -3: return "Mouse central";
    case -4: return "Mouse lateral 1";
    case -5: return "Mouse lateral 2";
    default: return std::string(1, char(key));
    }
}
inline bool actionById(const std::string &id, Action &out) {
    for (std::size_t i = 0; i < actionSpecs.size(); ++i)
        if (id == actionSpecs[i].id) {
            out = static_cast<Action>(i);
            return true;
        }
    return false;
}
struct GameControls {
    std::array<int,actionSpecs.size()> keys = [] {
        std::array<int,actionSpecs.size()> defaults{};
        for (size_t i=0;i<defaults.size();++i) defaults[i]=actionSpecs[i].key;
        return defaults;
    }();
    int key(Action action) const { return keys[static_cast<size_t>(action)]; }
    void validate() const {
        const auto &available = availableBindings();
        for (auto it=keys.begin();it!=keys.end();++it)
            if (std::find(available.begin(),available.end(),*it)==available.end() ||
                std::find(keys.begin(),it,*it)!=it)
                throw std::runtime_error("Controle do jogo invalido ou duplicado.");
    }
    template<class KeyPressed> bool pressed(Action action, KeyPressed keyboard) const {
        const int k=key(action);
        return k<0 ? IsMouseButtonPressed(-1-k) : keyboard(k);
    }
    bool down(Action action) const {
        const int k=key(action);
        return k<0 ? IsMouseButtonDown(-1-k) : IsKeyDown(k);
    }
    template<class KeyPressed> MovementInput movement(KeyPressed keyboard) const {
        MovementInput input;
        input.direction={float(down(Action::Right))-float(down(Action::Left)),0,
                         float(down(Action::Forward))-float(down(Action::Back))};
        input.swimUp=down(Action::Jump);
        input.sprint=down(Action::Sprint);
        input.crouch=down(Action::Crouch);
        input.jumpPressed=pressed(Action::Jump,keyboard);
        const int k=key(Action::Jump);
        input.jumpReleased=(k<0 ? IsMouseButtonReleased(-1-k) : IsKeyReleased(k)) ||
                           (input.jumpPressed && !input.swimUp);
        return input;
    }
};
}
