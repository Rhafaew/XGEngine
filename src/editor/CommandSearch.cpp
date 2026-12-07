#include "editor/EditorApp.hpp"
#include "editor/ComponentCommands.hpp"
#include "editor/TextSearch.hpp"
#include "imgui.h"
#include <functional>
#include <sstream>

namespace editor {
namespace {
std::string searchText(const std::string &text) {
    const auto lower=folded(text);
    std::string result;
    for(size_t i=0;i<lower.size();++i) {
        if(static_cast<unsigned char>(lower[i])==0xc3 && i+1<lower.size()) {
            const auto n=static_cast<unsigned char>(lower[i+1]);
            char plain=0;
            if(n>=0xa0 && n<=0xa5) plain='a';
            else if(n==0xa7) plain='c';
            else if(n>=0xa8 && n<=0xab) plain='e';
            else if(n>=0xac && n<=0xaf) plain='i';
            else if(n>=0xb2 && n<=0xb6) plain='o';
            else if(n>=0xb9 && n<=0xbc) plain='u';
            if(plain) {result+=plain;++i;continue;}
        }
        result+=lower[i];
    }
    return result;
}
struct Result {
    std::string label;
    std::function<void()> run;
    const char *reason;
};
}
void EditorApp::commandSearch(bool open) {
    constexpr auto title="Buscar comandos e componentes";
    if(open) {
        commandQuery_.fill(0);
        commandRow_=0;
        ImGui::OpenPopup(title);
    }
    ImGui::SetNextWindowSize({std::min(550.f,ImGui::GetIO().DisplaySize.x-20),0},ImGuiCond_Always);
    if(!ImGui::BeginPopupModal(title,nullptr,ImGuiWindowFlags_AlwaysAutoResize)) return;
    if(ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::SetNextItemWidth(-1);
    const bool changed=ImGui::InputTextWithHint("##Busca","Buscar por nome ou acao...",commandQuery_.data(),commandQuery_.size());
    if(changed) commandRow_=0;
    std::vector<std::string> words;
    std::istringstream query(searchText(commandQuery_.data()));
    for(std::string word;query>>word;) words.push_back(word);
    std::vector<Result> results;
    const auto add=[&](std::string label,std::function<void()> run,const char *reason=nullptr) {
        const auto text=searchText(label);
        if(std::all_of(words.begin(),words.end(),[&](const auto &word){return text.find(word)!=std::string::npos;}))
            results.push_back({std::move(label),std::move(run),reason});
    };
    add("Criar objeto | Ponto de entrada",[this]{createEntryPoint();});
    add("Criar objeto | Item coletavel",[this]{createCollectible();});
    add("Criar objeto | Exemplo de mecanismo",[this]{createBehaviorExample();});
    add("Criar objeto | Bloco",[this]{addPrimitive(false);});
    add("Criar objeto | Chao",[this]{addPrimitive(true);});
    const auto selected=std::find_if(document_.objects.begin(),document_.objects.end(),
        [&](const auto &o){return selection_.size()==1 && o.id==selection_.active();});
    const bool one=selected!=document_.objects.end();
    const bool editable=one && selectionEditable(document_,selection_.ids());
    const auto *prefab=one ? engine::prefabFor(document_,selected->id) : nullptr;
    for(const auto &entry:engine::componentCatalog()) {
        if(entry.required) continue;
        const char *reason=!one ? "Selecione um objeto." : !editable ? "Mostre e desbloqueie a subarvore." :
            componentAddRestriction(document_,*selected,entry.type,prefab && prefab->root==selected->id);
        add(std::string("Adicionar componente | ")+entry.name,[this,type=entry.type]{
            const auto before=document_;
            addEditorComponent(document_,selection_.active(),type);
            history(before);
            layout_.inspectorTab=0;
            notify("Componente adicionado ao objeto selecionado.");
        },reason);
    }
    add("Criar objeto | Grupo vazio",[this]{organizeHierarchy(HierarchyAction::EmptyGroup);});
    add("Projeto | Novo projeto",[this]{request(Action::NewProject);});
    add("Projeto | Abrir projeto",[this]{request(Action::OpenProject);});
    add("Projeto | Compilar e distribuir jogo",[this]{exportPopup_=true;},project_?nullptr:"Abra um projeto.");
    add("Cena | Nova cena",[this]{request(Action::New);});
    add("Cena | Abrir ou importar",[this]{request(Action::Open);});
    add("Cena | Salvar",[this]{save(false);});
    add("Cena | Salvar como",[this]{save(true);});
    add("Cena | Testar",[this]{play();},distribution_.running() || healthBusy() ? "Aguarde a operacao em andamento." : nullptr);
    add("Editar | Desfazer",[this]{undo(false);},edits_.undoCount()?nullptr:"Sem edicao para desfazer.");
    add("Editar | Refazer",[this]{undo(true);},edits_.redoCount()?nullptr:"Sem edicao para refazer.");
    add("Viewport | Enquadrar cena",[this]{frameCamera(true);});
    add("Viewport | Enquadrar selecao",[this]{frameCamera(false);},selection_.size()?nullptr:"Selecione um objeto.");
    std::stable_partition(results.begin(),results.end(),[](const auto &r){return !r.reason;});
    const int count=int(std::count_if(results.begin(),results.end(),[](const auto &r){return !r.reason;}));
    commandRow_=std::clamp(commandRow_,0,std::max(0,count-1));
    const int step=int(ImGui::IsKeyPressed(ImGuiKey_DownArrow))-int(ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    if(count && step) commandRow_=(commandRow_+step+count)%count;
    std::function<void()> run;
    ImGui::BeginChild("Resultados",{0,ImGui::GetTextLineHeightWithSpacing()*9});
    for(int i=0;i<int(results.size());++i) {
        const auto &r=results[i];
        ImGui::BeginDisabled(r.reason!=nullptr);
        if(ImGui::Selectable(r.label.c_str(),!r.reason && i==commandRow_)) run=r.run;
        if(i==commandRow_ && (step || changed || ImGui::IsWindowAppearing())) ImGui::SetScrollHereY();
        ImGui::EndDisabled();
        if(r.reason && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s",r.reason);
    }
    if(results.empty()) ImGui::TextDisabled("Nenhum comando encontrado.");
    ImGui::EndChild();
    if(one) ImGui::TextDisabled("Selecao: %s",selected->name.c_str());
    if(!count && !results.empty()) ImGui::TextWrapped("%s",results.front().reason);
    ImGui::TextDisabled("Setas: selecionar    Enter: executar    Esc: fechar");
    if(count && (ImGui::IsKeyPressed(ImGuiKey_Enter,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false))) run=results[commandRow_].run;
    if(run || ImGui::IsKeyPressed(ImGuiKey_Escape,false)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if(run) {
        try {run();} catch(const std::exception &e){notify(e.what(),MessageLevel::Error,title);}
    }
}
}
