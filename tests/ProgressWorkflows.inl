{"T22 salvar por F8 e clique carrega depois de reiniciar teste",[&]{
    const auto f=makePickupFixture(folder/"ProgressUi");EditorApp current(f.project.file,folder/"progress-ui/layout.json");frame(current);
    const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Teste nao iniciou.");pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==1,"Nao coletou.");
    pressKey(current,ImGuiKey_F8);require(current.simulation_.progress.visible(),"F8 nao abriu partidas.");
    const auto *w=child("Teste |");const float width=float(current.viewport_.texture.width),height=float(current.viewport_.texture.height),scale=std::min({1.f,width/700,height/600});
    const ImVec2 save{w->WorkRect.Min.x+width*.5f,w->WorkRect.Max.y-height+height*.5f+(-280+106+2*48+21)*scale};click(current,save);
    require(!current.simulation_.progress.currentId().empty()&&current.simulation_.progress.entries().size()==1,"Clique em Salvar nao gravou partida.");
    if(!qa.empty())TakeScreenshot((qa/"t22-salvar.png").u8string().c_str());const auto id=current.simulation_.progress.currentId();current.stop();current.play();require(current.simulation_.session.inventory().usedSlots()==0,"Novo teste herdou memoria.");
    pressKey(current,ImGuiKey_F8);for(int n=0;n<4;++n)pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);require(current.simulation_.progress.page()==game::SceneProgress::Page::Load,"Carregar nao abriu lista.");
    if(!qa.empty())TakeScreenshot((qa/"t22-carregar.png").u8string().c_str());pressKey(current,ImGuiKey_Enter);require(!current.simulation_.progress.visible()&&current.simulation_.progress.currentId()==id&&current.simulation_.session.inventory().usedSlots()==1,"Carregar nao retomou inventario.");
    current.stop();require(current.document_.serialize(current.path_)==before,"Progresso alterou autoria.");
}},
{"T22 carregar retoma segunda area e preserva cena aberta no editor",[&]{
    const auto f=makePickupFixture(folder/"ProgressAreaUi");EditorApp current(f.project.file,folder/"progress-area-ui/layout.json");frame(current);const auto path=current.path_;current.play();pressKey(current,ImGuiKey_E);pressKey(current,ImGuiKey_E);finishTravel(current);
    require(current.simulation_.session.renderDocument().name=="Floresta","Viagem nao ocorreu.");for(int n=0;n<30;++n)frame(current);pressKey(current,ImGuiKey_E);
    pressKey(current,ImGuiKey_F8);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);const auto position=current.simulation_.session.position();current.stop();current.play();
    pressKey(current,ImGuiKey_F8);for(int n=0;n<4;++n)pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);pressKey(current,ImGuiKey_Enter);
    require(current.simulation_.session.renderDocument().name=="Floresta"&&current.simulation_.session.inventory().usedSlots()==2&&Vector3Distance(position,current.simulation_.session.position())<.01f&&current.path_==path,"Save retomou area/posicao erradas ou mudou caminho de autoria.");
    if(!qa.empty())TakeScreenshot((qa/"t22-floresta.png").u8string().c_str());current.stop();
}},
{"T22 novo jogo confirma e cria partida independente",[&]{
    const auto f=makePickupFixture(folder/"ProgressNewUi");EditorApp current(f.project.file,folder/"progress-new-ui/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_E);current.simulation_.progress.save(current.simulation_.session,current.simulation_.travel);const auto first=current.simulation_.progress.currentId();
    pressKey(current,ImGuiKey_F8);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);require(current.simulation_.progress.page()==game::SceneProgress::Page::NewGame,"Novo jogo nao pediu confirmacao.");pressKey(current,ImGuiKey_Enter);require(current.simulation_.session.inventory().usedSlots()==1,"Confirmacao nao iniciou em Cancelar.");
    pressKey(current,ImGuiKey_Enter);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);require(!current.simulation_.progress.visible()&&current.simulation_.session.inventory().usedSlots()==0&&current.simulation_.progress.currentId().empty(),"Nova partida reteve progresso.");
    pressKey(current,ImGuiKey_F8);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);
    require(current.simulation_.progress.currentId()!=first&&current.simulation_.progress.entries().size()==2,"Novo jogo substituiu a partida anterior.");current.stop();
}},
{"T22 exclusao captura alvo e cancelar preserva arquivo",[&]{
    const auto f=makePickupFixture(folder/"ProgressDeleteUi");EditorApp current(f.project.file,folder/"progress-delete-ui/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_E);current.simulation_.progress.save(current.simulation_.session,current.simulation_.travel);const auto id=current.simulation_.progress.currentId();
    pressKey(current,ImGuiKey_F8);for(int n=0;n<4;++n)pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);pressKey(current,ImGuiKey_Delete);require(current.simulation_.progress.page()==game::SceneProgress::Page::Delete,"Delete nao pediu confirmacao.");
    if(!qa.empty())TakeScreenshot((qa/"t22-excluir.png").u8string().c_str());pressKey(current,ImGuiKey_Enter);require(current.simulation_.progress.entries().size()==1,"Cancelar excluiu partida.");
    pressKey(current,ImGuiKey_Delete);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);
    require(current.simulation_.progress.entries().empty()&&current.simulation_.progress.currentId().empty()&&current.simulation_.session.inventory().usedSlots()==1&&!fs::exists(current.simulation_.progress.library()->directory()/(id+".json")),"Exclusao atingiu sessao ou nao removeu arquivo.");current.stop();
}},
{"T22 arquivo corrompido aparece e nao substitui simulacao",[&]{
    const auto f=makePickupFixture(folder/"ProgressInvalidUi");EditorApp current(f.project.file,folder/"progress-invalid-ui/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_E);current.simulation_.progress.save(current.simulation_.session,current.simulation_.travel);const auto file=current.simulation_.progress.library()->directory()/(current.simulation_.progress.currentId()+".json");{std::ofstream out(file);out<<"{ incompleto";}
    pressKey(current,ImGuiKey_F8);for(int n=0;n<4;++n)pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);pressKey(current,ImGuiKey_Enter);
    require(current.simulation_.progress.visible()&&!current.simulation_.progress.entries().front().valid&&!current.simulation_.progress.message().empty()&&current.simulation_.session.inventory().usedSlots()==1,"Save invalido substituiu jogo ou nao mostrou diagnostico.");
    if(!qa.empty())TakeScreenshot((qa/"t22-invalido.png").u8string().c_str());pressKey(current,ImGuiKey_Escape);pressKey(current,ImGuiKey_Escape);require(current.simulation_.active()&&!current.simulation_.progress.visible(),"Esc nao retornou do menu.");current.stop();
}},
{"T22 pacote real aceita save portatil e renderiza retomada",[&]{
    const auto f=makePickupFixture(folder/"ProgressPackageUi");const auto context=game::ProgressContext::create(f.a,f.beach,f.project.file.parent_path(),&f.project);
    game::SceneSession source;game::SceneTravel journey;journey.begin(f.a,f.beach,f.project.file.parent_path());source.reset(f.a,engine::sceneCollisions(f.a));context.bind(source,journey);source.update(.01f,{}, {},0,false,true);const auto saved=game::captureProgress(context,source,journey);
    const auto target=qa.empty()?folder/"ProgressPackageExport":qa/"t22-export";engine::exportProject(f.project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
    const auto p=engine::ProjectDocument::load(target/"game.json");const auto initial=engine::SceneDocument::load(p.startScene);const auto relocated=game::ProgressContext::create(initial,p.startScene,target,&p);
    auto copy=game::parseProgress(game::serializeProgress(saved,context),relocated);game::SceneSession session;game::SceneTravel travel;travel.begin(initial,p.startScene,target);session.reset(initial,engine::sceneCollisions(initial));relocated.bind(session,travel);
    game::restoreProgress(copy,relocated,session,travel,true);require(session.inventory().usedSlots()==1&&travel.renderer(),"Pacote nao restaurou inventario/renderer.");
}},
{"T22 controles reais do runtime salvam fecham e retomam partida",[&]{
    const auto f=makePickupFixture(folder/"ProgressRuntimeUi");const auto saves=folder/"runtime-saves";
    const auto draw=[](game::SceneGame &game){BeginDrawing();game.draw();EndDrawing();};
    // raylib 6.2 automation types INPUT_KEY_UP=1, INPUT_KEY_DOWN=2. Exercise
    // the runtime's key queue/cursor/menu path, without the editor input shim.
    const auto key=[&](game::SceneGame &game,int code){PlayAutomationEvent({0,2,{code,0,0,0}});game.update(1.f/60);draw(game);PlayAutomationEvent({0,1,{code,0,0,0}});game.update(1.f/60);draw(game);};
    SetExitKey(KEY_NULL);std::string slot;
    {
        game::SceneGame game(f.beach,true,f.project.file.parent_path(),&f.project,saves);draw(game);require(game.progress().visible(),"Menu inicial do runtime nao abriu.");
        key(game,KEY_MINUS);require(game.session().audioVolume()<.7f,"Volume nao ajustou no menu.");key(game,KEY_ENTER);key(game,KEY_E);require(game.session().inventory().usedSlots()==1,"E do runtime nao coletou.");
        key(game,KEY_ESCAPE);key(game,KEY_DOWN);key(game,KEY_DOWN);key(game,KEY_ENTER);slot=game.progress().currentId();require(!slot.empty(),"Runtime nao salvou por teclado.");
        if(!qa.empty())TakeScreenshot((qa/"t22-runtime-salvar.png").u8string().c_str());
    }
    {
        game::SceneGame game(f.beach,true,f.project.file.parent_path(),&f.project,saves);draw(game);
        for(int n=0;n<4;++n)key(game,KEY_DOWN);key(game,KEY_ENTER);key(game,KEY_ENTER);
        require(!game.progress().visible()&&game.progress().currentId()==slot&&game.session().inventory().usedSlots()==1&&game.session().audioVolume()<.7f,"Runtime reaberto nao retomou save/volume.");
        key(game,KEY_TAB);require(game.session().inventoryOpen(),"Tab do runtime nao abriu inventario.");if(!qa.empty())TakeScreenshot((qa/"t22-runtime-retomado.png").u8string().c_str());
        key(game,KEY_ESCAPE);require(!game.session().inventoryOpen()&&!game.progress().visible(),"Esc nao fechou apenas inventario.");key(game,KEY_ESCAPE);require(game.progress().visible(),"Esc nao abriu menu de partidas.");
    }
    EnableCursor();
}},
