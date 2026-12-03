#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::textops {

enum class LineOrder {
    Ascending,
    Descending,
    Natural,
    Reverse,
};

struct WordCountStats {
    std::size_t words{0};
    std::size_t chars_with_spaces{0};
    std::size_t chars_no_spaces{0};
    std::size_t cjk_chars{0};
    std::size_t halfwidth_chars{0};
    std::size_t fullwidth_chars{0};
    std::size_t lines{0};
    std::size_t bytes{0};
};

/// ASCII (and space) -> fullwidth Unicode forms.
std::string to_fullwidth(std::string_view input);

/// Fullwidth Unicode forms -> ASCII.
std::string to_halfwidth(std::string_view input);

/// Expands tabs to spaces respecting `tab_width` stops and CJK character widths.
std::string tabs_to_spaces(std::string_view input, std::size_t tab_width = 4);

/// Compresses space runs ending on tab stops into tabs.
std::string spaces_to_tabs(std::string_view input, std::size_t tab_width = 4);

std::string trim_leading(std::string_view input);
std::string trim_trailing(std::string_view input);
std::string trim_both(std::string_view input);

std::string join_lines(std::string_view input);
std::string delete_empty_lines(std::string_view input, bool include_whitespace_only);

std::string capitalize(std::string_view input);
std::string invert_case(std::string_view input);

/// Natural comparison supporting arbitrarily long digit runs; equal values preserve order.
int natural_compare(std::string_view lhs, std::string_view rhs) noexcept;

/// Reorders lines while preserving any trailing newline at EOF.
std::string reorder_lines(std::string_view input, LineOrder order);

/// Removes duplicate lines while preserving first-seen order and trailing EOF newline.
std::string unique_lines(std::string_view input);

/// Prepends incremental numbering to each line.
std::string insert_numbering(std::string_view input, std::int64_t start, std::int64_t step,
                             std::size_t zero_pad, std::string_view prefix,
                             std::string_view suffix);

/// Aligns columns separated by `delimiter` using CJK-aware cell widths.
std::string align_columns(std::string_view input, char delimiter = ',');

/// Encodes raw bytes as uppercase hex string (optionally space-separated).
std::string to_hex_string(std::span<const std::uint8_t> bytes, bool with_spaces = true);

/// Decodes hex strings in formats like "4D6F64", "4D 6F 64", "%4D%6F%64", or "4D,6F,64".
/// Throws std::runtime_error on invalid hex input.
std::vector<std::uint8_t> from_hex_string(std::string_view hex_text);

/// Computes MadEdit-style CJK-aware word and character statistics.
WordCountStats word_count(std::string_view input) noexcept;

// ---------------------------------------------------------------------------------------------
// Case conversion (Notepad++ Edit > Convert Case To).
//
// All functions work on UTF-8 and map ASCII, Latin-1 Supplement, Latin Extended-A, Greek,
// Cyrillic and fullwidth Latin letters. Every other codepoint (CJK, emoji, ...) and any invalid
// byte is copied through unchanged, so the output is never corrupted. A "word" for the
// proper-case functions is a run of letters, digits and non-ASCII non-punctuation codepoints;
// an apostrophe (' or U+2019) between two letters does not end a word ("don't" is one word).
// ---------------------------------------------------------------------------------------------

/// UPPERCASE.
std::string to_upper(std::string_view input);
/// lowercase.
std::string to_lower(std::string_view input);
/// First letter of every word upper, the rest lower ("hELLO wORLD" -> "Hello World").
std::string proper_case(std::string_view input);
/// First letter of every word raised to upper; other letters are left as they are.
std::string proper_case_blend(std::string_view input);
/// First letter of every sentence upper, all other letters lower. A sentence ends at '.', '!',
/// '?' followed by whitespace or end of text, or at a CJK/fullwidth terminator (U+3002, U+FF01,
/// U+FF1F), or after a blank line.
std::string sentence_case(std::string_view input);
/// Like sentence_case but only raises sentence-initial letters; other letters are untouched.
std::string sentence_case_blend(std::string_view input);
/// Each cased letter becomes upper or lower pseudo-randomly. Deterministic for a given seed.
std::string random_case(std::string_view input, std::uint32_t seed);

// ---------------------------------------------------------------------------------------------
// Line sorting (Notepad++ Edit > Line Operations > Sort Lines ...).
// All preserve a trailing LF at the end of the text. Sorting is stable: lines comparing equal
// keep their original relative order.
// ---------------------------------------------------------------------------------------------

enum class LineSort {
    LexicographicAscending,    ///< byte order (same as LineOrder::Ascending)
    LexicographicDescending,
    CaseInsensitiveAscending,  ///< compared after to_lower() folding of the supported alphabets
    CaseInsensitiveDescending,
    LengthAscending,           ///< length in Unicode characters
    LengthDescending,
    IntegerAscending,
    IntegerDescending,
    DecimalDotAscending,       ///< decimal numbers with '.' as the decimal separator
    DecimalDotDescending,
    DecimalCommaAscending,     ///< decimal numbers with ',' as the decimal separator
    DecimalCommaDescending,
    Random,                    ///< Fisher-Yates shuffle driven by the seed
};

/// Sorts lines. Numeric modes read the number from the start of the line after leading
/// whitespace: optional sign, digits (integer modes), or digits with one separator and more
/// digits (decimal modes; the other separator ends the number). Integers of any length compare
/// exactly. Lines without a leading number are "smaller than every number": they come first in
/// ascending order and last in descending order, in original relative order. `seed` is only
/// used by LineSort::Random.
std::string sort_lines(std::string_view input, LineSort mode, std::uint32_t seed = 0);

/// Removes a line when it equals the line directly above it (Notepad++ "Remove Consecutive
/// Duplicate Lines"). Preserves a trailing LF.
std::string remove_consecutive_duplicate_lines(std::string_view input);

/// Replaces every line break (LF, CRLF, CR) with a single space, including a final one.
std::string eol_to_space(std::string_view input);

/// Trims leading and trailing whitespace of every line, then replaces each line break with a
/// space (a final line break becomes a trailing space).
std::string trim_both_and_eol_to_space(std::string_view input);

/// Converts only the leading whitespace of each line: every full `tab_width` columns of
/// indentation become one tab, leftover columns stay spaces. Text after the indentation is not
/// touched (unlike spaces_to_tabs).
std::string leading_spaces_to_tabs(std::string_view input, std::size_t tab_width = 4);

} // namespace notedit::textops
