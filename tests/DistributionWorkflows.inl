{"T24 painel orienta cena avulsa e preserva autoria", [&] {
    const auto p=engine::createProject(folder/"DistributionStandalone","Avulsa");
    EditorApp current(p.startScene,folder/"dist-standalone/layout.json");frame(current);
    const auto before=current.document_.serialize(current.path_);
    current.exportPopup_=true;frame(current);
    const auto *window=ImGui::FindWindowByName("Compilar e distribuir");
    require(window&&window->Active&&!current.distribution_.running()&&!current.project_,"Avulsa iniciou operacao.");
    require(current.document_.serialize(current.path_)==before,"Painel mudou autoria.");
}},
{"T24 botao gera pacote real com configuracao persistida e interface responsiva", [&] {
    const auto p=engine::createProject(folder/"DistributionPackage","Pacote T24");
    EditorApp current(p.file,folder/"dist-package/layout.json");frame(current);
    current.exportPopup_=true;frame(current);
    require(!current.buildRuntime_.empty(),"Runtime de desenvolvimento nao localizado.");
    const auto before=current.document_.serialize(current.path_);
    current.project_->title="Jogo do editor T24";current.project_->version="2.0.3";current.dirty_=true;
    const auto dest=qa.empty()?folder/"DistributionOutput":qa/"t24-package";
    destinations.push_back(dest);distributionButton(current,2);
    require(current.distribution_.snapshot().state!=BuildState::Idle,"Botao nao iniciou exportacao.");
    finishDistribution(current);
    const auto state=current.distribution_.snapshot();require(state.state==BuildState::Succeeded,state.error.c_str());
    require(fs::exists(state.logFile)&&state.progress==1,"Progresso/log nao concluiu.");
    const auto game=engine::ProjectDocument::load(dest/"game.json");
    require(game.title=="Jogo do editor T24"&&game.version=="2.0.3"&&current.document_.serialize(current.path_)==before,"Configuracao ou autoria perdida.");
    require(loadBuildSettings(p.file).configuration=="Release","Configuracao nao persistiu.");
    engine::validateRuntimeContract(dest/"Jogar.exe");
    if(!qa.empty()) { for(int i=0;i<4;++i)frame(current);TakeScreenshot((qa/"t24-distribuicao.png").u8string().c_str()); }
}},
{"T24 destino existente mostra erro e conserva distribuicao anterior", [&] {
    const auto p=engine::createProject(folder/"DistributionExisting","Anterior");
    EditorApp current(p.file,folder/"dist-existing/layout.json");frame(current);current.exportPopup_=true;frame(current);
    const auto dest=folder/"DistributionPrevious";fs::create_directory(dest);std::ofstream(dest/"anterior.txt")<<"preservado";
    destinations.push_back(dest);distributionButton(current,2);
    require(current.distribution_.snapshot().state==BuildState::Idle&&!current.buildConfigError_.empty()&&fileText(dest/"anterior.txt")=="preservado","Destino anterior alterado ou erro oculto.");
}},
{"T24 falha de compilacao permite corrigir origem sem trocar projeto durante job", [&] {
    const auto p=engine::createProject(folder/"DistributionFailure","Falha");
    EditorApp current(p.file,folder/"dist-failure/layout.json");frame(current);current.exportPopup_=true;frame(current);
    current.buildSourceInput_.fill(0);std::strncpy(current.buildSourceInput_.data(),folder.u8string().c_str(),current.buildSourceInput_.size()-1);
    distributionButton(current,0);finishDistribution(current);
    const auto state=current.distribution_.snapshot();
    require(state.state==BuildState::Failed&&!state.error.empty()&&current.project_->file==p.file&&!current.simulation_.active(),"Falha nao diagnosticada.");
    current.beginDistribution();require(loadBuildSettings(p.file).engineRoot==folder,"Configuracao perdida apos falha.");
}},
{"T24 conflito de salvamento aparece no painel antes de compilar", [&] {
    const auto p=engine::createProject(folder/"DistributionConflict","Conflito");
    EditorApp current(p.file,folder/"dist-conflict/layout.json");frame(current);current.exportPopup_=true;frame(current);
    auto external=p;external.title="Alterado fora";external.save();
    distributionButton(current,0);
    require(current.distribution_.snapshot().state==BuildState::Idle && current.buildConfigError_.find("Conflito")!=std::string::npos
        && engine::ProjectDocument::load(p.file).title=="Alterado fora","Conflito oculto ou manifesto externo sobrescrito.");
}},
{"T24 fechar durante compilacao cancela sem trocar projeto nem iniciar teste", [&] {
    const auto p=engine::createProject(folder/"DistributionClose","Fechar em compilacao");
    const auto source=folder/"CloseEngine";fs::create_directories(source/"src/game");
    std::ofstream(source/"CMakeLists.txt")<<"fixture";std::ofstream(source/"src/game/RuntimeMain.cpp")<<"fixture";
    const auto helper=engine::applicationDirectory()/"build_process_fixture.exe";
    for(const auto *file:{".tools/cmake-fixture/bin/cmake.exe",".tools/ninja/ninja.exe",".tools/llvm-mingw-fixture/bin/clang++.exe"}) {
        const auto target=source/file;fs::create_directories(target.parent_path());fs::copy_file(helper,target);
    }
    std::ofstream(source/"fixture.json")<<nlohmann::json({{"runtime",(engine::applicationDirectory()/"bin/game_runtime.exe").generic_u8string()},{"delay",5000}}).dump();
    EditorApp current(p.file,folder/"dist-close/layout.json");frame(current);current.exportPopup_=true;frame(current);
    std::strncpy(current.buildSourceInput_.data(),source.u8string().c_str(),current.buildSourceInput_.size()-1);
    distributionButton(current,0);require(current.distribution_.running(),"Compilacao lenta nao iniciou.");
    current.request(EditorApp::Action::OpenProject);current.play();
    require(current.project_->file==p.file&&!current.simulation_.active(),"Troca de projeto/teste permitida durante compilacao.");
    current.requestClose();finishDistribution(current);
    require(current.quitting()&&current.distribution_.snapshot().state==BuildState::Cancelled
        &&!fs::exists(p.file.parent_path()/".engine/compiled-runtime.json"),"Fechar deixou compilacao ativa ou publicou cancelamento.");
}},
{"T24 compilacao real pelo painel com CMake Ninja e clang", [&] {
    const auto p=engine::createProject(folder/"DistributionReal","Compilado no editor");
    const auto source=fs::path(__FILE__).parent_path().parent_path();
    EditorApp current(p.file,folder/"dist-real/layout.json");frame(current);current.exportPopup_=true;frame(current);
    std::strncpy(current.buildSourceInput_.data(),source.u8string().c_str(),current.buildSourceInput_.size()-1);
    const auto sourceFile=source/"src/game/RuntimeMain.cpp";const auto previous=fs::last_write_time(sourceFile);
    struct RestoreTime { fs::path file; fs::file_time_type value; ~RestoreTime(){std::error_code e;fs::last_write_time(file,value,e);} } restore{sourceFile,previous};
    fs::last_write_time(sourceFile,fs::file_time_type::clock::now());
    const auto dest=qa.empty()?folder/"DistributionRealOutput":qa/"t24-real-package";destinations.push_back(dest);
    distributionButton(current,1);finishDistribution(current);
    const auto state=current.distribution_.snapshot();require(state.state==BuildState::Succeeded,state.error.c_str());
    require(state.log.find("RuntimeMain.cpp")!=std::string::npos&&fs::exists(dest/"Jogar.exe")&&lastBuiltRuntime(p.file)==state.runtime,"Compilador real nao recompilou codigo e publicou runtime.");
    if(!qa.empty()) { for(int i=0;i<4;++i)frame(current);TakeScreenshot((qa/"t24-compilacao-real.png").u8string().c_str()); }
}},
