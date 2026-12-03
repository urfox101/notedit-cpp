#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::autocomplete {

/// A word character is an ASCII letter, digit or underscore, or any code point >= 0x80 that is
/// not whitespace/punctuation in the CJK ranges below. CJK ideographs (U+4E00..U+9FFF,
/// U+3400..U+4DBF), kana (U+3040..U+30FF), Hangul (U+AC00..U+D7AF) and CJK/fullwidth
/// punctuation (U+3000..U+303F, U+FF00..U+FFEF) are NOT word characters, so Chinese text does
/// not produce giant "words".
bool is_word_char(char32_t cp) noexcept;

struct WordRange {
    std::size_t start{0}; ///< character offset of the first character of the word
    std::size_t end{0};   ///< one past the last character
    bool empty() const noexcept { return start == end; }
};

/// The word containing or immediately preceding/touching `char_offset` (so a caret at the end
/// of a word still finds it). Returns an empty range {char_offset, char_offset} when the
/// offset is not in or adjacent to a word. `char_offset` beyond the end is clamped.
WordRange word_range_at(std::string_view text, std::size_t char_offset);

/// Distinct words in `text` that start with `prefix` and are longer than it, sorted
/// (case-insensitive ASCII order, ties by plain byte order), at most `max_results`
/// (0 = unlimited). With `ignore_case`, the prefix match ignores ASCII case. An empty prefix
/// returns nothing.
std::vector<std::string> collect_word_completions(std::string_view text, std::string_view prefix,
                                                  std::size_t max_results = 50,
                                                  bool ignore_case = true);

} // namespace notedit::autocomplete
