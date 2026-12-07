#include "editor/EditorLayout.hpp"
#include "editor/EditorMessages.hpp"
#include "editor/TextSearch.hpp"
#include "engine/ProjectDocument.hpp"
#include <nlohmann/json.hpp>
#include <functional>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
using namespace editor;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
std::string read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
void write(const fs::path &file, const std::string &text) {
    std::ofstream out(file, std::ios::binary);
    out << text;
}
} // namespace
int main() {
    const auto temp = fs::temp_directory_path() / fs::u8path("engine-ui-" + engine::newSceneId());
    fs::create_directory(temp);
    const auto file = temp / "editor-layout.json";
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"layout padrao separa os paineis sem sobreposicao",
         [] {
             const auto g = arrangeEditor({1440, 900}, {});
             require(g.scene.height == 250 && g.scene.x == g.inspector.x && g.inspector.width == 330 && g.bottom.height == 280,
                     "Padrao inesperado.");
             require(g.viewport.x == 0 && g.inspector.y == g.outlinerGrip.y + g.outlinerGrip.height &&
                         g.viewport.x + g.viewport.width == g.rightGrip.x &&
                         g.bottom.y == g.bottomGrip.y + g.bottomGrip.height &&
                         g.bottom.y + g.bottom.height == g.footer.y,
                     "Paineis sobrepostos.");
         }},
        {"layout limita tamanhos sem perder viewport em outras resolucoes",
         [] {
             EditorLayout l;
             l.outlinerHeight = 2000;
             l.inspectorWidth = 2000;
             l.bottomHeight = 2000;
             for (const auto size : {Vector2{640, 400}, Vector2{1100, 700}, Vector2{1920, 1080}}) {
                 const auto g = arrangeEditor(size, l);
                 for (const auto r : {g.scene, g.viewport, g.inspector, g.bottom, g.footer})
                     require(r.width > 0 && r.height > 0 && r.x >= 0 && r.y >= 0 &&
                                 r.x + r.width <= size.x + .01f && r.y + r.height <= size.y + .01f,
                             "Painel fora da janela.");
                 require(g.viewport.width >= std::min(300.f, size.x * .3f), "Viewport sumiu.");
             }
         }},
        {"preferencias persistem sem depender do projeto",
         [&] {
             EditorLayout l;
             l.outlinerHeight = 310;
             l.inspectorWidth = 410;
             l.bottomHeight = 340;
             l.infoFraction = .45f;
             l.messages = true;
             saveEditorLayout(file, l);
             const auto loaded = loadEditorLayout(file);
             require(loaded.warning.empty() && loaded.layout.outlinerHeight == 310 &&
                         loaded.layout.inspectorWidth == 410 && loaded.layout.bottomHeight == 340 &&
                         loaded.layout.infoFraction == .45f && loaded.layout.messages,
                     "Layout nao persistiu.");
         }},
        {"F3-T05 preferencias independentes e ultimo espaco ativo", [&] {
             const auto path = file.parent_path() / "workspaces.json";
             EditorLayout layout;
             layout.inspectorWidth = 390;
             layout.switchTo(Workspace::Materials);
             layout.resourceGrid = false;
             layout.switchTo(Workspace::Test);
             layout.bottomHeight = 215;
             saveEditorLayout(path, layout);
             auto loaded = loadEditorLayout(path);
             auto &saved = loaded.layout;
             require(loaded.warning.empty() && saved.active == Workspace::Test &&
                     saved.messages && saved.bottomHeight == 215, "Teste nao restaurado.");
             saved.switchTo(Workspace::Materials);
             require(!saved.resourceGrid && saved.inspectorWidth == 430, "Materiais perdeu ajustes.");
             saved.switchTo(Workspace::Scene);
             require(saved.inspectorWidth == 390 && saved.resourceGrid, "Cena perdeu ajustes.");
             std::filesystem::remove(path);
         }},
        {"layout corrompido invalido ou futuro recupera padrao sem sobrescrever",
         [&] {
             const auto original = read(file);
             for (const auto &bad : {std::string("nao e JSON"), std::string("{}"), std::string("[]")}) {
                 write(file, bad);
                 const auto loaded = loadEditorLayout(file);
                 require(!loaded.warning.empty() && loaded.layout.outlinerHeight == 250 && read(file) == bad,
                         "Recuperacao sobrescreveu dados.");
             }
             auto j = nlohmann::json::parse(original);
             j["version"] = 99;
             write(file, j.dump());
             require(!loadEditorLayout(file).warning.empty(), "Versao futura aceita.");
             j = nlohmann::json::parse(original);
             j["outliner_height"] = -1;
             write(file, j.dump());
             require(!loadEditorLayout(file).warning.empty(), "Dimensao invalida aceita.");
             write(file, original);
         }},
        {"falha de gravacao preserva preferencias anteriores",
         [&] {
#ifdef _WIN32
             const auto original = read(file);
             const auto permissions = fs::status(file).permissions();
             fs::permissions(file, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
                             fs::perm_options::remove);
             bool rejected = false;
             try {
                 saveEditorLayout(file, {});
             } catch (const std::exception &) {
                 rejected = true;
             }
             fs::permissions(file, permissions);
             require(rejected && read(file) == original, "Falha perdeu preferencias.");
             require(std::distance(fs::directory_iterator(temp), fs::directory_iterator{}) == 1,
                     "Temporario abandonado.");
#endif
         }},
        {"modo sem preferencias nao escreve e restaurar salva padrao",
         [&] {
             saveEditorLayout({}, {});
             require(loadEditorLayout({}).warning.empty(), "Modo temporario exige arquivo.");
             saveEditorLayout(file, {});
             require(loadEditorLayout(file).layout.outlinerHeight == 250 &&
                         !loadEditorLayout(file).layout.messages,
                     "Padrao nao foi restaurado.");
         }},
        {"layout v1 migra sem perder divisorias e v2 preserva categorias e miniaturas",
         [&] {
             saveEditorLayout(file, {});
             auto j = nlohmann::json::parse(read(file));
             j["version"] = 1;
             j.erase("inspector_tab"); j.erase("resource_grid");
             j["scene_width"] = 310;
             write(file, j.dump());
             auto loaded = loadEditorLayout(file);
             require(loaded.warning.empty() && loaded.layout.outlinerHeight == 310 &&
                     loaded.layout.inspectorTab == 0 && loaded.layout.resourceGrid, "Migracao perdeu layout.");
             loaded.layout.inspectorTab = 3; loaded.layout.resourceGrid = false;
             saveEditorLayout(file, loaded.layout);
             auto again = loadEditorLayout(file);
             require(again.warning.empty() && again.layout.inspectorTab == 3 && !again.layout.resourceGrid &&
                     again.layout.outlinerHeight == 310, "Categorias nao persistiram.");
         }},
        {"categoria invalida recusa escrita e leitura sem substituir original",
         [&] {
             const auto before = read(file);
             auto l = loadEditorLayout(file).layout; l.inspectorTab = 6;
             bool rejected = false;
             try { saveEditorLayout(file,l); } catch (...) { rejected = true; }
             require(rejected && read(file) == before,"Escrita invalida substituiu layout.");
             auto j = nlohmann::json::parse(before); j["inspector_tab"] = -1;
             write(file,j.dump());
             require(!loadEditorLayout(file).warning.empty(),"Categoria invalida foi aceita.");
             require(read(file) == j.dump(),"Leitura alterou arquivo invalido.");
             saveEditorLayout(file,{});
         }},
        {"mensagens retêm gravidade contexto e repeticoes",
         [] {
             EditorMessages log;
             log.append(MessageLevel::Info, "Cena", "Salva");
             log.append(MessageLevel::Warning, "Biblioteca", "Parcial");
             log.append(MessageLevel::Error, "Importar GLB | modelo.glb", "Invalido");
             const auto id = log.entries().back().id;
             log.append(MessageLevel::Error, "Importar GLB | modelo.glb", "Invalido");
             require(log.entries().size() == 3 && log.errors() == 1 && log.entries().back().repeats == 2 &&
                         log.entries().back().id == id &&
                         log.entries().back().context.find("modelo.glb") != std::string::npos,
                     "Diagnostico perdeu contexto ou se duplicou.");
         }},
        {"historico e limitado e limpar nao reutiliza identificadores",
         [] {
             EditorMessages log;
             for (int i = 0; i < 510; ++i)
                 log.append(MessageLevel::Info, "Teste", std::to_string(i));
             require(log.entries().size() == 500 && log.entries().front().text == "10",
                     "Historico sem limite.");
             const auto id = log.entries().back().id;
             log.clear();
             log.append(MessageLevel::Info, "Novo", "Mensagem");
             require(log.entries().size() == 1 && log.entries().back().id > id && log.errors() == 0,
                     "Limpeza deixou estado antigo.");
         }},
        {"filtros de mensagens combinam tipo texto e operacao",
         [] {
             EditorMessages log;
             log.append(MessageLevel::Error, "Importar GLB | pedra.glb", "Arquivo invalido");
             const auto &e = log.entries().back();
             require(EditorMessages::matches(e, "PEDRA", false, false, true) &&
                         EditorMessages::matches(e, "Invalido", false, false, true) &&
                         !EditorMessages::matches(e, "", true, true, false) &&
                         !EditorMessages::matches(e, "madeira", true, true, true),
                     "Filtro incorreto.");
         }},
        {"busca comum respeita maiusculas portuguesas sem corromper UTF8",
         [] {
             require(folded("EXPLORAÇÃO ÁRVORE ÊXITO ÚMIDO") == "exploração árvore êxito úmido" &&
                         folded("× 世界 🎮") == "× 世界 🎮",
                     "Normalizacao UTF8 incorreta.");
             EditorMessages log;
             log.append(MessageLevel::Error, "Importação | ÁRVORE.glb", "CÓPIA indisponível");
             require(EditorMessages::matches(log.entries().back(), "árvore", false, false, true) &&
                         EditorMessages::matches(log.entries().back(), "cópia", false, false, true),
                     "Mensagens nao usam busca portuguesa comum.");
         }},
        {"mensagens longas mantem UTF8 e limites de memoria",
         [] {
             EditorMessages log;
             std::string text;
             for (int i = 0; i < 20000; ++i)
                 text += "á";
             log.append(MessageLevel::Error, text, text);
             const auto &e = log.entries().back();
             require(e.context.size() <= 2048 && e.text.size() <= 16384, "Mensagem sem limite.");
             require(!nlohmann::json{{"context", e.context}, {"text", e.text}}.dump().empty(),
                     "UTF8 truncado.");
         }},
        {"atalhos respeitam os paineis de ferramentas historico e mensagens",
         [] {
             const auto ok = [](EditorShortcut key, EditorFocus focus) {
                 return allowEditorShortcut(key, focus, false, false, false, false);
             };
             require(ok(EditorShortcut::Tool, EditorFocus::Viewport) &&
                         !ok(EditorShortcut::Tool, EditorFocus::Inspector) &&
                         ok(EditorShortcut::Undo, EditorFocus::Inspector) &&
                         !ok(EditorShortcut::Undo, EditorFocus::Resources) &&
                         ok(EditorShortcut::Save, EditorFocus::Resources) &&
                         !ok(EditorShortcut::Play, EditorFocus::Messages) &&
                         ok(EditorShortcut::Objects, EditorFocus::Scene) &&
                         ok(EditorShortcut::Objects, EditorFocus::Viewport) &&
                         !ok(EditorShortcut::Objects, EditorFocus::Resources) &&
                         !ok(EditorShortcut::Objects, EditorFocus::Inspector) &&
                         !ok(EditorShortcut::Save, EditorFocus::None),
                     "Atalho escapou do painel.");
         }},
        {"texto controles dialogos e gestos bloqueiam todos os atalhos de edicao", [] {
             for (const auto key : {EditorShortcut::Save, EditorShortcut::Undo, EditorShortcut::Play,
                                    EditorShortcut::Tool, EditorShortcut::Objects})
                 for (int reason = 0; reason < 4; ++reason)
                     require(!allowEditorShortcut(key, EditorFocus::Viewport, reason == 0, reason == 1,
                                                  reason == 2, reason == 3),
                             "Atalho atravessou bloqueio.");
         }}};
    int failed = 0;
    for (const auto &test : cases)
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failed;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    require(engine::pathInside(temp, fs::temp_directory_path()) &&
                temp.filename().u8string().rfind("engine-ui-", 0) == 0,
            "Pasta temporaria invalida.");
    fs::remove_all(temp);
    std::cout << cases.size() - failed << '/' << cases.size() << " verificacoes de interface passaram.\n";
    return failed ? 1 : 0;
}
