#include "engine/SceneAudio.hpp"
#include <chrono>
#include <iostream>
#include <thread>
int main() {
  engine::AudioMixer mixer;
  mixer.master(0);
  auto clip = std::make_shared<engine::AudioClip>();
  clip->sampleRate = 48000;
  clip->channels = 1;
  clip->samples.resize(24000, 8192);
  engine::AudioOutput output;
  if (!output.start()) {
    std::cout << "SKIP: " << output.error() << '\n';
    return 77;
  }
  mixer.play(clip, 1);
  output.pause(true);
  for (int i = 0; i < 10; ++i) {
    output.pump(mixer);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  if (mixer.active() != 1) {
    std::cerr << "Pausa avancou a voz.\n";
    return 1;
  }
  // A second output must not close the shared device when it is destroyed.
  {
    engine::AudioMixer other;
    other.master(0);
    engine::AudioOutput preview;
    if (!preview.start())
      return 1;
    other.play(clip, 1);
    preview.pump(other);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
  }
  if (!IsAudioDeviceReady() || mixer.active() != 1) {
    std::cerr << "Saidas nao sao independentes.\n";
    return 1;
  }
  output.pause(false);
  output.pump(mixer);
  // No per-frame refill: a 0.5 s clip must finish during 0.7 s of device time.
  std::this_thread::sleep_for(std::chrono::milliseconds(700));
  if (mixer.active() != 0) {
    std::cerr << "Stream cortou blocos ou depende de refill por quadro.\n";
    return 1;
  }
  std::cout << "1/1: dispositivo real inicializado, PCM consumido em silencio; "
               "pausa/retomada verificadas. Audicao humana nao avaliada.\n";
  return 0;
}
