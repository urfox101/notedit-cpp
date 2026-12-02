#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::utf8 {

/// Decodes a single UTF-8 codepoint starting at `byte_pos`, advancing `byte_pos`.
/// Returns U+FFFD on malformed byte sequences.
char32_t next_codepoint(std::string_view text, std::size_t& byte_pos) noexcept;

/// Appends a single Unicode codepoint encoded as UTF-8 into `out`.
void append_codepoint(std::string& out, char32_t cp);

/// Decodes an entire UTF-8 string into codepoints.
std::vector<char32_t> decode(std::string_view text);

/// Encodes a span/vector of codepoints back into UTF-8.
std::string encode(const std::vector<char32_t>& codepoints);

/// Returns the number of Unicode scalar values (codepoints) in `text`.
std::size_t char_count(std::string_view text) noexcept;

/// Converts a 0-based codepoint index to a byte offset (clamped to text.size()).
std::size_t char_to_byte(std::string_view text, std::size_t char_index) noexcept;

/// Converts a byte offset to a 0-based codepoint index.
std::size_t byte_to_char(std::string_view text, std::size_t byte_offset) noexcept;

/// Returns display cell width (0 for combining/control, 2 for CJK/fullwidth, 1 otherwise).
std::size_t char_width(char32_t cp) noexcept;

/// Returns true if the codepoint is a CJK ideograph or fullwidth character.
bool is_cjk(char32_t cp) noexcept;

/// Returns true if `text` is valid UTF-8.
bool is_valid_utf8(std::string_view text) noexcept;

} // namespace notedit::utf8
