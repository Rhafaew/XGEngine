#include "editor/EditorApp.hpp"
#include "game/SceneInterface.hpp"
#include "game/InventoryView.hpp"
#include "game/SceneProgress.hpp"
#include "editor/NumericControls.hpp"
#include "imgui.h"
#include <algorithm>
#include <cstring>

namespace editor {
namespace {
const char *uiAnchors = "Topo esquerda\0Topo centro\0Topo direita\0Meio esquerda\0Centro\0Meio direita\0Base esquerda\0Base centro\0Base direita\0";
bool same(const engine::UiWidgetLayout &a,const engine::UiWidgetLayout &b){return a.anchor==b.anchor&&a.offset.x==b.offset.x&&a.offset.y==b.offset.y&&a.size.x==b.size.x&&a.size.y==b.size.y;}
void fullWidthLabel(const char *label){ImGui::TextUnformatted(label);ImGui::SetNextItemWidth(-1);}
bool uiColor(const char *label, Color &c) {
  float v[]{c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
  if (!ImGui::ColorEdit4(label,v,ImGuiColorEditFlags_NoInputs)) return false;
  c={static_cast<unsigned char>(v[0]*255+.5f),static_cast<unsigned char>(v[1]*255+.5f),static_cast<unsigned char>(v[2]*255+.5f),static_cast<unsigned char>(v[3]*255+.5f)};
  return true;
}
}

void EditorApp::commitHudPlacement(const engine::HudElement &element) {
  auto ui=document_.interface.value_or(engine::defaultInterface());
  auto it=std::find_if(ui.hud.begin(),ui.hud.end(),[&](const auto &h){return h.id==element.id;});
  if(it==ui.hud.end()||(it->anchor==element.anchor&&it->offset.x==element.offset.x&&it->offset.y==element.offset.y))return;
  it->anchor=element.anchor;it->offset=element.offset;engine::validateInterface(ui);
  history(document_);document_.interface=std::move(ui);dirty_=true;
}

void EditorApp::hudLayoutEditor() {
  if (!document_.interface) {
    if (ImGui::Button("Criar interface do zero")) {
      history(document_);
      document_.interface=engine::GameInterface{};
      document_.interface->hud.clear();
      engine::UiCanvasScreen first;first.id=engine::newSceneId();first.name="Tela inicial";
      document_.interface->screens.push_back(std::move(first));interfaceScreen_=3;interfaceCanvasScreen_=0;
      dirty_=true;
    }
    return;
  }
  auto ui=*document_.interface;
  bool changed=false;
  ImGui::SeparatorText("Telas e proporção");
  static constexpr const char *screenNames[]{"HUD","Menu","Inventario","Telas autorais"};
  fullWidthLabel("Prévia");
  ImGui::Combo("##PreviaInterface",&interfaceScreen_,screenNames,4);
  static constexpr const char *ratios[]{"16:9 • 1280 × 720","16:9 • 1920 × 1080","4:3 • 1024 × 768","Retrato • 720 × 1280","4:3 • 800 × 600"};
  fullWidthLabel("Resolução de referência");
  ImGui::Combo("##ResolucaoReferencia",&interfaceResolution_,ratios,5);
  ImGui::TextDisabled("A viewport usa proporção fixa; redimensionar a janela não altera a posição lógica dos elementos.");

  engine::UiCanvasScreen *screen=nullptr;
  engine::UiCanvasElement *element=nullptr;
  if(interfaceScreen_==3) {
    if(ImGui::Button("+ Tela")){engine::UiCanvasScreen s;s.id=engine::newSceneId();s.name="Tela "+std::to_string(ui.screens.size()+1);ui.screens.push_back(std::move(s));interfaceCanvasScreen_=int(ui.screens.size())-1;interfaceCanvasElement_=0;changed=true;}
    if(ui.screens.empty()) {
      ImGui::TextWrapped("Nenhuma tela autoral criada.");
    } else {
      interfaceCanvasScreen_=std::clamp(interfaceCanvasScreen_,0,int(ui.screens.size())-1);
      screen=&ui.screens[interfaceCanvasScreen_];
      fullWidthLabel("Tela autoral");
      if(ImGui::BeginCombo("##TelaAutoral",screen->name.c_str())) {for(int i=0;i<int(ui.screens.size());++i) if(ImGui::Selectable(ui.screens[i].name.c_str(),i==interfaceCanvasScreen_)){interfaceCanvasScreen_=i;screen=&ui.screens[i];interfaceCanvasElement_=0;} ImGui::EndCombo();}
      char name[128]{};std::strncpy(name,screen->name.c_str(),sizeof(name)-1);
      fullWidthLabel("Nome da tela");
      if(ImGui::InputText("##NomeTela",name,sizeof(name))&&name[0]){screen->name=name;changed=true;}
      int trigger=int(screen->trigger);const char *triggers[]={"Manual","HUD sempre","Pausa","Inventario"};
      fullWidthLabel("Ativação");
      if(ImGui::Combo("##AtivacaoTela",&trigger,triggers,4)){screen->trigger=engine::UiScreenTrigger(trigger==0?3:trigger==1?0:trigger==2?1:2);changed=true;}
      changed|=uiColor("Fundo",screen->background);
      ImGui::SeparatorText("Elementos");
      if(ImGui::Button("+ Texto")){engine::UiCanvasElement e;e.id=engine::newSceneId();e.name="Texto";e.kind=engine::UiElementKind::Text;e.text="Novo texto";e.layout.size={260,42};screen->elements.push_back(e);interfaceCanvasElement_=int(screen->elements.size())-1;changed=true;} ImGui::SameLine();
      if(ImGui::Button("+ Botão")){engine::UiCanvasElement e;e.id=engine::newSceneId();e.name="Botão";e.text="Novo botão";screen->elements.push_back(e);interfaceCanvasElement_=int(screen->elements.size())-1;changed=true;} ImGui::SameLine();
      if(ImGui::Button("+ Painel")){engine::UiCanvasElement e;e.id=engine::newSceneId();e.name="Painel";e.kind=engine::UiElementKind::Panel;e.text="";e.layout.size={360,180};screen->elements.push_back(e);interfaceCanvasElement_=int(screen->elements.size())-1;changed=true;}
      ImGui::SameLine();
      if(ImGui::Button("+ Slot")){engine::UiCanvasElement e;e.id=engine::newSceneId();e.name="Slot";e.kind=engine::UiElementKind::Slot;e.text="";e.layout.size={72,72};for(const auto &old:screen->elements)if(old.kind==engine::UiElementKind::Slot)e.slotIndex=std::max(e.slotIndex,old.slotIndex+1);screen->elements.push_back(e);interfaceCanvasElement_=int(screen->elements.size())-1;changed=true;}
      if(!screen->elements.empty()) {
        interfaceCanvasElement_=std::clamp(interfaceCanvasElement_,0,int(screen->elements.size())-1);
        fullWidthLabel("Elemento selecionado");
        if(ImGui::BeginCombo("##ElementoSelecionado",screen->elements[interfaceCanvasElement_].name.c_str())){for(int i=0;i<int(screen->elements.size());++i)if(ImGui::Selectable(screen->elements[i].name.c_str(),interfaceCanvasElement_==i))interfaceCanvasElement_=i;ImGui::EndCombo();}
        element=&screen->elements[interfaceCanvasElement_];
        ImGui::BeginDisabled(screen->elements.size()>=128);if(ImGui::Button("Duplicar")){auto copy=*element;copy.id=engine::newSceneId();copy.name+=" copia";copy.layout.offset.x+=24;copy.layout.offset.y+=24;screen->elements.push_back(copy);interfaceCanvasElement_=int(screen->elements.size())-1;changed=true;}ImGui::EndDisabled();ImGui::SameLine();
        if(ImGui::Button("Excluir")){screen->elements.erase(screen->elements.begin()+interfaceCanvasElement_);interfaceCanvasElement_=std::max(0,interfaceCanvasElement_-1);element=nullptr;changed=true;}
        if(element) {
          int kind=int(element->kind);const char *kinds[]={"Painel","Texto","Botão","Slot","Imagem"};
          if(ImGui::Combo("Tipo",&kind,kinds,5)){element->kind=engine::UiElementKind(kind);changed=true;}
          changed|=ImGui::Checkbox("Visível",&element->visible);
          char text[260]{};std::strncpy(text,element->text.c_str(),sizeof(text)-1);if(ImGui::InputText("Texto",text,sizeof(text))){element->text=text;changed=true;}
          if(element->kind==engine::UiElementKind::Slot)changed|=numeric::SliderInt("Índice do slot",&element->slotIndex,0,255,"%d");
          const char *actions[]={"Nenhuma","Abrir tela","Fechar tela","Ativar comportamento","Sair do jogo"};int action=int(element->action);
          if(ImGui::Combo("Ação",&action,actions,5)){element->action=engine::UiAction(action);if(action!=1&&action!=3)element->target.clear();changed=true;}
          if(action==1&&!ui.screens.empty()){fullWidthLabel("Tela destino");if(ImGui::BeginCombo("##TelaDestino",element->target.empty()?"Selecionar":element->target.c_str())){for(const auto &target:ui.screens)if(target.id!=screen->id&&ImGui::Selectable(target.name.c_str(),target.id==element->target)){element->target=target.id;changed=true;}ImGui::EndCombo();}}
          if(action==3){fullWidthLabel("Objeto com comportamento");if(ImGui::BeginCombo("##ComportamentoObjeto",element->target.empty()?"Selecionar":element->target.c_str())){for(const auto &object:document_.objects)if(object.behavior&&ImGui::Selectable(object.name.c_str(),object.id==element->target)){element->target=object.id;changed=true;}ImGui::EndCombo();}}
          changed|=uiColor("Preenchimento",element->fill);changed|=uiColor("Cor do texto",element->color);
          int anchor=int(element->layout.anchor);if(ImGui::Combo("Âncora",&anchor,uiAnchors,9)){element->layout.anchor=engine::UiAnchor(anchor);changed=true;}
          float pos[]{element->layout.offset.x,element->layout.offset.y},size[]{element->layout.size.x,element->layout.size.y};
          if(numeric::drag<2>("Posição",pos,1,-2000,2000,"%.0f",ImGuiSliderFlags_AlwaysClamp)){element->layout.offset={pos[0],pos[1]};changed=true;}
          if(numeric::drag<2>("Tamanho",size,1,24,2400,"%.0f",ImGuiSliderFlags_AlwaysClamp)){element->layout.size={size[0],size[1]};changed=true;}
        }
      }
    }
  } else {
    if(interfaceScreen_==0)ImGui::TextWrapped("Prévia do HUD. Edite seus elementos na seção Elementos do HUD.");
    else ImGui::TextWrapped("Prévia do menu ou inventário padrão do runtime. Para criar uma interface própria, selecione Telas autorais e adicione uma tela.");
  }
  if(changed){engine::validateInterface(ui);if(!interfacePropertiesBefore_)interfacePropertiesBefore_=document_;document_.interface=std::move(ui);dirty_=true;}
  else if(interfacePropertiesBefore_&&!ImGui::IsAnyItemActive()){history(*interfacePropertiesBefore_);interfacePropertiesBefore_.reset();}
  ImGui::TextDisabled("Ctrl+Z desfaz alterações | F5 testa a interface no jogo.");
}

void EditorApp::interfaceViewport() {
  static constexpr Vector2 targets[]={{1280,720},{1920,1080},{1024,768},{720,1280},{800,600}};
  const Vector2 target=targets[std::clamp(interfaceResolution_,0,4)];
  const float designScale=std::min(target.x/1280.f,target.y/720.f);
  const Vector2 letterbox{(target.x-1280*designScale)*.5f,(target.y-720*designScale)*.5f};
  ImGui::TextDisabled("Canvas 2D   •   %d × %d   •   Arraste elementos para posicioná-los",int(target.x),int(target.y));
  const ImVec2 avail=ImGui::GetContentRegionAvail();
  const float scale=std::max(.05f,std::min(avail.x/target.x,avail.y/target.y));
  const ImVec2 size{target.x*scale,target.y*scale};
  ImGui::SetCursorPosX(ImGui::GetCursorPosX()+std::max(0.f,(avail.x-size.x)*.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,{0,0});
  ImGui::BeginChild("CanvasInterface",size,ImGuiChildFlags_None,ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  const ImVec2 origin=ImGui::GetCursorScreenPos();
  if(hudCanvas_.id&&(hudCanvas_.texture.width!=int(target.x)||hudCanvas_.texture.height!=int(target.y))){UnloadRenderTexture(hudCanvas_);hudCanvas_={};}
  if(!hudCanvas_.id){hudCanvas_=LoadRenderTexture(int(target.x),int(target.y));if(hudCanvas_.id)SetTextureFilter(hudCanvas_.texture,TEXTURE_FILTER_BILINEAR);}
  const auto ui=document_.interface.value_or(engine::defaultInterface());
  if(hudCanvas_.id){
    BeginTextureMode(hudCanvas_);ClearBackground(document_.background);
    if(interfaceScreen_==3&&interfaceCanvasScreen_>=0&&interfaceCanvasScreen_<int(ui.screens.size())){
      if(!interfaceTheme_)interfaceTheme_=std::make_unique<game::UiTheme>();
      const auto &screen=ui.screens[interfaceCanvasScreen_];
      game::drawAuthorScreen(screen,ui,*interfaceTheme_,int(target.x),int(target.y));
    } else if(interfaceScreen_==0){if(!interfaceTheme_)interfaceTheme_=std::make_unique<game::UiTheme>();game::drawSceneInterface(ui,{document_.name,"","",0,16,70},*interfaceTheme_,int(target.x),int(target.y),project_?project_->controls:engine::GameControls{});}
    else if(interfaceScreen_==1){if(!interfaceMenuPreview_)interfaceMenuPreview_=std::make_unique<game::SceneProgress>();interfaceMenuPreview_->draw(int(target.x),int(target.y),{},ui,.7f,true,game::SceneProgress::Page(std::clamp(interfaceMenuPage_,0,3)),interfaceMenuSelection_);}
    else {game::Inventory sample(16);game::InventoryView view;if(!interfaceTheme_)interfaceTheme_=std::make_unique<game::UiTheme>();view.draw(sample,*interfaceTheme_,target,{-1,-1},&ui);}
    EndTextureMode();
  }
  ImGui::InvisibleButton("Canvas 2D",size);
  if(hudCanvas_.id)ImGui::GetWindowDrawList()->AddImage((ImTextureID)(intptr_t)hudCanvas_.texture.id,origin,{origin.x+size.x,origin.y+size.y},{0,1},{1,0});
  else ImGui::GetWindowDrawList()->AddRectFilled(origin,{origin.x+size.x,origin.y+size.y},IM_COL32(35,42,48,255));
  ImGui::GetWindowDrawList()->AddRect(origin,{origin.x+size.x,origin.y+size.y},IM_COL32(130,150,160,255));
  if(!document_.interface||ui.screens.empty())ImGui::GetWindowDrawList()->AddText({origin.x+18,origin.y+18},IM_COL32(230,230,230,255),"Canvas vazio  |  Use Interface > + Tela e adicione elementos.");
  if(interfaceScreen_==3&&interfaceCanvasScreen_>=0&&interfaceCanvasScreen_<int(ui.screens.size())){
    const auto &screen=ui.screens[interfaceCanvasScreen_];
    const auto point=ImGui::GetIO().MousePos;
    if(interfaceWidgetDrag_&&(ImGui::IsKeyPressed(ImGuiKey_Escape)||ImGui::GetIO().AppFocusLost)){
      if(interfacePropertiesBefore_)document_=*interfacePropertiesBefore_;
      interfaceWidgetDrag_.reset();interfaceWidgetBefore_.reset();interfacePropertiesBefore_.reset();interfaceResizing_=false;
    }
    if(ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      const Vector2 pixel{(point.x-origin.x)/scale,(point.y-origin.y)/scale};
      for(int i=int(screen.elements.size())-1;i>=0;--i) {
        const auto bounds=engine::uiWidgetViewportBounds(screen.elements[i].layout,target);
        if(CheckCollisionPointRec(pixel,bounds)){interfaceCanvasElement_=i;interfaceWidgetDrag_=screen.elements[i].layout;interfaceWidgetBefore_=interfaceWidgetDrag_;if(!interfacePropertiesBefore_)interfacePropertiesBefore_=document_;const Rectangle handle{bounds.x+bounds.width-12,bounds.y+bounds.height-12,18,18};interfaceResizing_=CheckCollisionPointRec(pixel,handle);hudGrab_={(pixel.x-bounds.x)/designScale,(pixel.y-bounds.y)/designScale};break;}
      }
    }
    std::optional<engine::UiWidgetLayout> previewLayout;
    if(interfaceWidgetDrag_&&interfaceCanvasElement_>=0&&interfaceCanvasElement_<int(screen.elements.size())){
      auto moved=*interfaceWidgetDrag_;const auto m=ImGui::GetIO().MousePos;
      const float px=(m.x-origin.x)/scale,py=(m.y-origin.y)/scale;
      if(interfaceResizing_){const auto old=engine::uiWidgetViewportBounds(moved,target);moved.size={std::clamp((px-old.x)/designScale,24.f,2400.f),std::clamp((py-old.y)/designScale,16.f,1800.f)};}
      else {moved.anchor=engine::UiAnchor::TopLeft;moved.offset={std::clamp((px-letterbox.x)/designScale-hudGrab_.x,-2000.f,2000.f),std::clamp((py-letterbox.y)/designScale-hudGrab_.y,-2000.f,2000.f)};}
      previewLayout=moved;
      if(ImGui::IsMouseDown(ImGuiMouseButton_Left)){
        auto live=document_.interface.value_or(engine::defaultInterface());
        if(interfaceCanvasScreen_<int(live.screens.size())&&interfaceCanvasElement_<int(live.screens[interfaceCanvasScreen_].elements.size())){
          live.screens[interfaceCanvasScreen_].elements[interfaceCanvasElement_].layout=moved;
          document_.interface=std::move(live);dirty_=true;
        }
      }
      if(ImGui::IsMouseReleased(ImGuiMouseButton_Left)){
        auto next=document_.interface.value_or(engine::defaultInterface());
        if(interfaceCanvasScreen_<int(next.screens.size())&&interfaceCanvasElement_<int(next.screens[interfaceCanvasScreen_].elements.size())){
          next.screens[interfaceCanvasScreen_].elements[interfaceCanvasElement_].layout=moved;engine::validateInterface(next);
          if(interfaceWidgetBefore_&&!same(*interfaceWidgetBefore_,moved)&&interfacePropertiesBefore_)history(*interfacePropertiesBefore_);
          document_.interface=std::move(next);dirty_=true;
        }
        interfaceWidgetDrag_.reset();interfaceWidgetBefore_.reset();interfacePropertiesBefore_.reset();interfaceResizing_=false;
      }
    }
    if(interfaceCanvasElement_>=0&&interfaceCanvasElement_<int(screen.elements.size())){
      const auto &layout=previewLayout?*previewLayout:screen.elements[interfaceCanvasElement_].layout;
      auto r=engine::uiWidgetViewportBounds(layout,target);
      const ImVec2 a{origin.x+r.x*scale,origin.y+r.y*scale},b{a.x+r.width*scale,a.y+r.height*scale};
      ImGui::GetWindowDrawList()->AddRect(a,b,IM_COL32(255,190,70,255),0.0f,2.0f,0);
      ImGui::GetWindowDrawList()->AddRectFilled({b.x-7,b.y-7},{b.x+5,b.y+5},IM_COL32(255,190,70,255));
    }
  }
  ImGui::EndChild();
}
}

