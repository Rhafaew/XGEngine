#include "engine/Performance.hpp"
#include "engine/DocumentIO.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define NOUSER
#define NOGDI
// clang-format off: psapi requires the Windows types first.
#include <windows.h>
#include <psapi.h>
// clang-format on
#endif
namespace engine {
void FrameHistory::record(FrameSample s) {
  if (paused)
    return;
  for (const auto value : {s.wallMs, s.updateMs, s.drawMs, s.presentMs})
    if (!std::isfinite(value) || value < 0)
      return;
  data_[next_] = s;
  next_ = (next_ + 1) % capacity;
  count_ = std::min(count_ + 1, capacity);
}
void FrameHistory::clear() { next_ = count_ = 0; }
std::vector<FrameSample> FrameHistory::samples() const {
  std::vector<FrameSample> out;
  out.reserve(count_);
  for (std::size_t i = 0; i < count_; ++i)
    out.push_back(data_[(next_ + capacity - count_ + i) % capacity]);
  return out;
}
FrameSummary FrameHistory::summary() const {
  FrameSummary s;
  s.count = count_;
  if (!count_)
    return s;
  std::vector<double> times;
  times.reserve(count_);
  for (const auto &f : samples()) {
    s.averageMs += f.wallMs;
    s.updateMs += f.updateMs;
    s.drawMs += f.drawMs;
    s.presentMs += f.presentMs;
    times.push_back(f.wallMs);
  }
  s.averageMs /= count_;
  s.updateMs /= count_;
  s.drawMs /= count_;
  s.presentMs /= count_;
  std::sort(times.begin(), times.end());
  s.maximumMs = times.back();
  s.p95Ms = times[std::size_t(std::ceil(count_ * .95)) - 1];
  return s;
}
void FrameHistory::exportCsv(const std::filesystem::path &file) const {
  auto extension = file.extension().u8string();
  std::transform(extension.begin(), extension.end(), extension.begin(),
                 [](unsigned char c) { return char(std::tolower(c)); });
  if (extension != ".csv")
    throw std::runtime_error(
        "Escolha um arquivo .csv para preservar projetos e recursos.");
  if (!std::filesystem::is_directory(
          std::filesystem::absolute(file).parent_path()))
    throw std::runtime_error("Pasta do CSV nao existe.");
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << "sample,wall_ms,update_cpu_ms,draw_submission_cpu_ms,present_wait_ms\n"
      << std::fixed << std::setprecision(6);
  int i = 0;
  for (const auto &s : samples())
    out << i++ << ',' << s.wallMs << ',' << s.updateMs << ',' << s.drawMs << ','
        << s.presentMs << '\n';
  atomicWriteText(file, out.str(), 1024 * 1024);
}
std::uint64_t residentMemoryBytes() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS info{};
  info.cb = sizeof(info);
  if (GetProcessMemoryInfo(GetCurrentProcess(), &info, sizeof(info)))
    return info.WorkingSetSize;
#endif
  return 0;
}
ViewFrustum::ViewFrustum(Matrix m) {
  planes_ = {Vector4{m.m3 + m.m0, m.m7 + m.m4, m.m11 + m.m8, m.m15 + m.m12},
             {m.m3 - m.m0, m.m7 - m.m4, m.m11 - m.m8, m.m15 - m.m12},
             {m.m3 + m.m1, m.m7 + m.m5, m.m11 + m.m9, m.m15 + m.m13},
             {m.m3 - m.m1, m.m7 - m.m5, m.m11 - m.m9, m.m15 - m.m13},
             {m.m3 + m.m2, m.m7 + m.m6, m.m11 + m.m10, m.m15 + m.m14},
             {m.m3 - m.m2, m.m7 - m.m6, m.m11 - m.m10, m.m15 - m.m14}};
}
bool ViewFrustum::intersects(BoundingBox b) const {
  const Vector3 c{(b.min.x + b.max.x) * .5f, (b.min.y + b.max.y) * .5f,
                  (b.min.z + b.max.z) * .5f};
  const Vector3 e{(b.max.x - b.min.x) * .5f, (b.max.y - b.min.y) * .5f,
                  (b.max.z - b.min.z) * .5f};
  for (const auto &p : planes_)
    if (p.x * c.x + p.y * c.y + p.z * c.z + p.w + std::abs(p.x) * e.x +
            std::abs(p.y) * e.y + std::abs(p.z) * e.z <
        -.0001f)
      return false;
  return true;
}
} // namespace engine
