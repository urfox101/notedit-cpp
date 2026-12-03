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

// ---------------------------------------------------------------------------------------------
// Case conversion
// ---------------------------------------------------------------------------------------------

namespace {

struct CpRange {
    char32_t lo;
    char32_t hi;
};

// Ranges of alternating pairs: the first codepoint of a pair is upper, the next is lower.
constexpr CpRange kPairRanges[] = {
    {0x100, 0x12F}, {0x132, 0x137}, {0x139, 0x148}, {0x14A, 0x177}, {0x179, 0x17E},
    {0x460, 0x481}, {0x48A, 0x4BF}, {0x4C1, 0x4CE}, {0x4D0, 0x52F},
};

char32_t lower_of(char32_t cp) noexcept {
    if (cp < 0x80U) {
        return (cp >= U'A' && cp <= U'Z') ? cp + 0x20U : cp;
    }
    if (cp >= 0xC0U && cp <= 0xDEU) {
        return cp == 0xD7U ? cp : cp + 0x20U;
    }
    if (cp == 0x178U) {
        return 0xFFU;
    }
    if (cp >= 0x100U && cp <= 0x52FU) {
        for (const CpRange& r : kPairRanges) {
            if (cp >= r.lo && cp <= r.hi) {
                return ((cp - r.lo) % 2U == 0U) ? cp + 1U : cp;
            }
        }
        if (cp >= 0x391U && cp <= 0x3ABU) {
            return cp == 0x3A2U ? cp : cp + 0x20U;
        }
        if (cp == 0x386U) {
            return 0x3ACU;
        }
        if (cp >= 0x388U && cp <= 0x38AU) {
            return cp + 0x25U;
        }
        if (cp == 0x38CU) {
            return 0x3CCU;
        }
        if (cp == 0x38EU || cp == 0x38FU) {
            return cp + 0x3FU;
        }
        if (cp >= 0x410U && cp <= 0x42FU) {
            return cp + 0x20U;
        }
        if (cp >= 0x400U && cp <= 0x40FU) {
            return cp + 0x50U;
        }
        if (cp == 0x4C0U) {
            return 0x4CFU;
        }
        return cp;
    }
    if (cp >= 0xFF21U && cp <= 0xFF3AU) {
        return cp + 0x20U;
    }
    return cp;
}

char32_t upper_of(char32_t cp) noexcept {
    if (cp < 0x80U) {
        return (cp >= U'a' && cp <= U'z') ? cp - 0x20U : cp;
    }
    if (cp >= 0xE0U && cp <= 0xFEU) {
        return cp == 0xF7U ? cp : cp - 0x20U;
    }
    if (cp == 0xFFU) {
        return 0x178U;
    }
    if (cp >= 0x100U && cp <= 0x52FU) {
        for (const CpRange& r : kPairRanges) {
            if (cp >= r.lo && cp <= r.hi) {
                return ((cp - r.lo) % 2U == 1U) ? cp - 1U : cp;
            }
        }
        if (cp == 0x3C2U) {
            return 0x3A3U;
        }
        if (cp >= 0x3B1U && cp <= 0x3CBU) {
            return cp - 0x20U;
        }
        if (cp == 0x3ACU) {
            return 0x386U;
        }
        if (cp >= 0x3ADU && cp <= 0x3AFU) {
            return cp - 0x25U;
        }
        if (cp == 0x3CCU) {
            return 0x38CU;
        }
        if (cp == 0x3CDU || cp == 0x3CEU) {
            return cp - 0x3FU;
        }
        if (cp >= 0x430U && cp <= 0x44FU) {
            return cp - 0x20U;
        }
        if (cp >= 0x450U && cp <= 0x45FU) {
            return cp - 0x50U;
        }
        if (cp == 0x4CFU) {
            return 0x4C0U;
        }
        return cp;
    }
    if (cp >= 0xFF41U && cp <= 0xFF5AU) {
        return cp - 0x20U;
    }
    return cp;
}

bool is_cased(char32_t cp) noexcept {
    return upper_of(cp) != cp || lower_of(cp) != cp;
}

bool is_word_cp(char32_t cp) noexcept {
    if (cp < 0x80U) {
        return (cp >= U'0' && cp <= U'9') || (cp >= U'a' && cp <= U'z') ||
               (cp >= U'A' && cp <= U'Z') || cp == U'_';
    }
    if (cp <= 0xBFU) {
        return cp == 0xAAU || cp == 0xB5U || cp == 0xBAU;
    }
    if (cp == 0xD7U || cp == 0xF7U || cp == 0xFFFDU) {
        return false;
    }
    if ((cp >= 0x2000U && cp <= 0x206FU) || (cp >= 0x2190U && cp <= 0x2BFFU) ||
        (cp >= 0x2E00U && cp <= 0x2E7FU) || (cp >= 0x3000U && cp <= 0x3004U) ||
        (cp >= 0x3008U && cp <= 0x303FU) || (cp >= 0xFE00U && cp <= 0xFE0FU) ||
        (cp >= 0xFE30U && cp <= 0xFE4FU) || (cp >= 0xFF00U && cp <= 0xFF0FU) ||
        (cp >= 0xFF1AU && cp <= 0xFF20U) || (cp >= 0xFF3BU && cp <= 0xFF40U) ||
        (cp >= 0xFF5BU && cp <= 0xFF65U) || (cp >= 0x1F000U && cp <= 0x1FFFFU)) {
        return false;
    }
    return true;
}

struct CpItem {
    char32_t cp;
    std::size_t byte;
    std::size_t len;
};

std::vector<CpItem> decode_items(std::string_view text) {
    std::vector<CpItem> items;
    items.reserve(text.size());
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t start = pos;
        const char32_t cp = utf8::next_codepoint(text, pos);
        items.push_back(CpItem{cp, start, pos - start});
    }
    return items;
}

