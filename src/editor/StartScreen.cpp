#include "engine/RuntimeContract.hpp"
#include "editor/EditorApp.hpp"
#include "editor/TextSearch.hpp"
#include "imgui.h"
#include <algorithm>
#include <ctime>
namespace editor {
void EditorApp::rememberProject() {
    if (!project_)
        return;
    try {
        std::unique_ptr<FileLock> lock;
        auto next = recents_;
        if (!recentsFile_.empty()) {
            lock = std::make_unique<FileLock>(recentsFile_.parent_path() / "recent-projects.lock");
            next = RecentProjects::load(recentsFile_);
        }
        next.remember(project_->file, project_->title);
        next.save(recentsFile_);
        next.warning.clear();
        recents_ = std::move(next);
    } catch (const std::exception &e) {
        notify("Projeto aberto, mas a lista de recentes nao foi salva: " + std::string(e.what()),
               MessageLevel::Warning, "Projetos recentes");
    }
}
void EditorApp::removeRecent(const std::filesystem::path &file) {
    try {
        std::unique_ptr<FileLock> lock;
        auto next = recents_;
        if (!recentsFile_.empty()) {
            lock = std::make_unique<FileLock>(recentsFile_.parent_path() / "recent-projects.lock");
            next = RecentProjects::load(recentsFile_);
        }
        next.forget(file);
        next.save(recentsFile_);
        next.warning.clear();
        recents_ = std::move(next);
        notify("Referencia removida dos recentes. Os arquivos do projeto foram preservados.",
               MessageLevel::Info, "Projetos recentes");
    } catch (const std::exception &e) {
        notify(e.what(), MessageLevel::Error, "Remover dos recentes");
    }
}
void EditorApp::homePanel() {
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize({float(GetScreenWidth()), float(GetScreenHeight())});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {32, 28});
    ImGui::Begin("Inicio | First Engine", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings);
    ImGui::TextUnformatted("FIRST ENGINE");
    ImGui::TextDisabled("Editor %s | Crie, teste e distribua seu projeto 3D.", engine::engineVersion);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ImGui::BeginTable("Abertura", 2, ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Comecar", ImGuiTableColumnFlags_WidthFixed, 270);
        ImGui::TableSetupColumn("Recentes", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted("Comecar");
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12, 12});
        ImGui::BeginChild("AcoesInicio", {0, 400}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
        const float width = ImGui::GetContentRegionAvail().x - 16;
        if (ImGui::Button("Novo projeto", {width, 38}))
            request(Action::NewProject);
        ImGui::TextWrapped("Escolha o nome e o local. Uma nova pasta sera criada com a cena inicial.");
        ImGui::Spacing();
        if (ImGui::Button("Abrir projeto", {width, 38}))
            request(Action::OpenProject);
        ImGui::TextWrapped("Selecione o arquivo .engine.json de um projeto existente.");
        ImGui::Spacing();
        if (ImGui::Button("Abrir demonstracao", {width, 38}))
            request(Action::Demo);
        ImGui::TextWrapped("Experimente a clareira criada no Blender.");
        ImGui::Spacing();
        if (ImGui::Button("Demonstracao integrada", {width, 38}))
            request(Action::IntegratedDemo);
        ImGui::TextWrapped("Personagem, duas areas, terreno, agua, interacoes, audio, bolsa e partidas.");
        ImGui::EndChild();
        ImGui::PopStyleVar();
        if (hasDocument_) {
            ImGui::Separator();
            ImGui::TextWrapped("Em edicao: %s%s", document_.name.c_str(), dirty_ ? " *" : "");
            if (ImGui::Button("Voltar a edicao", {width, 38}))
                home_ = false;
        }
        ImGui::Spacing();
        if (ImGui::Button("Sair do editor", {width, 32}))
            request(Action::Quit);
        ImGui::Spacing();
        if (ImGui::Button("Recuperar edicoes...", {width, 32}))
            refreshRecovery(true);
        if (ImGui::Button("Reparar recursos de um projeto...", {width, 32}))
            beginRepair({});
        ImGui::TableNextColumn();
        ImGui::Indent(16);
        ImGui::TextUnformatted("Projetos recentes");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputTextWithHint("##BuscaRecentes", "Buscar por nome ou caminho", recentSearch_.data(),
                                 recentSearch_.size());
        ImGui::TextDisabled("Remover da lista preserva todos os arquivos.");
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12, 12});
        ImGui::BeginChild("ListaRecentes", {0, std::max(150.f, ImGui::GetContentRegionAvail().y - 105)},
                          ImGuiChildFlags_Borders);
        const auto query = folded(recentSearch_.data());
        ImGuiTextFilter filter(query.c_str());
        std::optional<std::filesystem::path> remove;
        bool matched = false;
        // Opening a project can reorder the registry. Iterate a snapshot, applying removal after the loop.
        const auto entries = recents_.entries;
        for (const auto &entry : entries) {
            const auto text = folded(entry.title + " " + entry.file.u8string());
            if (!filter.PassFilter(text.c_str()))
                continue;
            matched = true;
            ImGui::PushID(entry.file.u8string().c_str());
            std::error_code ec;
            const bool available = std::filesystem::is_regular_file(entry.file, ec);
            ImGui::TextUnformatted(entry.title.c_str());
            ImGui::TextWrapped("%s", entry.file.u8string().c_str());
            if (!available) {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1, .71f, .37f, 1});
                ImGui::TextWrapped("Caminho indisponivel. Localize o projeto ou remova a referencia.");
                ImGui::PopStyleColor();
            } else {
                const auto timestamp = static_cast<std::time_t>(entry.opened);
                std::tm time{};
#ifdef _WIN32
                const bool validTime = localtime_s(&time, &timestamp) == 0;
#else
                const bool validTime = localtime_r(&timestamp, &time) != nullptr;
#endif
                char date[64]{};
                if (validTime && std::strftime(date, sizeof(date), "%d/%m/%Y %H:%M", &time))
                    ImGui::TextDisabled("Ultima abertura: %s", date);
            }
            if (ImGui::Button("Abrir")) {
                requestedPath_ = entry.file;
                request(Action::OpenSelectedProject);
            }
            ImGui::SameLine();
            if (ImGui::Button("Remover da lista"))
                remove = entry.file;
            ImGui::Separator();
            ImGui::PopID();
        }
        if (!matched)
            ImGui::TextWrapped(entries.empty()
                                   ? "Nenhum projeto recente. Crie ou abra um projeto para comecar."
                                   : "Nenhum projeto corresponde a busca.");
        ImGui::EndChild();
        ImGui::PopStyleVar();
        if (remove)
            removeRecent(*remove);
        ImGui::Unindent(16);
        ImGui::EndTable();
    }
    ImGui::Separator();
    if (statusLevel_ == MessageLevel::Info && messages_.entries().empty())
        ImGui::TextDisabled("Projetos abrem sua cena inicial. Salve suas alteracoes antes de trocar.");
    else {
        const auto color = statusLevel_ == MessageLevel::Error     ? ImVec4{1, .48f, .42f, 1}
                           : statusLevel_ == MessageLevel::Warning ? ImVec4{1, .75f, .4f, 1}
                                                                   : ImVec4{.8f, .85f, .84f, 1};
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::TextWrapped("%s", status_.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleVar();
}
} // namespace editor
