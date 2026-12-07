#include "editor/ProjectBrowser.hpp"
#include "engine/ProjectDocument.hpp"
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
namespace fs = std::filesystem;
namespace {
void require(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
void write(const fs::path &file, const char *content) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << content;
}
} // namespace
int main() {
    const auto folder = fs::temp_directory_path() / fs::u8path("engine-browser-" + engine::newSceneId());
    auto project = engine::createProject(folder / "Projeto", "Biblioteca");
    const auto root = project.file.parent_path();
    auto scene = engine::SceneDocument::load(project.startScene);
    scene.name = "Floresta distante";
    const auto nested = root / "Scenes/Areas/Floresta.json";
    scene.save(nested);
    const auto model = fs::u8path("Assets/Modelos/ÁRVORE.GLB");
    fs::create_directories((root / model).parent_path());
    fs::copy_file(scene.assets[0].file, root / model);
    write(root / "origem.blend", "fonte");
    write(root / "config.json", "{\"qualidade\":1}");
    write(root / "Scenes/Quebrada.scene.json", "{invalido");
    write(root / ".cache/oculta.scene.json", "{}");
    write(root / "notas.txt", "nao e um recurso desta versao");
    editor::ProjectBrowser browser;
    browser.setRoot(root);
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"catalogo inclui recursos fora da cena atual e classifica JSON pelo conteudo",
         [&] {
             require(browser.find(model) && browser.find(model)->kind == editor::ResourceKind::Model,
                     "Modelo fora da cena nao apareceu.");
             require(browser.find("Scenes/Areas/Floresta.json")->kind == editor::ResourceKind::Scene,
                     "Cena com extensao JSON simples nao reconhecida.");
             require(browser.find("config.json")->kind == editor::ResourceKind::Json &&
                         browser.find("Projeto.engine.json")->kind == editor::ResourceKind::Project &&
                         browser.find("origem.blend")->kind == editor::ResourceKind::BlenderSource,
                     "Arquivos confundidos com cenas.");
             require(!browser.find(".cache") && !browser.find(".cache/oculta.scene.json") &&
                         !browser.find("notas.txt"),
                     "Arquivos temporarios ou tipos nao suportados apareceram.");
         }},
        {"navegacao respeita pastas e nao permite escapar da raiz",
         [&] {
             require(browser.enter("Scenes") && browser.enter("Scenes/Areas"), "Subpastas indisponiveis.");
             auto list = browser.visible("", editor::ResourceFilter::All);
             require(list.size() == 1 && list[0]->relative == "Scenes/Areas/Floresta.json",
                     "Pasta mostrou projeto inteiro.");
             require(!browser.enter("../") && !browser.enter(root) && !browser.enter(model),
                     "Navegacao invalida aceita.");
             require(browser.up() && browser.folder() == "Scenes" && browser.up() &&
                         browser.folder().empty() && !browser.up(),
                     "Subir ultrapassou raiz.");
         }},
        {"busca global ignora caixa e cobre nomes com acentos",
         [&] {
             require(browser.enter("Scenes/Areas"), "Pasta ausente.");
             auto list = browser.visible("árvore", editor::ResourceFilter::Models);
             require(list.size() == 1 && list[0]->relative == model,
                     "Busca nao encontrou modelo em outra pasta.");
             list = browser.visible("FLORESTA", editor::ResourceFilter::Scenes);
             require(list.size() == 1 && list[0]->relative == "Scenes/Areas/Floresta.json",
                     "Busca por nome falhou.");
             browser.home();
         }},
        {"filtros preservam navegacao e separam cenas de modelos",
         [&] {
             for (const auto *entry : browser.visible("", editor::ResourceFilter::Models))
                 require(entry->kind == editor::ResourceKind::Folder ||
                             entry->kind == editor::ResourceKind::Model,
                         "Filtro de modelos deixou outro tipo.");
             for (const auto *entry : browser.visible(".json", editor::ResourceFilter::Scenes))
                 require(editor::opensScene(entry->kind), "Filtro de cenas incluiu configuracao/projeto.");
             require(browser.visible("nada-existe-aqui", editor::ResourceFilter::All).empty(),
                     "Busca vazia incorreta.");
         }},
        {"informacoes mostram nome contagens erros e recursos ausentes",
         [&] {
             auto detail = browser.details(*browser.find("Scenes/Areas/Floresta.json"));
             require(detail.name == "Floresta distante" && detail.objects == 1 && detail.assets == 1 &&
                         detail.missing == 0,
                     "Metadados de cena incorretos.");
             require(!browser.details(*browser.find("Scenes/Quebrada.scene.json")).error.empty(),
                     "Cena invalida nao mostra erro.");
             require(browser.details(*browser.find("Projeto.engine.json")).name == "Biblioteca",
                     "Titulo perdido.");
             auto missing = scene;
             missing.assets[0].file = root / "inexistente.glb";
             missing.save(root / "Scenes/Ausente.scene.json");
             browser.refresh();
             require(browser.details(*browser.find("Scenes/Ausente.scene.json")).missing == 1,
                     "Recurso ausente nao foi detectado.");
         }},
        {"atualizar descobre arquivos novos e retira arquivos removidos",
         [&] {
             const auto transient = root / "Assets/Novo.glb";
             fs::copy_file(scene.assets[0].file, transient);
             require(!browser.find("Assets/Novo.glb"), "Catalogo alterado sem atualizacao.");
             browser.refresh();
             require(browser.find("Assets/Novo.glb"), "Atualizacao nao incluiu modelo.");
             const auto entry = *browser.find("Assets/Novo.glb");
             fs::remove(transient);
             require(!browser.details(entry).error.empty(), "Modelo desaparecido nao gerou aviso.");
             browser.refresh();
             require(!browser.find("Assets/Novo.glb"), "Modelo removido continua na lista.");
         }},
        {"raiz indisponivel e limite de entradas produzem avisos recuperaveis",
         [&] {
             browser.refresh(1);
             require(!browser.warning().empty(), "Limite silencioso.");
             browser.setRoot(folder / "Ausente");
             require(!browser.warning().empty() && browser.visible("", editor::ResourceFilter::All).empty(),
                     "Pasta ausente nao foi tratada.");
             browser.setRoot(root);
             require(browser.warning().empty() && browser.find(model), "Catalogo nao recuperou.");
         }},
        {"links nao sao seguidos e mudanca de raiz limpa navegacao", [&] {
             write(folder / "Externa/fora.scene.json", "{}");
             std::error_code error;
             fs::create_directory_symlink(folder / "Externa", root / "Atalho", error);
             browser.refresh();
             require(!browser.find("Atalho/fora.scene.json"), "Catalogo seguiu link externo.");
             require(browser.enter("Scenes/Areas"), "Pasta ausente.");
             browser.setRoot(folder / "Externa");
             require(browser.folder().empty() && !browser.find(model) && browser.find("fora.scene.json"),
                     "Troca de raiz preservou entradas anteriores.");
         }}};
    int failures = 0;
    for (const auto &test : cases)
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    require(engine::pathInside(folder, fs::temp_directory_path()) &&
                folder.filename().u8string().rfind("engine-browser-", 0) == 0,
            "Pasta de teste invalida.");
    fs::remove_all(folder);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de biblioteca passaram.\n";
    return failures ? 1 : 0;
}
