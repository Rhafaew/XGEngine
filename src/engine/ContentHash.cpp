#include "engine/ContentHash.hpp"
#include "raylib.h"
#include <algorithm>
#include <mutex>
namespace engine {
std::array<unsigned int, 8> sha256Words(const unsigned char *data, int size) {
  static std::mutex mutex;
  std::lock_guard<std::mutex> lock(mutex);
  const auto *hash = ComputeSHA256(data, size);
  std::array<unsigned int, 8> result;
  std::copy_n(hash, result.size(), result.begin());
  return result;
}
} // namespace engine
