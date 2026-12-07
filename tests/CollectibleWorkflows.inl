// Entries in EditorWorkflowTest::run's list; these use the actual editor widgets.
{"T21 componente coletavel pelo inspetor salva e desfaz",[&]{
    const auto p=engine::createProject(folder/"PickupUi","Coleta T21");
    EditorApp current(p.file,folder/"pickup-ui/layout.json");frame(current);
    current.selection_.setOnly(current.document_.objects.front().id);componentAdd(current,8);
    const auto id=current.selection_.active();
    require(current.document_.objects[engine::SceneGraph(current.document_).index(id)].collectible.has_value(),"Menu nao adicionou Coletavel.");
    const auto point=inspectorPoint(current,[&]{const auto *w=child("ColetavelObjeto");return ImVec2{w->DC.CursorStartPos.x+45,w->DC.CursorStartPos.y+ImGui::GetFrameHeight()*.5f};});
    click(current,point);require(!current.document_.objects[engine::SceneGraph(current.document_).index(id)].collectible->enabled,"Checkbox nao mudou coleta.");
    current.undo(false);require(current.document_.objects[engine::SceneGraph(current.document_).index(id)].collectible->enabled,"Desfazer perdeu propriedade.");
    require(current.save(false),"Salvar coletavel falhou.");auto copy=engine::SceneDocument::load(p.startScene);
    require(copy.objects[engine::SceneGraph(copy).index(id)].collectible.has_value(),"Reabrir perdeu componente.");
    if(!qa.empty())TakeScreenshot((qa/"t21-componente.png").u8string().c_str());
}},
{"T21 criar item testar E Tab mover slot e Esc",[&]{
    const auto p=engine::createProject(folder/"PickupPlay","Inventario T21");
    EditorApp current(p.file,folder/"pickup-play/layout.json");frame(current);current.createCollectible();frame(current);
    const auto id=current.selection_.active();require(current.document_.objects.back().collectible&&current.save(false),"Criar/salvar item falhou.");
    const auto before=current.document_.serialize(current.path_);current.play();require(current.simulation_.active(),"Teste nao iniciou.");
    pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==1,"E nao coletou item criado.");
    pressKey(current,ImGuiKey_Tab);require(current.simulation_.session.inventoryOpen(),"Tab nao abriu inventario.");
    const auto slot=[&](int n){const auto *w=child("Teste |");const float width=float(current.viewport_.texture.width),height=float(current.viewport_.texture.height);const float scale=std::min({1.f,width/680,height/540});return ImVec2{w->WorkRect.Min.x+width*.5f+(-320+26+(n%4)*74+33)*scale,w->WorkRect.Max.y-height+height*.5f+(-250+104+(n/4)*74+33)*scale};};
    click(current,slot(0));click(current,slot(15));require(!current.simulation_.session.inventory().slot(0)&&current.simulation_.session.inventory().slot(15)&&current.simulation_.session.inventory().slot(15)->id==id,"Clique no viewport nao moveu slot.");
    if(!qa.empty())TakeScreenshot((qa/"t21-inventario.png").u8string().c_str());
    pressKey(current,ImGuiKey_Escape);require(current.simulation_.active()&&!current.simulation_.session.inventoryOpen(),"Esc nao fechou apenas inventario.");
    pressKey(current,ImGuiKey_Escape);require(!current.simulation_.active()&&current.document_.serialize(current.path_)==before,"Parar alterou autoria.");
    current.play();require(current.simulation_.session.inventory().usedSlots()==0,"Novo teste conservou inventario.");current.stop();
}},
{"F2-T01 interagir remapeado e exportado",[&]{
    auto f=makePickupFixture(folder/"Remap");
    const auto index=static_cast<size_t>(engine::Action::Interact);
    require(engine::ProjectDocument::load(f.project.file).controls.keys[index]==KEY_E,"Padrao legado incorreto.");
    {
        EditorApp author(f.project.file,folder/"remap-author/layout.json");frame(author);
        author.project_->controls.keys[index]=KEY_F;
        author.dirty_=true;
        require(author.save(false),"Falha ao salvar controles.");
    }
    auto project=engine::ProjectDocument::load(f.project.file);
    require(project.controls.keys[index]==KEY_F,"Reabrir perdeu remapeamento.");
    auto conflict=project;
    conflict.controls.keys[index]=KEY_W;
    bool refused=false;
    try { conflict.save(); } catch(const std::exception&){refused=true;}
    require(refused,"Conflito aceito.");
    EditorApp current(project.file,folder/"remap-play/layout.json");frame(current);current.play();
    pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==0,"E ainda coletou.");
    pressKey(current,ImGuiKey_F);require(current.simulation_.session.inventory().usedSlots()==1,"F nao coletou.");
    current.stop();
    const auto target=folder/"RemapExport";
    engine::exportProject(project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
    const auto package=engine::ProjectDocument::load(target/"game.json");
    game::SceneGame runtime(package.startScene,true,target,&package,folder/"remap-saves");
    const auto tap=[&](int code) {
        for(unsigned type:{2u,1u}) {
            PlayAutomationEvent({0,type,{code,0,0,0}});
            runtime.update(1.f/60);
            BeginDrawing();runtime.draw();EndDrawing();
        }
    };
    tap(KEY_ENTER);
    require(!runtime.progress().visible(),"Menu inicial do runtime nao fechou.");
    tap(KEY_E);
    require(runtime.session().inventory().usedSlots()==0,"Runtime aceitou tecla antiga.");
    tap(KEY_F);
    require(runtime.session().inventory().usedSlots()==1,"Runtime nao coletou com F.");
}},
{"T21 itens acompanham duas cenas no teste sem duplicar",[&]{
    const auto f=makePickupFixture(folder/"PickupTravel");EditorApp current(f.project.file,folder/"pickup-travel/layout.json");frame(current);current.play();require(current.simulation_.active(),"Teste nao iniciou.");
    pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==1,"Primeiro item nao coletou.");
    pressKey(current,ImGuiKey_E);finishTravel(current);require(current.simulation_.session.renderDocument().name=="Floresta"&&current.simulation_.session.inventory().usedSlots()==1,"Viagem perdeu inventario.");
    for(int n=0;n<30;++n)frame(current);pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==2,"Coleta na floresta conflitou por ID.");
    pressKey(current,ImGuiKey_E);finishTravel(current);require(current.simulation_.session.renderDocument().name=="Praia"&&current.simulation_.session.visit().collected.count("pickup"),"Volta perdeu coleta.");
    pressKey(current,ImGuiKey_Tab);frame(current);if(!qa.empty())TakeScreenshot((qa/"t21-duas-areas.png").u8string().c_str());current.stop();
}},
{"T21 exportacao real e inventario em viewport compacto",[&]{
    const auto f=makePickupFixture(folder/"PickupPackage");engine::validateProjectRendering(f.project);
    const auto target=qa.empty()?folder/"PickupPackageExport":qa/"t21-export";engine::exportProject(f.project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
    const auto p=engine::ProjectDocument::load(target/"game.json");EditorApp current(p.startScene,folder/"pickup-package/layout.json");frame(current);current.play();pressKey(current,ImGuiKey_E);require(current.simulation_.session.inventory().usedSlots()==1,"Pacote nao coletou.");
    pressKey(current,ImGuiKey_Tab);SetWindowSize(1100,700);frame(current);frame(current);
    const auto *w=child("Teste |");const float width=float(current.viewport_.texture.width),height=float(current.viewport_.texture.height),scale=std::min({1.f,width/680,height/540});
    const auto slot=[&](int n){return ImVec2{w->WorkRect.Min.x+width*.5f+(-320+26+(n%4)*74+33)*scale,w->WorkRect.Max.y-height+height*.5f+(-250+104+(n/4)*74+33)*scale};};
    click(current,slot(0));click(current,slot(14));require(current.simulation_.session.inventory().slot(14).has_value(),"Slot compacto nao respondeu.");
    if(!qa.empty())TakeScreenshot((qa/"t21-compacto.png").u8string().c_str());current.stop();SetWindowSize(1440,900);frame(current);
}},
