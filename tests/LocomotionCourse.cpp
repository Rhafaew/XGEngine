#include "engine/CollisionWorld.hpp"
#include "engine/SceneRenderer.hpp"
#include "game/SceneSession.hpp"
#include "game/SceneTravel.hpp"
#include <future>
#include <atomic>
#include <thread>
#include <algorithm>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define CloseWindow Win32CloseWindow
#define ShowCursor Win32ShowCursor
#include <windows.h>
#undef CloseWindow
#undef ShowCursor
#endif
#include "raymath.h"
#include <cmath>
#include <fstream>
#include <iostream>

namespace {
struct Station { const char *name; float x, z, seconds; };
const Station stations[] = {{"step",0,3,1.5f},{"block",-4,2,1.f},{"roof",4,2,5.f},
                            {"curve",-8,1,1.1f},{"water",9,2,8.f}};
struct Result {
    Vector3 end{};
    float apex=-100, initialCameraDistance=0;
    bool crouched=false, dry=false;
    bool grounded=false, blockedStand=false, shallow=false, deep=false, contact=false;
};
Result run(engine::SceneDocument scene,const Station &station,int fps,std::ofstream &csv,const std::filesystem::path &reference,bool profile) {
    scene.spawn={station.x,.08f,station.z};
    game::SceneSession session;
    session.reset(scene,engine::sceneCollisions(scene));
    for(int i=0;i<fps;++i) session.update(1.f/fps,{});
    const std::string name=station.name;
    std::unique_ptr<engine::SceneRenderer> renderer;
    if (fps==60 && (profile || (!reference.empty() && (name=="block" || name=="curve" || name=="water")))) {
        renderer=std::make_unique<engine::SceneRenderer>();
        renderer->load(scene);
    }
    std::vector<double> frameTimes;
    Result r;
    auto previous = session.locomotion();
    if(previous.stepSounds) throw std::runtime_error("Passos parado: "+name);
    for(int i=0;i<std::lround(station.seconds*fps);++i) {
        const float t=float(i)/fps;
        engine::MovementInput move;
        move.direction={0,0,1};
        if(name=="water" && t>=4.f) move.direction.z=-1;
        move.jumpPressed=name=="block" && i==0;
        move.sprint=name=="curve" || (name=="water" && t>2);
        move.crouch=name=="roof" && t<1.5f;
        const double start=GetTime();
        session.update(1.f/fps,move,name=="curve"?Vector2{240.f/fps,0}:Vector2{},0,i==0);
        if (profile && renderer) {
            const auto camera=session.camera();
            const auto &doc=session.renderDocument();
            renderer->prepareLighting(doc,camera,false,[&](Shader shader){session.draw(shader,true);});
            BeginDrawing();
            ClearBackground(doc.background);
            BeginMode3D(camera);
            renderer->draw(doc,camera.position);
            session.draw(renderer->shader());
            renderer->finishLighting();
            renderer->drawWater(doc,camera,t);
            EndMode3D();
            EndDrawing();
            frameTimes.push_back((GetTime()-start)*1000);
        }
        if (!reference.empty() && renderer && i==(name=="water" ? 95 : name=="block" ? 20 : 34)) {
            const auto feet=session.position();
            const auto target=Vector3Add(feet,{0,.85f,0});
            Camera3D camera{Vector3Add(target,{3,1.1f,2.6f}),target,{0,1,0},48,CAMERA_PERSPECTIVE};
            const auto &doc=session.renderDocument();
            const auto buffer=LoadRenderTexture(720,405);
            if (!IsRenderTextureValid(buffer)) throw std::runtime_error("Falha no alvo da referencia.");
            renderer->prepareLighting(doc,camera,false,[&](Shader shader){session.draw(shader,true);});
            BeginTextureMode(buffer);
            ClearBackground(doc.background);
            BeginMode3D(camera);
            renderer->draw(doc,camera.position);
            // The reference camera observes the actor independently of the player camera.
            session.draw(renderer->shader(),true);
            renderer->finishLighting();
            renderer->drawWater(doc,camera,t);
            EndMode3D();
            EndTextureMode();
            auto image=LoadImageFromTexture(buffer.texture);
            ImageFlipVertical(&image);
            const bool saved=ExportImage(image,(reference/(name+".png")).u8string().c_str());
            UnloadImage(image);
            UnloadRenderTexture(buffer);
            if (!saved) throw std::runtime_error("Falha ao gravar referencia.");
        }
        const auto sample=session.locomotion();
        const auto sounds=sample.stepSounds-previous.stepSounds;
        const bool walking=previous.grounded && sample.grounded && !sample.swimming &&
            std::hypot(sample.velocity.x,sample.velocity.z)>.1f;
        if(sounds!=unsigned(walking ? sample.clipContacts : 0))
            throw std::runtime_error("Som fora do contato no percurso: "+name);
        previous=sample;
        const auto cam=session.camera();
        r.end=session.position();
        if(i==0) r.initialCameraDistance=Vector3Distance(cam.position,Vector3Add(r.end,{0,1.62f,0}));
        r.dry=session.waterState()==engine::WaterState::Dry;
        r.crouched=session.progress().player.crouched;
        r.apex=std::max(r.apex,r.end.y);
        r.grounded=sample.grounded;
        r.contact|=sample.feet[0].contact || sample.feet[1].contact;
        r.blockedStand|=name=="roof" && !move.crouch && session.progress().player.crouched;
        r.shallow|=session.waterState()==engine::WaterState::Wading;
        r.deep|=sample.swimming;
        if(!std::isfinite(Vector3Length(cam.position)) || !std::isfinite(Vector3Length(r.end)) || sample.clip.empty())
            throw std::runtime_error("Amostra invalida: "+name);
        if(csv.is_open()) csv<<name<<','<<fps<<','<<t<<','<<r.end.x<<','<<r.end.y<<','<<r.end.z
            <<','<<sample.velocity.x<<','<<sample.velocity.y<<','<<sample.velocity.z<<','<<sample.clip<<','<<sample.phase
            <<','<<sample.feet[0].contact<<','<<sample.feet[1].contact<<','<<cam.position.x<<','<<cam.position.y<<','<<cam.position.z<<','<<sample.clipContacts<<','<<sounds<<'\n';
    }
    if ((name=="step" || name=="curve" || name=="roof") && !previous.stepSounds)
        throw std::runtime_error("Nenhum passo reproduzido: "+name);
    if (!frameTimes.empty()) {
        std::sort(frameTimes.begin(),frameTimes.end());
        std::cout<<"F4-T01 "<<name<<" frames="<<frameTimes.size()<<" p95_ms="
                 <<frameTimes[std::size_t(std::ceil(.95*frameTimes.size()))-1]<<" max_ms="<<frameTimes.back()<<"\n";
    }
    return r;
}
}
int main(int argc,char **argv) {
    SetConfigFlags(FLAG_WINDOW_HIDDEN);
    InitWindow(320,180,"Percurso de locomocao");
    int failures=0;
    try {
        std::filesystem::path reference;
        if (argc==3 && std::string(argv[1])=="--referencia") {
            reference=std::filesystem::u8path(argv[2]);
            std::filesystem::create_directories(reference);
        }
        std::ofstream csv;
        const bool profile=argc==2 && std::string(argv[1])=="--perfil";
        if(argc==2 && !profile) {
            csv.open(argv[1]);
            csv.exceptions(std::ios::badbit|std::ios::failbit);
            csv<<"station,fps,time,x,y,z,vx,vy,vz,clip,phase,right_contact,left_contact,camera_x,camera_y,camera_z,clip_contacts,step_sounds\n";
        }
        const auto courseFile = argc==3 && std::string(argv[1])=="--scene" ? std::filesystem::u8path(argv[2]) :
            std::filesystem::path(__FILE__).parent_path().parent_path()/"assets/engine-demo/Scenes/Percurso.scene.json";
        const auto scene=engine::SceneDocument::load(courseFile);
        if (profile) {
            const auto folder=std::filesystem::path(__FILE__).parent_path().parent_path()/"assets/engine-demo/Scenes";
            const auto beach=folder/"Praia.scene.json", forest=folder/"Floresta.scene.json";
            auto initial=engine::SceneDocument::load(beach);
            game::SceneSession session;
            session.reset(initial,engine::sceneCollisions(initial));
            game::SceneTravel travel;
            travel.begin(initial,beach,folder.parent_path());
            for (const auto &target : {forest,beach}) {
#ifdef _WIN32
                const auto hwnd=static_cast<HWND>(GetWindowHandle());
                std::atomic<bool> finished{false};
                std::promise<void> ready;
                auto ping=std::async(std::launch::async,[&] {
                    double longest = 0;
                    ready.set_value();
                    do {
                        const auto start = std::chrono::steady_clock::now();
                        DWORD_PTR reply{};
                        if (!SendMessageTimeoutW(hwnd,WM_NULL,0,0,SMTO_BLOCK,30000,&reply))
                            throw std::runtime_error("Janela nao respondeu ao WM_NULL.");
                        longest = std::max(longest, std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    } while (!finished);
                    return longest;
                });
                ready.get_future().wait();
#endif
                travel.queue({engine::BehaviorActionType::ChangeScene,{},target,{}});
                while (travel.loading()) {
                    travel.process(session);
                    PollInputEvents();
                }
#ifdef _WIN32
                finished = true;
#endif
                const auto &sample=travel.lastTransition();
                std::cout<<"F4-T01 "<<target.stem().string()<<" total_ms="<<sample.totalMs
                         <<" read_ms="<<sample.readMs<<" graphics_ms="<<sample.graphicsMs
                         <<" collision_ms="<<sample.collisionMs<<" session_ms="<<sample.sessionMs;
#ifdef _WIN32
                while (ping.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) PollInputEvents();
                std::cout<<" janela_ms="<<ping.get();
#endif
                std::cout<<"\n";
                if (!travel.error().empty()) throw std::runtime_error(travel.error());
            }
        }
        // A delayed frame and the simulation time actually accepted by the physics
        // controller must report the same displacement, speed and animation phase.
        auto delayedFrame = [&](float dt) {
            game::SceneSession session;
            session.reset(scene,engine::sceneCollisions(scene));
            for(int n=0;n<60;++n) session.update(1.f/60,{});
            engine::MovementInput walk; walk.direction={1,0,0};
            session.update(dt,walk);
            return session.locomotion();
        };
        const auto normal=delayedFrame(.1f), delayed=delayedFrame(.2f);
        if(Vector3Distance(normal.velocity,delayed.velocity)>.01f || std::abs(normal.phase-delayed.phase)>.01f) {
            std::cerr<<"FAIL delayed frame: "<<normal.velocity.x<<" vs "<<delayed.velocity.x<<" m/s\n";
            ++failures;
        }
        for(const auto &s:stations) {
            Result baseline;
            for(int fps:{60,30,144}) {
                auto r=run(scene,s,fps,csv,reference,profile);
                if(fps==60) baseline=r;
                const std::string name=s.name;
                bool ok=Vector3Distance(baseline.end,r.end)<.22f;
                if(name=="step") ok &= r.grounded && std::abs(r.end.y-.5f)<.05f && r.initialCameraDistance<3.2f;
                if(name=="block") ok &= r.grounded && std::abs(r.end.y-1.25f)<.06f && r.apex>1.3f;
                if(name=="roof") ok &= r.blockedStand && !r.crouched && r.end.z<-2;
                if(name=="curve") ok &= r.contact && r.apex>.7f && r.end.x>s.x+.3f;
                if(name=="water") ok &= r.shallow && r.deep && r.dry && r.end.z>0;
                std::cout<<(ok?"OK ":"FAIL ")<<name<<" fps="<<fps<<" end="<<r.end.x<<","<<r.end.y<<","<<r.end.z<<" apex="<<r.apex<<"\n";
                failures+=!ok;
            }
        }
    } catch(const std::exception &e) {std::cerr<<e.what()<<'\n';++failures;}
    CloseWindow();
    return failures?1:0;
}
