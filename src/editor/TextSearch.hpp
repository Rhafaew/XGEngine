#pragma once
#include <string>
namespace editor {
// Lowercase Latin-1 UTF-8 (including Portuguese) without changing the process locale.
inline std::string folded(std::string value) {
    for (std::size_t i = 0; i < value.size(); ++i) {
        const auto c = static_cast<unsigned char>(value[i]);
        if (c >= 'A' && c <= 'Z')
            value[i] += 'a' - 'A';
        if (c == 0xc3 && i + 1 < value.size()) {
            const auto next = static_cast<unsigned char>(value[++i]);
            if (next >= 0x80 && next <= 0x9e && next != 0x97)
                value[i] = char(next + 0x20);
        }
    }
    return value;
}
} // namespace editor
