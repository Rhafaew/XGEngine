#include "editor/EditorApp.hpp"
#include "editor/EditorInput.hpp"
#include "imgui.h"
#include <cmath>

namespace editor {
void EditorApp::play() {
    if (healthBusy())
        return;
    if (distribution_.running())
        return;
    stopAudioPreview();
    if (!hasDocument_ || home_ || simulation_.active())
        return;
    modelDrag_.reset();
    navigation_.cancel();
    if (transformDrag_.active())
        finishTransform(false);
    try {
        const auto saves = layoutFile_.empty()
                               ? game::ProjectSaveLibrary::defaultRoot().parent_path() / "EditorTests"
                               : layoutFile_.parent_path() / "PlaySaves";
        simulation_.session.soloAudioGroup(audioSolo_);
        simulation_.start(document_, path_, project_ ? &*project_ : nullptr, renderer_, saves,
                          audioOutputEnabled_);
        simulation_.session.controls=project_ ? project_->controls : engine::GameControls{};
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Testar cena");
        return;
    }
    if (!simulation_.session.audioError().empty())
        notify(simulation_.session.audioError(), MessageLevel::Warning, "Audio");
    locomotionOpen_=locomotionPaused_=pauseOnFootMotion_=false;
    lookWarmup_ = 3;
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    DisableCursor();
}
void EditorApp::playFocus(bool focused) {
    if (!simulation_.active() || focused)
        return;
    simulation_.openProgress();
    EnableCursor();
    lookWarmup_ = 3;
}
void EditorApp::stop() {
    if (simulation_.active()) {
        simulation_.stop();
        ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_NoMouseCursorChange;
        EnableCursor();
        notify("Teste encerrado. A cena de edicao foi preservada.");
    }
}
void EditorApp::updatePlayInput(float dt, bool hovered, Vector2 origin, int width, int height) {
    auto &session = simulation_.session;
    const auto gameKey=[this](int k) {
        if(k>=KEY_A && k<=KEY_Z) return pressed(k) || editorKey(k,ImGuiKey(ImGuiKey_A+k-KEY_A));
        return pressed(k) || (k==KEY_TAB && editorKey(KEY_TAB,ImGuiKey_Tab));
    };
    auto &travel = simulation_.travel;
    auto &progress = simulation_.progress;

    if (!IsWindowFocused() || ImGui::GetIO().AppFocusLost)
        playFocus(false);
    else if (progress.visible()) {
        const auto mouse = ImGui::GetIO().MousePos;
        game::ProgressInput in;
        in.up = pressed(KEY_UP) || editorKey(KEY_UP, ImGuiKey_UpArrow) ||
                editorKey(KEY_LEFT, ImGuiKey_LeftArrow);
        in.down = pressed(KEY_DOWN) || editorKey(KEY_DOWN, ImGuiKey_DownArrow) ||
                  editorKey(KEY_RIGHT, ImGuiKey_RightArrow);
        in.enter = pressed(KEY_ENTER) || editorKey(KEY_ENTER, ImGuiKey_Enter);
        in.escape = pressed(KEY_ESCAPE) || editorKey(KEY_ESCAPE, ImGuiKey_Escape);
        in.remove = pressed(KEY_DELETE) || editorKey(KEY_DELETE, ImGuiKey_Delete);
        in.mouse = {mouse.x - origin.x, mouse.y - origin.y};
        in.size = {float(width), float(height)};
        in.click = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        in.mouseMoved = ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0;
        in.wheel = GetMouseWheelMove();
        progress.update(in, session, travel);
        if (progress.exitRequested())
            stop();
        else if (!progress.visible()) {
            session.pauseAudio(locomotionPaused_);
            DisableCursor();
            lookWarmup_ = 3;
        }
    } else if (!travel.loading() && (pressed(KEY_F8) || editorKey(KEY_F8, ImGuiKey_F8))) {
        simulation_.openProgress();
        EnableCursor();
    } else if (pressed(KEY_ESCAPE) || editorKey(KEY_ESCAPE, ImGuiKey_Escape)) {
        if (session.inventoryOpen()) {
            session.toggleInventory();
            session.pauseAudio(false);
            DisableCursor();
            lookWarmup_ = 3;
        } else {
            simulation_.openProgress();
            EnableCursor();
        }
    } else if (session.inventoryOpen()) {
        if (session.controls.pressed(engine::Action::Inventory, gameKey)) {
            session.toggleInventory();
            session.pauseAudio(false);
            DisableCursor();
            lookWarmup_ = 3;
        } else if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            const auto mouse = ImGui::GetIO().MousePos;
            session.inventoryClick({mouse.x - origin.x, mouse.y - origin.y}, {float(width), float(height)});
        }
        session.inventoryKey(int(pressed(KEY_RIGHT) || editorKey(KEY_RIGHT, ImGuiKey_RightArrow)) -
                                 int(pressed(KEY_LEFT) || editorKey(KEY_LEFT, ImGuiKey_LeftArrow)),
                             int(pressed(KEY_DOWN) || editorKey(KEY_DOWN, ImGuiKey_DownArrow)) -
                                 int(pressed(KEY_UP) || editorKey(KEY_UP, ImGuiKey_UpArrow)),
                             pressed(KEY_ENTER) || editorKey(KEY_ENTER, ImGuiKey_Enter));
    } else if (!locomotionPaused_ && !travel.loading() && session.controls.pressed(engine::Action::Inventory, gameKey)) {
        session.toggleInventory();
        session.pauseAudio(true);
        EnableCursor();
    } else {
        if(!travel.loading()) {
            if(pressed(KEY_F9) || editorKey(KEY_F9,ImGuiKey_F9)) {
                locomotionOpen_=!locomotionOpen_;
                pauseOnFootMotion_=false;
                if(!locomotionOpen_ && locomotionPaused_) {
                    locomotionPaused_=false;
                    session.pauseAudio(false);
                    lookWarmup_=3;
                }
            }
            if(locomotionOpen_ && (pressed(KEY_F10) || editorKey(KEY_F10,ImGuiKey_F10))) {
                locomotionPaused_=!locomotionPaused_;
                session.pauseAudio(locomotionPaused_);
                lookWarmup_=3;
            }
            if(locomotionOpen_ && (pressed(KEY_INSERT) || editorKey(KEY_INSERT,ImGuiKey_Insert)))
                pauseOnFootMotion_=!pauseOnFootMotion_;
            if(locomotionPaused_) {
                if(!(pressed(KEY_F11) || editorKey(KEY_F11,ImGuiKey_F11))) return;
                dt=1.f/60;
            }
        }
        auto input=session.controls.movement(gameKey);
        const auto look = lookWarmup_ > 0 ? Vector2{} : GetMouseDelta();
        if (lookWarmup_ > 0)
            --lookWarmup_;
        if (pressed(KEY_F3) || editorKey(KEY_F3, ImGuiKey_F3))
            session.togglePhysicsDebug();
        if (pressed(KEY_F6) || editorKey(KEY_F6, ImGuiKey_F6))
            session.toggleBehaviorDebug();
        session.browseBehaviorDebug(int((pressed(KEY_PAGE_DOWN) || editorKey(KEY_PAGE_DOWN, ImGuiKey_PageDown)))-int((pressed(KEY_PAGE_UP) || editorKey(KEY_PAGE_UP, ImGuiKey_PageUp))),
            int((pressed(KEY_LEFT) || editorKey(KEY_LEFT, ImGuiKey_LeftArrow)))-int((pressed(KEY_RIGHT) || editorKey(KEY_RIGHT, ImGuiKey_RightArrow))));
        try {
            if (!travel.loading())
                session.update(dt, input, look, GetMouseWheelMove(), session.controls.pressed(engine::Action::Camera, gameKey),
                               session.controls.pressed(engine::Action::Interact, gameKey));
            if(pauseOnFootMotion_ && !travel.loading()) {
                const auto sample=session.locomotion();
                if(std::any_of(sample.feet.begin(),sample.feet.end(),[](const auto &foot){return foot.horizontalSpeed>.15f;})) {
                    pauseOnFootMotion_=false;
                    locomotionPaused_=true;
                    session.pauseAudio(true);
                }
            }
            const auto previousError = travel.error();
            if (travel.process(session))
                lookWarmup_ = 3;
            if (travel.error() != previousError && !travel.error().empty())
                notify(travel.error(), MessageLevel::Error, "Transicao de cena");
        } catch (const std::exception &e) {
            stop();
            notify(e.what(), MessageLevel::Error, "Simulacao fisica");
        }
    }
}
void EditorApp::drawLocomotionInspection(int width,int height) const {
    if(!locomotionOpen_ || !simulation_.active() || simulation_.progress.visible() ||
       simulation_.session.inventoryOpen() || simulation_.travel.loading() || width<220 || height<180) return;
    const auto frame=simulation_.session.locomotion();
    const int w=std::min(width-12,420), x=width-w-6;
    DrawRectangle(x,6,w,172,Fade(BLACK,.86f));
    BeginScissorMode(x,6,w,172);
    DrawText(locomotionPaused_ ? "LOCOMOCAO | PAUSADO" : "LOCOMOCAO | AO VIVO",x+8,12,16,RAYWHITE);
    DrawText("F9 fechar   F10 pausar/retomar   F11 +1 quadro",x+8,34,14,LIGHTGRAY);
    const char *state=frame.swimming ? "Nado" : engine::characterStateName(frame.state);
    DrawText(TextFormat("%s | %.2f m/s horiz. | %+.2f m/s vertical",state,
                        std::hypot(frame.velocity.x,frame.velocity.z),frame.velocity.y),x+8,56,15,RAYWHITE);
    DrawText(TextFormat("Clipe: %s | Sons de passo: %u",frame.clip.c_str(),frame.stepSounds),x+8,77,15,RAYWHITE);
    const auto phaseLabel=simulation_.session.renderDocument().character ? "Ciclo do clipe" : "Ciclo da passada";
    DrawText(TextFormat("%s: %.1f%% | %s",phaseLabel,frame.phase*100,frame.grounded?"No solo":"Sem solo"),x+8,96,15,LIGHTGRAY);
    for(int i=0;i<2;++i) {
        const auto &foot=frame.feet[i];
        const char *label=!frame.ik ? "IK desativada" : foot.contact ? "Em apoio" : "Sem apoio";
        const char *speed=foot.horizontalSpeed>=0 ? TextFormat(" | %.1f cm/s horizontal",foot.horizontalSpeed*100) : "";
        DrawText(TextFormat("Pe %s: %s%s",i==0?"direito":"esquerdo",label,speed),x+8,116+i*19,15,foot.contact?LIME:LIGHTGRAY);
    }
    DrawText(pauseOnFootMotion_ ? "Ins desarmar | Pausa acima de 15 cm/s em apoio" : "Ins armar pausa por movimento em apoio (>15 cm/s)",x+8,156,14,LIGHTGRAY);
    EndScissorMode();
}
} // namespace editor
