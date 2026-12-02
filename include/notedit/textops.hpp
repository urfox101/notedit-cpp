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

} // namespace notedit::textops
