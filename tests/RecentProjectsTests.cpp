#include "editor/RecentProjects.hpp"
#include "engine/ProjectDocument.hpp"
#include <nlohmann/json.hpp>
#include <fstream>
#include <functional>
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
    std::ifstream input(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}
void write(const fs::path &file, const std::string &data) {
    std::ofstream output(file, std::ios::binary);
    output << data;
}
} // namespace
int main() {
    const auto root = fs::temp_directory_path() / fs::u8path("engine-recents-" + engine::newSceneId());
    fs::create_directory(root);
    const auto registry = root / "prefs/recent-projects.json";
    const auto a = root / fs::u8path("Exploração/Projeto.engine.json");
    const auto b = root / "Outro/Projeto.engine.json";
    const std::vector<std::pair<std::string, std::function<void()>>> cases{
        {"primeira abertura nao cria preferencias",
         [&] {
             const auto list = RecentProjects::load(registry);
             require(list.entries.empty() && list.warning.empty() && !fs::exists(registry),
                     "Leitura gravou preferencias.");
         }},
        {"ordem deduplicada com titulo atualizado",
         [&] {
             RecentProjects list;
             list.remember(a, "Primeiro");
             list.remember(b, "Outro");
             list.remember(a, "Novo titulo");
             require(list.entries.size() == 2 && list.entries[0].file == a &&
                         list.entries[0].title == "Novo titulo" && list.entries[1].file == b &&
                         list.entries[0].opened > 0,
                     "Ordem ou identificacao incorreta.");
         }},
        {"caminhos equivalentes e caixa do Windows",
         [&] {
             RecentProjects list;
             list.remember(root / "Pasta/../Outro/Projeto.engine.json", "Um");
             list.remember(b, "Dois");
#ifdef _WIN32
             list.remember(root / "OUTRO/PROJETO.engine.json", "Tres");
#endif
             require(list.entries.size() == 1, "Caminho duplicado.");
         }},
        {"persistencia UTF-8 com datas e sem arquivos de projeto",
         [&] {
             RecentProjects list;
             list.remember(a, "Exploração da ilha");
             list.remember(b, "Outro");
             list.save(registry);
             const auto loaded = RecentProjects::load(registry);
             require(loaded.warning.empty() && loaded.entries.size() == 2 && loaded.entries[1].file == a &&
                         loaded.entries[1].title == "Exploração da ilha" &&
                         loaded.entries[0].opened == list.entries[0].opened,
                     "Persistencia perdeu dados.");
         }},
        {"limite retira somente referencias antigas",
         [&] {
             RecentProjects list;
             for (int i = 0; i < 25; ++i)
                 list.remember(root / (std::to_string(i) + ".engine.json"), std::to_string(i));
             list.save(registry);
             const auto loaded = RecentProjects::load(registry);
             require(loaded.entries.size() == 20 && loaded.entries.front().title == "24" &&
                         loaded.entries.back().title == "5",
                     "Limite ou ordenacao incorreta.");
         }},
        {"remocao persiste e preserva arquivos e demais projetos",
         [&] {
             fs::create_directories(a.parent_path());
             write(a, "projeto preservado");
             RecentProjects list;
             list.remember(a, "Um");
             list.remember(b, "Dois");
             list.forget(a);
             list.save(registry);
             require(read(a) == "projeto preservado" && RecentProjects::load(registry).entries.size() == 1 &&
                         RecentProjects::load(registry).entries[0].file == b,
                     "Remocao afetou projeto ou lista.");
         }},
        {"JSON invalido gera aviso sem sobrescrever",
         [&] {
             write(registry, "{ quebrado");
             const auto list = RecentProjects::load(registry);
             require(!list.warning.empty() && list.entries.empty() && read(registry) == "{ quebrado",
                     "Falha silenciosa.");
         }},
        {"schema versao e entradas invalidas rejeitados integralmente",
         [&] {
             RecentProjects valid;
             valid.remember(a, "A");
             valid.save(registry);
             const auto original = nlohmann::json::parse(read(registry));
             for (int variant = 0; variant < 5; ++variant) {
                 auto data = original;
                 if (variant == 0)
                     data["version"] = 99;
                 if (variant == 1)
                     data["projects"][0]["file"] = "relativo.engine.json";
                 if (variant == 2)
                     data["projects"][0]["opened"] = -1;
                 if (variant == 3)
                     data["projects"][0]["title"] = "";
                 if (variant == 4)
                     data["projects"].push_back({{"file", ""}});
                 write(registry, data.dump());
                 const auto list = RecentProjects::load(registry);
                 require(!list.warning.empty() && list.entries.empty() && read(registry) == data.dump(),
                         "Registro invalido aceito.");
             }
         }},
        {"falha de gravacao preserva registro anterior e limpa temporario",
         [&] {
             RecentProjects list;
             list.remember(a, "A");
             list.save(registry);
             const auto before = read(registry);
             bool failed = false;
             try {
                 list.save(registry / "filho.json");
             } catch (const std::exception &) {
                 failed = true;
             }
             require(failed && read(registry) == before, "Falha apagou registro.");
             const auto folder = root / "destino-diretorio";
             fs::create_directory(folder);
             failed = false;
             try {
                 list.save(folder);
             } catch (const std::exception &) {
                 failed = true;
             }
             require(failed && fs::is_directory(folder), "Destino invalido alterado.");
             for (const auto &entry : fs::directory_iterator(root))
                 require(entry.path().filename().u8string().find(".recents-") != 0, "Temporario vazou.");
         }},
        {"preferencias desativadas nao tocam o disco",
         [&] {
             RecentProjects list;
             list.remember(a, "A");
             list.save({});
             require(RecentProjects::load({}).entries.empty(), "Modo isolado leu preferencias.");
         }},
        {"registro grande demais e caminho ausente mantidos intactos", [&] {
             const std::string huge(1024 * 1024 + 1, 'x');
             write(registry, huge);
             require(!RecentProjects::load(registry).warning.empty() && read(registry) == huge,
                     "Limite ignorado.");
             RecentProjects list;
             list.remember(b, "Ausente");
             list.save(registry);
             require(!fs::exists(b) && RecentProjects::load(registry).entries.size() == 1,
                     "Referencia ausente removida sem acao do usuario.");
         }}};
    int failures = 0;
    for (const auto &test : cases) {
        try {
            test.second();
            std::cout << "[OK] " << test.first << '\n';
        } catch (const std::exception &e) {
            ++failures;
            std::cerr << "[FALHOU] " << test.first << ": " << e.what() << '\n';
        }
    }
    if (engine::pathInside(root, fs::temp_directory_path()) &&
        root.filename().u8string().find("engine-recents-") == 0)
        fs::remove_all(root);
    std::cout << cases.size() - failures << '/' << cases.size() << " verificacoes de recentes passaram.\n";
    return failures ? 1 : 0;
}
