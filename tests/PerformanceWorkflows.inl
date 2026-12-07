{"T25 F7 abre inspecao e controles pausam limpam retomam sem editar cena", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"PerformanceCapture","Inspecao");
    EditorApp current(p.file,folder/"perf-capture/layout.json");frame(current);
    const auto before=current.document_.serialize(current.path_);
    const auto view=current.geometry_.viewport;
    frame(current,{view.x+view.width*.5f,view.y+view.height*.5f});
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F7,true);frame(current,{view.x+view.width*.5f,view.y+view.height*.5f});
    ImGui::GetIO().AddKeyEvent(ImGuiKey_F7,false);frame(current);
    require(current.performanceOpen_,"Atalho F7 nao abriu inspecao.");
    performanceControl(current,0);require(current.frameHistory_.paused,"Checkbox nao pausou captura.");
    const auto count=current.frameHistory_.summary().count;frame(current);require(current.frameHistory_.summary().count==count,"Captura pausada mudou.");
    performanceControl(current,1);require(current.frameHistory_.samples().empty(),"Botao nao limpou amostras.");
    performanceControl(current,0);require(!current.frameHistory_.paused&&current.frameHistory_.summary().count>0,"Retomada nao registrou quadros.");
    require(current.document_.serialize(current.path_)==before&&!current.dirty_,"Inspecao alterou autoria.");
}},
{"T25 CSV pelo botao respeita cancelamento erro de escrita e caminho Unicode", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"PerformanceCsv","CSV");
    EditorApp current(p.file,folder/"perf-csv/layout.json");frame(current);current.performanceOpen_=true;frame(current);
    const auto file=folder/fs::u8path("medição-探索.csv");destinations.push_back(file);performanceControl(current,2);
    require(chooserKinds.back()==FileKind::PerformanceCsv&&fileText(file).find("draw_submission_cpu_ms")!=std::string::npos,"Botao nao gerou CSV correto.");
    destinations.push_back({});performanceControl(current,2);require(current.performanceError_.empty(),"Cancelar gerou erro.");
    destinations.push_back(folder/"missing/performance.csv");performanceControl(current,2);require(!current.performanceError_.empty(),"Falha de escrita oculta.");
}},
{"T25 abas inspecionam recursos e colisoes no editor e no teste sem alterar autoria", [&] {
    if(!ImGui::GetCurrentContext()->OpenPopupStack.empty())ImGui::ClosePopupToLevel(0,true);ImGui::ClearActiveID();
    const auto p=engine::createProject(folder/"PerformanceTabs","Recursos");
    EditorApp current(p.file,folder/"perf-tabs/layout.json");frame(current);current.performanceOpen_=true;frame(current);
    const auto before=current.document_.serialize(current.path_);const auto baseline=engine::SceneRenderer::liveResources();
    performanceTab(current,1);require(current.renderer_.resourceInfo().size()>0,"Lista de recursos vazia.");
    if(!qa.empty())TakeScreenshot((qa/"t25-recursos.png").u8string().c_str());
    performanceTab(current,2);
    auto *w=ImGui::FindWindowByName("Desempenho e inspecao");auto *bar=ImGui::GetCurrentContext()->TabBars.GetByKey(w->GetID("Diagnosticos"));
    click(current,{w->DC.CursorStartPos.x+ImGui::GetFrameHeight()*.5f,bar->BarRect.Max.y+ImGui::GetStyle().ItemSpacing.y+ImGui::GetFrameHeight()*.5f});
    require(current.inspectionCollisions_,"Checkbox de colisoes nao respondeu.");
    current.play();frame(current);require(current.simulation_.active()&&current.simulation_.session.physics(),"Teste nao iniciou com inspecao aberta.");
    current.simulation_.session.togglePhysicsDebug();frame(current);current.stop();frame(current);
    const auto after=engine::SceneRenderer::liveResources();
    require(after.models==baseline.models&&after.textures==baseline.textures&&current.document_.serialize(current.path_)==before,"Teste reteve renderizador ou alterou autoria.");
    performanceTab(current,0);if(!qa.empty())TakeScreenshot((qa/"t25-quadros.png").u8string().c_str());
}},

{"F2-T09 oficina compara materiais no painel sem alterar a cena", [&] {
    const auto demo=fs::path(__FILE__).parent_path().parent_path()/"assets/material-demo/Projeto.engine.json";
    EditorApp current(demo,folder/"compare-layout/layout.json");
    frame(current);
    const auto before=current.document_.serialize(current.path_);
    current.performanceOpen_=true;
    frame(current);
    performanceTab(current,3);
    frame(current);
    auto *window=ImGui::FindWindowByName("Desempenho e inspecao");
    click(current,{window->DC.CursorStartPos.x+55,window->DC.CursorMaxPos.y-ImGui::GetFrameHeight()*.5f});
    require(current.comparison_!=nullptr,"Botao de comparacao nao gerou capturas.");
    require(!current.dirty_ && current.document_.serialize(current.path_)==before,"Comparacao alterou a cena.");
}},
