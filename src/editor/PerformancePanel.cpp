#include "editor/EditorApp.hpp"
#include "editor/MaterialComparison.hpp"
#include "editor/NativeFileDialog.hpp"
#include "imgui.h"
#include "rlImGui.h"
#include <algorithm>
namespace editor {
void EditorApp::performancePanel() {
  if (!performanceOpen_)
    return;
  ImGui::SetNextWindowSize({650, 510}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Desempenho e inspecao", &performanceOpen_)) {
    ImGui::End();
    return;
  }
  focusPanel(EditorFocus::Inspector);
  auto &renderer =
      simulation_.active() && simulation_.travel.renderer() ? *simulation_.travel.renderer() : renderer_;
  const auto &d = renderer.drawStats();
  const auto &l = renderer.lightingStats();
  const auto s = frameHistory_.summary();
  ImGui::Text("%s | %zu quadros recentes",
              simulation_.active() ? "Teste do jogo" : "Editor", s.count);
  ImGui::Checkbox("Pausar captura", &frameHistory_.paused);
  ImGui::SameLine();
  if (ImGui::Button("Limpar amostras"))
    frameHistory_.clear();
  ImGui::SameLine();
  if (ImGui::Button("Salvar CSV")) {
    try {
      const auto file = chooseFile(true, path_.parent_path() / "desempenho.csv",
                                   FileKind::PerformanceCsv);
      if (!file.empty()) {
        frameHistory_.exportCsv(file);
        performanceError_.clear();
        notify("Amostras de desempenho salvas.", MessageLevel::Info,
               "Inspecao");
      }
    } catch (const std::exception &e) {
      performanceError_ = e.what();
    }
  }
  if (!performanceError_.empty())
    ImGui::TextWrapped("%s", performanceError_.c_str());
  if (ImGui::BeginTabBar("Diagnosticos")) {
    if (ImGui::BeginTabItem("Quadros")) {
      ImGui::Text("Media %.2f ms | p95 %.2f ms | max %.2f ms", s.averageMs,
                  s.p95Ms, s.maximumMs);
      ImGui::Text("Ritmo medio %.1f FPS | referencia: 16.67 ms / 60 FPS",
                  s.averageMs > 0 ? 1000 / s.averageMs : 0);
      std::vector<float> times;
      for (const auto &sample : frameHistory_.samples())
        times.push_back(float(sample.wallMs));
      ImGui::PlotLines("##Historico", times.data(), int(times.size()), 0,
                       "Quadro completo (ms)", 0, 50, {0, 86});
      ImGui::Text("Logica / editor CPU: %.2f ms", s.updateMs);
      ImGui::Text("Desenho / submissao CPU: %.2f ms", s.drawMs);
      ImGui::Text("Apresentacao / espera: %.2f ms", s.presentMs);
      ImGui::Separator();
      ImGui::Text("Modelos: %zu visiveis / %zu avaliados | %zu descartados",
                  d.visible, d.considered, d.culled);
      ImGui::Text("Passe principal: %zu malhas / %zu triangulos | %.2f ms CPU",
                  d.meshes, d.triangles, d.cpuMs);
      ImGui::Text("Sombras: %d px / %d malhas | %.2f ms CPU", l.resolution,
                  l.shadowMeshes, l.shadowCpuMs);
      ImGui::Checkbox("Descartar modelos fora da camera",
                      &renderer.cullingEnabled);
      ImGui::TextWrapped("Tempos CPU; espera pode incluir GPU/vsync/limitador. "
                         "Nao medimos tempo GPU. Contagens do passe principal "
                         "excluem personagem, terreno, agua e interface.");
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Recursos")) {
      const auto r = renderer.resourceStats(),
                 live = engine::SceneRenderer::liveResources();
      const auto load = renderer.loadStats();
      constexpr double mib = 1024 * 1024;
      ImGui::Text("Historico: %zu / 64 para desfazer | %zu para refazer",edits_.undoCount(),edits_.redoCount());
      const auto &travel=simulation_.travel.lastTransition();
      if (simulation_.active() && travel.totalMs>0) {
        ImGui::Text("Ultima troca de cena: %.2f ms",travel.totalMs);
        ImGui::TextWrapped("Leitura e preparo %.2f | Recursos graficos %.2f | Colisoes %.2f | Sessao e troca %.2f ms",
                           travel.readMs,travel.graphicsMs,travel.collisionMs,travel.sessionMs);
      }
      ImGui::Text("Processo residente: %.1f MiB (inclui editor e jogo)",
                  engine::residentMemoryBytes() / mib);
      ImGui::Text("Renderizador ativo: %zu modelos / %zu texturas", r.models,
                  r.textures);
      ImGui::Text("Buffers CPU: %.2f MiB | GPU estimada: %.2f MiB",
                  r.cpuBytes / mib, r.gpuBytes / mib);
      ImGui::Text("Todos os renderizadores: %zu modelos / %zu texturas",
                  live.models, live.textures);
      ImGui::Text("Ultima carga: %.2f ms | %zu enviados / %zu reutilizados",
                  load.milliseconds, load.uploaded, load.reused);
      if (simulation_.active())
        ImGui::Text("Sessao: carga %.2f ms | PCM de audio %.2f MiB | %zu vozes",
                    simulation_.session.timings().loadMs, simulation_.session.audioBytes() / mib,
                    simulation_.session.audioVoices());
      ImGui::TextWrapped(
          "Estimativa de buffers de malhas e texturas estaticas, sem overhead "
          "do driver. Nao e VRAM total. Terreno, agua, sombras, personagem e "
          "alvos de desenho nao entram nesta soma.");
      if (ImGui::BeginTable("RecursosCarregados", 3,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_ScrollY |
                                ImGuiTableFlags_RowBg,
                            {0, 160})) {
        ImGui::TableSetupColumn("Recurso", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("CPU KiB");
        ImGui::TableSetupColumn("GPU KiB est.");
        ImGui::TableHeadersRow();
        for (const auto &row : renderer.resourceInfo()) {
          ImGui::TableNextRow();
          ImGui::TableNextColumn();
          ImGui::TextUnformatted(row.file.filename().u8string().c_str());
          if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", row.file.u8string().c_str());
          ImGui::TableNextColumn();
          ImGui::Text("%.1f", row.stats.cpuBytes / 1024.0);
          ImGui::TableNextColumn();
          ImGui::Text("%.1f", row.stats.gpuBytes / 1024.0);
        }
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Fisica")) {
      ImGui::Checkbox("Mostrar colisoes 3D", &inspectionCollisions_);
      ImGui::TextWrapped(
          "Azul: estaticos | laranja: dinamicos | violeta: sensores | verde: "
          "jogador. Ate 256 objetos visiveis, mais o terreno. Diagnostico "
          "temporario; nao altera a cena.");
      if (simulation_.active() && simulation_.session.physics()) {
        const auto *p = simulation_.session.physics();
        const auto t = simulation_.session.timings();
        ImGui::Text("%zu corpos | %zu dinamicos | %zu ativos", p->bodyCount(),
                    p->dynamicCount(), p->activeCount());
        ImGui::Text("Ultima atualizacao: %.2f ms | fisica/eventos %.2f ms | "
                    "animacao %.2f ms",
                    t.updateMs, t.physicsMs, t.animationMs);
        ImGui::TextDisabled(
            "Valores da ultima simulacao; pausas mantem a ultima leitura.");
      } else
        ImGui::TextWrapped("Use Testar para inspecionar os corpos e a "
                           "simulacao. F3 no jogo mostra colisoes e gatilhos.");
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Comparar materiais")) {
      ImGui::TextWrapped("Enquadre o material na viewport. O ensaio percorre a mesma camera em 640 x 360: A original, B sem o mapa escolhido e A repetido.");
      if (ImGui::RadioButton("Normal", !compareOrm_)) compareOrm_ = false;
      ImGui::SameLine();
      if (ImGui::RadioButton("ORM", compareOrm_)) compareOrm_ = true;
      ImGui::BeginDisabled(!hasDocument_ || simulation_.active());
      if (ImGui::Button("Executar comparacao")) {
        try {
          comparison_ = compareMaterials(document_, camera_, compareOrm_);
          performanceError_.clear();
        } catch (const std::exception &e) { performanceError_ = e.what(); }
      }
      ImGui::EndDisabled();
      if (comparison_) {
        const auto &c = *comparison_;
        ImGui::Text("Ultimo ensaio: %s | mapa %s", c.scene.c_str(), c.map.c_str());
        if (ImGui::BeginTable("Capturas", 3, ImGuiTableFlags_BordersInnerV)) {
          for (const char *name : {"A: original", "B: sem mapa", "A: repeticao"}) ImGui::TableSetupColumn(name);
          ImGui::TableHeadersRow();
          ImGui::TableNextRow();
          for (int i = 0; i < 3; ++i) {
            ImGui::TableNextColumn();
            const auto &p = c.passes[i];
            int w = std::max(1, int(ImGui::GetContentRegionAvail().x));
            rlImGuiImageSize(&p.preview, w, w*9/16);
            if (ImGui::IsItemHovered()) {
              ImGui::BeginTooltip(); rlImGuiImageSize(&p.preview, 640, 360); ImGui::EndTooltip();
            }
            ImGui::Text("Media %.2f ms", p.frames.averageMs);
            ImGui::Text("P95 %.2f ms", p.frames.p95Ms);
            ImGui::Text("CPU %.1f KiB", p.memory.cpuBytes / 1024.);
            ImGui::Text("GPU est. %.1f KiB", p.memory.gpuBytes / 1024.);
            if (i) ImGui::Text("%zu pixels alterados", p.changedPixels);
          }
          ImGui::EndTable();
        }
        ImGui::TextWrapped("24 quadros por passagem apos 6 de aquecimento. Tempo de renderizacao inclui a espera pela GPU. Memoria estima buffers de malhas e texturas. Compare B com a variacao entre as duas passagens A.");
      }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  ImGui::End();
}
} // namespace editor
