{"F2-T07 HUD ancora persiste e runtime respeita as margens em varias resolucoes",[&]{
  auto f=makePickupFixture(folder/"HudCanvas");f.a.interface=engine::GameInterface{};makeTestHud(*f.a.interface);f.a.interface->hud[2].color=MAGENTA;f.a.save(f.beach);
  EditorApp app(f.project.file,folder/"hud-canvas/layout.json");app.layout_.inspectorTab=5;frame(app);
  auto anchored=app.document_.interface->hud[2];anchored.anchor=engine::UiAnchor::BottomRight;anchored.offset={-16,-16};app.commitHudPlacement(anchored);
  require(app.document_.interface->hud[2].anchor==engine::UiAnchor::BottomRight,"Ancora HUD nao foi persistida.");
  require(app.save(false),"Salvar HUD falhou.");
  const auto target=folder/"HudCanvasExport";engine::exportProject(f.project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
  const auto out=engine::ProjectDocument::load(target/"game.json");const auto doc=engine::SceneDocument::load(out.startScene);
  game::SceneGame runtime(out.startScene,false,target,&out,folder/"hud-layout-saves");
  for(float w:{1280.f,960.f}) {
    const auto r=engine::hudBounds(doc.interface->hud[2],{w,720},1);auto texture=LoadRenderTexture(int(w),720);
    BeginTextureMode(texture);ClearBackground(BLACK);runtime.session().drawBehaviorHud(int(w),720);EndTextureMode();
    auto image=LoadImageFromTexture(texture.texture);ImageFlipVertical(&image);int pixels=0;
    for(int y=int(r.y);y<int(r.y+r.height);++y)for(int x=int(r.x);x<int(r.x+r.width);++x){const auto c=GetImageColor(image,x,y);if(c.r>160&&c.b>160&&c.g<90)++pixels;}
    UnloadImage(image);UnloadRenderTexture(texture);require(pixels>25,"Texto do inventario nao apareceu nos limites esperados no runtime.");
    const auto margin="Pacote perdeu margem: w="+std::to_string(w)+" rect="+std::to_string(r.x)+","+std::to_string(r.y)+","+std::to_string(r.width)+","+std::to_string(r.height)+" offset="+std::to_string(doc.interface->hud[2].offset.x)+","+std::to_string(doc.interface->hud[2].offset.y);
    require(std::abs(w-r.x-r.width-24)<.01f&&std::abs(720-r.y-r.height-24)<.01f,margin.c_str());
  }
}},
{"compatibilidade UI legada removida e aba Editor 2D selecionavel",[&]{
  auto f=makePickupFixture(folder/"F5Interface");f.a.interface=engine::GameInterface{};f.a.save(f.beach);
  EditorApp app(f.project.file,folder/"f5-interface/layout.json");app.layout_.inspectorTab=5;frame(app);
  auto *props=ImGui::FindWindowByName("Propriedades");require(props&&props->Active,"Aba Interface nao foi desenhada.");
  auto *legacy=ImGui::FindWindowByName("MenusInterface");require(!legacy||!legacy->Active,"O painel limitado de compatibilidade ainda aparece.");
  app.interface2d_=false;frame(app);
  const ImVec2 tab{app.geometry_.viewport.x+125,app.geometry_.viewport.y+43};click(app,tab);
  require(app.interface2d_&&app.hudCanvas_.id,"Clique em Editor 2D nao trocou para o canvas.");
}},{"F5-T01 canvas autoral desenha move persiste e reabre elementos proprios",[&]{
  auto f=makePickupFixture(folder/"F5Authored");f.a.interface=engine::GameInterface{};f.a.interface->hud.clear();
  engine::UiCanvasScreen screen;screen.id="tela-pausa";screen.name="Pausa propria";screen.trigger=engine::UiScreenTrigger::Pause;
  engine::UiCanvasElement button;button.id="botao-voltar";button.name="Voltar";button.text="Continuar";button.kind=engine::UiElementKind::Button;button.action=engine::UiAction::CloseScreen;button.layout={engine::UiAnchor::TopLeft,{100,100},{280,68}};screen.elements.push_back(button);
  engine::UiCanvasElement slot;slot.id="slot-1";slot.name="Slot 1";slot.kind=engine::UiElementKind::Slot;slot.slotIndex=0;slot.action=engine::UiAction::None;slot.layout={engine::UiAnchor::TopLeft,{430,100},{78,78}};screen.elements.push_back(slot);
  f.a.interface->screens.push_back(screen);f.a.save(f.beach);
  EditorApp app(f.project.file,folder/"f5-authored/layout.json");app.layout_.inspectorTab=5;app.interface2d_=true;app.interfaceCanvasScreen_=0;frame(app);frame(app);
  for(int preset=0;preset<5;++preset){app.interfaceResolution_=preset;frame(app);frame(app);const auto *canvas=child("CanvasInterface");require(canvas&&canvas->Size.x>0&&canvas->Size.y>0,"Canvas autoral indisponivel em uma proporcao.");}
  app.interfaceResolution_=0;frame(app);frame(app);const auto *canvas=child("CanvasInterface");const ImVec2 canvasOrigin=canvas->DC.CursorStartPos;const float zoom=canvas->Size.x/1280.f;
  const auto before=engine::uiWidgetBounds(app.document_.interface->screens[0].elements[0].layout,{1280,720});ImVec2 from{canvasOrigin.x+(before.x+20)*zoom,canvasOrigin.y+(before.y+20)*zoom},to{from.x+72,from.y+36};
  frame(app,from,false);frame(app,from,true);frame(app,to,true);frame(app,to,false);
  require(app.document_.interface->screens[0].elements[0].layout.offset.x>100&&app.edits_.undoCount()==1,"Arraste nao moveu o elemento autoral em um passo.");
  require(app.save(false),"Salvar telas autorais falhou.");EditorApp reopened(f.project.file,folder/"f5-authored/reopened.json");frame(reopened);
  const auto &saved=*reopened.document_.interface;require(saved.hud.empty()&&saved.screens.size()==1&&saved.screens[0].elements.size()==2&&saved.screens[0].elements[0].action==engine::UiAction::CloseScreen&&saved.screens[0].elements[1].slotIndex==0,"Canvas autoral herdou a demo ou perdeu elementos/acoes.");
}},
{"T23 criar interface pelo inspetor desfazer salvar e reabrir",[&]{
  const auto f=makePickupFixture(folder/"InterfaceCreate");EditorApp current(f.project.file,folder/"interface-create/layout.json");current.layout_.inspectorTab=5;frame(current);
  const auto point=inspectorPoint(current,[&]{auto *w=ImGui::FindWindowByName("Propriedades");const auto origin=w->DC.CursorStartPos;const auto textHeight=ImGui::CalcTextSize("Monte suas proprias telas e elementos, defina botoes, slots e acoes e teste o resultado sem herdar a composicao do jogo de exemplo.",nullptr,false,w->WorkRect.GetWidth()).y;return ImVec2{origin.x+70,origin.y+ImGui::GetFrameHeightWithSpacing()+textHeight+ImGui::GetStyle().ItemSpacing.y+ImGui::GetFrameHeight()*.5f};});click(current,point);
  require(current.document_.interface.has_value()&&current.dirty_,"Criar interface nao alterou cena.");current.undo(false);require(!current.document_.interface,"Desfazer nao removeu interface.");current.undo(true);require(current.save(false),"Salvar interface falhou.");
  EditorApp loaded(f.project.file,folder/"interface-loaded/layout.json");frame(loaded);require(loaded.document_.interface.has_value(),"Reabrir perdeu interface.");current.interfacePreview_=true;current.layout_.inspectorTab=5;current.renderedInspectorTab_=-1;for(int n=0;n<3;++n)frame(current);if(!qa.empty())TakeScreenshot((qa/"t23-editor.png").u8string().c_str());
}},
{"T23 remove controles redundantes do menu legado sem alterar o runtime",[&]{
  auto f=makePickupFixture(folder/"InterfaceEdit");f.a.interface=engine::GameInterface{};f.a.save(f.beach);EditorApp current(f.project.file,folder/"interface-edit/layout.json");current.layout_.inspectorTab=5;frame(current);
  auto *w=ImGui::FindWindowByName("Propriedades");require(w&&w->Active,"Painel Interface nao abriu.");
  auto *legacy=ImGui::FindWindowByName("MenusInterface");require(!legacy||!legacy->Active,"Controles antigos reapareceram.");
  require(current.document_.interface->menuTitle=="Pausa"&&current.document_.interface->menu[0].action==engine::MenuAction::Continue,"Remover os controles do editor alterou o menu padrao do jogo.");
  require(current.save(false),"Salvar configuracao de interface falhou.");
}},
{"T23 inventario do editor move item pelo teclado e preserva pausa",[&]{
  auto f=makePickupFixture(folder/"InterfaceInventory");f.a.interface=engine::GameInterface{};f.a.interface->inventoryTitle="Bolsa de viagem";f.a.interface->scale=1.3f;f.a.save(f.beach);EditorApp current(f.project.file,folder/"interface-inventory/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_E);pressKey(current,ImGuiKey_Tab);const auto time=current.simulation_.session.elapsed();
  pressKey(current,ImGuiKey_Enter);pressKey(current,ImGuiKey_RightArrow);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);require(!current.simulation_.session.inventory().slot(0)&&current.simulation_.session.inventory().slot(5),"Setas e Enter nao moveram item no editor.");require(current.simulation_.session.elapsed()==time,"Inventario nao pausou simulacao.");if(!qa.empty())TakeScreenshot((qa/"t23-inventario.png").u8string().c_str());pressKey(current,ImGuiKey_Escape);require(!current.simulation_.session.inventoryOpen()&&current.simulation_.active(),"Esc nao fechou inventario.");current.stop();
}},
{"T23 menu configurado recebe clique na posicao escalada do viewport",[&]{
  auto f=makePickupFixture(folder/"InterfaceMenu");f.a.interface=engine::GameInterface{};f.a.interface->menuTitle="Acampamento";f.a.interface->scale=.8f;f.a.interface->accent={91,192,220,255};f.a.interface->menuLayout.panel.offset={48,-20};f.a.interface->menuLayout.actions.offset={45,112};f.a.interface->menuLayout.actions.size={500,45};f.a.interface->menuLayout.actionGap=12;std::swap(f.a.interface->menu[0],f.a.interface->menu[2]);f.a.interface->menu[0].label="Registrar viagem";f.a.save(f.beach);EditorApp current(f.project.file,folder/"interface-menu/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_F8);
  const auto *w=child("Teste |");const float width=float(current.viewport_.texture.width),height=float(current.viewport_.texture.height),scale=engine::interfaceScale({width,height},{700,600},.8f);const Vector2 logical{width/scale,height/scale};const auto panel=engine::uiWidgetBounds(f.a.interface->menuLayout.panel,logical);const auto actions=engine::uiWidgetBounds(f.a.interface->menuLayout.actions,{panel.width,panel.height});const ImVec2 save{w->WorkRect.Min.x+(panel.x+actions.x+actions.width*.5f)*scale,w->WorkRect.Max.y-height+(panel.y+actions.y+actions.height*.5f)*scale};click(current,save);require(!current.simulation_.progress.currentId().empty()&&current.simulation_.progress.visible(),"Menu personalizado ignorou layout, escala ou acao.");if(!qa.empty())TakeScreenshot((qa/"t23-pausa.png").u8string().c_str());pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);require(!current.simulation_.progress.visible()&&current.simulation_.active(),"Ordem configurada nao ativou Continuar.");current.stop();
}},
{"F5 inicia e encerra teste; Esc controla menu do jogo",[&]{
  auto f=makePickupFixture(folder/"PlayHotkey");EditorApp current(f.project.file,folder/"play-hotkey/layout.json");frame(current);current.play();require(current.simulation_.active(),"Teste nao iniciou.");
  pressKey(current,ImGuiKey_Escape);require(current.simulation_.active()&&current.simulation_.progress.visible(),"Esc encerrou o teste em vez de abrir o menu.");
  pressKey(current,ImGuiKey_Escape);require(current.simulation_.active()&&!current.simulation_.progress.visible(),"Esc nao fechou o menu do jogo.");
  auto &io=ImGui::GetIO();io.AddKeyEvent(ImGuiKey_F5,true);frame(current);require(!current.simulation_.active(),"F5 nao encerrou o teste.");frame(current);require(!current.simulation_.active(),"Segurar F5 reiniciou o teste.");io.AddKeyEvent(ImGuiKey_F5,false);frame(current);current.stop();
}},
{"T23 pacote aplica tema HUD vinculos e inventario no runtime real",[&]{
  auto f=makePickupFixture(folder/"InterfaceRuntime");f.a.interface=engine::GameInterface{};makeTestHud(*f.a.interface);f.a.interface->menuTitle="Acampamento T23";f.a.interface->inventoryTitle="Minha bolsa";f.a.interface->accent={91,192,220,255};f.a.interface->hud[0].text="{scene} | {camera}";f.a.interface->hud[2].text="Bolsa {used}/{capacity} | {volume}%";f.a.save(f.beach);
  const auto target=qa.empty()?folder/"InterfaceExport":qa/"t23-export";engine::exportProject(f.project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);const auto project=engine::ProjectDocument::load(target/"game.json");
  const auto draw=[](game::SceneGame &g){BeginDrawing();g.draw();EndDrawing();};const auto key=[&](game::SceneGame &g,int code){PlayAutomationEvent({0,2,{code,0,0,0}});g.update(1.f/60);draw(g);PlayAutomationEvent({0,1,{code,0,0,0}});g.update(1.f/60);draw(g);};
  game::SceneGame game(project.startScene,true,target,&project,folder/"interface-runtime-saves");draw(game);require(game.session().interface().menuTitle=="Acampamento T23","Pacote perdeu tema.");key(game,KEY_ENTER);key(game,KEY_E);key(game,KEY_F4);key(game,KEY_TAB);key(game,KEY_ENTER);key(game,KEY_RIGHT);key(game,KEY_ENTER);require(!game.session().inventory().slot(0)&&game.session().inventory().slot(1),"Runtime nao moveu item pelo teclado.");key(game,KEY_ESCAPE);key(game,KEY_F4);
  const auto data=game.session().hudData();require(engine::resolveHudText(game.session().interface().hud[2].text,data,game.session().controls)=="Bolsa 1/16 | 70%","HUD nao atualizou apos coleta.");
  for(const auto size:{Vector2{1280,720},Vector2{960,540},Vector2{640,360}}){SetWindowSize(int(size.x),int(size.y));for(int n=0;n<4;++n)draw(game);if(!qa.empty())TakeScreenshot((qa/("t23-hud-"+std::to_string(int(size.x))+".png")).u8string().c_str());key(game,KEY_ESCAPE);if(!qa.empty())TakeScreenshot((qa/("t23-menu-"+std::to_string(int(size.x))+".png")).u8string().c_str());key(game,KEY_ESCAPE);}
  SetWindowSize(1440,900);EnableCursor();
}},

