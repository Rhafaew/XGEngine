{"F3-T01 reabrir movimento interrompido e preservar conflito externo",[&]{
    const auto project=engine::createProject(folder/"RecoverMove","Recuperacao");
    const auto root=project.file.parent_path(), journal=root/".engine/resource-move.json";
    const auto source=root/"Assets/Antes.png", dest=root/"Assets/Depois.png";
    fs::copy_file(fs::path(__FILE__).parent_path().parent_path()/"assets/engine-demo/Resources/Tecido.png",source);
    const auto before=fileText(project.startScene);
    auto scene=engine::SceneDocument::load(project.startScene);
    scene.name="Revisao publicada";
    scene.save(project.startScene);
    const auto after=fileText(project.startScene);
    const auto other=root/"Scenes/Outra.scene.json";
    engine::atomicWriteText(other,before,engine::SceneDocument::maxFileBytes);
    nlohmann::json docs=nlohmann::json::array();
    for(const auto &path:{project.startScene,other})
        docs.push_back({{"path",path.lexically_relative(root).generic_u8string()},{"original",before},
                        {"before",textRevision(before).hash},{"after",textRevision(after).hash}});
    nlohmann::json record={{"version",1},{"publishing",false},{"source","Assets/Antes.png"},{"destination","Assets/Depois.png"},
        {"id","123abc"},{"hash",engine::modelFileHash(source)},{"documents",docs}};
    const auto write=[&](const fs::path &path,const std::string &text){engine::atomicWriteText(path,text,engine::SceneDocument::maxFileBytes);};
    write(journal,record.dump());
    write(other,before+" ");
    bool refused=false;
    try {recoverResourceMove(project.file);}catch(const std::exception&){refused=true;}
    require(refused && fs::exists(journal) && fileText(other)==before+" " && fileText(project.startScene)==after,
            "Conflito externo nao foi isolado antes da restauracao.");
    write(other,before);
    write(dest.parent_path()/".move-123abc.tmp","partial");
    EditorApp reopened(project.file,folder/"recover-move-ui/layout.json");
    require(reopened.hasDocument() && !fs::exists(journal) && fileText(project.startScene)==before &&
            fs::exists(source) && !fs::exists(dest.parent_path()/".move-123abc.tmp"),"Reabertura perdeu estado anterior.");
    write(project.startScene,after);write(other,after);
    record["publishing"]=true;write(journal,record.dump());fs::copy_file(source,dest);fs::remove(source);
    recoverResourceMove(project.file);recoverResourceMove(project.file);
    require(!fs::exists(journal) && fs::exists(dest) && fileText(other)==after && fileText(project.startScene)==after,
            "Recuperacao repetida desfez movimento concluido.");
}},
{"F2-T03 mover textura compartilhada reverte falhas e exporta",[&]{
    const auto project=engine::createProject(folder/"MoveProject","Mover recurso");
    const auto root=project.file.parent_path();
    const auto source=root/"Assets/Tecido.png", relative=fs::path("Scenes/Pano.png"), dest=root/relative;
    const auto demo=fs::path(__FILE__).parent_path().parent_path()/"assets/engine-demo/Resources";
    fs::copy_file(demo/"Tecido.png",source);
    auto scene=engine::SceneDocument::load(project.startScene);
    engine::SceneMaterial material;
    material.id="cloth";material.name="Tecido";material.values.texture=source;
    scene.materials.push_back(material);
    scene.objects.front().materials.push_back({0,"cloth",{}});
    const auto prefab=root/"Assets/Chao.prefab.json";
    auto templ=engine::makePrefab(scene,{scene.objects.front().id},"Chao");
    templ.save(prefab);
    engine::instantiatePrefab(scene,templ,prefab,{0,0,4});
    const auto sibling=root/"Scenes/Outra.scene.json";
    scene.save(project.startScene);scene.save(sibling);
    const auto original=fileText(project.startScene), other=fileText(sibling), model=fileText(prefab);
    const auto hash=engine::modelFileHash(source);
    EditorApp app(project.file,folder/"move-ui/layout.json");frame(app);
    app.movePreview_=previewResourceMove(project.file,source);
    require(app.movePreview_->uses.size()==3,"Previa perdeu documento dependente.");
    snprintf(app.moveDestination_.data(),app.moveDestination_.size(),"%s",relative.generic_u8string().c_str());
    const auto rejected=[&] {try{app.confirmResourceMove();return false;}catch(const std::exception&){return true;}};
    app.dirty_=true;require(rejected(),"Movimento aceitou edicao pendente.");app.dirty_=false;
    const auto permissions=fs::status(sibling).permissions();
    fs::permissions(sibling,fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,fs::perm_options::remove);
    const bool denied=rejected();
    fs::permissions(sibling,permissions);
    require(denied && fileText(prefab)==model && fileText(sibling)==other && fileText(project.startScene)==original &&
            fs::exists(source) && !fs::exists(dest),"Falha de escrita deixou movimento parcial.");
    app.confirmResourceMove();
    require(!fs::exists(source) && engine::modelFileHash(dest)==hash,"Recurso movido incorretamente.");
    for(const auto &doc:{project.startScene,sibling,prefab}) {
        const auto loaded=engine::SceneDocument::load(doc);
        require(sameEditorPath(loaded.materials.front().values.texture,dest),"Caminho antigo ao reabrir.");
        if(!loaded.prefabs.empty()) require(loaded.prefabs.front().revision==engine::modelFileHash(prefab),"Instancia desatualizada.");
    }
    require(sameEditorPath(app.document_.materials.front().values.texture,dest),"Cena aberta manteve caminho antigo.");
    const auto target=folder/"MovedTextureExport";
    engine::exportProject(project,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",target);
    const auto packaged=engine::ProjectDocument::load(target/"game.json");
    const auto output=engine::SceneDocument::load(packaged.startScene);
    require(engine::modelFileHash(output.materials.front().values.texture)==hash,"Pacote perdeu textura.");
}},
{"T29 projeto com cena inicial quebrada repara GLB PNG e WAV por referencia e exporta", [&] {
    const auto p = engine::createProject(folder/"RepairProject","Recursos T29");
    const auto root=p.file.parent_path(), demo=fs::path(__FILE__).parent_path().parent_path()/"assets/engine-demo/Resources";
    auto scene=engine::SceneDocument::load(p.startScene);
    const auto oldModel=scene.assets.front().file;
    const auto oldPng=root/"Assets/Original.png", oldWav=root/"Assets/Original.wav";
    fs::copy_file(demo/"Tecido.png",oldPng);
    fs::copy_file(demo/"Click.wav",oldWav);
    scene.materials.push_back({"cloth","Tecido",{WHITE,oldPng,{2,3},.6f,.2f}});
    scene.objects.front().materials.push_back({0,"cloth",{}});
    scene.audio.emplace();
    scene.audio->cues[0]={oldWav,.3f};
    scene.audio->cues[1]={oldWav,.6f};
    scene.save(p.startScene);
    const auto sibling=root/"Scenes/Outra.scene.json";
    scene.save(sibling);
    const auto untouched=fileText(sibling), original=fileText(p.startScene);
    const auto model=root/"Assets/Movido.glb", png=folder/fs::u8path(u8"Tecido movido-探索.png"), wav=root/"Assets/Movido.wav";
    fs::rename(oldModel,model);fs::rename(oldPng,png);fs::rename(oldWav,wav);
    EditorApp app(p.file,folder/"repair-prefs/layout.json");
    require(!app.hasDocument(),"Cena inicial sem GLB deveria recusar abertura.");
    auto findRow=[&](const fs::path &file) {
        const auto index=scanRepairResources(p.file);
        for(const auto &row:index.rows) if(sameEditorPath(row.document,p.startScene)&&sameEditorPath(row.file,file)) return row;
        throw std::runtime_error("Referencia ausente no indice: "+file.u8string());
    };
    if (!ImGui::GetCurrentContext()->OpenPopupStack.empty())
        ImGui::ClosePopupToLevel(0, true);
    ImGui::ClearActiveID();
    app.beginRepair(p.file, oldModel.filename().u8string());
    while(app.repairScan_.valid()) frame(app);
    auto *modal = ImGui::FindWindowByName("Gestao e reparo de recursos");
    require(!app.repairIndex_.rows.empty() && modal && modal->Active,"Reparo indisponivel no inicio.");
    auto modelRow=findRow(oldModel);
    require(modelRow.missing && modelRow.uses.front().label.find(scene.objects.front().name)!=std::string::npos,
            "Previa nao identificou o objeto que usa o modelo.");
    auto selectModel = [&] {
        auto *rows = child("Documentos e recursos");
        click(app, {rows->DC.CursorStartPos.x + 30, rows->DC.CursorStartPos.y + ImGui::GetTextLineHeight() * .5f});
        require(app.repairRow_ >= 0 && sameEditorPath(app.repairIndex_.rows[app.repairRow_].document,p.startScene),
                "Clique na lista nao selecionou a cena inicial.");
        auto *uses = child("Referencias afetadas");
        destinations.push_back(model);
        click(app, {uses->DC.CursorStartPos.x + 35, uses->DC.CursorMaxPos.y - ImGui::GetFrameHeight() * .5f});
    };
    selectModel();
    require(app.replacement_.has_value(),"Seletor nao preparou modelo.");
    pressKey(app,ImGuiKey_Escape);
    require(!app.repairOpen_ && fileText(p.startScene)==original,"Cancelar alterou autoria.");
    auto repair=[&](const RepairRow &row,const fs::path &source,const std::set<std::string> &uses) {
        const auto replacement=inspectReplacement(row,source,root,app.renderer_);
        applyRepair(row,uses,replacement,root);
        return replacement.destination;
    };
    app.beginRepair(p.file, oldModel.filename().u8string());
    while(app.repairScan_.valid()) frame(app);
    selectModel();
    click(app, {modal->DC.CursorStartPos.x + 35, modal->DC.CursorMaxPos.y - ImGui::GetFrameHeight() * .5f});
    while(app.repairScan_.valid()) frame(app);
    require(sameEditorPath(engine::SceneDocument::load(p.startScene).assets.front().file,model),
            "Botao Aplicar nao reparou o modelo em disco.");
    pressKey(app,ImGuiKey_Escape);
    auto tex=findRow(oldPng);
    const auto texture=repair(tex,png,{tex.uses.front().pointer});
    require(engine::pathInside(texture,root)&&engine::modelFileHash(texture)==engine::modelFileHash(png),"Copia externa divergiu.");
    auto audio=findRow(oldWav);
    require(audio.uses.size()==2 && audio.missing,"Previa perdeu referencia compartilhada.");
    repair(audio,wav,{audio.uses[0].pointer});
    auto partial=engine::SceneDocument::load(p.startScene);
    require(sameEditorPath(partial.audio->cues[0].file,wav)&&sameEditorPath(partial.audio->cues[1].file,oldWav),"Reparo alterou referencia desmarcada.");
    bool rejected=false;
    try {repair(audio,wav,{audio.uses[1].pointer});}catch(const std::exception &){rejected=true;}
    require(rejected,"Revisao antiga foi aceita.");
    auto remaining=findRow(oldWav);
    repair(remaining,wav,{remaining.uses.front().pointer});
    EditorApp reopened(p.file,folder/"repair-reopened/layout.json");
    require(reopened.hasDocument() && reopened.document_.assets.front().id==scene.assets.front().id &&
            reopened.document_.materials.front().values.tiling.y==3 &&
            reopened.document_.audio->cues[1].volume==.6f && untouched==fileText(sibling),"Reabertura perdeu IDs ou ajustes.");
    engine::validateProjectRendering(p);
    const auto package=folder/"RepairPackage";
    engine::exportProject(p,fs::path(GetApplicationDirectory())/"bin/game_runtime.exe",package);
    engine::preflightResources(engine::SceneDocument::load(package/"Data/Inicial.scene.json"));
}},
{"T29 substituicao na cena aberta cancela conflitos e usa desfazer e salvar", [&] {
    const auto p=engine::createProject(folder/"RepairActive","Reparo ativo");
    EditorApp app(p.file,folder/"repair-active/layout.json");
    const auto root=p.file.parent_path(), old=app.document_.assets.front().file, other=root/"Assets/Outra.glb";
    fs::copy_file(old,other);
    const auto raw=fileText(p.startScene);
    auto index=scanRepairResources(p.file);
    auto row=index.rows.front();
    app.repairProject_=p.file;
    app.repairSelected_={row.uses.front().pointer};
    auto choice=inspectReplacement(row,other,root,app.renderer_);
    app.replacement_=choice;
    {std::ofstream changed(other,std::ios::binary|std::ios::app);changed.put('x');}
    app.confirmRepair(row);
    require(!app.dirty_ && fileText(p.startScene)==raw && app.edits_.undoCount()==0,"Conflito mudou a cena ativa.");
    fs::copy_file(old,other,fs::copy_options::overwrite_existing);
    app.confirmRepair(row);
    require(app.dirty_ && app.edits_.undoCount()==1 && fileText(p.startScene)==raw &&
            sameEditorPath(app.document_.assets.front().file,other),"Confirmar deveria editar somente a memoria.");
    app.undo(false);
    require(sameEditorPath(app.document_.assets.front().file,old),"Desfazer perdeu a referencia original.");
    app.undo(true);
    require(app.save(false) && sameEditorPath(engine::SceneDocument::load(p.startScene).assets.front().file,other),"Salvar perdeu reparo.");
    const auto blender = p.startScene.parent_path()/"Origem.blender.json";
    fs::copy_file(p.startScene, blender);
    const auto bytes = fileText(blender);
    index = scanRepairResources(p.file);
    const auto origin = std::find_if(index.rows.begin(), index.rows.end(), [&](const auto &r) {
        return r.blenderSource && sameEditorPath(r.document, blender);
    });
    require(origin != index.rows.end(), "Usos da origem Blender nao aparecem.");
    const auto candidate = inspectReplacement(*origin,old,root,app.renderer_);
    bool refused = false;
    try { applyRepair(*origin,{origin->uses.front().pointer},candidate,root); }
    catch(const std::exception &) { refused = true; }
    require(refused && fileText(blender)==bytes, "O reparo alterou a origem Blender.");
}},
{"T29 biblioteca restaura arquivo registrado por identidade", [&] {
    const auto p=engine::createProject(folder/"RepairLibrary","Biblioteca T29");
    EditorApp app(p.file,folder/"repair-library/layout.json");
    auto library=engine::AssetLibrary::open(p.file.parent_path());
    const auto original=app.document_.assets.front().file;
    const auto m=library.importModel(original,[&](const auto &path){return app.renderer_.inspect(path);}).model;
    auto moved=p.file.parent_path()/"Movido.glb";
    fs::rename(m.file,moved);
    auto index=scanRepairResources(p.file);
    auto it=std::find_if(index.rows.begin(),index.rows.end(),[](const auto &r){return r.catalogue;});
    require(it!=index.rows.end() && it->missing,"Catalogo ausente perdeu registro.");
    const auto before=fileText(library.manifest());
    const auto candidate=inspectReplacement(*it,moved,p.file.parent_path(),app.renderer_);
    applyRepair(*it,{"catalogue"},candidate,p.file.parent_path());
    require(fileText(library.manifest())==before && engine::modelFileHash(m.file)==m.hash && fs::exists(moved),"Restauro alterou cadastro ou origem.");
}},