// Re-encodes `items` with `mapped[i]`; unchanged codepoints copy their original bytes.
std::string emit_items(std::string_view text, const std::vector<CpItem>& items,
                       const std::vector<char32_t>& mapped) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (mapped[i] == items[i].cp) {
            out.append(text.substr(items[i].byte, items[i].len));
        } else {
            utf8::append_codepoint(out, mapped[i]);
        }
    }
    return out;
}

bool is_ascii_only(std::string_view s) noexcept {
    return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80U; });
}

template <typename Fn>
std::string map_simple(std::string_view input, Fn fn) {
    if (is_ascii_only(input)) {
        std::string out(input);
        for (char& c : out) {
            c = static_cast<char>(fn(static_cast<char32_t>(static_cast<unsigned char>(c))));
        }
        return out;
    }
    const auto items = decode_items(input);
    std::vector<char32_t> mapped(items.size());
    for (std::size_t i = 0; i < items.size(); ++i) {
        mapped[i] = fn(items[i].cp);
    }
    return emit_items(input, items, mapped);
}

bool is_apostrophe(char32_t cp) noexcept {
    return cp == U'\'' || cp == 0x2019U;
}

std::string proper_impl(std::string_view input, bool blend) {
    const auto items = decode_items(input);
    std::vector<char32_t> mapped(items.size());
    bool in_word = false;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const char32_t cp = items[i].cp;
        mapped[i] = cp;
        if (is_word_cp(cp)) {
            if (!in_word) {
                mapped[i] = upper_of(cp);
            } else if (!blend) {
                mapped[i] = lower_of(cp);
            }
            in_word = true;
        } else if (in_word && is_apostrophe(cp) && i + 1 < items.size() &&
                   is_word_cp(items[i + 1].cp)) {
            // apostrophe inside a word keeps the word going
        } else {
            in_word = false;
        }
    }
    return emit_items(input, items, mapped);
}

bool is_space_cp(char32_t cp) noexcept {
    return cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' || cp == U'\v' || cp == U'\f' ||
           cp == 0x3000U || cp == 0xA0U;
}

std::string sentence_impl(std::string_view input, bool blend) {
    const auto items = decode_items(input);
    std::vector<char32_t> mapped(items.size());
    bool new_sentence = true;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const char32_t cp = items[i].cp;
        mapped[i] = cp;
        if (is_word_cp(cp)) {
            if (new_sentence) {
                mapped[i] = upper_of(cp);
            } else if (!blend) {
                mapped[i] = lower_of(cp);
            }
            new_sentence = false;
        } else if (cp == U'.' || cp == U'!' || cp == U'?') {
            if (i + 1 == items.size() || is_space_cp(items[i + 1].cp)) {
                new_sentence = true;
            }
        } else if (cp == 0x3002U || cp == 0xFF01U || cp == 0xFF1FU) {
            new_sentence = true;
        } else if (cp == U'\n' && i > 0 && items[i - 1].cp == U'\n') {
            new_sentence = true;
        }
    }
    return emit_items(input, items, mapped);
}

