#pragma once
#include <cstdint>
#include <nlohmann/json.hpp>
#include <stdexcept>
namespace engine {
inline std::int64_t jsonInteger(const nlohmann::json &value, std::int64_t low,
                                std::int64_t high, const char *message) {
  if (!value.is_number_integer())
    throw std::runtime_error(message);
  if (value.is_number_unsigned()) {
    const auto v = value.get<std::uint64_t>();
    if (high < 0 || v > std::uint64_t(high) ||
        (low > 0 && v < std::uint64_t(low)))
      throw std::runtime_error(message);
    return std::int64_t(v);
  }
  const auto v = value.get<std::int64_t>();
  if (v < low || v > high)
    throw std::runtime_error(message);
  return v;
}
} // namespace engine
