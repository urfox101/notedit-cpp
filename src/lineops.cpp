#include "notedit/lineops.hpp"
#include "notedit/utf8.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace notedit::lineops {

namespace {

bool has_phantom_line(const TextBuffer& buf) noexcept {
    const std::string& t = buf.text();
    return buf.line_count() > 1 && !t.empty() && t.back() == '\n';
}

// Clamps to real lines; `keep_phantom` allows the phantom line when the range is exactly it.
LineRange clamp_range(const TextBuffer& buf, LineRange r) {
    const std::size_t lc = buf.line_count();
    if (lc == 0) {
        return {0, 0};
    }
    r.first = std::min(r.first, lc - 1);
    r.last = std::min(r.last, lc - 1);
    if (r.first > r.last) {
        std::swap(r.first, r.last);
    }
    return r;
}

// Drops the phantom line from a multi-line range.
LineRange drop_phantom(const TextBuffer& buf, LineRange r) {
    if (r.last > r.first && has_phantom_line(buf) && r.last == buf.line_count() - 1) {
        --r.last;
    }
    return r;
}

std::size_t chars(std::string_view s) noexcept {
    return utf8::char_count(s);
}

// Maps an original character position through sorted edits. An insertion exactly at `pos` is
// counted only when `inclusive`.
std::size_t map_pos(const std::vector<TextEdit>& edits, std::size_t pos, bool inclusive) {
    std::ptrdiff_t delta = 0;
    for (const TextEdit& e : edits) {
        const bool before = e.end < pos || (e.end == pos && (inclusive || e.start < e.end));
        if (!before) {
            break;
        }
        delta += static_cast<std::ptrdiff_t>(chars(e.replacement)) -
                 static_cast<std::ptrdiff_t>(e.end - e.start);
    }
    return static_cast<std::size_t>(static_cast<std::ptrdiff_t>(pos) + delta);
}

// Per-line helper data: char offset of the start of each line of the range.
struct LineInfo {
    std::size_t line;
    std::size_t start; // char offset of line start
    std::string_view text;
    std::size_t len; // chars of text
};

std::vector<LineInfo> collect_lines(const TextBuffer& buf, LineRange r) {
    std::vector<LineInfo> out;
    out.reserve(r.last - r.first + 1);
    std::size_t pos = buf.line_to_char(r.first);
    for (std::size_t i = r.first; i <= r.last; ++i) {
        const std::string_view view = buf.line_view(i);
        const std::string_view text = buf.line_text(i);
        out.push_back(LineInfo{i, pos, text, chars(text)});
        pos += chars(view);
    }
    return out;
}

// Result covering the lines of the range after `edits`.
LineEditResult finish_lines(const std::vector<LineInfo>& lines, std::vector<TextEdit> edits) {
    LineEditResult res;
    const std::size_t a = lines.front().start;
    const std::size_t b = lines.back().start + lines.back().len;
    res.selection = Sel::range(map_pos(edits, a, false), map_pos(edits, b, true));
    res.edits = std::move(edits);
    return res;
}

bool is_blank(std::string_view s) noexcept {
    return std::all_of(s.begin(), s.end(), [](char c) { return c == ' ' || c == '\t' || c == '\r'; });
}

std::size_t indent_bytes(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) {
        ++i;
    }
    return i;
}

Sel shift_sel(const Sel& sel, std::ptrdiff_t delta) {
    auto sh = [&](std::size_t p) {
        const auto v = static_cast<std::ptrdiff_t>(p) + delta;
        return static_cast<std::size_t>(std::max<std::ptrdiff_t>(v, 0));
    };
    Sel out = sel;
    out.anchor = sh(sel.anchor);
    out.head = sh(sel.head);
    return out;
}

std::string join_with_lf(const std::vector<LineInfo>& lines) {
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out.push_back('\n');
        }
        out.append(lines[i].text);
    }
    return out;
}

} // namespace

LineRange lines_of_selection(const TextBuffer& buf, const Sel& sel) {
    LineRange r{buf.char_to_line(sel.start()), buf.char_to_line(sel.end())};
    if (!sel.is_empty() && r.last > r.first && sel.end() == buf.line_to_char(r.last)) {
        --r.last;
    }
    return r;
}