std::uint64_t splitmix64(std::uint64_t& state) noexcept {
    state += 0x9E3779B97F4A7C15ULL;
    std::uint64_t z = state;
    z = (z ^ (z >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27U)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31U);
}

} // namespace

std::string to_upper(std::string_view input) {
    return map_simple(input, [](char32_t cp) { return upper_of(cp); });
}

std::string to_lower(std::string_view input) {
    return map_simple(input, [](char32_t cp) { return lower_of(cp); });
}

std::string proper_case(std::string_view input) {
    return proper_impl(input, false);
}

std::string proper_case_blend(std::string_view input) {
    return proper_impl(input, true);
}

std::string sentence_case(std::string_view input) {
    return sentence_impl(input, false);
}

std::string sentence_case_blend(std::string_view input) {
    return sentence_impl(input, true);
}

std::string random_case(std::string_view input, std::uint32_t seed) {
    std::uint64_t state = seed;
    std::uint64_t bits = 0;
    unsigned avail = 0;
    return map_simple(input, [&](char32_t cp) {
        if (!is_cased(cp)) {
            return cp;
        }
        if (avail == 0) {
            bits = splitmix64(state);
            avail = 64;
        }
        const bool up = (bits & 1U) != 0;
        bits >>= 1U;
        --avail;
        return up ? upper_of(cp) : lower_of(cp);
    });
}

// ---------------------------------------------------------------------------------------------
// Line sorting and cleanup
// ---------------------------------------------------------------------------------------------

namespace {

struct NumKey {
    bool valid{false};
    bool neg{false};
    std::string_view int_digits{};  // without leading zeros
    std::string_view frac_digits{}; // without trailing zeros
};

NumKey parse_number(std::string_view line, bool allow_fraction, char sep) noexcept {
    NumKey key;
    std::size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) {
        ++i;
    }
    bool neg = false;
    if (i < line.size() && (line[i] == '-' || line[i] == '+')) {
        neg = line[i] == '-';
        ++i;
    }
    const std::size_t int_start = i;
    while (i < line.size() && line[i] >= '0' && line[i] <= '9') {
        ++i;
    }
    std::string_view ints = line.substr(int_start, i - int_start);
    std::string_view frac;
    if (allow_fraction && i + 1 < line.size() && line[i] == sep && line[i + 1] >= '0' &&
        line[i + 1] <= '9') {
        const std::size_t fs = i + 1;
        i = fs;
        while (i < line.size() && line[i] >= '0' && line[i] <= '9') {
            ++i;
        }
        frac = line.substr(fs, i - fs);
    }
    if (ints.empty() && frac.empty()) {
        return key;
    }
    while (!ints.empty() && ints.front() == '0') {
        ints.remove_prefix(1);
    }
    while (!frac.empty() && frac.back() == '0') {
        frac.remove_suffix(1);
    }
    key.valid = true;
    key.int_digits = ints;
    key.frac_digits = frac;
    key.neg = neg && !(ints.empty() && frac.empty());
    return key;
}

int compare_magnitude(const NumKey& a, const NumKey& b) noexcept {
    if (a.int_digits.size() != b.int_digits.size()) {
        return a.int_digits.size() < b.int_digits.size() ? -1 : 1;
    }
    if (const int c = a.int_digits.compare(b.int_digits); c != 0) {
        return c < 0 ? -1 : 1;
    }
    const int c = a.frac_digits.compare(b.frac_digits);
    return c < 0 ? -1 : (c > 0 ? 1 : 0);
}

int compare_numbers(const NumKey& a, const NumKey& b) noexcept {
    if (a.valid != b.valid) {
        return a.valid ? 1 : -1;
    }
    if (!a.valid) {
        return 0;
    }
    if (a.neg != b.neg) {
        return a.neg ? -1 : 1;
    }
    const int m = compare_magnitude(a, b);
    return a.neg ? -m : m;
}

} // namespace

