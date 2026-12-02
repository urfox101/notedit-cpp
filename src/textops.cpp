#include "notedit/textops.hpp"
#include "notedit/utf8.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <set>
#include <sstream>
#include <stdexcept>

namespace notedit::textops {

namespace {

std::vector<std::string_view> split_lines_view(std::string_view input, bool& had_trailing_nl) {
    had_trailing_nl = !input.empty() && input.back() == '\n';
    if (had_trailing_nl) {
        input.remove_suffix(1);
    }
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = input.find('\n', start);
        if (nl == std::string_view::npos) {
            lines.push_back(input.substr(start));
            break;
        }
        lines.push_back(input.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

std::string join_lines_view(const std::vector<std::string_view>& lines, bool trailing_nl) {
    std::string out;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out.push_back('\n');
        }
        out.append(lines[i]);
    }
    if (trailing_nl) {
        out.push_back('\n');
    }
    return out;
}

std::string_view trim_start_view(std::string_view s) noexcept {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) {
        s.remove_prefix(1);
    }
    return s;
}

std::string_view trim_end_view(std::string_view s) noexcept {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())) != 0) {
        s.remove_suffix(1);
    }
    return s;
}

std::size_t display_width(std::string_view s) noexcept {
    std::size_t w = 0;
    std::size_t pos = 0;
    while (pos < s.size()) {
        w += utf8::char_width(utf8::next_codepoint(s, pos));
    }
    return w;
}

} // namespace

std::string to_fullwidth(std::string_view input) {
    std::string out;
    out.reserve(input.size() * 2);
    std::size_t pos = 0;
    while (pos < input.size()) {
        char32_t cp = utf8::next_codepoint(input, pos);
        if (cp == U' ') {
            cp = 0x3000U;
        } else if (cp >= 0x21U && cp <= 0x7EU) {
            cp = cp - 0x21U + 0xFF01U;
        }
        utf8::append_codepoint(out, cp);
    }
    return out;
}

std::string to_halfwidth(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    std::size_t pos = 0;
    while (pos < input.size()) {
        char32_t cp = utf8::next_codepoint(input, pos);
        if (cp == 0x3000U) {
            cp = U' ';
        } else if (cp >= 0xFF01U && cp <= 0xFF5EU) {
            cp = cp - 0xFF01U + 0x21U;
        }
        utf8::append_codepoint(out, cp);
    }
    return out;
}

std::string tabs_to_spaces(std::string_view input, std::size_t tab_width) {
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    std::string out;
    out.reserve(input.size());
    std::size_t col = 0;
    std::size_t pos = 0;
    while (pos < input.size()) {
        const char32_t cp = utf8::next_codepoint(input, pos);
        if (cp == U'\t') {
            const std::size_t spaces = tab - (col % tab);
            out.append(spaces, ' ');
            col += spaces;
        } else if (cp == U'\n') {
            out.push_back('\n');
            col = 0;
        } else {
            utf8::append_codepoint(out, cp);
            col += utf8::char_width(cp);
        }
    }
    return out;
}

std::string spaces_to_tabs(std::string_view input, std::size_t tab_width) {
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    std::string out;
    out.reserve(input.size());
    std::size_t col = 0;
    std::size_t pending = 0;
    std::size_t pos = 0;
    while (pos < input.size()) {
        const char32_t cp = utf8::next_codepoint(input, pos);
        if (cp == U' ') {
            ++pending;
            ++col;
            if (col % tab == 0) {
                out.push_back(pending > 1 ? '\t' : ' ');
                pending = 0;
            }
            continue;
        }
        out.append(pending, ' ');
        pending = 0;
        if (cp == U'\n') {
            out.push_back('\n');
            col = 0;
        } else if (cp == U'\t') {
            out.push_back('\t');
            col += tab - (col % tab);
        } else {
            utf8::append_codepoint(out, cp);
            col += utf8::char_width(cp);
        }
    }
    out.append(pending, ' ');
    return out;
}

std::string trim_leading(std::string_view input) {
    bool trailing = false;
    auto lines = split_lines_view(input, trailing);
    for (auto& l : lines) {
        l = trim_start_view(l);
    }
    return join_lines_view(lines, trailing);
}

std::string trim_trailing(std::string_view input) {
    bool trailing = false;
    auto lines = split_lines_view(input, trailing);
    for (auto& l : lines) {
        l = trim_end_view(l);
    }
    return join_lines_view(lines, trailing);
}

std::string trim_both(std::string_view input) {
    bool trailing = false;
    auto lines = split_lines_view(input, trailing);
    for (auto& l : lines) {
        l = trim_end_view(trim_start_view(l));
    }
    return join_lines_view(lines, trailing);
}

