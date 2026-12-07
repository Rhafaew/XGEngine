#include "engine/SceneAudio.hpp"
#include "engine/AssetLibrary.hpp"
#include "engine/SceneDocument.hpp"
#include "engine/SceneResources.hpp"
#include "raymath.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <stdexcept>
namespace engine {
namespace {
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
bool unit(float v) { return std::isfinite(v) && v >= 0 && v <= 1; }
template <class S, class F> void paths(S &s, F f, bool bases) {
  if (s.audio)
    for (auto &c : s.audio->cues)
      f(c.file);
  for (auto &o : s.objects)
    if (o.audioSource)
      f(o.audioSource->file);
  if (bases)
    for (auto &p : s.prefabs)
      for (auto &b : p.bindings)
        if (b.base.audioSource)
          f(b.base.audioSource->file);
}
struct Device {
  bool owned = false;
  Device() {
    if (!IsAudioDeviceReady()) {
      InitAudioDevice();
      owned = IsAudioDeviceReady();
    }
  }
  ~Device() {
    if (owned)
      CloseAudioDevice();
  }
};
std::weak_ptr<Device> device;
} // namespace
const char *audioCueName(int i) {
  static const char *names[]{
      "Passos: grama/terra", "Passos: pedra", "Passos: madeira",
      "Passos: agua rasa",   "Salto",         "Aterrissagem",
      "Entrada na agua",     "Natacao"};
  return i >= 0 && i < audioCueCount ? names[i] : "Desconhecido";
}
bool sameAudioSource(const std::optional<AudioSourceOptions> &a,
                     const std::optional<AudioSourceOptions> &b) {
  if (bool(a) != bool(b))
    return false;
  return !a || (a->group == b->group && a->file == b->file && a->enabled == b->enabled &&
                a->looping == b->looping && a->spatial == b->spatial &&
                a->autoPlay == b->autoPlay && a->volume == b->volume &&
                a->minDistance == b->minDistance && a->range == b->range);
}
void validateAudio(const SceneDocument &s) {
  const auto path = [](const auto &p) {
    require(p.empty() || p.is_absolute(), "Som exige caminho resolvido.");
  };
  if (s.audio) {
    require(s.prefabId.empty(),
            "Audio de acoes pertence a cena, nao a um prefab.");
    require(unit(s.audio->master) && int(s.audio->terrainSurface) >= 0 &&
                int(s.audio->terrainSurface) < 3,
            "Volume ou superficie do terreno invalido.");
    for(float volume:s.audio->groups) require(unit(volume),"Volume de grupo invalido.");
    for (const auto &c : s.audio->cues) {
      path(c.file);
      require(unit(c.volume), "Volume de acao invalido.");
    }
  }
  int count = 0;
  const auto object = [&](const auto &o) {
    require(int(o.boxCollider.surface) >= 0 && int(o.boxCollider.surface) < 3,
            "Superficie sonora invalida.");
    if (o.audioSource) {
      const auto &a = *o.audioSource;
      path(a.file);
      require(!a.group || (int(*a.group)>=0 && int(*a.group)<=int(AudioGroup::Interactions)),
              "Grupo de fonte sonora invalido.");
      require(unit(a.volume) && std::isfinite(a.minDistance) &&
                  std::isfinite(a.range) && a.minDistance >= .1f &&
                  a.range > a.minDistance && a.range <= 1000,
              "Fonte sonora: volume/distancias invalidos (0,1 <= perto < "
              "alcance <= 1000 m).");
    }
  };
  for (const auto &o : s.objects) {
    object(o);
    if (o.audioSource)
      require(++count <= 64, "Limite de 64 fontes sonoras por cena.");
  }
  for (const auto &p : s.prefabs)
    for (const auto &b : p.bindings)
      object(b.base);
}
AudioClip readAudioClip(const std::filesystem::path &file) {
  const auto size = std::filesystem::file_size(file);
  require(size >= 44 && size <= 16 * 1024 * 1024,
          "WAV ausente, incompleto ou maior que 16 MiB.");
  std::ifstream in(file, std::ios::binary);
  std::vector<unsigned char> bytes(static_cast<std::size_t>(size));
  in.read(reinterpret_cast<char *>(bytes.data()), bytes.size());
  require(bool(in), "Falha ao ler WAV.");
  const auto u16 = [&](std::size_t p) {
    return unsigned(bytes[p]) | (unsigned(bytes[p + 1]) << 8);
  };
  const auto u32 = [&](std::size_t p) {
    return std::uint32_t(u16(p)) | (std::uint32_t(u16(p + 2)) << 16);
  };
  const auto tag = [&](std::size_t p, const char *s) {
    return std::equal(bytes.begin() + p, bytes.begin() + p + 4, s);
  };
  require(tag(0, "RIFF") && tag(8, "WAVE") && std::uint64_t(u32(4)) + 8 == size,
          "WAV: cabecalho RIFF/WAVE ou tamanho invalido.");
  AudioClip clip;
  bool format = false, data = false;
  std::size_t begin = 0, length = 0;
  for (std::size_t p = 12; p < size;) {
    require(size - p >= 8, "WAV: bloco truncado.");
    const std::size_t n = u32(p + 4), start = p + 8;
    require(n <= size - start && n + (n & 1) <= size - start,
            "WAV: bloco fora dos limites.");
    if (tag(p, "fmt ")) {
      require(!format && n >= 16, "WAV: formato duplicado ou incompleto.");
      format = true;
      clip.channels = u16(start + 2);
      clip.sampleRate = u32(start + 4);
      require(u16(start) == 1 && u16(start + 14) == 16 &&
                  (clip.channels == 1 || clip.channels == 2) &&
                  clip.sampleRate >= 8000 && clip.sampleRate <= 96000,
              "Use WAV PCM de 16 bits, mono/estereo, 8 a 96 kHz.");
      require(u16(start + 12) == clip.channels * 2 &&
                  u32(start + 8) == clip.sampleRate * clip.channels * 2,
              "WAV: alinhamento/taxa invalidos.");
    } else if (tag(p, "data")) {
      require(!data, "WAV: dados duplicados.");
      data = true;
      begin = start;
      length = n;
    }
    p = start + n + (n & 1);
  }
  require(format && data && length > 0 && length % (clip.channels * 2) == 0 &&
              length / (clip.channels * 2) <= clip.sampleRate * 30,
          "WAV: dados invalidos ou duracao maior que 30 segundos.");
  clip.samples.resize(length / 2);
  for (std::size_t i = 0; i < clip.samples.size(); ++i) {
    const auto v = u16(begin + i * 2);
    clip.samples[i] =
        static_cast<std::int16_t>(v < 32768 ? int(v) : int(v) - 65536);
  }
  return clip;
}
AudioBank loadSceneAudio(const SceneDocument &s, bool bases) {
  validateAudio(s);
  AudioBank result;
  std::size_t bytes = 0;
  paths(
      s,
      [&](const auto &p) {
        if (p.empty())
          return;
        const auto key = std::filesystem::weakly_canonical(p);
        if (result.count(key))
          return;
        require(result.size() < 32, "Limite de 32 sons diferentes por cena.");
        auto clip = std::make_shared<AudioClip>(readAudioClip(key));
        bytes += clip->samples.size() * 2;
        require(bytes <= 64 * 1024 * 1024,
                "Sons da cena excedem 64 MiB de PCM.");
        result.emplace(key, std::move(clip));
      },
      bases);
  return result;
}
void copyAudioResources(SceneDocument &s, const std::filesystem::path &folder) {
  const auto bank = loadSceneAudio(s, true);
  std::map<std::filesystem::path, std::filesystem::path> targets;
  std::filesystem::create_directories(folder);
  for (const auto &entry : bank) {
    const auto target =
        std::filesystem::absolute(folder / (newSceneId() + ".wav"));
    std::filesystem::copy_file(entry.first, target);
    targets.emplace(entry.first, target);
  }
  paths(
      s,
      [&](auto &p) {
        if (!p.empty())
          p = targets.at(std::filesystem::weakly_canonical(p));
      },
      true);
}
std::filesystem::path importAudio(const std::filesystem::path &source,
                                  const std::filesystem::path &root) {
  (void)readAudioClip(source);
  const auto hash = modelFileHash(source);
  const auto folder = root / "Assets/Audio";
  requireResourceDestination(folder, root);
  const auto lockFile = root / ".engine/audio-import.lock";
  requireResourceDestination(lockFile, root);
  std::filesystem::create_directories(lockFile.parent_path());
  requireResourceDestination(lockFile, root);
  ResourceWriteLock lease(lockFile);
  requireResourceDestination(folder, root);
  std::filesystem::create_directories(folder);
  requireResourceDestination(folder, root);
  const auto suffix = "-" + hash + ".wav";
  std::size_t visited = 0;
  for (const auto &entry : std::filesystem::directory_iterator(folder)) {
    require(++visited <= 20000, "Pasta de sons excede 20 mil entradas.");
    const auto name = entry.path().filename().u8string();
    if (entry.is_regular_file() &&
        (name == hash + ".wav" || (name.size() >= suffix.size() &&
                                   name.compare(name.size() - suffix.size(),
                                                suffix.size(), suffix) == 0))) {
      requireResourceDestination(entry.path(), root);
      require(modelFileHash(entry.path()) == hash,
              "Som importado foi alterado; restaure o recurso antes de "
              "reimportar.");
      return std::filesystem::absolute(entry.path());
    }
  }
  auto stem = source.stem().u8string();
  for (auto &c : stem)
    if (!(static_cast<unsigned char>(c) >= 128 ||
          std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'))
      c = '_';
  if (stem.empty())
    stem = "Som";
  if (stem.size() > 80) {
    std::size_t end = 80;
    while (end && (static_cast<unsigned char>(stem[end]) & 0xc0) == 0x80)
      --end;
    stem.resize(end);
  }
  const auto target = std::filesystem::absolute(
      folder / std::filesystem::u8path(stem + suffix));
  const auto staged = folder / (".audio-" + newSceneId() + ".tmp");
  requireResourceDestination(target, root);
  requireResourceDestination(staged, root);
  try {
    std::filesystem::copy_file(source, staged);
    require(modelFileHash(staged) == hash,
            "O som de origem mudou durante a importacao. Tente novamente.");
    (void)readAudioClip(staged);
    requireResourceDestination(staged, root);
    requireResourceDestination(target, root);
    std::filesystem::rename(staged, target);
  } catch (...) {
    std::error_code ignored;
    std::filesystem::remove(staged, ignored);
    throw;
  }

  return target;
}
std::uint64_t AudioMixer::play(std::shared_ptr<const AudioClip> c, float gain,
                               bool loop, bool spatial, Vector3 pos, float near,
                               float far, float playbackRate, AudioGroup group) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (size_t(group)>=groups_.size() || !c || (c->channels != 1 && c->channels != 2) || c->sampleRate < 8000 ||
      c->sampleRate > 96000 || c->samples.empty() ||
      c->samples.size() % c->channels || !std::isfinite(gain) ||
      !std::isfinite(near) || !std::isfinite(far) || !std::isfinite(playbackRate) ||
      !std::isfinite(Vector3Length(pos)))
    return 0;
  Voice next{std::move(c),
             0,
             0,
             std::clamp(gain, 0.f, 1.f),
             std::max(.1f, near),
             std::max(std::max(.1f, near) + .01f, far),
             std::clamp(playbackRate, .5f, 2.f),
             loop,
             spatial,
             pos,group};
  auto it = std::find_if(voices_.begin(), voices_.end(),
                         [](const auto &v) { return !v.clip; });
  if (it == voices_.end()) {
    // Persistent emitters retain their logical identity even under action spam.
    it = std::min_element(voices_.begin(), voices_.end(),
                          [&](const auto &a, const auto &b) {
                            if (a.loop != b.loop)
                              return !a.loop;
                            const auto pa = priority(a), pb = priority(b);
                            return pa == pb ? a.id < b.id : pa < pb;
                          });
    if (!loop && (it->loop || priority(next) < priority(*it)))
      return 0;
  }
  next.id = ++serial_;
  *it = std::move(next);
  return serial_;
}
void AudioMixer::position(std::uint64_t id, Vector3 pos) {
  if (!std::isfinite(Vector3Length(pos)))
    return;
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto &v : voices_)
    if (v.id == id)
      v.position = pos;
}
void AudioMixer::stop(std::uint64_t id) {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto &v : voices_)
    if (v.id == id)
      v = {};
}
void AudioMixer::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (auto &v : voices_)
    v = {};
}
float AudioMixer::master() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return master_;
}
void AudioMixer::master(float v) {
  std::lock_guard<std::mutex> lock(mutex_);
  master_ = std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 0;
}
void AudioMixer::groupVolumes(AudioGroupVolumes values) {
  std::lock_guard<std::mutex> lock(mutex_);
  for(size_t i=0;i<values.size();++i)
    groups_[i]=std::isfinite(values[i]) ? std::clamp(values[i],0.f,1.f) : 0.f;
}
void AudioMixer::solo(std::optional<AudioGroup> group) {
  std::lock_guard<std::mutex> lock(mutex_);
  solo_=group;
}
float AudioMixer::groupGain(AudioGroup group) const {
  return solo_ && *solo_!=group ? 0.f : groups_[size_t(group)];
}
void AudioMixer::listener(Camera3D c) {
  std::lock_guard<std::mutex> lock(mutex_);
  ear_ = c.position;
  right_ = Vector3Normalize(
      Vector3CrossProduct(Vector3Subtract(c.target, c.position), c.up));
  if (Vector3Length(right_) < .01f)
    right_ = {1, 0, 0};
}
float AudioMixer::priority(const Voice &v) const {
  if (!v.clip)
    return -1;
  float gain = v.volume * groupGain(v.group);
  if (v.spatial) {
    const auto distance = Vector3Distance(v.position, ear_);
    gain *= std::pow(
        1 - std::clamp((distance - v.near) / (v.far - v.near), 0.f, 1.f), 2);
  }
  // Player/action sounds win ties; silent loops keep logical identity/cursor.
  return gain * (v.loop ? 1.f : 2.f);
}
std::size_t AudioMixer::logicalActive() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::count_if(voices_.begin(), voices_.end(),
                       [](const auto &v) { return bool(v.clip); });
}
std::size_t AudioMixer::active() const {
  return std::min(physicalVoices, logicalActive());
}
void AudioMixer::mix(float *out, unsigned frames) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::fill(out, out + frames * 2, 0);
  std::array<std::size_t, logicalVoices> ranked{};
  for (std::size_t i = 0; i < ranked.size(); ++i)
    ranked[i] = i;
  std::partial_sort(ranked.begin(), ranked.begin() + physicalVoices,
                    ranked.end(), [&](auto a, auto b) {
                      const auto pa = priority(voices_[a]),
                                 pb = priority(voices_[b]);
                      return pa == pb ? voices_[a].id > voices_[b].id : pa > pb;
                    });
  std::array<bool, logicalVoices> audible{};
  for (std::size_t i = 0; i < physicalVoices; ++i)
    audible[ranked[i]] = true;
  for (std::size_t index = 0; index < voices_.size(); ++index) {
    auto &v = voices_[index];
    if (!v.clip)
      continue;
    if (!audible[index] || priority(v) <= 0) {
      v.cursor += double(frames) * v.clip->sampleRate / sampleRate * v.playbackRate;
      if (v.cursor >= v.clip->frames()) {
        if (v.loop)
          v.cursor = std::fmod(v.cursor, double(v.clip->frames()));
        else
          v.clip.reset();
      }
      continue;
    }
    float left = v.volume * groupGain(v.group) * master_, right = left;
    if (v.spatial) {
      const auto offset = Vector3Subtract(v.position, ear_);
      const float distance = Vector3Length(offset);
      const float attenuation = std::pow(
          1 - std::clamp((distance - v.near) / (v.far - v.near), 0.f, 1.f), 2);
      const float pan =
          distance > .0001f
              ? std::clamp(Vector3DotProduct(Vector3Scale(offset, 1 / distance),
                                             right_),
                           -1.f, 1.f)
              : 0;
      left *= attenuation * std::sqrt((1 - pan) * .5f);
      right *= attenuation * std::sqrt((1 + pan) * .5f);
    }
    const auto &c = *v.clip;
    const auto count = c.frames();
    for (unsigned i = 0; i < frames; ++i) {
      if (v.cursor >= count) {
        if (v.loop)
          v.cursor = std::fmod(v.cursor, double(count));
        else {
          v.clip.reset();
          break;
        }
      }
      const auto a = std::size_t(v.cursor),
                 b = a + 1 < count ? a + 1 : (v.loop ? 0 : a);
      const float t = float(v.cursor - a);
      const auto sample = [&](unsigned channel) {
        return (c.samples[a * c.channels + channel] * (1 - t) +
                c.samples[b * c.channels + channel] * t) /
               32768.f;
      };
      float l = sample(0), r = c.channels == 2 ? sample(1) : l;
      if (v.spatial)
        l = r = (l + r) * .5f;
      out[i * 2] += l * left;
      out[i * 2 + 1] += r * right;
      v.cursor += double(c.sampleRate) / sampleRate * v.playbackRate;
    }
  }
  for (unsigned i = 0; i < frames * 2; ++i)
    out[i] = std::clamp(out[i], -1.f, 1.f);
}
struct AudioOutput::Impl {
  std::shared_ptr<Device> device;
  AudioStream stream{};
  std::atomic<AudioMixer *> mixer{nullptr};
  std::string error;
  bool paused = false;
  int slot = -1;
  inline static std::array<Impl *, 8> slots{};
  template <int N> static void callback(void *buffer, unsigned frames) {
    auto *self = slots[N];
    auto *m = self ? self->mixer.load(std::memory_order_acquire) : nullptr;
    if (m)
      m->mix(static_cast<float *>(buffer), frames);
    else
      std::fill_n(static_cast<float *>(buffer), std::size_t(frames) * 2, 0.f);
  }
};
AudioOutput::AudioOutput() : impl_(std::make_unique<Impl>()) {}
AudioOutput::~AudioOutput() {
  if (impl_->stream.buffer) {
    // This call waits for any current callback under raylib's audio mutex.
    SetAudioStreamCallback(impl_->stream, nullptr);
    UnloadAudioStream(impl_->stream);
  }
  if (impl_->slot >= 0 && Impl::slots[impl_->slot] == impl_.get())
    Impl::slots[impl_->slot] = nullptr;
}
bool AudioOutput::start() {
  if (impl_->stream.buffer)
    return true;
  impl_->device = device.lock();
  if (!impl_->device) {
    impl_->device = std::make_shared<Device>();
    device = impl_->device;
  }
  if (!IsAudioDeviceReady()) {
    impl_->error =
        "Dispositivo de audio indisponivel. A simulacao continua sem som.";
    return false;
  }
  for (int i = 0; i < int(Impl::slots.size()); ++i)
    if (!Impl::slots[i]) {
      impl_->slot = i;
      break;
    }
  if (impl_->slot < 0) {
    impl_->error = "Limite de saidas de audio simultaneas atingido.";
    return false;
  }
  impl_->stream = LoadAudioStream(AudioMixer::sampleRate, 32, 2);
  if (!IsAudioStreamValid(impl_->stream)) {
    impl_->error = "Nao foi possivel abrir a saida de audio.";
    return false;
  }
  Impl::slots[impl_->slot] = impl_.get();
  const AudioCallback callbacks[]{Impl::callback<0>, Impl::callback<1>,
                                  Impl::callback<2>, Impl::callback<3>,
                                  Impl::callback<4>, Impl::callback<5>,
                                  Impl::callback<6>, Impl::callback<7>};
  SetAudioStreamCallback(impl_->stream, callbacks[impl_->slot]);
  PlayAudioStream(impl_->stream);
  return true;
}
void AudioOutput::pump(AudioMixer &m) {
  impl_->mixer.store(&m, std::memory_order_release);
}
void AudioOutput::pause(bool value) {
  if (!impl_->stream.buffer || value == impl_->paused)
    return;
  impl_->paused = value;
  if (value)
    PauseAudioStream(impl_->stream);
  else
    ResumeAudioStream(impl_->stream);
}
const std::string &AudioOutput::error() const { return impl_->error; }
void ActionAudio::reset(Vector3 p, bool grounded, int water) {
  feet_ = p;
  grounded_ = grounded;
  water_ = water;
  distance_ = swimTime_ = velocity_ = 0;
}
std::vector<AudioCue> ActionAudio::update(Vector3 p, bool grounded, float vy,
                                          int water, float dt, int animatedSteps) {
  std::vector<AudioCue> result;
  const float travel = Vector2Distance({p.x, p.z}, {feet_.x, feet_.z});
  if (water_ == 0 && water != 0)
    result.push_back(AudioCue::Splash);
  if (grounded_ && !grounded && vy > 1 && water == 0)
    result.push_back(AudioCue::Jump);
  if (!grounded_ && grounded && velocity_ < -1 && water == 0)
    result.push_back(AudioCue::Land);
  if (grounded && grounded_ && travel < 2 && dt > 0) {
    if (animatedSteps >= 0) {
      distance_ = 0;
      if (travel / dt > .1f && water != 2)
        for (int i = 0; i < std::min(animatedSteps, 4); ++i)
          result.push_back(water == 1 ? AudioCue::Wade : AudioCue::Grass);
    } else {
      distance_ += travel;
      const float speed = travel / dt, stride = speed > 4 ? 1.25f : .8f;
      if (distance_ >= stride) {
        distance_ = std::fmod(distance_, stride);
        result.push_back(water == 1 ? AudioCue::Wade : AudioCue::Grass);
      }
    }
  } else
    distance_ = 0;
  if (water == 2 && travel > .001f) {
    swimTime_ += dt;
    if (swimTime_ >= .8f) {
      swimTime_ = std::fmod(swimTime_, .8f);
      result.push_back(AudioCue::Swim);
    }
  } else
    swimTime_ = 0;
  feet_ = p;
  grounded_ = grounded;
  water_ = water;
  velocity_ = vy;
  return result;
}
} // namespace engine
