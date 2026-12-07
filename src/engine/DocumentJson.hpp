#pragma once
#include "engine/DocumentIO.hpp"
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <vector>
namespace engine {
inline nlohmann::json parseDocumentJson(const std::string &text,
                                        const std::string &context,
                                        std::size_t limit) {
  using Json = nlohmann::json;
  try {
    if (text.empty() || text.size() > limit)
      throw std::runtime_error(
          "Documento vazio ou maior que o limite permitido.");
    std::vector<std::set<std::string>> keys;
    auto value = Json::parse(text, [&](int depth, Json::parse_event_t event,
                                       Json &node) {
      if (depth > 128)
        throw std::runtime_error("JSON excede 128 niveis de profundidade.");
      if (event == Json::parse_event_t::object_start)
        keys.emplace_back();
      if (event == Json::parse_event_t::key) {
        const auto key = node.get<std::string>();
        if (!keys.back().insert(key).second)
          throw std::runtime_error("Propriedade JSON duplicada: " + key);
      }
      if (node.is_string() &&
          node.get_ref<const std::string &>().find('\0') != std::string::npos)
        throw std::runtime_error("Texto JSON contem caractere nulo.");
      if (event == Json::parse_event_t::object_end)
        keys.pop_back();
      return true;
    });
    if (!value.is_object())
      throw std::runtime_error("O documento deve ser um objeto JSON.");
    return value;
  } catch (const std::exception &e) {
    throw std::runtime_error(context + ": " + e.what() +
                             " Arquivo original preservado.");
  }
}
inline nlohmann::json readDocumentJson(const std::filesystem::path &file,
                                       std::size_t limit) {
  return parseDocumentJson(readDocumentText(file, limit), file.u8string(),
                           limit);
}
inline void requireDocumentKeys(const nlohmann::json &json,
                                std::initializer_list<const char *> allowed,
                                const std::string &context) {
  for (const auto &entry : json.items()) {
    bool known = false;
    for (const auto *key : allowed)
      if (entry.key() == key) {
        known = true;
        break;
      }
    if (!known)
      throw std::runtime_error(
          context + ": propriedade nao suportada '" + entry.key() +
          "'. Use uma versao compativel; arquivo preservado.");
  }
}
} // namespace engine
