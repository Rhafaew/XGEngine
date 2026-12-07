#pragma once
#include <array>
namespace engine {
// raylib exposes a shared static buffer. Copy under one common lock before
// any worker/main-thread caller can reuse it; preserve existing word order.
std::array<unsigned int, 8> sha256Words(const unsigned char *data, int size);
} // namespace engine
