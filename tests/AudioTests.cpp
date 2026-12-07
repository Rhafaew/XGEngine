#include "RuntimeFixture.hpp"
#include "AudioFixture.hpp"
#include "editor/RecoveryStore.hpp"
#include "engine/CollisionWorld.hpp"
#include "engine/Prefab.hpp"
#include "engine/ProjectDocument.hpp"
#include "engine/SceneAudio.hpp"
#include "engine/SceneComponents.hpp"
#include "engine/SceneGraph.hpp"
#include "game/SceneSession.hpp"
#include "raymath.h"
#include <atomic>
#include <cmath>
#include <functional>
#include <iostream>
#include <nlohmann/json.hpp>
#include <thread>
using namespace engine;
namespace fs = std::filesystem;
namespace {
void require(bool v, const char *s) {
  if (!v)
    throw std::runtime_error(s);
}
template <class F> bool fails(F f) {
  try {
    f();
    return false;
  } catch (const std::exception &) {
    return true;
  }
}
bool near(float a, float b) { return std::abs(a - b) < .0001f; }
SceneDocument source(const fs::path &file) {
  SceneDocument s;
  SceneObject o;
  o.id = "speaker";
  o.name = "Fonte";
  o.local = true;
  o.audioSource.emplace();
  o.audioSource->file = file;
  s.objects.push_back(o);
  s.audio.emplace();
  s.audio->cues[0].file = file;
  return s;
}
} // namespace
int main() {
  const auto root =
      fs::temp_directory_path() / fs::u8path("engine-audio-" + newSceneId());
  fs::create_directories(root);
  const auto file = root / "clip.wav";
  writeAudioFixture(file);
  const auto clip = std::make_shared<AudioClip>(readAudioClip(file));
  int errors = 0;
  const std::vector<std::pair<const char *, std::function<void()>>> cases{
      {"PCM16 mono preserva taxa frames e amplitude",
       [&] {
         require(clip->sampleRate == 24000 && clip->channels == 1 &&
                     clip->frames() == 2400 && clip->samples[0] == 8192 &&
                     near(float(clip->seconds()), .1f),
                 "PCM incorreto.");
       }},
      {"PCM16 estereo preserva canais e sinal",
       [&] {
         auto p = root / "stereo.wav";
         writeAudioFixture(p, audioFixture(48000, 2));
         auto c = readAudioClip(p);
         require(c.channels == 2 && c.samples[1] == -4096,
                 "Canais incorretos.");
       }},
      {"arquivo ausente gera diagnostico",
       [&] {
         require(fails([&] { readAudioClip(root / "missing.wav"); }),
                 "Aceitou ausente.");
       }},
      {"RIFF e tamanho declarados sao obrigatorios",
       [&] {
         for (int i : {0, 4, 8}) {
           auto b = audioFixture();
           b[i] ^= 1;
           auto p = root / "header.wav";
           writeAudioFixture(p, b);
           require(fails([&] { readAudioClip(p); }),
                   "Aceitou cabecalho adulterado.");
         }
       }},
      {"formatos comprimidos bits canais e taxas invalidos recusados",
       [&] {
         for (int i : {20, 22, 24, 28, 32, 34}) {
           auto b = audioFixture();
           b[i] = 0;
           auto p = root / "fmt.wav";
           writeAudioFixture(p, b);
           require(fails([&] { readAudioClip(p); }),
                   "Aceitou formato invalido.");
         }
       }},
      {"dados truncados blocos gigantes e alinhamento invalidos",
       [&] {
         for (int n : {1, 2, 20, 43, 44}) {
           auto b = audioFixture();
           b.resize(n);
           auto p = root / "trunc.wav";
           writeAudioFixture(p, b);
           require(fails([&] { readAudioClip(p); }), "Aceitou truncado.");
         }
         auto b = audioFixture();
         b[43] = 255;
         auto p = root / "chunk.wav";
         writeAudioFixture(p, b);
         require(fails([&] { readAudioClip(p); }), "Aceitou bloco gigante.");
       }},
      {"30 segundos limite e excesso rejeitado",
       [&] {
         auto p = root / "duration.wav";
         writeAudioFixture(p, audioFixture(8000, 1, 240000));
         require(readAudioClip(p).frames() == 240000, "Recusou limite.");
         writeAudioFixture(p, audioFixture(8000, 1, 240001));
         require(fails([&] { readAudioClip(p); }), "Aceitou mais de 30s.");
       }},
      {"bloco desconhecido com padding aceito",
       [&] {
         auto b = audioFixture();
         b.insert(b.begin() + 12, {'J', 'U', 'N', 'K', 1, 0, 0, 0, 42, 0});
         const auto n = unsigned(b.size() - 8);
         for (int i = 0; i < 4; ++i)
           b[4 + i] = (n >> (8 * i)) & 255;
         auto p = root / "junk.wav";
         writeAudioFixture(p, b);
         require(readAudioClip(p).frames() == 2400, "Padding invalido.");
       }},
      {"formato e data duplicados recusados",
       [&] {
         for (bool fmt : {true, false}) {
           auto b = audioFixture();
           std::vector<unsigned char> part(b.begin() + (fmt ? 12 : 36),
                                           b.begin() +
                                               (fmt ? 36 : int(b.size())));
           b.insert(b.end(), part.begin(), part.end());
           const auto n = unsigned(b.size() - 8);
           for (int i = 0; i < 4; ++i)
             b[4 + i] = (n >> (8 * i)) & 255;
           auto p = root / "duplicate.wav";
           writeAudioFixture(p, b);
           require(fails([&] { readAudioClip(p); }), "Aceitou duplicado.");
         }
       }},
      {"importacao reutiliza hash e nao colide por nome",
       [&] {
         auto a = importAudio(file, root / "project");
         auto b = importAudio(file, root / "project");
         const auto renamed = root / "Alias.wav";
         writeAudioFixture(renamed);
         require(importAudio(renamed, root / "project") == a,
                 "Nome diferente duplicou conteudo identico.");
         auto bytes = audioFixture();
         bytes[44] = 17;
         auto other = root / "other/clip.wav";
         writeAudioFixture(other, bytes);
         auto c = importAudio(other, root / "project");
         require(a == b && c != a && fs::is_regular_file(a),
                 "Importacao colidiu.");
       }},
      {"importacao corrompida nao cria recurso",
       [&] {
         auto p = root / "bad.wav";
         writeAudioFixture(p, {1, 2, 3});
         require(fails([&] { importAudio(p, root / "badproject"); }) &&
                     !fs::exists(root / "badproject"),
                 "Criou recurso invalido.");
       }},
      {"mixer ganho master e silencio",
       [&] {
         AudioMixer m;
         m.master(.5f);
         m.play(clip, .4f, true);
         float b[32];
         m.mix(b, 16);
         require(near(b[8], .05f) && near(b[9], .05f), "Ganho incorreto.");
         m.master(0);
         m.mix(b, 16);
         for (float v : b)
           require(v == 0, "Mute vazou.");
       }},
      {"grupo explicito isola uma fonte pontual e uma fonte em loop",
       [&] {
         AudioSourceOptions bird, machine;
         bird.looping=false;
         bird.group=AudioGroup::Environment;
         machine.looping=true;
         machine.group=AudioGroup::Interactions;
         AudioMixer mixer;
         mixer.master(1);
         mixer.play(clip,.4f,bird.looping,false,{},1,20,1,sourceGroup(bird));
         mixer.play(clip,.8f,machine.looping,false,{},1,20,1,sourceGroup(machine));
         float samples[32];
         mixer.solo(AudioGroup::Environment);
         mixer.mix(samples,16);
         require(near(samples[8],.1f),"Solo perdeu ambiente pontual.");
         mixer.solo(AudioGroup::Interactions);
         mixer.mix(samples,16);
         require(near(samples[8],.2f),"Solo perdeu interacao em loop.");
         mixer.solo(AudioGroup::Steps);
         mixer.mix(samples,16);
         require(near(samples[8],0),"Fontes vazaram no grupo de passos.");
       }},
      {"grupos aplicam ganhos independentes e solo reversivel",
       [&] {
         AudioMixer mixer;
         mixer.master(1);
         mixer.groupVolumes({.25f,.5f,.125f});
         for (auto group : {AudioGroup::Environment, AudioGroup::Steps, AudioGroup::Interactions})
           mixer.play(clip, 1, true, false, {}, 1, 20, 1, group);
         float samples[32];
         mixer.solo(AudioGroup::Steps);
         mixer.mix(samples, 16);
         require(near(samples[8], .125f), "Solo de passos incorreto.");
         mixer.solo(std::nullopt);
         mixer.mix(samples, 16);
         require(near(samples[8], .21875f), "Mixagem completa incorreta.");
       }},
      {"panorama direita e esquerda segue camera",
       [&] {
         for (int sign : {-1, 1}) {
           AudioMixer m;
           m.master(1);
           m.listener({{0, 0, 0}, {0, 0, -1}, {0, 1, 0}, 60, 0});
           m.play(clip, 1, true, true, {float(sign), 0, 0}, 2, 20);
           float b[4];
           m.mix(b, 2);
           require(near(b[sign > 0 ? 0 : 1], 0) && b[sign > 0 ? 1 : 0] > .24f,
                   "Pan errado.");
         }
       }},
      {"rotacao do ouvinte inverte canais",
       [&] {
         AudioMixer m;
         m.master(1);
         m.listener({{0, 0, 0}, {0, 0, 1}, {0, 1, 0}, 60, 0});
         m.play(clip, 1, true, true, {1, 0, 0}, 2, 20);
         float b[2];
         m.mix(b, 1);
         require(b[0] > .24f && b[1] == 0, "Orientacao ignorada.");
       }},
      {"atenuacao monotona e zero no limite",
       [&] {
         float previous = 1;
         for (float distance : {1.f, 5.f, 10.f, 20.f, 25.f}) {
           AudioMixer m;
           m.master(1);
           m.play(clip, 1, true, true, {0, 0, -distance}, 1, 20);
           float b[2];
           m.mix(b, 1);
           require(b[0] <= previous, "Volume cresce com distancia.");
           if (distance >= 20)
             require(b[0] == 0, "Vazou fora do alcance.");
           previous = b[0];
         }
       }},
      {"fonte movel atualiza posicao",
       [&] {
         AudioMixer m;
         m.master(1);
         auto id = m.play(clip, 1, true, true, {-1, 0, 0}, 2, 20);
         m.position(id, {1, 0, 0});
         float b[2];
         m.mix(b, 1);
         require(b[0] == 0 && b[1] > .24f, "Fonte congelada.");
       }},
      {"estereo nao posicional conserva separacao",
       [&] {
         auto c = std::make_shared<AudioClip>();
         c->channels = 2;
         c->sampleRate = 48000;
         c->samples = {8192, -4096};
         AudioMixer m;
         m.master(1);
         m.play(c, 1);
         float b[2];
         m.mix(b, 1);
         require(near(b[0], .25f) && near(b[1], -.125f), "Misturou canais.");
       }},
      {"resampling respeita duracao e loop nao termina",
       [&] {
         AudioMixer m;
         m.play(clip, 1);
         std::vector<float> b(9602);
         m.mix(b.data(), 4801);
         require(m.active() == 0 && b.back() == 0, "Duracao errada.");
         m.play(clip, 1, true);
         m.mix(b.data(), 4801);
         require(m.active() == 1 && b.back() != 0, "Loop terminou.");
       }},
      {"vozes limitadas saturacao e limpeza",
       [&] {
         AudioMixer m;
         m.master(1);
         for (int i = 0; i < 100; ++i)
           m.play(clip, 1, true);
         require(m.active() == 32, "Vozes sem limite.");
         float b[2];
         m.mix(b, 1);
         require(b[0] == 1 && b[1] == 1, "Saturacao invalida.");
         m.clear();
         m.mix(b, 1);
         require(m.active() == 0 && b[0] == 0, "Clear vazou.");
       }},
      {"parar voz nao interrompe outra",
       [&] {
         AudioMixer m;
         auto a = m.play(clip, 1, true);
         m.play(clip, 1, true);
         m.stop(a);
         require(m.active() == 1, "Parou voz errada.");
       }},
      {"passos dependem de distancia sem som parado",
       [] {
         ActionAudio a;
         a.reset({}, true, 0);
         int count = 0;
         for (int i = 1; i <= 120; ++i)
           for (auto c : a.update({i * .025f, 0, 0}, true, 0, 0, 1.f / 60))
             if (c == AudioCue::Grass)
               ++count;
         require(count == 3, "Passos nao acompanham distancia.");
         for (int i = 0; i < 180; ++i)
           require(a.update({3, 0, 0}, true, 0, 0, 1.f / 60).empty(),
                   "Passos parado.");
       }},
      {"passos estaveis em 30 60 e 144 FPS",
       [] {
         for (int fps : {30, 60, 144}) {
           ActionAudio a;
           a.reset({}, true, 0);
           int count = 0;
           for (int i = 1; i <= fps * 4; ++i)
             count +=
                 int(a.update({float(i) * 3 / fps, 0, 0}, true, 0, 0, 1.f / fps)
                         .size());
           require(count >= 14 && count <= 15, "Ritmo muda com FPS.");
         }
       }},
      {"salto e pouso so nas transicoes",
       [] {
         ActionAudio a;
         a.reset({}, true, 0);
         auto jump = a.update({0, .1f, 0}, false, 5, 0, .016f);
         require(jump.size() == 1 && jump[0] == AudioCue::Jump,
                 "Salto ausente.");
         require(a.update({0, 1, 0}, false, 2, 0, .016f).empty(),
                 "Salto repetido.");
         a.update({0, .1f, 0}, false, -3, 0, .016f);
         auto land = a.update({}, true, 0, 0, .016f);
         require(land.size() == 1 && land[0] == AudioCue::Land &&
                     a.update({}, true, 0, 0, .016f).empty(),
                 "Pouso repetido.");
       }},
      {"agua entrada unica passos e natacao",
       [] {
         ActionAudio a;
         a.reset({}, true, 0);
         auto v = a.update({}, true, 0, 1, .016f);
         require(v.size() == 1 && v[0] == AudioCue::Splash, "Entrada ausente.");
         require(a.update({}, true, 0, 1, .016f).empty(), "Splash repetido.");
         v = a.update({1, 0, 0}, true, 0, 1, .3f);
         require(v.size() == 1 && v[0] == AudioCue::Wade,
                 "Passo molhado ausente.");
         a.reset({}, false, 2);
         int count = 0;
         for (int i = 1; i <= 120; ++i)
           for (auto c : a.update({i * .02f, 0, 0}, false, 0, 2, 1.f / 60))
             if (c == AudioCue::Swim)
               ++count;
         require(count == 2, "Natacao errada.");
       }},
      {"teleporte e reset nao produzem passos",
       [] {
         ActionAudio a;
         a.reset({}, true, 0);
         require(a.update({100, 0, 0}, true, 0, 0, .016f).empty(),
                 "Teleporte disparou.");
         a.reset({100, 0, 0}, true, 0);
         require(a.update({100, 0, 0}, true, 0, 0, .016f).empty(),
                 "Reset disparou.");
       }},
      {"contatos animados substituem completamente a cadencia por distancia", [] {
         ActionAudio a;
         a.reset({}, true, 0);
         for (int i = 1; i <= 120; ++i)
           require(a.update({i * .05f, 0, 0}, true, 0, 0, 1.f / 60, 0).empty(),
                   "Distancia inventou passo fora da animacao.");
         const auto contact = a.update({6.05f, 0, 0}, true, 0, 0, 1.f / 60, 1);
         require(contact.size() == 1 && contact[0] == AudioCue::Grass,
                 "Contato do clip nao disparou passo.");
       }},
      {"contato animado nao toca parado teletransportado no ar ou nadando", [] {
         ActionAudio a;
         a.reset({}, true, 0);
         require(a.update({}, true, 0, 0, .016f, 1).empty(), "Passo bloqueado.");
         require(a.update({100, 0, 0}, true, 0, 0, .016f, 1).empty(), "Passo no teleporte.");
         a.reset({}, false, 0);
         require(a.update({.04f, 1, 0}, false, 0, 0, .016f, 1).empty(), "Passo no ar.");
         a.reset({}, true, 2);
         require(a.update({.04f, 0, 0}, true, 0, 2, .016f, 1).empty(), "Passo nadando.");
       }},
      {"contato molhado respeita apoio e nao duplica pouso", [] {
         ActionAudio a;
         a.reset({}, true, 1);
         const auto wade = a.update({.04f, 0, 0}, true, 0, 1, .016f, 1);
         require(wade.size() == 1 && wade[0] == AudioCue::Wade, "Superficie molhada perdida.");
         a.reset({}, false, 0);
         a.update({0, .1f, 0}, false, -4, 0, .016f, 0);
         const auto landing = a.update({.04f, 0, 0}, true, 0, 0, .016f, 1);
         require(landing.size() == 1 && landing[0] == AudioCue::Land, "Pouso duplicado com passo.");
       }},
      {"variacao de reproducao avanca cursor audivel e virtual igualmente", [&] {
         auto clip = std::make_shared<AudioClip>(readAudioClip(file));
         AudioMixer fast, slow;
         fast.play(clip, 1, false, false, {}, 1, 20, 2);
         slow.play(clip, 1, false, false, {}, 1, 20, .5f);
         std::vector<float> out(6000);
         fast.mix(out.data(), 3000);
         slow.mix(out.data(), 3000);
         require(fast.logicalActive() == 0 && slow.logicalActive() == 1, "Taxa nao controla duracao.");
         AudioMixer hidden;
         hidden.play(clip, 0, false, false, {}, 1, 20, 2);
         hidden.mix(out.data(), 3000);
         require(hidden.logicalActive() == 0, "Voz virtual ignorou taxa.");
         require(!hidden.play(clip, 1, false, false, {}, 1, 20, NAN), "Taxa invalida aceita.");
       }},
      {"schema v12 caminhos relativos e propriedades",
       [&] {
         auto s = source(file);
         s.objects[0].audioOverride = true;
         auto p = root / "scene.scene.json";
         s.save(p);
         auto d = SceneDocument::load(p);
         require(d.audio &&
                     sameAudioSource(s.objects[0].audioSource,
                                     d.objects[0].audioSource) &&
                     d.objects[0].audioOverride &&
                     d.audio->cues[0].file == file,
                 "Persistencia perdeu dados.");
         auto j = nlohmann::json::parse(s.serialize(p));
         require(j["version"] == 12 &&
                     j["audio"]["cues"][0]["file"] == "clip.wav",
                 "Referencia nao relativa.");
       }},
      {"versao antiga nao aceita audio novo",
       [&] {
         auto s = source(file);
         auto p = root / "old.scene.json";
         auto j = nlohmann::json::parse(s.serialize(p));
         j["version"] = 11;
         std::ofstream(p) << j;
         require(fails([&] { SceneDocument::load(p); }),
                 "Aceitou versao inconsistente.");
       }},
      {"metadados invalidos volume distancia e superficie",
       [&] {
         auto s = source(file);
         s.audio->master = NAN;
         require(fails([&] { s.validate(); }), "Aceitou NaN.");
         s.audio->master = .7f;
         s.objects[0].audioSource->range = .5f;
         require(fails([&] { s.validate(); }), "Aceitou range menor.");
         s.objects[0].audioSource->range = 20;
         s.objects[0].boxCollider.surface = FootSurface(9);
         require(fails([&] { s.validate(); }), "Aceitou superficie.");
       }},
      {"limite de fontes e clips unicos",
       [&] {
         auto s = source(file);
         for (int i = 1; i < 65; ++i) {
           auto o = s.objects[0];
           o.id = std::to_string(i);
           s.objects.push_back(o);
         }
         require(fails([&] { s.validate(); }), "Aceitou fontes demais.");
         s.objects.resize(33);
         for (int i = 0; i < 33; ++i) {
           auto p = root / ("clip-" + std::to_string(i) + ".wav");
           writeAudioFixture(p);
           s.objects[i].audioSource->file = p;
         }
         require(fails([&] { loadSceneAudio(s); }), "Aceitou clips demais.");
       }},
      {"banco limita memoria PCM agregada antes do uso",
       [&] {
         auto s = source(file);
         s.audio.reset();
         s.objects.clear();
         const auto bytes = audioFixture(96000, 2, 96000 * 30);
         for (int i = 0; i < 6; ++i) {
           auto path = root / ("large-" + std::to_string(i) + ".wav");
           writeAudioFixture(path, bytes);
           auto o = source(path).objects[0];
           o.id = std::to_string(i);
           s.objects.push_back(o);
         }
         require(fails([&] { loadSceneAudio(s); }), "Aceitou mais de 64 MiB.");
       }},
      {"mixer sincroniza comandos com renderizacao continua",
       [&] {
         AudioMixer m;
         std::atomic<bool> valid{true};
         std::thread render([&] {
           std::array<float, 2048> b;
           for (int n = 0; n < 200; ++n) {
             m.mix(b.data(), 1024);
             for (float v : b)
               if (!std::isfinite(v) || std::abs(v) > 1)
                 valid = false;
           }
         });
         for (int n = 0; n < 200; ++n) {
           m.master(float(n % 10) / 10);
           auto id = m.play(clip, .5f, true);
           m.position(id, {float(n), 0, 0});
           if (n % 3 == 0)
             m.stop(id);
           if (n % 11 == 0)
             m.clear();
         }
         render.join();
         require(valid, "Render concorrente produziu amostras invalidas.");
       }},
      {"banco deduplica referencias e valida desativados",
       [&] {
         auto s = source(file);
         require(loadSceneAudio(s).size() == 1, "Duplicou clip.");
         s.objects[0].audioSource->enabled = false;
         s.objects[0].audioSource->file = root / "absent.wav";
         require(fails([&] { loadSceneAudio(s); }), "Ignorou recurso ausente.");
       }},
      {"componente adiciona remove e seleciona sem modelo",
       [&] {
         SceneDocument s;
         SceneObject o;
         o.id = "empty";
         o.group = true;
         s.objects.push_back(o);
         addComponent(s, "empty", ComponentType::AudioSource);
         require(!s.objects[0].group &&
                     localEditorBounds(s, s.objects[0]).has_value(),
                 "Fonte sem limites.");
         removeComponent(s, "empty", ComponentType::AudioSource);
         require(s.objects[0].group && s.objects[0].audioOverride,
                 "Remocao inconsistente.");
       }},
      {"reimportacao conserva configuracao e remocao local",
       [&] {
         auto incoming = source(file), s = incoming;
         s.objects[0].audioSource->volume = .2f;
         s.objects[0].audioOverride = true;
         auto merged = s.reimport(incoming);
         require(merged.objects[0].audioSource->volume == .2f,
                 "Reimportacao apagou ajuste.");
         s.objects[0].audioSource.reset();
         s.objects[0].group = true;
         merged = s.reimport(incoming);
         require(!merged.objects[0].audioSource,
                 "Reimportacao ressuscitou fonte.");
       }},
      {"prefab preserva e restaura ajuste de fonte",
       [&] {
         auto s = source(file);
         s.audio.reset();
         auto p = makePrefab(s, {"speaker"}, "Fonte");
         p.save(root / "p.prefab.json");
         SceneDocument d;
         auto id = instantiatePrefab(d, p, root / "p.prefab.json");
         auto &o = d.objects.back();
         o.audioSource->volume = .2f;
         require(prefabOverrides(d, id, o.id).modified == 1,
                 "Override nao detectado.");
         updatePrefab(d, id, p, true, std::string(64, 'a'));
         require(d.objects.back().audioSource->volume == .2f,
                 "Override perdido.");
         updatePrefab(d, id, p, false, std::string(64, 'b'));
         require(d.objects.back().audioSource->volume == .6f,
                 "Restauracao falhou.");
       }},
      {"copia portatil sobrevive sem origem",
       [&] {
         auto original = root / "external.wav";
         writeAudioFixture(original);
         auto s = source(original);
         auto p = root / "portable/scene.scene.json";
         savePortableScene(s, p);
         fs::remove(original);
         auto d = SceneDocument::load(p);
         require(loadSceneAudio(d).size() == 1 &&
                     pathInside(d.audio->cues[0].file, p.parent_path()),
                 "Copia ainda depende da origem.");
       }},
      {"recuperacao inclui audio e superficies",
       [&] {
         auto s = source(file);
         editor::RecoveryStore store(root / "recovery");
         editor::RecoverySnapshot snap;
         snap.scene = s;
         snap.scenePath = root / "saved.scene.json";
         store.write(snap);
         require(store.read().scene.audio->cues[0].file == file,
                 "Recuperacao perdeu audio.");
       }},
      {"exportacao inclui WAV e runtime abre banco",
       [&] {
         auto p = createProject(root / "export-source", "Audio");
         auto s = source(file);
         auto &emitter = *s.objects[0].audioSource;
         require(sourceGroup(emitter)==AudioGroup::Environment,"Loop legado perdeu grupo.");
         emitter.looping=false;
         require(sourceGroup(emitter)==AudioGroup::Interactions,"Fonte pontual legada perdeu grupo.");
         emitter.group=AudioGroup::Environment;
         require(sourceGroup(emitter)==AudioGroup::Environment,"Som ambiente pontual ignorou grupo.");
         emitter.looping=true;
         emitter.group=AudioGroup::Interactions;
         s.audio->groups = {.25f,.5f,.75f};
         s.save(p.startScene);
         auto runtime = root / "fake.exe";
         std::ofstream(runtime) << "fixture"; prepareRuntimeFixture(runtime);
         exportProject(p, runtime, root / "exported");
         auto d =
             SceneDocument::load(root / "exported/Data/Inicial.scene.json");
         require(
             d.audio && d.audio->groups == s.audio->groups &&
                 d.objects[0].audioSource->looping && sourceGroup(*d.objects[0].audioSource)==AudioGroup::Interactions &&
                 loadSceneAudio(d).size() == 1 &&
                 pathInside(d.objects[0].audioSource->file, root / "exported"),
             "Exportacao nao e portatil.");
       }},
      {"exportacao falha antes de criar destino com WAV ausente",
       [&] {
         auto p = createProject(root / "bad-source", "Audio");
         auto s = source(root / "missing.wav");
         s.save(p.startScene);
         auto runtime = root / "fake.exe";
         std::ofstream(runtime) << "fixture"; prepareRuntimeFixture(runtime);
         auto dest = root / "bad-export";
         require(fails([&] { exportProject(p, runtime, dest); }) &&
                     !fs::exists(dest),
                 "Exportacao deixou pacote invalido.");
       }},
      {"superficie sonora segue corpo real ignorando gatilho",
       [] {
         SceneDocument s;
         SceneObject floor;
         floor.id = "wood";
         floor.collision = true;
         floor.boxCollider.fitModel = false;
         floor.boxCollider.size = {4, 1, 4};
         floor.position.y = -.5f;
         floor.boxCollider.surface = FootSurface::Wood;
         s.objects.push_back(floor);
         auto sensor = floor;
         sensor.id = "sensor";
         sensor.position.y = .5f;
         sensor.boxCollider.sensor = true;
         s.objects.push_back(sensor);
         auto w = buildPhysicsWorld(s);
         require(w->groundObject({0, .02f, 0}) == "wood",
                 "Sensor mascarou apoio.");
       }},
      {"gravacoes da demo tem ataques curtos limites de pico e loops continuos", [] {
         const auto folder = fs::path(__FILE__).parent_path().parent_path() / "assets/audio-natural";
         nlohmann::json manifest; std::ifstream(folder / "manifest.json") >> manifest;
         require(manifest.at("outputs").size() == 10, "Biblioteca incompleta.");
         for (const auto &item : manifest.at("outputs").items()) {
           const auto file = folder / "Sounds" / item.key();
           require(modelFileHash(file) == item.value().at("sha256"), "Gravacao diverge do manifesto.");
           const auto clip = readAudioClip(file);
           int peak = 0;
           for (const auto sample : clip.samples) peak = std::max(peak, std::abs(int(sample)));
           require(peak <= 20000, "Efeito sem margem de pico.");
           if (item.key() == "Agua.wav" || item.key() == "Passaros.wav") {
             require(clip.channels == 2 && std::abs(clip.seconds() - 28.5) < .001,
                     "Loop perdeu duracao ou estereo.");
             for (unsigned channel = 0; channel < 2; ++channel)
               require(std::abs(int(clip.samples[channel]) - int(clip.samples[clip.samples.size() - 2 + channel])) < 1000,
                       "Descontinuidade na emenda do loop.");
           } else {
             require(clip.channels == 1 && clip.seconds() <= 1, "Acao longa ou espacializacao embutida.");
             const auto first = std::find_if(clip.samples.begin(), clip.samples.end(),
                 [&](auto sample) { return std::abs(int(sample)) > peak * .05f; });
             require(double(first - clip.samples.begin()) / clip.sampleRate < .02,
                     "Silencio de entrada atrasa contato.");
           }
         }
       }},
      {"duas areas da demo usam gravacoes e volumes discretos", [] {
         const auto folder = fs::path(__FILE__).parent_path().parent_path() / "assets/engine-demo";
         for (const auto *area : {"Praia.scene.json", "Floresta.scene.json"}) {
           const auto d = SceneDocument::load(folder / "Scenes" / area);
           const auto bank = loadSceneAudio(d);
           require(bank.size() == 10 && d.audio->master <= .65f, "Demo nao usa banco esperado.");
           for (const auto &cue : d.audio->cues) {
             require(cue.volume <= .35f && pathInside(cue.file, folder), "Acao alta ou externa.");
             require(modelFileHash(cue.file) == modelFileHash(folder.parent_path() / "audio-natural/Sounds" / cue.file.filename()),
                     "Gerador voltou ao som sintetico.");
           }
           for (const auto &o : d.objects)
             if (o.audioSource && o.audioSource->autoPlay)
               require(o.audioSource->volume <= .28f && bank.at(fs::weakly_canonical(o.audioSource->file))->seconds() > 28,
                       "Ambiente alto ou repetitivo.");
         }
       }},
      {"demo e sessao iniciam silenciosas nos testes", [] {
         const auto p = fs::path(__FILE__).parent_path().parent_path() /
                        "assets/audio-demo/Paisagem.scene.json";
         auto d = SceneDocument::load(p);
         require(loadSceneAudio(d).size() == 10, "Demo incompleta.");
         game::SceneSession session;
         session.reset(d, sceneCollisions(d));
         require(session.audioVoices() == 2 && !IsAudioDeviceReady(),
                 "Teste abriu dispositivo ou perdeu fontes.");
         for (int i = 0; i < 60; ++i)
           session.update(1.f / 60, {});
         auto bad = d;
         bad.objects.back().audioSource->file =
             fs::absolute("missing-sound.wav");
         require(fails([&] { session.reset(bad, sceneCollisions(bad)); }) &&
                     session.audioVoices() == 2,
                 "Reset invalido descartou sessao ativa.");
         session.clear();
         require(session.audioVoices() == 0, "Stop manteve vozes.");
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
            << " verificacoes de audio passaram.\n";
  if (pathInside(root, fs::temp_directory_path()) &&
      root.filename().u8string().rfind("engine-audio-", 0) == 0)
    fs::remove_all(root);
  return errors ? 1 : 0;
}
