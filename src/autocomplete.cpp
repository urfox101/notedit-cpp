#include "notedit/autocomplete.hpp"

#include "notedit/utf8.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace notedit::autocomplete {

namespace {

char ascii_lower_byte(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
}

/// Case-insensitive ASCII comparison; ties (equal ignoring case) are broken by plain bytes.
bool word_less(std::string_view a, std::string_view b) noexcept {
    const std::size_t n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        const char la = ascii_lower_byte(a[i]);
        const char lb = ascii_lower_byte(b[i]);
        if (la != lb) {
            return static_cast<unsigned char>(la) < static_cast<unsigned char>(lb);
        }
    }
    if (a.size() != b.size()) {
        return a.size() < b.size();
    }
    return a < b;
}

bool starts_with(std::string_view word, std::string_view prefix, bool ignore_case) noexcept {
    if (word.size() < prefix.size()) {
        return false;
    }
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        const char w = ignore_case ? ascii_lower_byte(word[i]) : word[i];
        const char p = ignore_case ? ascii_lower_byte(prefix[i]) : prefix[i];
        if (w != p) {
            return false;
        }
    }
    return true;
}

} // namespace

bool is_word_char(char32_t cp) noexcept {
    if (cp < 0x80U) {
        return (cp >= U'0' && cp <= U'9') || (cp >= U'a' && cp <= U'z') ||
               (cp >= U'A' && cp <= U'Z') || cp == U'_';
    }
    // Latin-1 controls, no-break space and Latin-1 punctuation/symbols; ª, µ and º are letters.
    if (cp <= 0xBFU) {
        return cp == 0xAAU || cp == 0xB5U || cp == 0xBAU;
    }
    if (cp == 0xFFFDU) {
        return false; // replacement character from malformed UTF-8
    }
    if ((cp >= 0x2000U && cp <= 0x206FU) ||   // general punctuation and spaces
        (cp >= 0x2190U && cp <= 0x2BFFU) ||   // arrows, math, technical, symbols
        (cp >= 0x3000U && cp <= 0x303FU) ||   // CJK symbols and punctuation
        (cp >= 0x3040U && cp <= 0x30FFU) ||   // hiragana and katakana
        (cp >= 0x3400U && cp <= 0x4DBFU) ||   // CJK extension A
        (cp >= 0x4E00U && cp <= 0x9FFFU) ||   // CJK unified ideographs
        (cp >= 0xAC00U && cp <= 0xD7AFU) ||   // Hangul syllables
        (cp >= 0xFF00U && cp <= 0xFFEFU) ||   // halfwidth and fullwidth forms
        (cp >= 0x1F000U && cp <= 0x1FAFFU)) { // emoji and pictographs
        return false;
    }
    return true;
}

WordRange word_range_at(std::string_view text, std::size_t char_offset) {
    const std::vector<char32_t> cps = utf8::decode(text);
    const std::size_t n = cps.size();
    const std::size_t pos = std::min(char_offset, n);

    std::size_t anchor = n; // index of a word character we can expand from
    if (pos < n && is_word_char(cps[pos])) {
        anchor = pos;
    } else if (pos > 0 && is_word_char(cps[pos - 1])) {
        anchor = pos - 1;
    }
    if (anchor == n) {
        return WordRange{pos, pos};
    }

    std::size_t start = anchor;
    while (start > 0 && is_word_char(cps[start - 1])) {
        --start;
    }
    std::size_t end = anchor + 1;
    while (end < n && is_word_char(cps[end])) {
        ++end;
    }
    return WordRange{start, end};
}

std::vector<std::string> collect_word_completions(std::string_view text, std::string_view prefix,
                                                  std::size_t max_results, bool ignore_case) {
    std::vector<std::string> result;
    if (prefix.empty()) {
        return result;
    }

    // Single linear pass: split the text into maximal runs of word characters (byte spans).
    std::unordered_set<std::string_view> unique;
    std::size_t pos = 0;
    std::size_t word_start = 0;
    bool in_word = false;
    while (pos <= text.size()) {
        bool word_cp = false;
        std::size_t next = pos;
        if (pos < text.size()) {
            const char32_t cp = utf8::next_codepoint(text, next);
            word_cp = is_word_char(cp);
        }
        if (word_cp) {
            if (!in_word) {
                word_start = pos;
                in_word = true;
            }
        } else if (in_word) {
            const std::string_view word = text.substr(word_start, pos - word_start);
            if (word.size() > prefix.size() && starts_with(word, prefix, ignore_case)) {
                unique.insert(word);
            }
            in_word = false;
        }
        if (pos >= text.size()) {
            break;
        }
        pos = next;
    }

    std::vector<std::string_view> sorted(unique.begin(), unique.end());
    std::sort(sorted.begin(), sorted.end(), word_less);
    if (max_results != 0 && sorted.size() > max_results) {
        sorted.resize(max_results);
    }

    result.reserve(sorted.size());
    for (const std::string_view word : sorted) {
        result.emplace_back(word);
    }
    return result;
}

} // namespace notedit::autocomplete
