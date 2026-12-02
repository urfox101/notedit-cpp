#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::highlight {

enum class TokenKind {
    Plain,
    Keyword,
    Type,
    String,
    Comment,
    Number,
    Preprocessor,
    Operator,
};

struct Token {
    std::size_t start{0};
    std::size_t length{0};
    TokenKind kind{TokenKind::Plain};
};

struct Rgb {
    std::uint8_t r{0};
    std::uint8_t g{0};
    std::uint8_t b{0};
};

struct Palette {
    Rgb background{};
    Rgb plain{};
    Rgb keyword{};
    Rgb type{};
    Rgb string_lit{};
    Rgb comment{};
    Rgb number{};
    Rgb preprocessor{};
    Rgb op{};
};

/// Detects language identifier from file extension (e.g. "cpp", "rust", "python", "markdown").
std::string detect_language(std::string_view filename);

/// Tokenizes a single line of code for the given language.
std::vector<Token> tokenize_line(std::string_view lang, std::string_view line);

/// GitHub Light palette (v0.7.1, all token colors WCAG AA >= 4.5:1 against background).
Palette github_light_palette() noexcept;

/// One Dark palette (v0.7.1, all token colors WCAG AA >= 4.5:1 against background).
Palette one_dark_palette() noexcept;

/// Computes WCAG 2.1 contrast ratio between two sRGB colors.
double contrast_ratio(Rgb fg, Rgb bg) noexcept;

} // namespace notedit::highlight
