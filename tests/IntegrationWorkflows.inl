{"T27 ciclo integrado cria edita reabre joga verifica e distribui", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);
    ImGui::ClearActiveID();
    const auto root = qa.empty() ? folder / "Integrated" : qa / "Integrated";
    fs::create_directories(root);
    const auto prefs = root / "Preferences/layout.json";
    fs::path manifest;
    {
        EditorApp current({}, prefs);
        destinations.push_back(root / "Exploracao.engine.json");
        homeAction(current,0);
        require(current.project_ && !current.home_,"Criacao integrada pela tela inicial falhou.");
        manifest = current.project_->file;
        current.project_->controls.keys[size_t(engine::Action::Interact)] = KEY_F;
        auto scenes = integratedScenes(*current.project_);
        scenes.b.save(scenes.forest);
        current.history(current.document_);
        current.document_ = scenes.a; current.renderer_.load(current.document_);
        current.project_->sceneNames = {{"Scenes/Praia.scene.json",scenes.beach},
                                        {"Scenes/Floresta.scene.json",scenes.forest}};
        if(!current.save(false))throw std::runtime_error("Salvar autoria integrada: "+current.status_);
        const auto before = current.document_.objects.size();
        current.addPrimitive(false);
        require(current.document_.objects.size()==before+1,"Criacao de objeto falhou.");
        current.undo(false); require(current.document_.objects.size()==before,"Desfazer falhou.");
        current.undo(true); require(current.document_.objects.size()==before+1,"Refazer falhou.");
        current.undo(false); require(current.save(false),"Salvar apos historico falhou.");
    }
    EditorApp current(manifest,prefs); frame(current);
    require(current.document_.terrain && current.document_.water && current.document_.character &&
            current.document_.interface && current.document_.audio && current.project_->sceneNames.size()==2,
            "Reabrir perdeu componentes ou mapa de cenas.");
    const auto before = fileText(current.path_);
    current.play(); require(current.simulation_.active(),"Teste integrado nao iniciou.");
    for(int n=0;n<90;++n)frame(current);
    pressKey(current,ImGuiKey_F); require(current.simulation_.session.inventory().usedSlots()==1,"Coleta integrada falhou.");
    pressKey(current,ImGuiKey_F); for(int n=0;n<40;++n)frame(current);
    require(current.simulation_.session.renderDocument().name=="Floresta","Viagem integrada falhou.");
    pressKey(current,ImGuiKey_F); require(current.simulation_.session.inventory().usedSlots()==2,"Segunda coleta falhou.");
    pressKey(current,ImGuiKey_F8); pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_DownArrow);pressKey(current,ImGuiKey_Enter);
    require(!current.simulation_.progress.currentId().empty(),"Salvar integrado nao gravou progresso.");
    current.stop(); require(fileText(current.path_)==before,"Simulacao alterou autoria.");
    current.healthOpen_=true; frame(current);healthButton(current,0);finishHealth(current);
    require(current.healthReport_ && !current.healthReport_->count(HealthLevel::Error),"Projeto integrado nao passou na verificacao.");
    current.healthOpen_=false;frame(current);
    current.exportPopup_=true;frame(current);
    destinations.push_back(root/"Package");distributionButton(current,2);finishDistribution(current);
    const auto state=current.distribution_.snapshot();require(state.state==BuildState::Succeeded,state.error.c_str());
    engine::validateRuntimeContract(root/"Package/Jogar.exe");
    if(!qa.empty())TakeScreenshot((qa/"t27-ciclo-editor.png").u8string().c_str());
    std::ofstream(root/"result.json") << nlohmann::json{{"project",manifest.generic_u8string()},
        {"package",(root/"Package").generic_u8string()},{"engine",engine::engineVersion},
        {"editor_save",current.simulation_.progress.currentId()}}.dump(2);
}},
