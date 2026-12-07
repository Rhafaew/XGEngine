#pragma once
#include <chrono>
#include <cstdint>
#include <deque>
#include <string>
namespace editor {
enum class MessageLevel { Info, Warning, Error };
struct EditorMessage {
    std::uint64_t id = 0;
    MessageLevel level = MessageLevel::Info;
    std::string context, text;
    std::chrono::system_clock::time_point time;
    unsigned repeats = 1;
};
class EditorMessages {
  public:
    void append(MessageLevel level, std::string context, std::string text);
    const std::deque<EditorMessage> &entries() const { return entries_; }
    void clear() { entries_.clear(); }
    std::size_t errors() const;
    static bool matches(const EditorMessage &entry, const std::string &query, bool info, bool warning,
                        bool error);

  private:
    std::deque<EditorMessage> entries_;
    std::uint64_t next_ = 1;
};
} // namespace editor