std::string join_lines(std::string_view input) {
    std::string out;
    std::size_t start = 0;
    std::size_t index = 0;
    while (true) {
        const std::size_t nl = input.find('\n', start);
        const std::string_view raw =
            (nl == std::string_view::npos) ? input.substr(start) : input.substr(start, nl - start);
        const std::string_view piece =
            (index == 0) ? trim_end_view(raw) : trim_end_view(trim_start_view(raw));
        if (index > 0 && !out.empty() && !piece.empty()) {
            out.push_back(' ');
        }
        out.append(piece);
        if (nl == std::string_view::npos) {
            break;
        }
        start = nl + 1;
        ++index;
    }
    return out;
}

std::string delete_empty_lines(std::string_view input, bool include_whitespace_only) {
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::vector<std::string_view> kept;
    kept.reserve(lines.size());
    for (const auto l : lines) {
        const bool is_empty = include_whitespace_only ? trim_start_view(l).empty() : l.empty();
        if (!is_empty) {
            kept.push_back(l);
        }
    }
    return join_lines_view(kept, trailing && !kept.empty());
}

std::string capitalize(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    bool at_word_start = true;
    for (const char ch : input) {
        const auto uch = static_cast<unsigned char>(ch);
        if (std::isalpha(uch) != 0) {
            out.push_back(static_cast<char>(at_word_start ? std::toupper(uch) : std::tolower(uch)));
            at_word_start = false;
        } else {
            out.push_back(ch);
            at_word_start = (std::isalnum(uch) == 0);
        }
    }
    return out;
}

std::string invert_case(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const char ch : input) {
        const auto uch = static_cast<unsigned char>(ch);
        if (std::islower(uch) != 0) {
            out.push_back(static_cast<char>(std::toupper(uch)));
        } else if (std::isupper(uch) != 0) {
            out.push_back(static_cast<char>(std::tolower(uch)));
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

int natural_compare(std::string_view lhs, std::string_view rhs) noexcept {
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < lhs.size() && j < rhs.size()) {
        const bool d1 = std::isdigit(static_cast<unsigned char>(lhs[i])) != 0;
        const bool d2 = std::isdigit(static_cast<unsigned char>(rhs[j])) != 0;
        if (d1 && d2) {
            const std::size_t s1 = i;
            while (i < lhs.size() && std::isdigit(static_cast<unsigned char>(lhs[i])) != 0) {
                ++i;
            }
            const std::size_t s2 = j;
            while (j < rhs.size() && std::isdigit(static_cast<unsigned char>(rhs[j])) != 0) {
                ++j;
            }
            std::string_view n1 = lhs.substr(s1, i - s1);
            std::string_view n2 = rhs.substr(s2, j - s2);
            while (n1.size() > 1 && n1.front() == '0') {
                n1.remove_prefix(1);
            }
            while (n2.size() > 1 && n2.front() == '0') {
                n2.remove_prefix(1);
            }
            if (n1.size() != n2.size()) {
                return n1.size() < n2.size() ? -1 : 1;
            }
            const int cmp = n1.compare(n2);
            if (cmp != 0) {
                return cmp < 0 ? -1 : 1;
            }
            continue;
        }
        if (lhs[i] != rhs[j]) {
            return static_cast<unsigned char>(lhs[i]) < static_cast<unsigned char>(rhs[j]) ? -1 : 1;
        }
        ++i;
        ++j;
    }
    if (i == lhs.size() && j == rhs.size()) {
        return 0;
    }
    return i == lhs.size() ? -1 : 1;
}

std::string reorder_lines(std::string_view input, LineOrder order) {
    if (input.empty()) {
        return {};
    }
    bool trailing = false;
    auto lines = split_lines_view(input, trailing);
    switch (order) {
    case LineOrder::Ascending:
        std::stable_sort(lines.begin(), lines.end());
        break;
    case LineOrder::Descending:
        std::stable_sort(lines.begin(), lines.end(),
                         [](std::string_view a, std::string_view b) { return a > b; });
        break;
    case LineOrder::Natural:
        std::stable_sort(lines.begin(), lines.end(), [](std::string_view a, std::string_view b) {
            return natural_compare(a, b) < 0;
        });
        break;
    case LineOrder::Reverse:
        std::reverse(lines.begin(), lines.end());
        break;
    }
    return join_lines_view(lines, trailing);
}

std::string unique_lines(std::string_view input) {
    if (input.empty()) {
        return {};
    }
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::set<std::string_view> seen;
    std::vector<std::string_view> out;
    out.reserve(lines.size());
    for (const auto l : lines) {
        if (seen.insert(l).second) {
            out.push_back(l);
        }
    }
    return join_lines_view(out, trailing);
}

std::string insert_numbering(std::string_view input, std::int64_t start, std::int64_t step,
                             std::size_t zero_pad, std::string_view prefix,
                             std::string_view suffix) {
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::ostringstream oss;
    std::int64_t cur = start;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            oss << '\n';
        }
        oss << prefix;
        if (zero_pad > 0) {
            oss << std::setw(static_cast<int>(zero_pad)) << std::setfill('0') << cur;
        } else {
            oss << cur;
        }
        oss << suffix << lines[i];
        cur += step;
    }
    if (trailing) {
        oss << '\n';
    }
    return oss.str();
}

