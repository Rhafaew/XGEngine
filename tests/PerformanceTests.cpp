#include "engine/Performance.hpp"
#include "engine/SceneDocument.hpp"
#include "raymath.h"
#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <string>
using namespace engine;
namespace fs = std::filesystem;
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
int main() {
  const auto root =
      fs::temp_directory_path() / ("engine-perf-data-" + newSceneId());
  fs::create_directories(root);
  const auto box = [](Vector3 p, float radius = .1f) {
    return BoundingBox{Vector3Subtract(p, {radius, radius, radius}),
                       Vector3Add(p, {radius, radius, radius})};
  };
  int failed = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"historico vazio nao inventa medidas",
       [] {
         FrameHistory h;
         const auto s = h.summary();
         require(!s.count && s.averageMs == 0 && s.p95Ms == 0 &&
                     h.samples().empty(),
                 "Resumo vazio invalido.");
       }},
      {"janela limitada mantem ordem e percentil nearest-rank",
       [] {
         FrameHistory h;
         for (int i = 0; i < 700; ++i)
           h.record({double(i), 1, 2, 3});
         const auto s = h.summary();
         require(s.count == 300 && s.averageMs == 549.5 && s.p95Ms == 684 &&
                     s.maximumMs == 699 && h.samples().front().wallMs == 400 &&
                     s.updateMs == 1 && s.drawMs == 2 && s.presentMs == 3,
                 "Janela/estatisticas incorretas.");
       }},
      {"pausar limpar retomar sem contaminar medidas",
       [] {
         FrameHistory h;
         h.record({10, 1, 2, 7});
         h.paused = true;
         h.record({50, 1, 2, 47});
         require(h.summary().count == 1, "Pausa ignorada.");
         h.clear();
         require(!h.summary().count && h.paused,
                 "Limpar mudou estado de captura.");
         h.paused = false;
         h.record({20, 2, 3, 15});
         require(h.summary().averageMs == 20, "Retomada incorreta.");
       }},
      {"amostras negativas NaN e infinito sao rejeitadas",
       [] {
         FrameHistory h;
         h.record({-1, 0, 0, 0});
         h.record({1, std::numeric_limits<double>::quiet_NaN(), 0, 0});
         h.record({1, 0, std::numeric_limits<double>::infinity(), 0});
         require(h.samples().empty(), "Amostra invalida aceita.");
       }},
      {"CSV Unicode conserva valores e colunas explicitas",
       [&] {
         FrameHistory h;
         h.record({16.125, 2.25, 3.5, 10.375});
         const auto file = root / fs::u8path("medição-探索.csv");
         h.exportCsv(file);
         std::ifstream in(file, std::ios::binary);
         std::string text((std::istreambuf_iterator<char>(in)), {});
         require(text.find("draw_submission_cpu_ms") != std::string::npos &&
                     text.find("0,16.125000,2.250000,3.500000,10.375000") !=
                         std::string::npos,
                 "CSV perdeu precisao ou semantica.");
       }},
      {"CSV nao pode substituir arquivos de projeto",
       [&] {
         const auto file = root / "Projeto.engine.json";
         std::ofstream(file) << "preservado";
         FrameHistory h;
         bool failed = false;
         try {
           h.exportCsv(file);
         } catch (const std::exception &) {
           failed = true;
         }
         std::ifstream input(file);
         std::string value;
         input >> value;
         require(failed && value == "preservado",
                 "CSV sobrescreveu documento.");
       }},
      {"erro de escrita CSV e diagnosticado",
       [&] {
         FrameHistory h;
         bool error = false;
         try {
           h.exportCsv(root / "missing/data.csv");
         } catch (const std::exception &) {
           error = true;
         }
         require(error, "Falha de gravacao ignorada.");
       }},
      {"frustum ortografico rejeita cada um dos seis lados",
       [&] {
         ViewFrustum f(MatrixIdentity());
         require(f.intersects(box({0, 0, 0})), "Centro descartado.");
         for (auto p : {Vector3{2, 0, 0},
                        {-2, 0, 0},
                        {0, 2, 0},
                        {0, -2, 0},
                        {0, 0, 2},
                        {0, 0, -2}})
           require(!f.intersects(box(p)), "Plano nao rejeitou caixa exterior.");
       }},
      {"frustum preserva caixa que cruza plano e envolve camera",
       [&] {
         ViewFrustum f(MatrixIdentity());
         require(f.intersects(box({1.1f, 0, 0}, .2f)) &&
                     f.intersects(box({0, 0, 0}, 10)),
                 "Teste nao conservador.");
       }},
      {"perspectiva distingue frente tras e plano distante",
       [&] {
         ViewFrustum f(MatrixPerspective(PI / 2, 1, .1, 100));
         require(f.intersects(box({0, 0, -2})) &&
                     !f.intersects(box({0, 0, 2})) &&
                     !f.intersects(box({0, 0, -101})),
                 "Perspectiva incorreta.");
       }},
      {"memoria residente pode ser consultada sem janela", [] {
#ifdef _WIN32
         require(residentMemoryBytes() > 0,
                 "Memoria do processo indisponivel.");
#else
            (void)residentMemoryBytes();
#endif
       }}};
  for (const auto &c : cases)
    try {
      c.second();
      std::cout << "[OK] " << c.first << '\n';
    } catch (const std::exception &e) {
      ++failed;
      std::cerr << "[FAIL] " << c.first << ": " << e.what() << '\n';
    }
  fs::remove_all(root);
  std::cout << cases.size() - failed << '/' << cases.size()
            << " verificacoes de desempenho passaram.\n";
  return failed ? 1 : 0;
}