LineEditResult move_lines_up(const TextBuffer& buf, LineRange range, const Sel& sel) {
    LineEditResult res;
    res.selection = sel;
    range = drop_phantom(buf, clamp_range(buf, range));
    if (range.first == 0) {
        return res;
    }
    const auto lines = collect_lines(buf, {range.first - 1, range.last});
    const std::string_view prev = lines.front().text;
    const std::vector<LineInfo> block(lines.begin() + 1, lines.end());
    std::string repl = join_with_lf(block);
    repl.push_back('\n');
    repl.append(prev);
    const std::size_t start = lines.front().start;
    const std::size_t end = lines.back().start + lines.back().len;
    res.edits.push_back(TextEdit{start, end, std::move(repl)});
    res.selection = shift_sel(sel, -static_cast<std::ptrdiff_t>(lines.front().len + 1));
    return res;
}

LineEditResult move_lines_down(const TextBuffer& buf, LineRange range, const Sel& sel) {
    LineEditResult res;
    res.selection = sel;
    range = drop_phantom(buf, clamp_range(buf, range));
    const std::size_t lc = buf.line_count();
    if (range.last + 1 >= lc || (has_phantom_line(buf) && range.last + 1 == lc - 1)) {
        return res;
    }
    const auto lines = collect_lines(buf, {range.first, range.last + 1});
    const std::string_view next = lines.back().text;
    const std::vector<LineInfo> block(lines.begin(), lines.end() - 1);
    std::string repl(next);
    repl.push_back('\n');
    repl.append(join_with_lf(block));
    res.edits.push_back(TextEdit{lines.front().start, lines.back().start + lines.back().len,
                                 std::move(repl)});
    res.selection = shift_sel(sel, static_cast<std::ptrdiff_t>(lines.back().len + 1));
    return res;
}

LineEditResult duplicate_lines(const TextBuffer& buf, LineRange range, const Sel& sel) {
    LineEditResult res;
    range = clamp_range(buf, range);
    const auto lines = collect_lines(buf, range);
    std::string block = join_with_lf(lines);
    const std::size_t lc = buf.line_count();
    std::size_t at = 0;
    std::string ins;
    if (range.last + 1 < lc) {
        at = lines.back().start + lines.back().len + 1; // start of the next line
        ins = block;
        ins.push_back('\n');
    } else {
        at = lines.back().start + lines.back().len; // end of text
        ins = "\n" + block;
    }
    res.selection = shift_sel(sel, static_cast<std::ptrdiff_t>(chars(block) + 1));
    res.edits.push_back(TextEdit{at, at, std::move(ins)});
    return res;
}

LineEditResult join_lines(const TextBuffer& buf, LineRange range) {
    range = clamp_range(buf, range);
    const std::size_t lc = buf.line_count();
    const std::size_t last_real = has_phantom_line(buf) ? lc - 2 : lc - 1;
    if (range.first == range.last) {
        range.last = range.first + 1;
    }
    range.last = std::min(range.last, last_real);
    if (range.first >= range.last) {
        LineEditResult res;
        const auto one = collect_lines(buf, {range.first, range.first});
        res.selection = Sel::range(one.front().start, one.front().start + one.front().len);
        return res;
    }
    const auto lines = collect_lines(buf, range);
    std::vector<TextEdit> edits;
    bool left_nonempty = !lines.front().text.empty();
    for (std::size_t i = 0; i + 1 < lines.size(); ++i) {
        const LineInfo& cur = lines[i];
        const LineInfo& nxt = lines[i + 1];
        const std::size_t left_end = cur.start + cur.len;
        const std::size_t ws = indent_bytes(nxt.text); // spaces/tabs: 1 char each
        const bool next_empty = ws == nxt.text.size();
        TextEdit e{left_end, left_end + 1 + ws, {}};
        if (!next_empty && left_nonempty) {
            e.replacement = " ";
        }
        edits.push_back(std::move(e));
        left_nonempty = left_nonempty || !next_empty;
    }
    return finish_lines(lines, std::move(edits));
}

