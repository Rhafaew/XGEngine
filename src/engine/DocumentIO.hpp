#pragma once
#include <filesystem>
#include <string>
namespace engine {
std::string readDocumentText(const std::filesystem::path &file,
                             std::size_t limit);
// A unique, exclusively created sibling is flushed before atomic replacement.
// A failure removes only this call's temporary; the destination stays intact.
void atomicWriteText(const std::filesystem::path &file, const std::string &text,
                     std::size_t limit);
} // namespace engine
