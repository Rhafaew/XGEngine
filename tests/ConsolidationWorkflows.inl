{"Consolidacao foco pausa preservando inventario viagem e autoria",
 [&] {
   auto f = makePickupFixture(folder / "ConsolidationFocus");
   EditorApp current(f.project.file,
                     folder / "consolidation-focus/layout.json");
   frame(current);
   const auto before = current.document_.serialize(current.path_);
   current.play();
   require(current.simulation_.active(), "Teste nao iniciou.");
   current.simulation_.session.update(.01f, {}, {}, 0, false, true);
   require(current.simulation_.session.inventory().usedSlots() == 1,
           "Fixture nao coletou.");
   const auto position = current.simulation_.session.position();
   const auto time = current.simulation_.session.elapsed();
   current.playFocus(false);
   require(current.simulation_.active() && current.simulation_.progress.visible() &&
               current.simulation_.session.inventory().usedSlots() == 1 &&
               current.simulation_.session.elapsed() == time,
           "Perder foco descartou estado.");
   current.playFocus(true);
   require(current.simulation_.progress.visible(), "Retomou automaticamente ao voltar.");
   pressKey(current, ImGuiKey_Escape);
   require(current.simulation_.active() && !current.simulation_.progress.visible() &&
               Vector3Distance(position, current.simulation_.session.position()) < .001f,
           "Continuar alterou posicao.");
   current.stop();
   require(current.document_.serialize(current.path_) == before &&
               !current.simulation_.session.physics(),
           "Parar alterou autoria.");
 }},
    {"Consolidacao Salvar como copia personagem textura e audio de cena avulsa",
     [&] {
       const auto assets =
           fs::path(__FILE__).parent_path().parent_path() / "assets";
       const auto p =
           engine::createProject(folder / "ConsolidationCopyOrigin", "Copy");
       auto scene = engine::SceneDocument::load(p.startScene);
       const auto glb = assets / "character/editable-mannequin.character.glb";
       scene.character =
           engine::defaultCharacterSettings(glb, engine::inspectCharacter(glb));
       scene.audio.emplace();
       scene.audio->cues[0].file = folder / "consolidation-step.wav";
       writeAudioFixture(scene.audio->cues[0].file);
       engine::SceneMaterial m;
       m.id = "cloth";
       m.name = m.id;
       m.values.texture = assets / "character/canvas.png";
       scene.materials.push_back(m);
       scene.objects.front().materials.push_back({0, m.id, {}});
       const auto file = folder / "ConsolidationStandalone/Original.scene.json";
       engine::savePortableScene(scene, file);
       EditorApp current(file, folder / "consolidation-copy/layout.json");
       frame(current);
       const auto copy =
           folder / "ConsolidationStandaloneCopy/Copia.scene.json";
       destinations.push_back(copy);
       require(current.save(true), "Salvar como falhou.");
       const auto saved = engine::SceneDocument::load(copy);
       require(saved.character && saved.audio && saved.materials.size() == 1,
               "Copia perdeu componentes.");
       for (const auto &r : engine::sceneResources(saved))
         require(engine::pathInside(r.file, copy.parent_path()),
                 "Salvar como depende de pasta anterior.");
       const auto original = engine::SceneDocument::load(file);
       for (const auto &r : engine::sceneResources(original))
         fs::remove(r.file);
       current.play();
       require(current.simulation_.active(), "Copia nao iniciou sem origem.");
       current.stop();
     }},
    {"Consolidacao demonstracao integrada testa viagem save load e pacote",
     [&] {
       const auto source = fs::path(__FILE__).parent_path().parent_path() /
                           "assets/engine-demo";
       const auto own = folder / "ConsolidationIntegrated";
       fs::copy(source, own, fs::copy_options::recursive);
       EditorApp current(own / "Projeto.engine.json",
                         folder / "consolidation-integrated/layout.json");
       frame(current);
       const auto before = fileText(current.path_);
       current.play();
       require(current.simulation_.active() && current.document_.character &&
                   current.simulation_.session.audioVoices() == 2,
               "Demo integrada incompleta.");
       current.simulation_.progress.save(current.simulation_.session, current.simulation_.travel);
       const auto id = current.simulation_.progress.currentId();
       engine::BehaviorAction action;
       bool found = false;
       for (const auto &o : current.document_.objects)
         if (o.behavior)
           for (const auto &r : o.behavior->rules)
             for (const auto &a : r.actions)
               if (a.type == engine::BehaviorActionType::ChangeScene) {
                 action = a;
                 found = true;
               }
       require(found && current.simulation_.travel.go(current.simulation_.session, action) &&
                   current.simulation_.session.renderDocument().name == "Floresta",
               "Demo nao viajou.");
       for (int n = 0; n < 60; ++n)
         current.simulation_.session.update(1.f / 60, {});
       current.simulation_.progress.save(current.simulation_.session, current.simulation_.travel, true);
       current.simulation_.progress.load(id, current.simulation_.session, current.simulation_.travel);
       require(current.simulation_.session.renderDocument().name == "Praia" &&
                   current.simulation_.progress.entries().size() == 2,
               "Demo nao restaurou area e slots.");
       for (int n = 0; n < 4; ++n)
         frame(current);
       if (!qa.empty())
         TakeScreenshot(
             (qa / "consolidacao-editor-demo.png").u8string().c_str());
       current.stop();
       require(fileText(current.path_) == before,
               "Teste da demo mudou autoria.");
       const auto output = qa.empty() ? folder / "IntegratedPackage"
                                      : qa / "integrated-package";
       engine::validateProjectRendering(*current.project_);
       engine::exportProject(*current.project_,
                             fs::path(GetApplicationDirectory()) /
                                 "bin/game_runtime.exe",
                             output);
       const auto packaged =
           engine::ProjectDocument::load(output / "game.json");
       const auto initial = engine::SceneDocument::load(packaged.startScene);
       require(initial.character && initial.audio && initial.water &&
                   initial.terrain && initial.interface,
               "Pacote integrado perdeu componentes.");
       engine::validateRuntimeContract(output / "Jogar.exe");
     }},
{"Consolidacao inicio abre demonstracao integrada pelo botao",[&]{
  EditorApp start({},folder/"consolidation-home/layout.json");frame(start);if(!qa.empty())TakeScreenshot((qa/"consolidacao-inicio.png").u8string().c_str());homeAction(start,3);require(start.project_&&start.project_->projectId=="demo-engine-pre-e-20261119"&&start.document_.character&&!start.home_,"Botao integrado nao abriu projeto completo.");
}},
