#include "editor/EditorWindow.hpp"
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
namespace fs=std::filesystem;
using namespace editor;
void require(bool ok,const char *message) { if(!ok)throw std::runtime_error(message); }
std::string read(const fs::path &p){std::ifstream in(p);return {std::istreambuf_iterator<char>(in),{}};}
int main() {
    const auto folder=fs::temp_directory_path()/("engine-window-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(folder);
    const auto file=folder/"janela.json";
    std::vector<std::pair<std::string,std::function<void()>>> cases{
        {"arquivo ausente e modo isolado nao gravam preferencias",[&]{
            require(!loadEditorWindow(file).found && !fs::exists(file),"Leitura criou arquivo.");
            saveEditorWindow({},{});require(!loadEditorWindow({}).found,"Modo isolado carregou estado.");
        }},
        {"estado normal e maximizado preservam tamanho restaurado",[&]{
            for(bool max:{false,true}) {
                saveEditorWindow(file,{-1500,45,1280,800,max});
                const auto l=loadEditorWindow(file);
                require(l.found && l.warning.empty() && l.state.x==-1500 && l.state.y==45 &&
                    l.state.width==1280 && l.state.height==800 && l.state.maximized==max,"Estado perdeu dados.");
            }
        }},
        {"estado invalido e falha de escrita preservam arquivo anterior",[&]{
            const auto before=read(file);bool rejected=false;
            try {saveEditorWindow(file,{0,0,0,0,false});}catch(...){rejected=true;}
            require(rejected && read(file)==before,"Estado invalido substituiu arquivo.");
            fs::create_directory(folder/"bloqueado");rejected=false;
            try{saveEditorWindow(folder/"bloqueado",{});}catch(...){rejected=true;}
            require(rejected && fs::is_directory(folder/"bloqueado"),"Falha de destino nao foi detectada.");
            for(const auto &p:fs::directory_iterator(folder))require(p.path().extension()!=".tmp","Temporario abandonado.");
        }},
        {"arquivo corrompido nao e sobrescrito na leitura",[&]{
            {std::ofstream out(file);out<<"{invalido";}
            const auto before=read(file),warning=loadEditorWindow(file).warning;
            require(!warning.empty()&&!loadEditorWindow(file).found&&read(file)==before,"Corrupcao nao preservada.");
        }},
        {"monitor removido reposiciona janela dentro da area util",[]{
            const auto s=fitEditorWindow({-5000,3000,1800,1200,true},0,40,1366,728);
            require(s.x==0&&s.y==40&&s.width==1366&&s.height==728&&s.maximized,"Janela ficou fora da tela.");
        }},
        {"monitor negativo e tela pequena continuam acessiveis",[]{
            const auto s=fitEditorWindow({-1800,80,1200,750,false},-1920,0,1920,1040);
            require(s.x==-1800&&s.y==80&&s.width==1200,"Monitor secundario foi ignorado.");
            const auto small=fitEditorWindow({},0,0,800,600);
            require(small.x==0&&small.y==0&&small.width==800&&small.height==600,"Tela pequena excedida.");
        }},
#ifdef _WIN32
        {"Win32 restaura normal maximizado e minimizado preservando retangulo",[]{
            const auto window=CreateWindowExW(0,L"STATIC",L"Engine window test",WS_OVERLAPPEDWINDOW,
                80,80,1200,760,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            require(window!=nullptr,"Janela de ensaio indisponivel.");
            try {
                EditorWindowState normal;
                require(restoreEditorWindow(window,{80,80,1200,760,false}) && captureEditorWindow(window,normal),"Restauro normal falhou.");
                require(!normal.maximized&&normal.width==1200&&normal.height==760,"Tamanho restaurado incorreto.");
                auto max=normal;max.maximized=true;
                require(restoreEditorWindow(window,max),"Maximizar falhou.");
                EditorWindowState captured;
                require(captureEditorWindow(window,captured)&&captured.maximized&&captured.width==normal.width,
                    "Maximizacao substituiu tamanho normal.");
                ShowWindow(window,SW_MINIMIZE);
                require(captureEditorWindow(window,captured)&&captured.maximized,"Minimizar apagou maximizacao.");
                captured.maximized=false;
                require(restoreEditorWindow(window,captured)&&captureEditorWindow(window,captured)&&!captured.maximized,
                    "Voltar ao normal falhou.");
            } catch (...) {DestroyWindow(window);throw;}
            DestroyWindow(window);
        }},
#endif
    };
    int failures=0;
    for(const auto &c:cases)try{c.second();std::cout<<"[OK] "<<c.first<<'\n';}
        catch(const std::exception &e){++failures;std::cerr<<"[FAIL] "<<c.first<<": "<<e.what()<<'\n';}
    // This directory is freshly created by this process and never contains user files.
    if(folder.parent_path()==fs::temp_directory_path()&&folder.filename().string().find("engine-window-")==0)
        fs::remove_all(folder);
    std::cout<<cases.size()<<" verificacoes, "<<failures<<" falhas.\n";
    return failures?1:0;
}
