#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>
inline std::vector<unsigned char> audioFixture(unsigned rate = 24000,
                                               unsigned channels = 1,
                                               unsigned frames = 2400) {
  std::vector<unsigned char> v;
  const auto tag = [&](const char *t) {
    for (int i = 0; i < 4; ++i)
      v.push_back(t[i]);
  };
  const auto u16 = [&](unsigned x) {
    v.push_back(x & 255);
    v.push_back((x >> 8) & 255);
  };
  const auto u32 = [&](unsigned x) {
    for (int i = 0; i < 4; ++i)
      v.push_back((x >> (8 * i)) & 255);
  };
  tag("RIFF");
  u32(36 + frames * channels * 2);
  tag("WAVE");
  tag("fmt ");
  u32(16);
  u16(1);
  u16(channels);
  u32(rate);
  u32(rate * channels * 2);
  u16(channels * 2);
  u16(16);
  tag("data");
  u32(frames * channels * 2);
  for (unsigned i = 0; i < frames; ++i)
    for (unsigned c = 0; c < channels; ++c)
      u16(c == 0 ? 8192 : unsigned(std::uint16_t(-4096)));
  return v;
}
inline void
writeAudioFixture(const std::filesystem::path &file,
                  const std::vector<unsigned char> &v = audioFixture()) {
  std::filesystem::create_directories(file.parent_path());
  std::ofstream out(file, std::ios::binary);
  out.write(reinterpret_cast<const char *>(v.data()), v.size());
}
