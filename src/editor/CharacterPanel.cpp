#include "editor/NumericControls.hpp"
#include "editor/EditorApp.hpp"
#include "editor/NativeFileDialog.hpp"
#include "game/ExplorerAssets.hpp"
#include "imgui.h"
#include "raymath.h"
#include <algorithm>
#include <cmath>
#include <fstream>
namespace editor {
namespace {
struct CharacterPanelScope {
    explicit CharacterPanelScope(const char *name) {
        ImGui::BeginChild(name, {0, 0}, ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysAutoResize);
    }
    ~CharacterPanelScope() { ImGui::EndChild(); }
};
struct CharacterDisabledScope {
    explicit CharacterDisabledScope(bool value) { ImGui::BeginDisabled(value); }
    ~CharacterDisabledScope() { ImGui::EndDisabled(); }
};
} // namespace
bool EditorApp::assignCharacter(const std::filesystem::path &source) {
    if (!project_)
        throw std::runtime_error("Abra um projeto para importar personagens.");
    engine::inspectCharacter(source);
    const auto root = project_->file.parent_path(), folder = root / "Assets/Characters",
               lock = root / ".engine/character-import.lock";
    if (!engine::pathInside(folder, root) || !engine::pathInside(lock, root))
        throw std::runtime_error("Pasta de personagens fora do projeto.");
    std::filesystem::create_directories(folder);
    FileLock lease(lock);
    const auto hash = engine::modelFileHash(source);
    const auto target = folder / (hash + ".character.glb");
    std::filesystem::path created;
    try {
        if (std::filesystem::is_symlink(target))
            throw std::runtime_error("Destino do personagem e um link.");
        if (!std::filesystem::exists(target)) {
            created = target;
            std::filesystem::copy_file(source, target);
        }
        if (engine::modelFileHash(target) != hash)
            throw std::runtime_error("Personagem mudou durante a importacao.");
        const auto info = engine::inspectCharacter(target);
        const bool same = document_.character && document_.character->model == target;
        auto settings = same ? *document_.character : engine::defaultCharacterSettings(target, info);
        auto next = document_;
        next.character = settings;
        next.serialize(path_);
        auto candidate = std::make_unique<game::CharacterPlayer>(settings);
        document_.character = settings;
        characterInfo_ = info;
        characterInfoPath_ = target;
        characterResourceError_.clear();
        characterPreview_ = std::move(candidate);
        showCharacterPreview_ = true;
        characterPreviewTime_ = 0;
        characterPreviewClip_.clear();
        browserRefresh_ = true;
        notify(same ? "Personagem reutilizado; configuracao preservada."
                    : "Personagem importado e atribuido ao jogador.");
        return !same;
    } catch (...) {
        if (!created.empty()) {
            std::error_code ignored;
            std::filesystem::remove(created, ignored);
        }
        throw;
    }
}
bool EditorApp::characterProperties() {
    bool changed = false;
    CharacterPanelScope outer("PersonagemCena");
    if (!ImGui::CollapsingHeader("Personagem e animacoes", ImGuiTreeNodeFlags_DefaultOpen))
        return false;
    try {
        {
            CharacterPanelScope resources("RecursoPersonagem");
            ImGui::TextWrapped(
                "GLB humanoide com esqueleto e clipes embutidos. FBX deve passar pelo Blender.");
            {
                CharacterDisabledScope disabled(!project_);
                if (ImGui::Button("Importar personagem GLB")) {
                    const auto file = chooseFile(false, project_->file.parent_path() / "Assets/Characters",
                                                 FileKind::Character);
                    if (!file.empty())
                        changed |= assignCharacter(file);
                }
                if (ImGui::Button("Criar recurso do manequim")) {
                    const auto temp = project_->file.parent_path() / ".engine" /
                                      (".mannequin-" + engine::newSceneId() + ".character.glb");
                    if (!engine::pathInside(temp, project_->file.parent_path()))
                        throw std::runtime_error("Pasta temporaria fora do projeto.");
                    std::filesystem::create_directories(temp.parent_path());
                    try {
                        std::ofstream out(temp, std::ios::binary);
                        out.write(reinterpret_cast<const char *>(game::assets::editableCharacter),
                                  game::assets::editableCharacterSize);
                        out.close();
                        if (!out)
                            throw std::runtime_error("Falha ao preparar manequim.");
                        changed |= assignCharacter(temp);
                        std::filesystem::remove(temp);
                    } catch (...) {
                        std::error_code ignored;
                        std::filesystem::remove(temp, ignored);
                        throw;
                    }
                }
            }
            if (!project_)
                ImGui::TextWrapped("Abra um projeto para copiar os recursos.");
            if (document_.character) {
                ImGui::TextWrapped("GLB: %s", document_.character->model.filename().u8string().c_str());
                if (ImGui::Button("Usar personagem padrao embutido")) {
                    document_.character.reset();
                    showCharacterPreview_ = false;
                    characterPreview_.reset();
                    changed = true;
                }
                if (document_.character && ImGui::Button("Recarregar recurso")) {
                    characterInfoPath_.clear();
                    characterPreview_.reset();
                }
            } else
                ImGui::TextWrapped("Jogador usa o manequim embutido e suas animacoes originais.");
        }
        if (document_.character) {
            auto &s = *document_.character;
            if (characterInfoPath_ != s.model) {
                characterInfoPath_ = s.model;
                characterInfo_.reset();
                characterResourceError_.clear();
                try {
                    characterInfo_ = engine::inspectCharacter(s.model);
                    engine::validateCharacterBindings(s, *characterInfo_);
                } catch (const std::exception &e) {
                    characterResourceError_ = e.what();
                }
            }
            if (characterInfo_)
                try {
                    engine::validateCharacterBindings(s, *characterInfo_);
                    characterResourceError_.clear();
                } catch (const std::exception &e) {
                    characterResourceError_ = e.what();
                }
            if (!characterResourceError_.empty())
                ImGui::TextWrapped("%s", characterResourceError_.c_str());
            CharacterPanelScope settings("ConfiguracaoPersonagem");
            ImGui::TextUnformatted("Aparencia e reproducao");
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::drag("##AlturaPersonagem", &s.height, .01f, 1.5f, 2.1f,
                                        "Altura visual %.2f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::SliderFloat("##FrentePersonagem", &s.yaw, -180, 180, "Frente %.0f graus");
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::drag("##ApoioPersonagem", &s.groundOffset, .001f, -.2f, .2f,
                                        "Ajuste vertical %.3f m", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(-1);
            changed |=
                numeric::SliderFloat("##TransicaoPersonagem", &s.transition, .02f, 1, "Transicao %.2f s");
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::drag("##PassadaPersonagem", &s.walkSpeed, .05f, .1f, 10,
                                        "Caminhada ref. %.2f m/s", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SetNextItemWidth(-1);
            changed |= numeric::drag("##CorridaPersonagem", &s.runSpeed, .05f, .1f, 16,
                                        "Corrida ref. %.2f m/s", ImGuiSliderFlags_AlwaysClamp);
            changed |= ImGui::Checkbox("Apoiar pes no chao", &s.footIK);
            ImGui::TextWrapped("Altura altera a malha; a capsula fisica continua em 1,80 m. Referencias de "
                               "passada ajustam o ritmo, sem mudar a velocidade fisica.");
            if (ImGui::TreeNode("Fases do salto no clip")) {
                ImGui::SetNextItemWidth(-1);
                changed |=
                    numeric::drag("##DecolagemPersonagem", &s.jumpTakeoff, .01f, 0, s.jumpApex - .01f,
                                     "Decolagem %.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetNextItemWidth(-1);
                changed |= numeric::drag("##ApicePersonagem", &s.jumpApex, .01f, s.jumpTakeoff + .01f,
                                            s.jumpLanding - .01f, "Apice %.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SetNextItemWidth(-1);
                changed |= numeric::drag("##PousoPersonagem", &s.jumpLanding, .01f, s.jumpApex + .01f, 1,
                                            "Pouso %.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TreePop();
            }
            if (characterInfo_ && characterInfo_->clips.size()) {
                const auto &info = *characterInfo_;
                CharacterPanelScope states("EstadosPersonagem");
                ImGui::TextWrapped("%zu ossos | %d vertices | %zu clipes", info.bones.size(), info.vertices,
                                   info.clips.size());
                for (int n = 0; n < engine::characterStateCount; ++n) {
                    ImGui::PushID(n);
                    ImGui::TextUnformatted(engine::characterStateName(n));
                    ImGui::SetNextItemWidth(-1);
                    if (ImGui::BeginCombo("##ClipEstado", s.states[n].clip.c_str())) {
                        for (const auto &clip : info.clips)
                            if (ImGui::Selectable(clip.name.c_str(), s.states[n].clip == clip.name)) {
                                s.states[n].clip = clip.name;
                                changed = true;
                            }
                        ImGui::EndCombo();
                    }
                    ImGui::SetNextItemWidth(-1);
                    changed |= numeric::SliderFloat("##RitmoEstado", &s.states[n].rate, .1f, 3, "Ritmo %.2fx");
                    ImGui::PopID();
                }
            }
            {
                CharacterPanelScope preview("PreviaPersonagem");
                ImGui::Checkbox("Mostrar previa na cena", &showCharacterPreview_);
                ImGui::Checkbox("Reproduzir previa", &playCharacterPreview_);
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##EstadoPrevia", engine::characterStateName(characterPreviewState_))) {
                    for (int n = 0; n < engine::characterStateCount; ++n)
                        if (ImGui::Selectable(engine::characterStateName(n), characterPreviewState_ == n)) {
                            characterPreviewState_ = n;
                            characterPreviewTime_ = 0;
                            characterPreviewClip_.clear();
                        }
                    ImGui::EndCombo();
                }
                ImGui::SetNextItemWidth(-1);
                float duration = 30;
                if (characterInfo_)
                    for (const auto &clip : characterInfo_->clips)
                        if (clip.name == (characterPreviewClip_.empty()
                                              ? s.states[characterPreviewState_].clip
                                              : characterPreviewClip_))
                            duration =
                                clip.duration /
                                (characterPreviewClip_.empty() ? s.states[characterPreviewState_].rate : 1.f);
                numeric::SliderFloat("##TempoPrevia", &characterPreviewTime_, 0, duration, "Tempo %.2f s");
                if (ImGui::Button("Enquadrar previa")) {
                    navigation_.cancel();
                    camera_ = {Vector3Add(document_.spawn, {3, 2.2f, 4}),
                               Vector3Add(document_.spawn, {0, .9f, 0}),
                               {0, 1, 0},
                               45,
                               CAMERA_PERSPECTIVE};
                }
                ImGui::TextUnformatted("Clip livre (somente previa)");
                ImGui::SetNextItemWidth(-1);
                if (ImGui::BeginCombo("##ClipLivre", characterPreviewClip_.empty()
                                                         ? "Seguir estado"
                                                         : characterPreviewClip_.c_str())) {
                    if (ImGui::Selectable("Seguir estado", characterPreviewClip_.empty())) {
                        characterPreviewClip_.clear();
                        characterPreviewTime_ = 0;
                    }
                    if (characterInfo_)
                        for (const auto &clip : characterInfo_->clips)
                            if (ImGui::Selectable(clip.name.c_str(), characterPreviewClip_ == clip.name)) {
                                characterPreviewClip_ = clip.name;
                                characterPreviewTime_ = 0;
                            }
                    ImGui::EndCombo();
                }
                ImGui::TextWrapped(
                    "Previa no inicio do jogador; transporte e enquadramento nao alteram o salvamento.");
            }
        }
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Personagem");
    }
    return changed;
}
void EditorApp::prepareCharacterPreview(float dt) {
    if (!document_.character) {
        characterPreview_.reset();
        showCharacterPreview_ = false;
        return;
    }
    if (!showCharacterPreview_)
        return;
    try {
        if (!characterPreview_ || characterPreview_->resourcePath() != document_.character->model) {
            characterPreview_ = std::make_unique<game::CharacterPlayer>(*document_.character);
            characterPreviewClip_.clear();
        } else
            characterPreview_->configure(*document_.character);
        if (playCharacterPreview_)
            characterPreviewTime_ += std::clamp(dt, 0.f, .1f);
        const auto &settings = *document_.character;
        for (const auto &clip : characterPreview_->info().clips)
            if (clip.name == (characterPreviewClip_.empty() ? settings.states[characterPreviewState_].clip
                                                            : characterPreviewClip_)) {
                const float duration =
                    clip.duration /
                    (characterPreviewClip_.empty() ? settings.states[characterPreviewState_].rate : 1.f);
                characterPreviewTime_ = playCharacterPreview_
                                            ? std::fmod(characterPreviewTime_, duration)
                                            : std::clamp(characterPreviewTime_, 0.f, duration);
                break;
            }
        const auto collisions = renderer_.collisions(document_);
        if (characterPreviewClip_.empty())
            characterPreview_->preview(characterPreviewState_, characterPreviewTime_, document_.spawn,
                                       collisions);
        else
            characterPreview_->previewClip(characterPreviewClip_, characterPreviewTime_, document_.spawn,
                                           collisions);
    } catch (const std::exception &e) {
        showCharacterPreview_ = false;
        characterPreview_.reset();
        notify(e.what(), MessageLevel::Error, "Previa do personagem");
    }
}
} // namespace editor