std::string sort_lines(std::string_view input, LineSort mode, std::uint32_t seed) {
    if (input.empty()) {
        return {};
    }
    bool trailing = false;
    auto lines = split_lines_view(input, trailing);
    const std::size_t n = lines.size();
    std::vector<std::size_t> idx(n);
    for (std::size_t i = 0; i < n; ++i) {
        idx[i] = i;
    }

    auto sort_by = [&](const auto& keys, bool descending, const auto& cmp) {
        std::stable_sort(idx.begin(), idx.end(), [&](std::size_t a, std::size_t b) {
            return descending ? cmp(keys[b], keys[a]) < 0 : cmp(keys[a], keys[b]) < 0;
        });
    };

    switch (mode) {
    case LineSort::LexicographicAscending:
    case LineSort::LexicographicDescending: {
        sort_by(lines, mode == LineSort::LexicographicDescending,
                [](std::string_view a, std::string_view b) { return a.compare(b); });
        break;
    }
    case LineSort::CaseInsensitiveAscending:
    case LineSort::CaseInsensitiveDescending: {
        std::vector<std::string> keys;
        keys.reserve(n);
        for (const auto l : lines) {
            keys.push_back(to_lower(l));
        }
        sort_by(keys, mode == LineSort::CaseInsensitiveDescending,
                [](const std::string& a, const std::string& b) { return a.compare(b); });
        break;
    }
    case LineSort::LengthAscending:
    case LineSort::LengthDescending: {
        std::vector<std::size_t> keys;
        keys.reserve(n);
        for (const auto l : lines) {
            keys.push_back(utf8::char_count(l));
        }
        sort_by(keys, mode == LineSort::LengthDescending, [](std::size_t a, std::size_t b) {
            return a < b ? -1 : (a > b ? 1 : 0);
        });
        break;
    }
    case LineSort::IntegerAscending:
    case LineSort::IntegerDescending:
    case LineSort::DecimalDotAscending:
    case LineSort::DecimalDotDescending:
    case LineSort::DecimalCommaAscending:
    case LineSort::DecimalCommaDescending: {
        const bool fraction = mode != LineSort::IntegerAscending && mode != LineSort::IntegerDescending;
        const char sep = (mode == LineSort::DecimalCommaAscending ||
                          mode == LineSort::DecimalCommaDescending)
                             ? ','
                             : '.';
        const bool desc = mode == LineSort::IntegerDescending ||
                          mode == LineSort::DecimalDotDescending ||
                          mode == LineSort::DecimalCommaDescending;
        std::vector<NumKey> keys;
        keys.reserve(n);
        for (const auto l : lines) {
            keys.push_back(parse_number(l, fraction, sep));
        }
        sort_by(keys, desc, [](const NumKey& a, const NumKey& b) { return compare_numbers(a, b); });
        break;
    }
    case LineSort::Random: {
        std::uint64_t state = seed;
        for (std::size_t i = n; i > 1; --i) {
            const std::size_t j = static_cast<std::size_t>(splitmix64(state) % i);
            std::swap(idx[i - 1], idx[j]);
        }
        break;
    }
    }

    std::vector<std::string_view> sorted;
    sorted.reserve(n);
    for (const std::size_t i : idx) {
        sorted.push_back(lines[i]);
    }
    return join_lines_view(sorted, trailing);
}

std::string remove_consecutive_duplicate_lines(std::string_view input) {
    if (input.empty()) {
        return {};
    }
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::vector<std::string_view> out;
    out.reserve(lines.size());
    for (const auto l : lines) {
        if (out.empty() || out.back() != l) {
            out.push_back(l);
        }
    }
    return join_lines_view(out, trailing);
}

std::string eol_to_space(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        const char c = input[i];
        if (c == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                ++i;
            }
            out.push_back(' ');
        } else if (c == '\n') {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

std::string trim_both_and_eol_to_space(std::string_view input) {
    if (input.empty()) {
        return {};
    }
    bool trailing = false;
    const auto lines = split_lines_view(input, trailing);
    std::string out;
    out.reserve(input.size());
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            out.push_back(' ');
        }
        out.append(trim_end_view(trim_start_view(lines[i])));
    }
    if (trailing) {
        out.push_back(' ');
    }
    return out;
}

std::string leading_spaces_to_tabs(std::string_view input, std::size_t tab_width) {
    const std::size_t tab = std::max<std::size_t>(1, tab_width);
    std::string out;
    out.reserve(input.size());
    std::size_t pos = 0;
    while (pos < input.size()) {
        std::size_t col = 0;
        std::size_t i = pos;
        while (i < input.size() && (input[i] == ' ' || input[i] == '\t')) {
            col += (input[i] == '\t') ? tab - (col % tab) : 1;
            ++i;
        }
        out.append(col / tab, '\t');
        out.append(col % tab, ' ');
        const std::size_t nl = input.find('\n', i);
        if (nl == std::string_view::npos) {
            out.append(input.substr(i));
            break;
        }
        out.append(input.substr(i, nl - i + 1));
        pos = nl + 1;
    }
    return out;
}

} // namespace notedit::textops
