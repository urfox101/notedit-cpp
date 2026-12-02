#include "notedit/bookmarks.hpp"
#include "notedit/utf8.hpp"

namespace notedit::bookmarks {

std::set<std::size_t> invert(const TextBuffer& buffer, const std::set<std::size_t>& marks) {
    std::set<std::size_t> result;
    const std::size_t total = buffer.line_count();
    for (std::size_t line = 0; line < total; ++line) {
        if (!marks.contains(line)) {
            result.insert(line);
        }
    }
    return result;
}

std::string collect(const TextBuffer& buffer, const std::set<std::size_t>& marks) {
    std::string text;
    const std::size_t total = buffer.line_count();
    for (const std::size_t line : marks) {
        if (line >= total) {
            break;
        }
        const std::string_view part = buffer.line_view(line);
        text.append(part);
        if (part.empty() || part.back() != '\n') {
            text.push_back('\n');
        }
    }
    return text;
}

std::vector<TextEdit> deletions(const TextBuffer& buffer, const std::set<std::size_t>& marks) {
    std::vector<TextEdit> ranges;
    const std::size_t total = buffer.line_count();
    for (const std::size_t line : marks) {
        if (line >= total) {
            break;
        }
        const std::size_t start = buffer.line_to_char(line);
        const std::size_t end = start + utf8::char_count(buffer.line_view(line));
        if (!ranges.empty() && ranges.back().end >= start) {
            ranges.back().end = end;
        } else if (start < end || start > 0) {
            ranges.push_back(TextEdit{start, end, {}});
        }
    }

    if (!ranges.empty()) {
        TextEdit& last = ranges.back();
        const std::size_t last_line = total - 1;
        const bool final_blank_marked =
            buffer.line_view(last_line).empty() && marks.contains(last_line);
        const std::size_t total_chars = buffer.char_length();
        const bool ends_with_newline = !buffer.text().empty() && buffer.text().back() == '\n';
        if (last.end == total_chars && last.start > 0 &&
            (final_blank_marked || !ends_with_newline)) {
            --last.start;
        }
    }
    return ranges;
}

} // namespace notedit::bookmarks
