{"T26 painel de verificacao orienta cena avulsa sem iniciar trabalho", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthStandalone","Avulsa");
    EditorApp current(p.startScene,folder/"health-standalone/layout.json");frame(current);current.healthOpen_=true;frame(current);
    const auto *w=ImGui::FindWindowByName("Verificar projeto");require(w&&w->Active&&!current.project_&&!current.healthBusy(),"Avulsa iniciou verificacao indevida.");
    current.healthOpen_=false;frame(current);
}},
{"T26 verificacao assincroma e botao de relatorio preservam autoria e GPU", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthReport","Verificacao");
    EditorApp current(p.file,folder/"health-report/layout.json");frame(current);const auto before=current.document_.serialize(current.path_);
    const auto live=engine::SceneRenderer::liveResources();current.healthOpen_=true;frame(current);healthButton(current,0);finishHealth(current);
    require(current.healthReport_&&!current.healthReport_->count(HealthLevel::Error)&&current.healthError_.empty(),"Projeto valido nao passou na verificacao.");
    const auto file=folder/fs::u8path("verificação-探索.txt");destinations.push_back(file);healthButton(current,1);
    require(chooserKinds.back()==FileKind::HealthReport&&fileText(file).find("VERIFICACAO DE PROJETO")!=std::string::npos,"Botao nao salvou relatorio.");
    destinations.push_back({});healthButton(current,1);require(current.healthError_.empty(),"Cancelar relatorio gerou erro.");
    const auto after=engine::SceneRenderer::liveResources();require(after.models==live.models&&after.textures==live.textures&&current.document_.serialize(current.path_)==before&&!current.dirty_,"Verificacao alterou GPU ou autoria.");
    if(!qa.empty())TakeScreenshot((qa/"t26-verificacao.png").u8string().c_str());current.healthOpen_=false;frame(current);
}},
{"T26 dependencia de cena nao aberta e diagnosticada e relatorio nao sobrescreve manifesto", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthMissing","Recursos");auto other=engine::SceneDocument::load(p.startScene);other.assets.front().file=p.file.parent_path()/"Assets/ausente.glb";other.save(p.startScene.parent_path()/"Outra.scene.json");
    EditorApp current(p.file,folder/"health-missing/layout.json");frame(current);current.healthOpen_=true;frame(current);healthButton(current,0);finishHealth(current);
    require(current.healthReport_&&current.healthReport_->count(HealthLevel::Error)>0,"Cena nao aberta ignorada.");
    const auto bytes=fileText(p.file);destinations.push_back(p.file);healthButton(current,1);require(!current.healthError_.empty()&&fileText(p.file)==bytes,"Relatorio sobrescreveu projeto.");
    current.healthOpen_=false;frame(current);
}},
{"T26 copia atualizada pelo botao e independente e preserva projeto aberto", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthCopy","Copiar");EditorApp current(p.file,folder/"health-copy/layout.json");frame(current);
    const auto original=fileText(p.file),scene=current.document_.serialize(current.path_);current.healthOpen_=true;frame(current);
    const auto dest=qa.empty()?folder/"HealthCopied":qa/"t26-project-copy";destinations.push_back(dest);healthButton(current,2);finishHealth(current);
    require(current.healthError_.empty()&&current.healthCopied_==dest/p.file.filename()&&engine::ProjectDocument::load(current.healthCopied_).identity()==p.identity(),"Copia falhou ou mudou identidade.");
    require(current.project_->file==p.file&&fileText(p.file)==original&&current.document_.serialize(current.path_)==scene,"Copia substituiu projeto aberto.");
    current.healthOpen_=false;frame(current);
}},
{"T26 edicao pendente impede copia e destino existente mostra erro sem perdas", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthDirty","Pendente");EditorApp current(p.file,folder/"health-dirty/layout.json");frame(current);current.healthOpen_=true;current.dirty_=true;frame(current);
    const auto count=chooserKinds.size();healthButton(current,2);require(chooserKinds.size()==count&&!current.healthBusy(),"Copia ignorou edicoes pendentes.");
    current.dirty_=false;const auto dest=folder/"HealthPrevious";fs::create_directory(dest);std::ofstream(dest/"anterior.txt")<<"preservado";
    destinations.push_back(dest);healthButton(current,2);finishHealth(current);require(!current.healthError_.empty()&&fileText(dest/"anterior.txt")=="preservado","Destino existente nao foi preservado.");
    current.healthOpen_=false;frame(current);
}},
{"T26 fechar durante verificacao aguarda worker e bloqueia troca de projeto e teste", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"HealthClose","Fechar");EditorApp current(p.file,folder/"health-close/layout.json");frame(current);current.healthOpen_=true;frame(current);current.startHealthCheck();
    current.request(EditorApp::Action::OpenProject);current.play();require(current.project_->file==p.file&&!current.simulation_.active(),"Troca/teste permitidos durante verificacao.");
    current.requestClose();finishHealth(current);require(current.quitting()&&!current.healthBusy(),"Fechar deixou worker ativo.");
}},
