#include "RuntimeFixture.hpp"
#include "CollectibleFixture.hpp"
#include "editor/EditorLayout.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/GameInterfaceJson.hpp"
#include "game/SceneProgress.hpp"
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *m) {
  if (!ok)
    throw std::runtime_error(m);
}
template <class F> bool fails(F fn) {
  try {
    fn();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
void write(const fs::path &p, const std::string &s) { std::ofstream(p) << s; }
} // namespace
int main() {
  const auto root = fs::temp_directory_path() /
                    fs::u8path("engine-interface-" + newSceneId());
  fs::create_directory(root);
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"cena v19 conserva telas autorais e layouts de interface",
       [&] {
         auto f = makePickupFixture(root / "format");
         auto &d = f.a;
         d.interface = GameInterface{};
         d.interface->scale = 1.3f;
         d.interface->menuTitle = "Pausa de exploração";
         std::swap(d.interface->menu[0], d.interface->menu[2]);
         d.interface->menuLayout.actions.offset={44,118};
         d.interface->menuLayout.actionGap=11;
         d.interface->inventoryLayout.grid.size={320,304};
         d.interface->inventoryLayout.slotGap=10;
         UiCanvasScreen authored;authored.id="tela-principal";authored.name="Tela própria";authored.trigger=UiScreenTrigger::Pause;
         UiCanvasElement button;button.id="botao-continuar";button.name="Continuar";button.text="Voltar ao jogo";button.action=UiAction::CloseScreen;
         authored.elements.push_back(button);d.interface->screens.push_back(authored);
         d.interface->hud.push_back({"painel",
                                     "",
                                     HudKind::Panel,
                                     UiAnchor::BottomRight,
                                     {-20, -20},
                                     {160, 60},
                                     16,
                                     {12, 80, 150, 220},
                                     false});
         d.save(f.beach);
         const auto loaded = SceneDocument::load(f.beach);
         require(nlohmann::json::parse(d.serialize(f.beach))["version"] == 19 &&
                     interfaceJson(*loaded.interface) ==
                         interfaceJson(*d.interface),
                 "Perdeu tela autoral, acao ou formato v19.");
       }},
      {"widgets ancorados calculam posicao e rejeitam dimensoes invalidas",[] {
        UiWidgetLayout w{UiAnchor::BottomRight,{-12,-8},{80,30}};
        const auto r=uiWidgetBounds(w,{400,240});
        require(r.x==308&&r.y==202&&r.width==80&&r.height==30,"Ancora inferior direita incorreta.");
        auto ui=GameInterface{};ui.inventoryLayout.slotGap=100;
        require(fails([&]{validateInterface(ui);}),"Aceitou espacamento impossivel.");
      }},
      {"telas autorais validam IDs e destinos das acoes",[] {
        UiCanvasScreen one;one.id="pausa";one.elements.push_back(UiCanvasElement{});one.elements.back().id="abrir";one.elements.back().name="Abrir";one.elements.back().action=UiAction::OpenScreen;one.elements.back().target="ausente";
        require(fails([&]{validateUiCanvas({one});}),"Aceitou destino de navegacao inexistente.");
        UiCanvasScreen two;two.id="opcoes";one.elements.back().target="opcoes";
        validateUiCanvas({one,two});two.id="pausa";
        require(fails([&]{validateUiCanvas({one,two});}),"Aceitou IDs de tela duplicados.");
      }},
      {"recuperacao conserva interface sem substituir a cena salva",[&]{
        auto f=makePickupFixture(root/"recovery");f.a.interface=GameInterface{};f.a.interface->menuTitle="Edicao recuperada";
        editor::RecoveryStore store(root/"Recovery");store.write({f.a,f.beach,f.project,false,0,{},{}});
        const auto restored=store.read();require(restored.scene.interface&&restored.scene.interface->menuTitle=="Edicao recuperada"&&!SceneDocument::load(f.beach).interface,"Recuperacao perdeu UI ou alterou original.");
      }},
      {"cena anterior continua sem configuracao artificial",
       [&] {
         auto f = makePickupFixture(root / "legacy");
         const auto d = SceneDocument::load(f.beach);
         require(!d.interface && nlohmann::json::parse(
                                     d.serialize(f.beach))["version"] == 15,
                 "Mudou cena anterior ao abrir.");
         validateInterface(defaultInterface());
       }},
      {"versao anterior com interface e versao futura sao rejeitadas",
       [&] {
         auto f = makePickupFixture(root / "version");
         auto j = nlohmann::json::parse(f.a.serialize(f.beach));
         j["interface"] = interfaceJson({});
         j["version"] = 15;
         write(f.beach, j.dump());
         require(fails([&] { SceneDocument::load(f.beach); }),
                 "Aceitou interface na v15.");
         j["version"] = 20;
         write(f.beach, j.dump());
         require(fails([&] { SceneDocument::load(f.beach); }),
                 "Aceitou versao futura.");
       }},
      {"interface v16 sem layouts novos recebe configuracao padrao",[] {
        auto old=interfaceJson(GameInterface{});old.erase("menu_layout");old.erase("inventory_layout");
        const auto loaded=readInterface(old);const GameInterface expected{};
        require(loaded.menuLayout.panel.size.x==expected.menuLayout.panel.size.x&&
                loaded.menuLayout.actions.offset.y==expected.menuLayout.actions.offset.y&&
                loaded.inventoryLayout.grid.size.x==expected.inventoryLayout.grid.size.x&&
                loaded.inventoryLayout.slotGap==expected.inventoryLayout.slotGap,
                "Leitura v16 nao preencheu layouts padrao.");
      }},
      {"vinculos refletem dados sem impor metas",
       [] {
         const HudData d{"Praia", "Primeira pessoa", "Agua rasa", 3, 16, 45};
         require(resolveHudText("{scene} | {used}/{capacity} | {free} | "
                                "{volume}% | {camera} | {water}",
                                d, GameControls{}) ==
                     "Praia | 3/16 | 13 | 45% | Primeira pessoa | Agua rasa",
                 "Vinculos incorretos.");
         require(resolveHudText("Sem objetivo", d, GameControls{}) ==
                     "Sem objetivo",
                 "Texto simples alterado.");
       }},
      {"campos nao interpretam recursivamente dados vinculados",
       [] {
         require(resolveHudText("{scene}", {"{volume}", "", "", 0, 16, 70},
                         GameControls{}) ==
                     "{volume}",
                 "Interpretou conteudo como comando.");
       }},
      {"vinculos de tecla seguem os controles do projeto",
       [] {
         const HudData d{"Praia", "", "", 0, 16, 70};
         require(resolveHudText("[{key:interact}] Coletar", d,
                                GameControls{}) == "[E] Coletar",
                 "Tecla padrao de interacao incorreta.");
         GameControls custom;
         custom.keys[static_cast<std::size_t>(Action::Interact)] = KEY_F;
         require(resolveHudText("[{key:interact}] Coletar", d, custom) ==
                     "[F] Coletar",
                 "Tecla remapeada nao apareceu no texto.");
         require(resolveHudText("{key:jump} {key:sprint}", d, custom) ==
                     "Espaco Shift esquerdo",
                 "Rotulos de acoes compostas incorretos.");
         require(fails([&] { validateHudText("{key:teleport}"); }),
                 "Aceitou acao de tecla desconhecida.");
         require(fails([&] { validateHudText("{key:}"); }),
                 "Aceitou acao de tecla vazia.");
       }},
      {"tokens desconhecidos incompletos e controles sao recusados",
       [] {
         for (const auto &s :
              {"{goal}", "{scene", "scene}", "{{scene}}", "linha\nextra"})
           require(fails([&] { validateHudText(s); }),
                   "Aceitou token ou controle invalido.");
       }},
      {"escala nao finita ou fora da faixa e rejeitada",
       [] {
         for (float v :
              {0.f, .74f, 1.51f, std::numeric_limits<float>::infinity(),
               std::numeric_limits<float>::quiet_NaN()}) {
           GameInterface ui;
           ui.scale = v;
           require(fails([&] { validateInterface(ui); }),
                   "Aceitou escala invalida.");
         }
       }},
      {"menu preserva as seis acoes obrigatorias e rotulos validos",
       [] {
         GameInterface ui;
         ui.menu[1].action = ui.menu[0].action;
         require(fails([&] { validateInterface(ui); }),
                 "Aceitou acao duplicada.");
         ui = {};
         ui.menu[1].action = MenuAction(99);
         require(fails([&] { validateInterface(ui); }),
                 "Aceitou acao desconhecida.");
         ui = {};
         ui.menu[1].label = "";
         require(fails([&] { validateInterface(ui); }), "Aceitou botao vazio.");
       }},
      {"limites de HUD e identificadores impedem dados ambiguos",
       [] {
         GameInterface ui;
         HudElement validHud; validHud.id="hud"; ui.hud.resize(33, validHud);
         require(fails([&] { validateInterface(ui); }),
                 "Aceitou 33 elementos.");
         ui = {};
         ui.hud.resize(2);
         ui.hud[0].id="hud-a"; ui.hud[1].id="hud-b";
         ui.hud[1].id = ui.hud[0].id;
         require(fails([&] { validateInterface(ui); }),
                 "Aceitou IDs repetidos.");
         ui = {};
         ui.hud.emplace_back();
         ui.hud[0].id="hud";
         ui.hud[0].text = std::string(257, 'a');
         require(fails([&] { validateInterface(ui); }), "Aceitou texto longo.");
       }},
      {"dimensoes posicao fonte e ancora invalidas sao recusadas",
       [] {
         for (int type = 0; type < 5; ++type) {
           GameInterface ui;
           ui.hud.emplace_back();
           ui.hud[0].id="hud";
           auto &h = ui.hud[0];
           if (type == 0)
             h.offset.x = NAN;
           if (type == 1)
             h.size.y = -1;
           if (type == 2)
             h.fontSize = 3;
           if (type == 3)
             h.anchor = UiAnchor(9);
           if (type == 4)
             h.kind = HudKind(-1);
           require(fails([&] { validateInterface(ui); }),
                   "Aceitou geometria de HUD invalida.");
         }
       }},
      {"cores e enumeracoes JSON nao sao truncadas silenciosamente",
       [] {
         auto j = interfaceJson({});
         j["accent"][0] = 256;
         require(fails([&] { readInterface(j); }), "Aceitou canal 256.");
         j = interfaceJson({});
         j["menu"][0]["action"] = .7;
         require(fails([&] { readInterface(j); }), "Aceitou acao fracionaria.");
         j = interfaceJson({});
         j["menu_layout"]["panel"]["anchor"] = -256;
         require(fails([&] { readInterface(j); }), "Aceitou ancora invalida.");
       }},
      {"HUD ancora e limita todos os elementos em varias resolucoes",
       [] {
         for (const auto size : {Vector2{1920, 1080}, Vector2{1280, 720},
                                 Vector2{640, 360}, Vector2{320, 240}})
           for (int a = 0; a < 9; ++a) {
             HudElement h;
             h.anchor = UiAnchor(a);
             h.offset = {-1800, 1800};
             h.size = {1600, 800};
             const auto r =
                 hudBounds(h, size, interfaceScale(size, {960, 600}, 1.5f));
             require(r.x >= 0 && r.y >= 0 && r.x + r.width <= size.x &&
                         r.y + r.height <= size.y && r.width > 0 &&
                         r.height >= 12,
                     "HUD saiu da visao.");
           }
       }},
      {"escala de menu cabe no viewport e respeita preferencia",
       [] {
         for (const auto size :
              {Vector2{1920, 1080}, Vector2{1100, 700}, Vector2{480, 320}}) {
           const auto s = interfaceScale(size, {700, 600}, 1.5f);
           require(s <= 1.5f && 700 * s <= size.x + .01f &&
                       600 * s <= size.y + .01f,
                   "Menu nao cabe na visao.");
         }
         require(interfaceScale({1920, 1080}, {700, 600}, .75f) == .75f,
                 "Ignorou preferencia.");
       }},
      {"inventario teclado move troca e respeita bordas",
       [] {
         game::Inventory inv(16);
         inv.add({"Pedra", WHITE, ItemKind::Ore, "a", "scene"});
         inv.add({"Planta", GREEN, ItemKind::Herb, "b", "scene"});
         game::InventoryView view;
         view.key(0, 0, true, inv);
         view.key(1, 0, false, inv);
         view.key(0, 0, true, inv);
         require(inv.slot(0)->id == "b" && inv.slot(1)->id == "a",
                 "Enter nao trocou itens.");
         view.key(0, 0, true, inv);
         view.key(0, 1, false, inv);
         view.key(0, 0, true, inv);
         require(!inv.slot(1) && inv.slot(5)->id == "a",
                 "Nao moveu para vazio.");
         for (int n = 0; n < 10; ++n)
           view.key(1, 1, false, inv);
         require(view.selectedSlot() == 15, "Saiu da grade.");
         view.reset();
         require(view.selectedSlot() == -1 && view.movingSlot() == -1,
                 "Reset reteve gesto.");
       }},
      {"inventario mouse usa a mesma escala configurada",
       [] {
         game::Inventory inv(16);
         inv.add({"A", WHITE, ItemKind::Ore, "a", "scene"});
         game::InventoryView view;
         GameInterface ui;
         ui.scale = 1.25f;
         const Vector2 size{1280, 900};
         const float scale = interfaceScale(size, {680, 540}, ui.scale);
         const Vector2 origin{size.x / 2 - 320 * scale,
                              size.y / 2 - 250 * scale};
         view.click({origin.x + 59 * scale, origin.y + 137 * scale}, inv, size,
                    &ui);
         view.click({origin.x + 133 * scale, origin.y + 137 * scale}, inv, size,
                    &ui);
         require(!inv.slot(0) && inv.slot(1), "Mouse ignorou escala.");
       }},
      {"grade visual do inventario e hit test compartilham layout configuravel",[] {
        GameInterface style;style.inventoryLayout.panel.offset={-48,12};style.inventoryLayout.grid.offset={52,112};
        style.inventoryLayout.grid.size={304,296};style.inventoryLayout.slotGap=12;
        game::Inventory inventory(16);require(inventory.add({"Teste",RED,ItemKind::Ore}),"Fixture sem item.");
        game::InventoryView view;const Vector2 viewport{1280,720};
        const auto panel=uiWidgetBounds(style.inventoryLayout.panel,viewport);
        const auto grid=uiWidgetBounds(style.inventoryLayout.grid,style.inventoryLayout.panel.size);
        const float gap=style.inventoryLayout.slotGap,cell=std::min((grid.width-gap*3)/4,(grid.height-gap*3)/4);
        const Vector2 first{panel.x+grid.x+(grid.width-(cell*4+gap*3))*.5f+cell*.5f,
                            panel.y+grid.y+(grid.height-(cell*4+gap*3))*.5f+cell*.5f};
        view.click(first,inventory,viewport,&style);
        require(view.selectedSlot()==0&&view.movingSlot()==0,"Clique nao seguiu a grade visual deslocada.");
      }},
      {"reimportacao preserva interface local e dados originais",
       [&] {
         auto f = makePickupFixture(root / "reimport");
         f.a.interface = GameInterface{};
         f.a.interface->menuTitle = "Local";
         auto incoming = f.a;
         incoming.interface->menuTitle = "Blender";
         const auto d = f.a.reimport(incoming);
         require(d.interface->menuTitle == "Local",
                 "Reimportacao perdeu interface.");
       }},
      {"aba Interface persiste no layout do editor",
       [&] {
         editor::EditorLayout l;
         l.inspectorTab = 5;
         editor::saveEditorLayout(root / "layout.json", l);
         require(editor::loadEditorLayout(root / "layout.json")
                         .layout.inspectorTab == 5,
                 "Nao retomou aba Interface.");
       }},
      {"tema e HUD nao invalidam progresso existente",
       [&] {
         auto f = makePickupFixture(root / "progress");
         auto context = game::ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         game::SceneSession s;
         game::SceneTravel travel;
         travel.begin(f.a, f.beach, f.project.file.parent_path());
         s.reset(f.a, sceneCollisions(f.a));
         context.bind(s, travel);
         s.update(.01f, {}, {}, 0, false, true);
         const auto saved = game::serializeProgress(
             game::captureProgress(context, s, travel), context);
         f.a.interface = GameInterface{};
         f.a.interface->menuTitle = "Tema novo";
         f.a.interface->hud.push_back(HudElement{});
         f.a.interface->hud[0].id = "progress-hud";
         f.a.interface->hud[0].text = "{volume}%";
         f.a.save(f.beach);
         const auto fresh = game::ProgressContext::create(
             f.a, f.beach, f.project.file.parent_path(), &f.project);
         const auto restored = game::parseProgress(saved, fresh);
         require(restored.player.slots[0].has_value(),
                 "Mudanca visual invalidou save.");
       }},
      {"menu reordenado vincula teclas e cliques a acao configurada",
       [&] {
         auto f = makePickupFixture(root / "actions");
         f.a.interface = GameInterface{};
         std::swap(f.a.interface->menu[0], f.a.interface->menu[2]);
         f.a.interface->scale = 1.25f;
         f.a.save(f.beach);
         game::SceneSession s;
         game::SceneTravel t;
         t.begin(f.a, f.beach, f.project.file.parent_path());
         s.reset(f.a, sceneCollisions(f.a));
         game::SceneProgress p;
         p.initialize(
             game::ProgressContext::create(
                 f.a, f.beach, f.project.file.parent_path(), &f.project),
             root / "saves", s, t);
         p.open();
         game::ProgressInput in;
         in.enter = true;
         in.size = {1280, 900};
         p.update(in, s, t);
         require(!p.currentId().empty() && p.visible(),
                 "Primeiro botao nao executou Salvar.");
         in.enter = false;
         in.click = true;
         in.mouse = {640, 450 + (-280 + 106 + 2 * 48 + 21) * 1.25f};
         p.update(in, s, t);
         require(!p.visible(), "Clique escalado nao executou Continuar.");
       }},
      {"viajar aplica interface do destino sem perder inventario",
       [&] {
         auto f = makePickupFixture(root / "travel");
         f.a.interface = GameInterface{};
         f.b.interface = GameInterface{};
         f.b.interface->menuTitle = "Floresta - pausa";
         f.b.save(f.forest);
         game::SceneSession s;
         game::SceneTravel t;
         t.begin(f.a, f.beach, f.project.file.parent_path());
         s.reset(f.a, sceneCollisions(f.a));
         s.update(.01f, {}, {}, 0, false, true);
         require(t.go(s, {BehaviorActionType::ChangeScene, {}, f.forest, {}},
                      false) &&
                     s.interface().menuTitle == "Floresta - pausa" &&
                     s.inventory().usedSlots() == 1,
                 "Viagem nao aplicou interface.");
       }},
      {"exportacao movida conserva tema e configuracoes das duas areas", [&] {
         auto f = makePickupFixture(root / "export-source");
         f.a.interface = GameInterface{};
         f.a.interface->menuTitle = "Praia - pausa";
         f.b.interface = GameInterface{};
         f.b.interface->inventoryTitle = "Bolsa da floresta";
         f.a.save(f.beach);
         f.b.save(f.forest);
         const auto runtime = root / "runtime.exe";
         write(runtime, "fake runtime"); prepareRuntimeFixture(runtime);
         const auto output = root / "export";
         exportProject(f.project, runtime, output);
         const auto moved = root / "moved";
         fs::rename(output, moved);
         const auto p = ProjectDocument::load(moved / "game.json");
         auto c = game::ProgressContext::create(
             SceneDocument::load(p.startScene), p.startScene, moved, &p);
         require(c.scenes.size() == 2, "Exportacao perdeu cena.");
         bool a = false, b = false;
         for (const auto &e : c.scenes) {
           a |= e.second.document.interface->menuTitle == "Praia - pausa";
           b |= e.second.document.interface->inventoryTitle ==
                "Bolsa da floresta";
         }
         require(a && b, "Pacote perdeu interface.");
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++errors;
      std::cerr << "[FALHOU] " << c.first << ": " << e.what() << '\n';
    }
  std::cout << cases.size() - errors << '/' << cases.size()
            << " verificacoes de interface passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-interface-", 0) == 0)
    fs::remove_all(root);
  return errors ? 1 : 0;
}
