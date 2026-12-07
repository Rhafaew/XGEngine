#include "editor/EditorMessages.hpp"
#include "editor/TextSearch.hpp"
#include <algorithm>
namespace editor {
namespace {
void limit(std::string &s, std::size_t max) {
    if (s.size() <= max)
        return;
    while (max && (static_cast<unsigned char>(s[max]) & 0xc0) == 0x80)
        --max;
    s.resize(max);
}
} // namespace
void EditorMessages::append(MessageLevel level, std::string context, std::string text) {
    limit(context, 2048);
    limit(text, 16384);
    const auto now = std::chrono::system_clock::now();
    if (!entries_.empty()) {
        auto &last = entries_.back();
        if (last.level == level && last.context == context && last.text == text) {
            last.time = now;
            if (last.repeats < 1000000)
                ++last.repeats;
            return;
        }
    }
    entries_.push_back({next_++, level, std::move(context), std::move(text), now, 1});
    if (entries_.size() > 500)
        entries_.pop_front();
}
std::size_t EditorMessages::errors() const {
    return std::count_if(entries_.begin(), entries_.end(),
                         [](const auto &e) { return e.level == MessageLevel::Error; });
}
bool EditorMessages::matches(const EditorMessage &entry, const std::string &query, bool info, bool warning,
                             bool error) {
    if ((entry.level == MessageLevel::Info && !info) || (entry.level == MessageLevel::Warning && !warning) ||
        (entry.level == MessageLevel::Error && !error))
        return false;
    return query.empty() ||
           folded(entry.context + "\n" + entry.text).find(folded(query)) != std::string::npos;
}
} // namespace editor
