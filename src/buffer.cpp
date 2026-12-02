#include "notedit/buffer.hpp"
#include "notedit/utf8.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <stdexcept>
#include <utility>

namespace notedit {

std::size_t normalize_selections(std::vector<Sel>& sels, std::size_t primary) {
    if (sels.empty()) {
        sels.push_back(Sel::caret(0));
        return 0;
    }
    const Sel prim = sels[std::min(primary, sels.size() - 1)];
    std::sort(sels.begin(), sels.end(), [](const Sel& a, const Sel& b) {
        if (a.start() != b.start()) {
            return a.start() < b.start();
        }
        return a.end() < b.end();
    });

    std::vector<Sel> merged;
    merged.reserve(sels.size());
    for (const Sel& s : sels) {
        if (!merged.empty()) {
            Sel& last = merged.back();
            const bool same = s.start() == last.start() && s.end() == last.end();
            const bool overlaps = same || s.start() < last.end() ||
                                  (s.is_empty() && last.is_empty() && s.start() == last.start());
            if (overlaps) {
                const std::size_t st = std::min(last.start(), s.start());
                const std::size_t en = std::max(last.end(), s.end());
                const bool fwd = last.head >= last.anchor;
                last = fwd ? Sel::range(st, en) : Sel::range(en, st);
                continue;
            }
        }
        merged.push_back(s);
    }

    sels = std::move(merged);
    for (std::size_t i = 0; i < sels.size(); ++i) {
        if (sels[i].start() <= prim.start() && prim.end() <= sels[i].end()) {
            return i;
        }
    }
    return 0;
}

std::optional<MarkdownListContinuation> markdown_list_next(std::string_view line) {
    std::size_t indent_len = 0;
    while (indent_len < line.size() && (line[indent_len] == ' ' || line[indent_len] == '\t')) {
        ++indent_len;
    }
    const std::string_view indent = line.substr(0, indent_len);
    const std::string_view rest = line.substr(indent_len);

    std::string marker;
    std::string_view content;
    if (rest.size() >= 2 && (rest[0] == '-' || rest[0] == '+' || rest[0] == '*') &&
        rest[1] == ' ') {
        marker = std::string(rest.substr(0, 2));
        content = rest.substr(2);
    } else {
        std::size_t digits = 0;
        while (digits < rest.size() &&
               std::isdigit(static_cast<unsigned char>(rest[digits])) != 0) {
            ++digits;
        }
        if (digits == 0 || digits > 9 || digits + 1 >= rest.size() ||
            (rest[digits] != '.' && rest[digits] != ')') || rest[digits + 1] != ' ') {
            return std::nullopt;
        }
        std::uint64_t number = 0;
        const auto [ptr, ec] = std::from_chars(rest.data(), rest.data() + digits, number);
        if (ec != std::errc{} || ptr != rest.data() + digits) {
            return std::nullopt;
        }
        marker = std::to_string(number + 1) + rest[digits] + ' ';
        content = rest.substr(digits + 2);
    }

    std::string_view task;
    if (content.starts_with("[ ] ") || content.starts_with("[x] ") || content.starts_with("[X] ")) {
        task = "[ ] ";
        content = content.substr(4);
    }

    bool empty_content = true;
    for (const char ch : content) {
        if (std::isspace(static_cast<unsigned char>(ch)) == 0) {
            empty_content = false;
            break;
        }
    }

    std::string prefix;
    prefix.reserve(indent.size() + marker.size() + task.size());
    prefix.append(indent);
    prefix.append(marker);
    prefix.append(task);
    return MarkdownListContinuation{std::move(prefix), empty_content};
}

TextBuffer::TextBuffer(std::string content) : content_(std::move(content)) {
    rebuild_line_index();
}

void TextBuffer::rebuild_line_index() {
    line_starts_.clear();
    line_starts_.push_back(0);
    for (std::size_t i = 0; i < content_.size(); ++i) {
        if (content_[i] == '\n') {
            line_starts_.push_back(i + 1);
        }
    }
}

std::size_t TextBuffer::char_length() const noexcept {
    return utf8::char_count(content_);
}

std::size_t TextBuffer::line_count() const noexcept {
    return line_starts_.size();
}

std::string_view TextBuffer::line_view(std::size_t line_index) const {
    if (line_index >= line_starts_.size()) {
        return {};
    }
    const std::size_t start = line_starts_[line_index];
    const std::size_t end =
        (line_index + 1 < line_starts_.size()) ? line_starts_[line_index + 1] : content_.size();
    return std::string_view{content_}.substr(start, end - start);
}

std::string_view TextBuffer::line_text(std::size_t line_index) const {
    std::string_view view = line_view(line_index);
    if (!view.empty() && view.back() == '\n') {
        view.remove_suffix(1);
    }
    return view;
}

std::size_t TextBuffer::line_to_char(std::size_t line_index) const {
    if (line_index >= line_starts_.size()) {
        return char_length();
    }
    return utf8::byte_to_char(content_, line_starts_[line_index]);
}

std::size_t TextBuffer::char_to_line(std::size_t char_offset) const {
    const std::size_t byte_pos = utf8::char_to_byte(content_, char_offset);
    const auto it = std::upper_bound(line_starts_.begin(), line_starts_.end(), byte_pos);
    if (it == line_starts_.begin()) {
        return 0;
    }
    return static_cast<std::size_t>(std::distance(line_starts_.begin(), it) - 1);
}

void TextBuffer::apply_raw_edits(const std::vector<TextEdit>& edits) {
    if (edits.empty()) {
        return;
    }
    std::vector<TextEdit> sorted = edits;
    std::sort(sorted.begin(), sorted.end(),
              [](const TextEdit& a, const TextEdit& b) { return a.start < b.start; });

    // Apply from back to front so earlier char offsets remain valid.
    for (auto it = sorted.rbegin(); it != sorted.rend(); ++it) {
        const std::size_t b_start = utf8::char_to_byte(content_, it->start);
        const std::size_t b_end = utf8::char_to_byte(content_, it->end);
        content_.replace(b_start, b_end - b_start, it->replacement);
    }
    rebuild_line_index();
}

void TextBuffer::apply_edits(const std::vector<TextEdit>& edits, EditKind kind) {
    if (edits.empty()) {
        return;
    }
    UndoEntry entry;
    entry.before = content_;
    entry.sels_before = sels_;
    entry.kind = kind;
    entry.rev_before = revision_;

    apply_raw_edits(edits);
    ++revision_;

    entry.after = content_;
    entry.sels_after = sels_;
    entry.rev_after = revision_;

    undo_stack_.push_back(std::move(entry));
    redo_stack_.clear();
}

void TextBuffer::set_text(std::string new_content, EditKind kind) {
    if (new_content == content_) {
        return;
    }
    UndoEntry entry;
    entry.before = content_;
    entry.sels_before = sels_;
    entry.kind = kind;
    entry.rev_before = revision_;

    content_ = std::move(new_content);
    rebuild_line_index();
    const std::size_t max_chars = char_length();
    for (Sel& s : sels_) {
        s.anchor = std::min(s.anchor, max_chars);
        s.head = std::min(s.head, max_chars);
    }
    primary_ = normalize_selections(sels_, primary_);
    ++revision_;

    entry.after = content_;
    entry.sels_after = sels_;
    entry.rev_after = revision_;

    undo_stack_.push_back(std::move(entry));
    redo_stack_.clear();
}

void TextBuffer::insert_at_selections(std::string_view str) {
    primary_ = normalize_selections(sels_, primary_);
    std::vector<TextEdit> edits;
    edits.reserve(sels_.size());
    for (const Sel& s : sels_) {
        edits.push_back(TextEdit{s.start(), s.end(), std::string(str)});
    }
    const std::size_t inserted_chars = utf8::char_count(str);

    UndoEntry entry;
    entry.before = content_;
    entry.sels_before = sels_;
    entry.kind = EditKind::Insert;
    entry.rev_before = revision_;

    apply_raw_edits(edits);

    std::ptrdiff_t delta = 0;
    for (Sel& s : sels_) {
        const std::size_t old_len = s.end() - s.start();
        const std::size_t new_pos =
            static_cast<std::size_t>(static_cast<std::ptrdiff_t>(s.start()) + delta) +
            inserted_chars;
        delta += static_cast<std::ptrdiff_t>(inserted_chars) - static_cast<std::ptrdiff_t>(old_len);
        s = Sel::caret(new_pos);
    }
    ++revision_;

    entry.after = content_;
    entry.sels_after = sels_;
    entry.rev_after = revision_;
    undo_stack_.push_back(std::move(entry));
    redo_stack_.clear();
}

bool TextBuffer::undo() {
    if (undo_stack_.empty()) {
        return false;
    }
    UndoEntry entry = std::move(undo_stack_.back());
    undo_stack_.pop_back();
    content_ = entry.before;
    sels_ = entry.sels_before;
    revision_ = entry.rev_before;
    rebuild_line_index();
    redo_stack_.push_back(std::move(entry));
    return true;
}

bool TextBuffer::redo() {
    if (redo_stack_.empty()) {
        return false;
    }
    UndoEntry entry = std::move(redo_stack_.back());
    redo_stack_.pop_back();
    content_ = entry.after;
    sels_ = entry.sels_after;
    revision_ = entry.rev_after;
    rebuild_line_index();
    undo_stack_.push_back(std::move(entry));
    return true;
}

void TextBuffer::set_selections(std::vector<Sel> sels, std::size_t primary) {
    const std::size_t max_chars = char_length();
    for (Sel& s : sels) {
        s.anchor = std::min(s.anchor, max_chars);
        s.head = std::min(s.head, max_chars);
    }
    sels_ = std::move(sels);
    primary_ = normalize_selections(sels_, primary);
}

std::optional<std::size_t> TextBuffer::find_matching_bracket(std::size_t char_pos) const {
    const std::vector<char32_t> chars = utf8::decode(content_);
    if (char_pos >= chars.size()) {
        return std::nullopt;
    }
    const char32_t open_ch = chars[char_pos];
    char32_t target = 0;
    int dir = 0;
    switch (open_ch) {
    case U'(':
        target = U')';
        dir = 1;
        break;
    case U'[':
        target = U']';
        dir = 1;
        break;
    case U'{':
        target = U'}';
        dir = 1;
        break;
    case U')':
        target = U'(';
        dir = -1;
        break;
    case U']':
        target = U'[';
        dir = -1;
        break;
    case U'}':
        target = U'{';
        dir = -1;
        break;
    default:
        return std::nullopt;
    }

    int depth = 0;
    auto idx = static_cast<std::ptrdiff_t>(char_pos);
    while (idx >= 0 && static_cast<std::size_t>(idx) < chars.size()) {
        const char32_t ch = chars[static_cast<std::size_t>(idx)];
        if (ch == open_ch) {
            ++depth;
        } else if (ch == target) {
            --depth;
            if (depth == 0) {
                return static_cast<std::size_t>(idx);
            }
        }
        idx += dir;
    }
    return std::nullopt;
}

std::vector<VisualRow> TextBuffer::build_layout(std::size_t max_cols, std::size_t tab_width) const {
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    std::vector<VisualRow> rows;
    rows.reserve(line_count());

    for (std::size_t line_idx = 0; line_idx < line_count(); ++line_idx) {
        const std::string_view lt = line_text(line_idx);
        const std::size_t line_char_start = line_to_char(line_idx);
        const std::size_t line_chars = utf8::char_count(lt);
        if (max_cols == 0 || line_chars == 0) {
            rows.push_back(
                VisualRow{line_idx, line_char_start, line_char_start + line_chars, false});
            continue;
        }

        std::size_t seg_start = 0;
        std::size_t col = 0;
        std::size_t char_idx = 0;
        std::size_t byte_pos = 0;
        bool cont = false;
        while (byte_pos < lt.size()) {
            const char32_t cp = utf8::next_codepoint(lt, byte_pos);
            const std::size_t w = (cp == U'\t') ? (tab - (col % tab)) : utf8::char_width(cp);
            if (col > 0 && col + w > max_cols) {
                rows.push_back(VisualRow{line_idx, line_char_start + seg_start,
                                         line_char_start + char_idx, cont});
                seg_start = char_idx;
                col = 0;
                cont = true;
            }
            col += w;
            ++char_idx;
        }
        rows.push_back(
            VisualRow{line_idx, line_char_start + seg_start, line_char_start + line_chars, cont});
    }
    return rows;
}

std::vector<std::pair<std::size_t, std::size_t>> TextBuffer::detect_fold_ranges() const {
    std::vector<std::size_t> brace_stack;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    for (std::size_t i = 0; i < line_count(); ++i) {
        const std::string_view lt = line_text(i);
        for (const char ch : lt) {
            if (ch == '{') {
                brace_stack.push_back(i);
            } else if (ch == '}' && !brace_stack.empty()) {
                const std::size_t start_line = brace_stack.back();
                brace_stack.pop_back();
                if (i > start_line) {
                    ranges.emplace_back(start_line, i);
                }
            }
        }
    }
    std::sort(ranges.begin(), ranges.end());
    return ranges;
}

} // namespace notedit
