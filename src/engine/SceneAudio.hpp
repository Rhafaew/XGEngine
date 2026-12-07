#pragma once
#include "raylib.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace engine {
struct SceneDocument;
enum class FootSurface { Grass, Stone, Wood };
enum class AudioCue {
  Grass,
  Stone,
  Wood,
  Wade,
  Jump,
  Land,
  Splash,
  Swim,
  Count
};
constexpr int audioCueCount = int(AudioCue::Count);
const char *audioCueName(int index);
enum class AudioGroup { Environment, Steps, Interactions };
using AudioGroupVolumes=std::array<float,3>;
constexpr AudioGroupVolumes defaultGroupVolumes{1,1,1};
inline AudioGroup cueGroup(AudioCue cue) {
  return int(cue)<=int(AudioCue::Wade) ? AudioGroup::Steps : AudioGroup::Interactions;
}
struct AudioClipBinding {
  std::filesystem::path file;
  float volume = .65f;
};
struct SceneAudioSettings {
  float master = .7f;
  FootSurface terrainSurface = FootSurface::Grass;
  std::array<AudioClipBinding, audioCueCount> cues{};
  AudioGroupVolumes groups=defaultGroupVolumes;
};
struct AudioSourceOptions {
  bool enabled = true, looping = true, spatial = true, autoPlay = true;
  std::filesystem::path file;
  float volume = .6f, minDistance = 1, range = 20;
  std::optional<AudioGroup> group{};
};
inline AudioGroup sourceGroup(const AudioSourceOptions &source) {
  return source.group.value_or(source.looping ? AudioGroup::Environment : AudioGroup::Interactions);
}
bool sameAudioSource(const std::optional<AudioSourceOptions> &a,
                     const std::optional<AudioSourceOptions> &b);
void validateAudio(const SceneDocument &scene);
struct AudioClip {
  unsigned sampleRate = 0, channels = 0;
  std::vector<std::int16_t> samples;
  std::size_t frames() const { return samples.size() / channels; }
  double seconds() const { return double(frames()) / sampleRate; }
};
// Strict bounded PCM16 RIFF/WAVE reader; no window or audio device required.
AudioClip readAudioClip(const std::filesystem::path &file);
using AudioBank =
    std::map<std::filesystem::path, std::shared_ptr<const AudioClip>>;
AudioBank loadSceneAudio(const SceneDocument &scene,
                         bool includePrefabBases = false);
void copyAudioResources(SceneDocument &scene,
                        const std::filesystem::path &folder);
std::filesystem::path importAudio(const std::filesystem::path &source,
                                  const std::filesystem::path &project);
class AudioMixer {
public:
  static constexpr unsigned sampleRate = 48000;
  std::uint64_t play(std::shared_ptr<const AudioClip> clip, float volume,
                     bool loop = false, bool spatial = false,
                     Vector3 position = {}, float near = 1, float far = 20,
                     float playbackRate = 1, AudioGroup group=AudioGroup::Interactions);
  void position(std::uint64_t voice, Vector3 value);
  void stop(std::uint64_t voice);
  void clear();
  void listener(Camera3D camera);
  void master(float value);
  float master() const;
  void groupVolumes(AudioGroupVolumes values);
  void solo(std::optional<AudioGroup> group);
  void mix(float *stereo, unsigned frames);
  std::size_t active() const;
  std::size_t logicalActive() const;
  static constexpr std::size_t physicalVoices = 32, logicalVoices = 128;

private:
  struct Voice {
    std::shared_ptr<const AudioClip> clip;
    double cursor = 0;
    std::uint64_t id = 0;
    float volume = 0, near = 1, far = 20, playbackRate = 1;
    bool loop = false, spatial = false;
    Vector3 position{};
    AudioGroup group=AudioGroup::Interactions;
  };
  mutable std::mutex mutex_;
  float priority(const Voice &voice) const;
  std::array<Voice, logicalVoices> voices_{};
  std::uint64_t serial_ = 0;
  AudioGroupVolumes groups_=defaultGroupVolumes;
  std::optional<AudioGroup> solo_;
  float groupGain(AudioGroup group) const;
  float master_ = .7f;
  Vector3 ear_{}, right_{1, 0, 0};
};
// The device requests the exact PCM frame count. A short mixer lock protects
// voices; no scene, file access, decoding or resource loading on the audio
// thread. A bound mixer must outlive this output.
class AudioOutput {
public:
  AudioOutput();
  ~AudioOutput();
  AudioOutput(const AudioOutput &) = delete;
  AudioOutput &operator=(const AudioOutput &) = delete;
  bool start();
  void pump(AudioMixer &mixer);
  void pause(bool value);
  const std::string &error() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
// Animated characters supply contacts; distance is a fallback for procedural ones.
class ActionAudio {
public:
  std::vector<AudioCue> update(Vector3 feet, bool grounded,
                               float verticalVelocity, int waterState,
                               float dt, int animatedSteps = -1);
  void reset(Vector3 feet, bool grounded, int waterState);

private:
  Vector3 feet_{};
  bool grounded_ = false;
  int water_ = 0;
  float distance_ = 0, swimTime_ = 0, velocity_ = 0;
};
} // namespace engine
