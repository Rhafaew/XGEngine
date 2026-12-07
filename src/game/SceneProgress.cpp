#include "game/SceneProgress.hpp"
#include "game/SceneInterface.hpp"
#include "rlgl.h"
#include <algorithm>
#include <chrono>
namespace game {
namespace {
struct Layout {
  float scale;
  Vector2 size;
  Rectangle panel;
  engine::MenuScreenLayout config;
  explicit Layout(Vector2 pixels, const engine::GameInterface &style) : config(style.menuLayout) {
    scale = engine::interfaceScale(pixels, {700, 600}, style.scale);
    size = {pixels.x / scale, pixels.y / scale};
    panel = engine::uiWidgetBounds(config.panel,size);
  }
  Rectangle row(int n) const {
    const auto a=engine::uiWidgetBounds(config.actions,{panel.width,panel.height});
    return {panel.x+a.x,panel.y+a.y+n*(a.height+config.actionGap),a.width,a.height};
  }
  Rectangle choice(bool confirm) const {
    return {panel.x + (confirm ? 342 : 28), panel.y + 360, 290, 44};
  }
  Vector2 mouse(Vector2 value) const {
    return {value.x / scale, value.y / scale};
  }
};
} // namespace
void SceneProgress::initialize(ProgressContext context,
                               const std::filesystem::path &root,
                               SceneSession &session, SceneTravel &travel,
                               bool editor) {
  if (listing_.valid())
    listing_.get();
  auto library = std::make_shared<ProjectSaveLibrary>(root, context.projectId);
  context.bind(session, travel);
  context_ = std::move(context);
  library_ = std::move(library);
  id_.clear();
  message_.clear();
  entries_.clear();
  visible_ = exit_ = false;
  customScreenId_.clear();
  editor_ = editor;
}
void SceneProgress::refresh(bool background) {
  if (!library_)
    return;
  if (listing_.valid()) {
    if (background)
      return;
    listing_.get();
  }
  if (background && library_->largeLibrary()) {
    ProgressContext metadata;
    metadata.projectId = context_->projectId;
    for (const auto &e : context_->scenes) {
      auto &out = metadata.scenes[e.first];
      out.document.name = e.second.document.name;
      out.signature = e.second.signature;
    }
    entries_.clear();
    listing_ = std::async(std::launch::async,
                          [library = library_, context = std::move(metadata)] {
                            return library->list(context);
                          });
    message_ = "Lendo biblioteca de partidas...";
  } else
    entries_ = library_->list(*context_);
}
void SceneProgress::open(const engine::GameInterface &style) {
  visible_ = true;
  exit_ = false;
  page_ = Page::Main;
  selected_ = 0;
  customScreenId_.clear();
  for(const auto &screen:style.screens)if(screen.trigger==engine::UiScreenTrigger::Pause){customScreenId_=screen.id;for(int i=0;i<int(screen.elements.size());++i)if(screen.elements[std::size_t(i)].visible&&(screen.elements[std::size_t(i)].kind==engine::UiElementKind::Button||screen.elements[std::size_t(i)].kind==engine::UiElementKind::Slot)){selected_=i;break;}break;}
  deletion_.close();
  message_.clear();
  // Main pause must never scan or parse the save library.
}
const engine::UiCanvasScreen *SceneProgress::customPauseScreen(const engine::GameInterface &style) const {
  if(customScreenId_.empty())return nullptr;
  const auto it=std::find_if(style.screens.begin(),style.screens.end(),[&](const auto &s){return s.id==customScreenId_;});
  return it==style.screens.end()?nullptr:&*it;
}
void SceneProgress::save(const SceneSession &session, const SceneTravel &travel,
                         bool copy) {
  if (!library_ || !context_)
    throw std::runtime_error("Inicie uma cena para salvar progresso.");
  auto target = copy ? std::string{} : id_;
  library_->save(target, captureProgress(*context_, session, travel),
                 *context_);
  id_ = target;
  message_ = copy ? "Nova copia da partida salva." : "Partida salva.";
  refresh();
}
void SceneProgress::load(const std::string &id, SceneSession &session,
                         SceneTravel &travel, bool graphics) {
  if (!library_)
    throw std::runtime_error("Biblioteca de partidas indisponivel.");
  const auto save = library_->load(id, *context_);
  restoreProgress(save, *context_, session, travel, graphics);
  id_ = id;
  message_ = "Partida carregada.";
  visible_ = false;
}
void SceneProgress::remove(const std::string &id) {
  if (!library_)
    throw std::runtime_error("Biblioteca de partidas indisponivel.");
  library_->remove(id);
  if (id_ == id)
    id_.clear();
  refresh();
  message_ = "Partida excluida. A sessao em memoria foi mantida.";
}
void SceneProgress::newGame(SceneSession &session, SceneTravel &travel,
                            bool graphics) {
  const auto &first = context_->scenes.at(context_->initial);
  context_->verifyFiles();
  travel.restart(session, first.document, first.file, graphics);
  context_->bind(session, travel);
  id_.clear();
  message_.clear();
  visible_ = false;
}
void SceneProgress::activate(SceneSession &session, SceneTravel &travel) {
  if(page_==Page::Main)if(const auto *screen=customPauseScreen(session.interface())){
    if(selected_<0||selected_>=int(screen->elements.size()))return;
    const auto &e=screen->elements[std::size_t(selected_)];
    switch(e.action){
    case engine::UiAction::CloseScreen:visible_=false;customScreenId_.clear();break;
    case engine::UiAction::Quit:exit_=true;visible_=false;break;
    case engine::UiAction::OpenScreen:customScreenId_=e.target;selected_=0;break;
    case engine::UiAction::TriggerBehavior:if(session.triggerUiBehavior(e.target)){visible_=false;customScreenId_.clear();}else message_="O comportamento vinculado nao pode ser ativado.";break;
    case engine::UiAction::None:break;
    }
    return;
  }
  if (page_ == Page::Main) {
    switch (int(session.interface().menu[std::size_t(selected_)].action)) {
    case 0:
      visible_ = false;
      break;
    case 1:
      page_ = Page::NewGame;
      confirmNew_ = false;
      break;
    case 2:
      save(session, travel);
      break;
    case 3:
      save(session, travel, true);
      break;
    case 4:
      refresh(true);
      list_.open(int(entries_.size()));
      page_ = Page::Load;
      break;
    case 5:
      exit_ = true;
      visible_ = false;
      break;
    }
  } else if (page_ == Page::Load) {
    if (list_.backSelected()) {
      page_ = Page::Main;
      return;
    }
    const auto &entry = entries_.at(std::size_t(list_.selected()));
    if (!entry.valid) {
      message_ = entry.error;
      return;
    }
    load(entry.id, session, travel);
  } else if (page_ == Page::Delete) {
    const auto target = deletion_.id();
    const bool confirmed = deletion_.confirmSelected();
    deletion_.close();
    page_ = Page::Load;
    if (confirmed) {
      remove(target);
      list_.open(int(entries_.size()));
    }
  } else if (page_ == Page::NewGame) {
    if (confirmNew_)
      newGame(session, travel);
    else
      page_ = Page::Main;
  }
}
void SceneProgress::update(const ProgressInput &input, SceneSession &session,
                           SceneTravel &travel) {
  if (!visible_)
    return;
  try {
    if (listing_.valid() && listing_.wait_for(std::chrono::seconds(0)) ==
                                std::future_status::ready) {
      entries_ = listing_.get();
      list_.open(int(entries_.size()));
      message_.clear();
      if (entries_.size() > 128)
        message_ = "Biblioteca acima de 128 partidas. Exclua as que nao "
                   "precisa para criar outra.";
    }
    if (input.escape) {
      if (page_ == Page::Main)
        visible_ = false;
      else if (page_ == Page::Load)
        page_ = Page::Main;
      else {
        deletion_.close();
        page_ = Page::Main;
      }
      return;
    }
    if(page_==Page::Main)if(const auto *screen=customPauseScreen(session.interface())){
      std::vector<int> controls;for(int i=0;i<int(screen->elements.size());++i){const auto &e=screen->elements[std::size_t(i)];if(e.visible&&(e.kind==engine::UiElementKind::Button||e.kind==engine::UiElementKind::Slot))controls.push_back(i);}
      if(controls.empty())return;
      auto it=std::find(controls.begin(),controls.end(),selected_);int current=it==controls.end()?0:int(it-controls.begin());
      int direction=int(input.down)-int(input.up);if(input.wheel)direction=input.wheel<0?1:-1;
      if(direction){current=(current+direction+int(controls.size()))%int(controls.size());selected_=controls[std::size_t(current)];}
      const float scale=std::max(.01f,std::min(input.size.x/1280.f,input.size.y/720.f));
      const Vector2 point{(input.mouse.x-(input.size.x-1280*scale)*.5f)/scale,(input.mouse.y-(input.size.y-720*scale)*.5f)/scale};
      bool clicked=false;
      if(input.mouseMoved||input.click)for(const int index:controls){const auto &e=screen->elements[std::size_t(index)];if(CheckCollisionPointRec(point,engine::uiWidgetBounds(e.layout,{1280,720}))){selected_=index;clicked=input.click;break;}}
      if(input.enter||clicked)activate(session,travel);
      return;
    }
    if (page_ == Page::Load && listing_.valid())
      return;
    int direction = int(input.down) - int(input.up);
    if (input.wheel)
      direction = input.wheel < 0 ? 1 : -1;
    if (direction) {
      if (page_ == Page::Main)
        selected_ = (selected_ + direction + 6) % 6;
      else if (page_ == Page::Load)
        list_.move(direction);
      else if (page_ == Page::Delete)
        deletion_.move(direction);
      else
        confirmNew_ = !confirmNew_;
    }
    const Layout layout(input.size, session.interface());
    const auto mouse = layout.mouse(input.mouse);
    bool activateClick = false;
    if (input.mouseMoved || input.click) {
      if (page_ == Page::Main) {
        for (int n = 0; n < 6; ++n)
          if (CheckCollisionPointRec(mouse, layout.row(n))) {
            selected_ = n;
            activateClick = input.click;
          }
      } else if (page_ == Page::Load) {
        for (int row = 0; row < 5; ++row) {
          const int index = list_.firstVisible() + row;
          if (index < int(entries_.size()) &&
              CheckCollisionPointRec(mouse, layout.row(row))) {
            list_.select(index);
            activateClick = input.click;
          }
        }
        if (CheckCollisionPointRec(mouse, layout.row(6))) {
          list_.select(int(entries_.size()));
          activateClick = input.click;
        }
      } else {
        for (int n = 0; n < 2; ++n)
          if (CheckCollisionPointRec(mouse, layout.choice(n == 1))) {
            if (page_ == Page::Delete)
              deletion_.select(n == 1);
            else
              confirmNew_ = n == 1;
            activateClick = input.click;
          }
      }
    }
    if (input.remove && page_ == Page::Load && !list_.backSelected()) {
      const auto &entry = entries_.at(std::size_t(list_.selected()));
      deletion_.open(entry.id, entry.name, entry.id == id_);
      page_ = Page::Delete;
      message_.clear();
      return;
    }
    if (page_ == Page::Load && !list_.backSelected() && input.click &&
        CheckCollisionPointRec(mouse, layout.row(5))) {
      const auto &entry = entries_.at(std::size_t(list_.selected()));
      deletion_.open(entry.id, entry.name, entry.id == id_);
      page_ = Page::Delete;
      message_.clear();
      return;
    }
    if (input.enter || activateClick)
      activate(session, travel);
  } catch (const std::exception &e) {
    message_ = e.what();
  }
}
void SceneProgress::draw(int width, int height, Vector2 mouse,
                         const engine::GameInterface &style,
                         float volume, bool preview, Page previewPage,
                         int previewSelection) const {
  if (!visible_ && !preview)
    return;
  if (!theme_)
    theme_ = std::make_unique<UiTheme>();
  const auto &ui = *theme_;
  if(!preview&&page_==Page::Main)if(const auto *screen=customPauseScreen(style)){drawAuthorScreen(*screen,style,ui,width,height,selected_);return;}
  const auto drawPage=preview?previewPage:page_;
  const int drawSelection=preview?previewSelection:selected_;
  const Layout layout({float(width), float(height)}, style);
  (void)mouse;
  rlPushMatrix();
  rlScalef(layout.scale, layout.scale, 1);
  DrawRectangle(0, 0, int(layout.size.x), int(layout.size.y), style.overlay);
  ui.panel(layout.panel, style.panel, style.accent);
  const float x = layout.panel.x, y = layout.panel.y;
  const auto titleRect=engine::uiWidgetBounds(layout.config.title,{layout.panel.width,layout.panel.height});
  const auto subtitleRect=engine::uiWidgetBounds(layout.config.subtitle,{layout.panel.width,layout.panel.height});
  const auto infoRect=engine::uiWidgetBounds(layout.config.info,{layout.panel.width,layout.panel.height});
  const auto footerRect=engine::uiWidgetBounds(layout.config.footer,{layout.panel.width,layout.panel.height});
  const auto text = [&](std::string value, float px, float py, float size,
                        Color color = UiTheme::paper) {
    if (color.r == UiTheme::paper.r && color.g == UiTheme::paper.g &&
        color.b == UiTheme::paper.b)
      color = style.text;
    size = std::max(size, 14 / layout.scale);
    const float max = x + layout.panel.width - 28 - px;
    if (ui.measure(value.c_str(), size) > max) {
      while (!value.empty() &&
             ui.measure((value + "...").c_str(), size) > max) {
        auto end = value.size() - 1;
        while (end > 0 &&
               (static_cast<unsigned char>(value[end]) & 0xc0) == 0x80)
          --end;
        value.resize(end);
      }
      value += "...";
    }
    ui.text(value.c_str(), {px, py}, size, color);
  };
  text(drawPage == Page::Main     ? style.menuTitle.c_str()
       : drawPage == Page::Load   ? "Carregar partida"
       : drawPage == Page::Delete ? "Excluir partida?"
                               : "Novo jogo?",
       x + titleRect.x, y + titleRect.y, 28);
  text((editor_||preview) ? "PREVIA DO EDITOR | menu de partidas"
               : TextFormat("Volume %i%% | -/+ ajustar | M silenciar",
                            int(volume * 100 + .5f)),
       x + subtitleRect.x, y + subtitleRect.y, 13, style.accent);
  const auto button = [&](Rectangle rect, const char *label, bool selected) {
    DrawRectangleRounded(rect, .10f, 6,
                         selected ? ColorBrightness(style.panel, .18f)
                                  : style.panel);
    DrawRectangleRoundedLinesEx(
        rect, .1f, 6, 1, selected ? style.accent : Fade(style.accent, .2f));
    text(label, rect.x + 14, rect.y + 11, 18,
         selected ? UiTheme::paper : style.muted);
  };
  if (drawPage == Page::Main) {
    for (int n = 0; n < 6; ++n) {
      const auto &b = style.menu[std::size_t(n)];
      const char *label = (editor_||preview) && b.action == engine::MenuAction::Quit &&
                                  b.label == "Sair do jogo"
                              ? "Encerrar teste"
                              : b.label.c_str();
      button(layout.row(n), label, drawSelection == n);
    }
    text(id_.empty()
             ? "Sessao ainda sem slot salvo."
             : "Salvar atualiza a partida carregada. Salvar como cria outra.",
         x + infoRect.x, y + infoRect.y, 14, style.muted);
  } else if (drawPage == Page::Load) {
    const int count=preview?3:5;
    for (int row = 0; row < count; ++row) {
      if(preview){button(layout.row(row),row==0?"Acampamento | Praia | agora":row==1?"Floresta | ha 2 dias":"Jardim | ha 5 dias",drawSelection==row);continue;}
      const int index = list_.firstVisible() + row;
      if (index >= int(entries_.size()))
        break;
      const auto &e = entries_[std::size_t(index)];
      const auto label =
          e.valid ? e.name + " | " + e.scene : "Invalida | " + e.name;
      button(layout.row(row), label.c_str(),
             !list_.backSelected() && list_.selected() == index);
    }
    if (preview) button(layout.row(6),"Voltar",drawSelection>=3);
    else if (entries_.empty())
      text(listing_.valid() ? "Lendo partidas..."
                            : "Nenhuma partida salva para este projeto.",
           x + 42, y + 128, 18, style.muted);
    button(layout.row(5), "Excluir selecionada (Delete)", false);
    if(!preview) button(layout.row(6), "Voltar", list_.backSelected());
  } else {
    text(drawPage == Page::Delete ? (preview?"Acampamento | Praia":deletion_.name())
                               : "Iniciar uma partida independente?",
         x + 28, y + 136, 21);
    text(drawPage == Page::Delete
             ? "Apenas este arquivo sera excluido."
             : "O progresso nao salvo desta sessao sera descartado.",
         x + 28, y + 190, 17, style.muted);
    text(drawPage == Page::Delete && (preview||deletion_.activeSession())
             ? "A sessao em memoria continua; o proximo Salvar cria outro slot."
             : "As outras partidas salvas permanecem disponiveis.",
         x + 28, y + 228, 15, style.muted);
    const bool confirm =
        drawPage == Page::Delete ? (preview?drawSelection==1:deletion_.confirmSelected()) : (preview?drawSelection==1:confirmNew_);
    button(layout.choice(false), "Cancelar", !confirm);
    button(layout.choice(true),
           drawPage == Page::Delete ? "Excluir" : "Iniciar nova partida", confirm);
  }
  if (!message_.empty())
    text(message_, x + 28, y + 462, 15, style.accent);
  text((editor_||preview) ? "Setas  Selecionar    Enter  Ativar    Esc  Voltar"
               : "Setas/Enter  Menu | Esc  Voltar | -/+  Volume | M  Silenciar",
       x + footerRect.x, y + footerRect.y, 14, style.muted);
  rlPopMatrix();
}
} // namespace game