std::string align_columns(std::string_view input, char delimiter) {
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::vector<std::vector<std::string_view>> rows;
    rows.reserve(lines.size());
    std::vector<std::size_t> col_widths;

    for (const auto line : lines) {
        std::vector<std::string_view> cols;
        std::size_t start = 0;
        while (true) {
            const std::size_t sep = line.find(delimiter, start);
            std::string_view cell = (sep == std::string_view::npos)
                                        ? line.substr(start)
                                        : line.substr(start, sep - start);
            cell = trim_end_view(trim_start_view(cell));
            const std::size_t col_idx = cols.size();
            const std::size_t w = display_width(cell);
            if (col_idx >= col_widths.size()) {
                col_widths.push_back(w);
            } else {
                col_widths[col_idx] = std::max(col_widths[col_idx], w);
            }
            cols.push_back(cell);
            if (sep == std::string_view::npos) {
                break;
            }
            start = sep + 1;
        }
        rows.push_back(std::move(cols));
    }

    std::string out;
    for (std::size_t r = 0; r < rows.size(); ++r) {
        if (r > 0) {
            out.push_back('\n');
        }
        for (std::size_t c = 0; c < rows[r].size(); ++c) {
            const std::string_view cell = rows[r][c];
            out.append(cell);
            if (c + 1 < rows[r].size()) {
                const std::size_t pad = col_widths[c] - display_width(cell);
                out.append(pad, ' ');
                out.push_back(delimiter);
                out.push_back(' ');
            }
        }
    }
    if (trailing) {
        out.push_back('\n');
    }
    return out;
}

std::string to_hex_string(std::span<const std::uint8_t> bytes, bool with_spaces) {
    static constexpr std::string_view kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(bytes.size() * (with_spaces ? 3U : 2U));
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (with_spaces && i > 0) {
            out.push_back(' ');
        }
        out.push_back(kHex[(bytes[i] >> 4U) & 0x0FU]);
        out.push_back(kHex[bytes[i] & 0x0FU]);
    }
    return out;
}

std::vector<std::uint8_t> from_hex_string(std::string_view hex_text) {
    auto hex_val = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') {
            return ch - '0';
        }
        if (ch >= 'a' && ch <= 'f') {
            return 10 + (ch - 'a');
        }
        if (ch >= 'A' && ch <= 'F') {
            return 10 + (ch - 'A');
        }
        return -1;
    };

    std::string nibbles;
    nibbles.reserve(hex_text.size());
    for (const char ch : hex_text) {
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == ',' || ch == '%' ||
            ch == ':' || ch == '-') {
            continue;
        }
        if (hex_val(ch) < 0) {
            throw std::runtime_error(std::string("無效的十六進位字元：") + ch);
        }
        nibbles.push_back(ch);
    }
    if (nibbles.size() % 2 != 0) {
        throw std::runtime_error("十六進位字串長度必須為偶數");
    }

    std::vector<std::uint8_t> out;
    out.reserve(nibbles.size() / 2);
    for (std::size_t i = 0; i < nibbles.size(); i += 2) {
        const auto byte =
            static_cast<std::uint8_t>((hex_val(nibbles[i]) << 4) | hex_val(nibbles[i + 1]));
        out.push_back(byte);
    }
    return out;
}

WordCountStats word_count(std::string_view input) noexcept {
    WordCountStats stats;
    stats.bytes = input.size();
    stats.lines = input.empty() ? 0 : 1;

    bool in_latin_word = false;
    std::size_t pos = 0;
    while (pos < input.size()) {
        const char32_t cp = utf8::next_codepoint(input, pos);
        if (cp == U'\n') {
            ++stats.lines;
            in_latin_word = false;
            continue;
        }
        if (cp == U'\r') {
            continue;
        }
        ++stats.chars_with_spaces;

        const bool is_space =
            (cp == U' ' || cp == U'\t' || cp == U'\v' || cp == U'\f' || cp == 0x3000U);
        if (!is_space) {
            ++stats.chars_no_spaces;
        }

        if (utf8::is_cjk(cp)) {
            ++stats.cjk_chars;
            ++stats.fullwidth_chars;
            ++stats.words;
            in_latin_word = false;
        } else if (cp >= 0x20U && cp <= 0x7EU) {
            ++stats.halfwidth_chars;
            if (std::isalnum(static_cast<unsigned char>(cp)) != 0 || cp == U'_' || cp == U'\'') {
                if (!in_latin_word) {
                    ++stats.words;
                    in_latin_word = true;
                }
            } else {
                in_latin_word = false;
            }
        } else {
            if (utf8::char_width(cp) == 2) {
                ++stats.fullwidth_chars;
            } else {
                ++stats.halfwidth_chars;
            }
            in_latin_word = false;
        }
    }
    return stats;
}

} // namespace notedit::textops