LineEditResult split_lines(const TextBuffer& buf, LineRange range, std::size_t max_width,
                           std::size_t tab_width) {
    range = clamp_range(buf, range);
    const auto lines = collect_lines(buf, range);
    std::vector<TextEdit> edits;
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    if (max_width > 0) {
        for (const LineInfo& li : lines) {
            if (li.text.empty()) {
                continue;
            }
            const std::vector<char32_t> cps = utf8::decode(li.text);
            const std::size_t n = cps.size();
            constexpr std::size_t kNone = static_cast<std::size_t>(-1);
            std::size_t seg = 0;
            std::size_t i = 0;
            std::size_t col = 0;
            std::size_t last_space = kNone;
            while (i < n) {
                const char32_t cp = cps[i];
                const std::size_t w = (cp == U'\t') ? tab - (col % tab) : utf8::char_width(cp);
                if ((cp == U' ' || cp == U'\t') && i > seg) {
                    last_space = i;
                }
                if (col + w > max_width && i > seg) {
                    if (last_space != kNone && last_space > seg) {
                        edits.push_back(
                            TextEdit{li.start + last_space, li.start + last_space + 1, "\n"});
                        seg = last_space + 1;
                    } else {
                        edits.push_back(TextEdit{li.start + i, li.start + i, "\n"});
                        seg = i;
                    }
                    i = seg;
                    col = 0;
                    last_space = kNone;
                    continue;
                }
                col += w;
                ++i;
            }
        }
    }
    return finish_lines(lines, std::move(edits));
}

LineEditResult insert_blank_line_above(const TextBuffer& buf, std::size_t line) {
    LineEditResult res;
    line = std::min(line, buf.line_count() - 1);
    const std::size_t at = buf.line_to_char(line);
    res.edits.push_back(TextEdit{at, at, "\n"});
    res.selection = Sel::caret(at);
    return res;
}

LineEditResult insert_blank_line_below(const TextBuffer& buf, std::size_t line) {
    LineEditResult res;
    line = std::min(line, buf.line_count() - 1);
    const std::size_t end = buf.line_to_char(line) + chars(buf.line_text(line));
    if (line + 1 < buf.line_count()) {
        // The new empty line sits between this line's '\n' and the next line.
        res.edits.push_back(TextEdit{end + 1, end + 1, "\n"});
        res.selection = Sel::caret(end + 1);
    } else {
        res.edits.push_back(TextEdit{end, end, "\n"});
        res.selection = Sel::caret(end + 1);
    }
    return res;
}

LineEditResult indent_lines(const TextBuffer& buf, LineRange range, const IndentUnit& unit) {
    range = drop_phantom(buf, clamp_range(buf, range));
    const auto lines = collect_lines(buf, range);
    const std::string text = unit.text();
    std::vector<TextEdit> edits;
    if (!text.empty()) {
        for (const LineInfo& li : lines) {
            if (!li.text.empty()) {
                edits.push_back(TextEdit{li.start, li.start, text});
            }
        }
    }
    return finish_lines(lines, std::move(edits));
}

LineEditResult unindent_lines(const TextBuffer& buf, LineRange range, const IndentUnit& unit) {
    range = drop_phantom(buf, clamp_range(buf, range));
    const auto lines = collect_lines(buf, range);
    std::vector<TextEdit> edits;
    const std::size_t width = std::max<std::size_t>(1, unit.spaces);
    for (const LineInfo& li : lines) {
        std::size_t k = 0;
        if (!li.text.empty() && li.text.front() == '\t') {
            k = 1;
        } else {
            while (k < width && k < li.text.size() && li.text[k] == ' ') {
                ++k;
            }
        }
        if (k > 0) {
            edits.push_back(TextEdit{li.start, li.start + k, {}});
        }
    }
    return finish_lines(lines, std::move(edits));
}

