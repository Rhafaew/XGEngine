#include "engine/NativeFiles.hpp"
#include "engine/DocumentJson.hpp"
#include "engine/RuntimeContract.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneGame.hpp"
#include "raymath.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
using Json = nlohmann::json;
namespace {
void check(bool ok,const char *message) { if(!ok)throw std::runtime_error(message); }
void draw(game::SceneGame &g) { BeginDrawing();g.draw();EndDrawing(); }
void tick(game::SceneGame &g,int frames=1) {
  for(int n=0;n<frames;++n){g.update(1.f/60);draw(g);}
}
void arrive(game::SceneGame &game, const std::string &name) {
  const auto deadline = GetTime() + 10;
  while (game.session().renderDocument().name != name && GetTime() < deadline) tick(game);
  check(game.session().renderDocument().name == name, "Tempo esgotado na viagem.");
}
void key(game::SceneGame &g,int code) {
  PlayAutomationEvent({0,2,{code,0,0,0}});tick(g);
  PlayAutomationEvent({0,1,{code,0,0,0}});tick(g);
}
void menu(game::SceneGame &g,int index) {
  if(!g.progress().visible())key(g,KEY_ESCAPE);
  check(g.progress().visible(),"Menu nao abriu.");
  for(int n=0;n<index;++n)key(g,KEY_DOWN);
  key(g,KEY_ENTER);
}
void checkResources(const game::SceneGame &g) {
  const auto &d=g.session().renderDocument();
  check(d.character&&d.terrain&&d.water&&d.audio&&d.interface&&d.lighting&&
        !d.materials.empty(),"Pacote perdeu componente integrado.");
  check(d.audio->groups == engine::AudioGroupVolumes{.5f,.75f,.625f} &&
        d.interface->hud.at(2).anchor == engine::UiAnchor::BottomRight &&
        engine::resolveHudText(d.interface->hud.at(2).text,g.session().hudData(),g.session().controls).find("F Interagir") != std::string::npos,
        "Mixagem ou HUD divergente no pacote.");
  check(g.session().audioError().empty(),"Banco de audio falhou.");
}
Json evidence(const game::SceneGame &g) {
  const auto &s=g.session();const auto p=s.progress();
  const auto body=s.physics()->bodyState("integration-body");
  check(bool(body),"Corpo fisico ausente.");
  return {{"slot",g.progress().currentId()},{"scene",s.renderDocument().name},
    {"position",{s.position().x,s.position().y,s.position().z}},
    {"camera",p.camera.thirdPerson},{"volume",s.audioVolume()},
    {"body_y",body->position.y},{"inventory",s.inventory().usedSlots()}};
}
}
int main(int argc,char **argv) {
  auto args=engine::applicationArguments(argc,argv);
  if(args.size()!=5){std::cerr<<"Use write/read/reject package saves evidence.json ou blender base.blender.json updated.blender.json output.scene.json\n";return 2;}
  bool opened=false;
  try {
    const auto phase=args[1];const auto input=fs::absolute(fs::u8path(args[2]));
    const auto second=fs::absolute(fs::u8path(args[3])), proof=fs::absolute(fs::u8path(args[4]));
    if (phase=="blender") {
      auto base=engine::SceneDocument::load(input);
      auto &item=base.objects.at(0);
      item.name="Nome local"; item.nameOverride=true;
      base.source=second;
      const auto incoming=engine::SceneDocument::load(base.source);
      auto merged=base.reimport(incoming);
      merged.save(proof);
      auto reopened=engine::SceneDocument::load(proof);
      const engine::SceneGraph graph(reopened);
      const auto &updated=reopened.objects.at(graph.index(item.id));
      check(reopened.objects.size()==incoming.objects.size() && updated.name=="Nome local" && updated.id==item.id &&
            updated.position.x==3 && reopened.asset(updated.asset)->file!=base.asset(item.asset)->file,
            "Reimportacao Blender perdeu identidade, geometria, transformacao ou ajuste local.");
      for (const auto &sourceObject : incoming.objects) {
        if (sourceObject.id==item.id) continue;
        const auto &copy=reopened.objects.at(graph.index(sourceObject.id));
        check(copy.name==sourceObject.name && copy.asset==sourceObject.asset &&
              Vector3Distance(copy.position,sourceObject.position)<.0001f,
              "Duplicata perdeu identidade, malha ou posicao.");
      }
      SetConfigFlags(FLAG_WINDOW_HIDDEN);InitWindow(128,128,"Blender reimport");opened=true;
      {engine::SceneRenderer renderer;renderer.load(reopened);
       check(renderer.resourceStats().models==incoming.assets.size(),"GLBs da origem e da duplicata nao carregaram.");}
      CloseWindow();std::cout<<"BLENDER_REIMPORT_OK\n";return 0;
    }
    const auto &root=input, &saves=second;
    check(phase=="write"||phase=="read"||phase=="reject","Fase desconhecida.");
    engine::validateRuntimeContract(root/"Jogar.exe");
    const auto project=engine::ProjectDocument::load(root/"game.json");
    SetConfigFlags(FLAG_WINDOW_HIDDEN);InitWindow(1100,700,"T27 integrated runtime core");opened=true;
    check(IsWindowReady(),"Janela de validacao indisponivel.");SetExitKey(KEY_NULL);
    {
      game::SceneGame game(project.startScene,true,root,&project,saves);draw(game);
      checkResources(game);
      if(phase=="write") {
        key(game,KEY_ENTER);check(!game.progress().visible(),"Continuar nao saiu do menu inicial (foco da janela).");tick(game,90);
        key(game,KEY_C); // First person aims at the door, third person at the key beside it.
        key(game,KEY_F);tick(game,30);
        check(game.session().renderDocument().name=="Praia" && !game.session().behaviors().state("praia-portal")
              && game.session().inventory().usedSlots()==0,"Porta permitiu interacao sem chave.");
        key(game,KEY_C);
        key(game,KEY_E);check(game.session().inventory().usedSlots()==0,"Tecla antiga ainda coleta.");
        key(game,KEY_F);
        check(game.session().inventory().hasDefinition("chave_porto"),"Coleta da chave falhou.");
        key(game,KEY_TAB);key(game,KEY_ENTER);key(game,KEY_RIGHT);key(game,KEY_DOWN);key(game,KEY_ENTER);
        check(game.session().inventory().slot(5).has_value()&&!game.session().inventory().slot(0),"Bolsa nao moveu item.");
        key(game,KEY_ESCAPE);menu(game,2);
        const auto first=game.progress().currentId();check(!first.empty(),"Primeiro slot nao foi salvo.");
        key(game,KEY_ESCAPE);key(game,KEY_F);arrive(game,"Floresta");tick(game,90);
        check(game.session().renderDocument().name=="Floresta","Portal nao chegou a segunda area.");
        key(game,KEY_F);check(game.session().inventory().usedSlots()==2,"Segunda coleta falhou.");
        key(game,KEY_C);key(game,KEY_ESCAPE);key(game,KEY_MINUS);key(game,KEY_ESCAPE);menu(game,3);
        check(game.progress().currentId()!=first&&game.progress().entries().size()==2,"Salvar copia substituiu primeiro slot.");
        auto data=evidence(game);data["first"]=first;data["project_id"]=project.identity();
        engine::atomicWriteText(proof,data.dump(2),1024*1024);
        std::cout<<"[OK] T27 gravacao: recursos, duas areas, bolsa, camera, volume e duas partidas\n";
      } else {
        const auto expected=engine::readDocumentJson(proof,1024*1024);
        menu(game,4);check(game.progress().page()==game::SceneProgress::Page::Load,"Lista nao abriu.");
        // Find the saved target in the actual menu order (timestamps may tie).
        const auto &entries=game.progress().entries();std::size_t selected=entries.size();
        for(std::size_t n=0;n<entries.size();++n)if(entries[n].id==expected.at("slot").get<std::string>())selected=n;
        check(selected<entries.size(),"Partida da outra execucao nao foi listada.");
        for(std::size_t n=0;n<selected;++n)key(game,KEY_DOWN);
        if(phase=="reject") {
          key(game,KEY_ENTER);
          check(game.progress().visible()&&!game.progress().message().empty()&&
                game.session().renderDocument().name=="Praia"&&game.session().inventory().usedSlots()==0,
                "Partida corrompida alterou a sessao ou erro foi ocultado.");
          check(game.progress().entries().size()==2,"Erro eliminou outra partida.");
          std::cout<<"[OK] T27 corrupcao isolada: diagnostico e sessao original preservados\n";
        } else {
          key(game,KEY_ENTER);check(!game.progress().visible(),"Carregamento falhou.");
          const auto actual=evidence(game);const auto &s=game.session();
          check(actual.at("scene")==expected.at("scene")&&actual.at("inventory")==2&&
                actual.at("camera")==expected.at("camera")&&actual.at("volume")==expected.at("volume"),
                "Reabertura perdeu area, inventario, camera ou volume.");
          const auto p=expected.at("position");
          check(Vector3Distance(s.position(),{p[0],p[1],p[2]})<.04f&&
                std::abs(actual.at("body_y").get<float>()-expected.at("body_y").get<float>())<.04f,
                "Reabertura perdeu posicao do jogador ou corpo.");
          check(s.inventory().hasDefinition("chave_porto") && s.inventory().slot(5)&&s.inventory().slot(0)&&s.inventory().slot(5)->origin!=s.inventory().slot(0)->origin,
                "Itens com mesmo ID entre cenas foram fundidos.");
          if(game.session().cameraState().thirdPerson)key(game,KEY_C);
          tick(game,30); // Arrival protection intentionally rejects immediate portal reuse.
          key(game,KEY_F);arrive(game,"Praia");
          check(game.session().renderDocument().name=="Praia"&&game.session().inventory().usedSlots()==2&&
                game.session().behaviors().state("praia-portal"),"Voltar perdeu visita/comportamento.");
          const auto &d=game.session().renderDocument();
          check(d.objects.at(engine::SceneGraph(d).index("lamp")).pointLight->enabled,
                "Luz acionada na primeira visita nao foi preservada.");
          key(game,KEY_F);check(game.session().inventory().usedSlots()==2,"Coleta foi duplicada apos carregar/voltar.");
          menu(game,4);key(game,KEY_DELETE);key(game,KEY_ENTER);
          check(game.progress().entries().size()==2,"Cancelar exclusao removeu partida.");
          key(game,KEY_DELETE);key(game,KEY_DOWN);key(game,KEY_ENTER);
          check(game.progress().entries().size()==1,"Exclusao nao foi isolada.");
          std::cout<<"[OK] T27 retomada entre processos: posicao, corpo, bolsa, visitas, luz e exclusao\n";
        }
      }
    }
    CloseWindow();return 0;
  } catch(const std::exception &e) {
    std::cerr<<"T27: "<<e.what()<<'\n';if(opened)CloseWindow();return 1;
  }
}