namespace {

enum class CommentAction { Toggle, Set, Remove };

bool starts_with(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && s.substr(0, p.size()) == p;
}

bool ends_with(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && s.substr(s.size() - p.size()) == p;
}

std::string_view rtrim_ws(std::string_view s) noexcept {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

LineEditResult comment_lines(const TextBuffer& buf, LineRange range, const CommentStyle& style,
                             CommentAction action) {
    range = drop_phantom(buf, clamp_range(buf, range));
    const auto lines = collect_lines(buf, range);
    const bool use_line = style.has_line();
    if (!use_line && !style.has_block()) {
        return finish_lines(lines, {});
    }
    const std::string_view open = use_line ? style.line : style.block_open;
    const std::string_view close = use_line ? std::string_view{} : style.block_close;

    auto is_commented = [&](std::string_view text) {
        const std::string_view body = rtrim_ws(text.substr(indent_bytes(text)));
        if (!starts_with(body, open)) {
            return false;
        }
        return use_line || (body.size() >= open.size() + close.size() && ends_with(body, close));
    };

    bool any_non_blank = false;
    bool all_commented = true;
    for (const LineInfo& li : lines) {
        if (is_blank(li.text)) {
            continue;
        }
        any_non_blank = true;
        all_commented = all_commented && is_commented(li.text);
    }
    if (!any_non_blank) {
        return finish_lines(lines, {});
    }
    const bool do_comment = action == CommentAction::Set ||
                            (action == CommentAction::Toggle && !all_commented);

    std::vector<TextEdit> edits;
    for (const LineInfo& li : lines) {
        if (is_blank(li.text)) {
            continue;
        }
        const std::size_t ind = indent_bytes(li.text); // ASCII: bytes == chars
        const std::size_t body_end_b = rtrim_ws(li.text).size();
        const std::size_t body_end = chars(li.text.substr(0, body_end_b));
        if (do_comment) {
            edits.push_back(TextEdit{li.start + ind, li.start + ind, std::string(open) + " "});
            if (!use_line) {
                edits.push_back(TextEdit{li.start + body_end, li.start + body_end,
                                         " " + std::string(close)});
            }
        } else if (is_commented(li.text)) {
            const std::string_view after = li.text.substr(ind + open.size());
            const std::size_t open_chars = chars(open) + (starts_with(after, " ") ? 1U : 0U);
            edits.push_back(TextEdit{li.start + ind, li.start + ind + open_chars, {}});
            if (!use_line) {
                const std::size_t close_chars = chars(close);
                std::size_t cs = body_end - close_chars;
                const std::string_view before = li.text.substr(0, body_end_b - close.size());
                if (before.size() > ind + open.size() && before.back() == ' ') {
                    --cs; // also drop the space before the closing delimiter
                }
                edits.push_back(TextEdit{li.start + cs, li.start + body_end, {}});
            }
        }
    }
    return finish_lines(lines, std::move(edits));
}

} // namespace

LineEditResult toggle_line_comment(const TextBuffer& buf, LineRange range,
                                   const CommentStyle& style) {
    return comment_lines(buf, range, style, CommentAction::Toggle);
}

LineEditResult set_line_comment(const TextBuffer& buf, LineRange range, const CommentStyle& style) {
    return comment_lines(buf, range, style, CommentAction::Set);
}

LineEditResult remove_line_comment(const TextBuffer& buf, LineRange range,
                                   const CommentStyle& style) {
    return comment_lines(buf, range, style, CommentAction::Remove);
}

LineEditResult block_comment(const TextBuffer& buf, std::size_t char_start, std::size_t char_end,
                             const CommentStyle& style) {
    LineEditResult res;
    const std::size_t total = buf.char_length();
    char_start = std::min(char_start, total);
    char_end = std::min(char_end, total);
    if (char_start > char_end) {
        std::swap(char_start, char_end);
    }
    res.selection = Sel::range(char_start, char_end);
    if (!style.has_block()) {
        return res;
    }
    const std::string open(style.block_open);
    const std::string close(style.block_close);
    if (char_start == char_end) {
        res.edits.push_back(TextEdit{char_start, char_start, open + "  " + close});
        res.selection = Sel::caret(char_start + chars(open) + 1);
        return res;
    }
    res.edits.push_back(TextEdit{char_start, char_start, open + " "});
    res.edits.push_back(TextEdit{char_end, char_end, " " + close});
    res.selection = Sel::range(char_start, char_end + chars(open) + chars(close) + 2);
    return res;
}

LineEditResult block_uncomment(const TextBuffer& buf, std::size_t char_start,
                               std::size_t char_end, const CommentStyle& style) {
    LineEditResult res;
    const std::string& text = buf.text();
    const std::size_t total = buf.char_length();
    char_start = std::min(char_start, total);
    char_end = std::min(char_end, total);
    if (char_start > char_end) {
        std::swap(char_start, char_end);
    }
    res.selection = Sel::range(char_start, char_end);
    if (!style.has_block() || char_start == char_end) {
        return res;
    }
    const std::size_t bs = utf8::char_to_byte(text, char_start);
    const std::size_t be = utf8::char_to_byte(text, char_end);
    std::string_view sel(text.data() + bs, be - bs);
    auto is_ws = [](char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    std::size_t lo = 0;
    std::size_t hi = sel.size();
    while (lo < hi && is_ws(sel[lo])) {
        ++lo;
    }
    while (hi > lo && is_ws(sel[hi - 1])) {
        --hi;
    }
    const std::string_view body = sel.substr(lo, hi - lo);
    if (body.size() < style.block_open.size() + style.block_close.size() ||
        !starts_with(body, style.block_open) || !ends_with(body, style.block_close)) {
        return res;
    }
    std::size_t open_len = style.block_open.size();
    if (body.size() > open_len + style.block_close.size() && body[open_len] == ' ') {
        ++open_len;
    }
    std::size_t close_len = style.block_close.size();
    if (body.size() >= open_len + close_len + 1 && body[body.size() - close_len - 1] == ' ') {
        ++close_len;
    }
    const std::size_t open_start = char_start + chars(sel.substr(0, lo));
    const std::size_t open_chars = chars(body.substr(0, open_len));
    const std::size_t close_chars = chars(body.substr(body.size() - close_len));
    const std::size_t body_chars = chars(body);
    const std::size_t close_start = open_start + body_chars - close_chars;
    res.edits.push_back(TextEdit{open_start, open_start + open_chars, {}});
    res.edits.push_back(TextEdit{close_start, close_start + close_chars, {}});
    res.selection = Sel::range(char_start, char_end - open_chars - close_chars);
    return res;
}

namespace {

// Char index in `text` where display column `column` starts; pads is the number of spaces
// missing when the line ends before the column.
struct ColumnPos {
    std::size_t char_index;
    std::size_t pad;
};

ColumnPos locate_column(std::string_view text, std::size_t column, std::size_t tab) {
    std::size_t col = 0;
    std::size_t idx = 0;
    std::size_t pos = 0;
    while (pos < text.size() && col < column) {
        const char32_t cp = utf8::next_codepoint(text, pos);
        col += (cp == U'\t') ? tab - (col % tab) : utf8::char_width(cp);
        ++idx;
    }
    if (col < column) {
        return {idx, column - col};
    }
    return {idx, 0};
}

std::string format_number(std::uint64_t magnitude, int base, bool upper) {
    if (magnitude == 0) {
        return "0";
    }
    const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    std::string out;
    const auto b = static_cast<std::uint64_t>(base);
    while (magnitude > 0) {
        out.push_back(digits[magnitude % b]);
        magnitude /= b;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

LineEditResult column_fill(const TextBuffer& buf, LineRange range, std::size_t column,
                           const std::vector<std::string>& texts, std::size_t tab_width) {
    const auto lines = collect_lines(buf, clamp_range(buf, range));
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    std::vector<TextEdit> edits;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& t = texts.size() == 1 ? texts.front() : texts[i];
        const ColumnPos cp = locate_column(lines[i].text, column, tab);
        if (t.empty() && cp.pad == 0) {
            continue;
        }
        const std::size_t at = lines[i].start + cp.char_index;
        edits.push_back(TextEdit{at, at, std::string(cp.pad, ' ') + t});
    }
    return finish_lines(lines, std::move(edits));
}

} // namespace

LineEditResult column_fill_text(const TextBuffer& buf, LineRange range, std::size_t display_column,
                                std::string_view text, std::size_t tab_width) {
    return column_fill(buf, range, display_column, {std::string(text)}, tab_width);
}

LineEditResult column_fill_numbers(const TextBuffer& buf, LineRange range,
                                   std::size_t display_column, const NumberFill& fill,
                                   std::size_t tab_width) {
    range = clamp_range(buf, range);
    const std::size_t count = range.last - range.first + 1;
    const int base = (fill.base == 2 || fill.base == 8 || fill.base == 16) ? fill.base : 10;
    const std::size_t repeat = std::max<std::size_t>(1, fill.repeat);

    std::vector<bool> negative(count);
    std::vector<std::string> digits(count);
    std::size_t max_digits = 0;
    std::size_t max_total = 0;
    for (std::size_t i = 0; i < count; ++i) {
        // Unsigned arithmetic wraps instead of overflowing.
        const std::uint64_t v = static_cast<std::uint64_t>(fill.start) +
                                static_cast<std::uint64_t>(fill.step) *
                                    static_cast<std::uint64_t>(i / repeat);
        const auto sv = static_cast<std::int64_t>(v);
        negative[i] = sv < 0;
        const std::uint64_t mag = sv < 0 ? (~v + 1U) : v;
        digits[i] = format_number(mag, base, fill.uppercase);
        max_digits = std::max(max_digits, digits[i].size());
        max_total = std::max(max_total, digits[i].size() + (negative[i] ? 1U : 0U));
    }
    std::vector<std::string> texts(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::string s;
        if (negative[i]) {
            s.push_back('-');
        }
        if (fill.pad == NumberPad::Zero) {
            s.append(max_digits - digits[i].size(), '0');
        }
        s.append(digits[i]);
        if (fill.pad == NumberPad::Space) {
            s.insert(0, max_total - s.size(), ' ');
        }
        texts[i] = std::move(s);
    }
    return column_fill(buf, range, display_column, texts, tab_width);
}

CommentStyle comment_style_for(std::string_view lang) {
    struct Entry {
        std::string_view id;
        CommentStyle style;
    };
    static constexpr CommentStyle kC{"//", "/*", "*/"};
    static const std::array<Entry, 46> kTable{{
        {"cpp", kC},
        {"c", kC},
        {"rust", kC},
        {"python", {"#", {}, {}}},
        {"powershell", {"#", "<#", "#>"}},
        {"javascript", kC},
        {"typescript", kC},
        {"markdown", {{}, "<!--", "-->"}},
        {"json", kC},
        {"xml", {{}, "<!--", "-->"}},
        {"html", {{}, "<!--", "-->"}},
        {"css", {{}, "/*", "*/"}},
        {"toml", {"#", {}, {}}},
        {"yaml", {"#", {}, {}}},
        {"shell", {"#", {}, {}}},
        {"sql", {"--", "/*", "*/"}},
        {"java", kC},
        {"csharp", kC},
        {"go", kC},
        {"php", kC},
        {"ruby", {"#", {}, {}}},
        {"lua", {"--", "--[[", "]]"}},
        {"perl", {"#", {}, {}}},
        {"batch", {"REM", {}, {}}},
        {"ini", {";", {}, {}}},
        {"makefile", {"#", {}, {}}},
        {"cmake", {"#", "#[[", "]]"}},
        {"kotlin", kC},
        {"swift", kC},
        {"pascal", {"//", "(*", "*)"}},
        {"vb", {"'", {}, {}}},
        {"lisp", {";", "#|", "|#"}},
        {"haskell", {"--", "{-", "-}"}},
        {"latex", {"%", {}, {}}},
        {"fortran", {"!", {}, {}}},
        {"asm", {";", {}, {}}},
        {"dart", kC},
        {"scala", kC},
        {"r", {"#", {}, {}}},
        {"tcl", {"#", {}, {}}},
        {"dockerfile", {"#", {}, {}}},
        {"properties", {"#", {}, {}}},
        {"registry", {";", {}, {}}},
        {"inno", {";", {}, {}}},
        {"objc", kC},
        {"diff", {}},
    }};
    for (const Entry& e : kTable) {
        if (e.id == lang) {
            return e.style;
        }
    }
    return {};
}

} // namespace notedit::lineops
