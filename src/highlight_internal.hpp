#pragma once
// Internal to the highlight module (not installed, not part of the public API).

#include "notedit/highlight.hpp"

#include <cstdint>
#include <string_view>
#include <unordered_set>

namespace notedit::highlight::detail {

enum Flag : std::uint64_t {
    F_ICASE = 1ULL << 0,        // keywords are case-insensitive
    F_SQ = 1ULL << 1,           // 'single quoted' strings
    F_SQ_CHAR = 1ULL << 2,      // 'c' char literals only (Rust, Haskell...)
    F_DQ = 1ULL << 3,           // "double quoted" strings
    F_BT_STR = 1ULL << 4,       // `backtick` single-line string
    F_TEMPLATE = 1ULL << 5,     // `template literal` spanning lines (escapes)
    F_BT_RAW = 1ULL << 6,       // `raw string` spanning lines (Go)
    F_TRIPLE_DQ = 1ULL << 7,    // """ ... """
    F_TRIPLE_SQ = 1ULL << 8,    // ''' ... '''
    F_CPP_RAW = 1ULL << 9,      // R"delim( ... )delim"
    F_RUST_RAW = 1ULL << 10,    // r#"..."#
    F_CS_VERB = 1ULL << 11,     // @"..." with "" escape
    F_HEREDOC = 1ULL << 12,     // <<WORD heredocs
    F_PP = 1ULL << 13,          // #directive at line start
    F_DOLLAR_IDENT = 1ULL << 14,// '$' is an identifier character
    F_VAR_DOLLAR = 1ULL << 15,  // $var / ${var}
    F_AT_VAR = 1ULL << 16,      // @var
    F_AT_ANNOT = 1ULL << 17,    // @Annotation / decorator
    F_AT_KW = 1ULL << 18,       // @interface (Objective-C)
    F_PERCENT_VAR = 1ULL << 19, // %hash (Perl)
    F_REGEX = 1ULL << 20,       // /regex/ literals
    F_PRIME_IDENT = 1ULL << 21, // foo' identifiers
    F_CAP_TYPE = 1ULL << 22,    // Capitalised identifiers are types
    F_DOT_DIRECTIVE = 1ULL << 23,
    F_NEST = 1ULL << 24,        // nested block comments
    F_RUST_ATTR = 1ULL << 25,   // #[attr]
    F_CSS = 1ULL << 26,
    F_DASH_IDENT = 1ULL << 27,  // identifiers may contain '-'
    F_LONG_BRACKET = 1ULL << 28,// Lua/CMake [[ ]] strings and comments
    F_DQ_MULTI = 1ULL << 29,    // "strings" continue across lines (CMake)
    F_LS_SEMI = 1ULL << 30,     // ';' at line start is a comment (INI/Inno)
    F_LS_SECTION = 1ULL << 31,  // [Section] at line start
    F_KV = 1ULL << 32,          // key = value (key becomes Attribute)
    F_YAML = 1ULL << 33,
    F_BATCH = 1ULL << 34,
    F_MAKE = 1ULL << 35,
    F_SHEBANG = 1ULL << 36,     // #! first-line
    F_LATEX = 1ULL << 37,
    F_JSON_KEY = 1ULL << 38,
    F_PASCAL = 1ULL << 39,
    F_PS = 1ULL << 40,          // PowerShell here-strings, -params
    F_POD = 1ULL << 41,         // Perl POD blocks
    F_DIGITSEP = 1ULL << 42,    // C++14 digit separators 1'000
    F_MAKE_VAR = 1ULL << 43,    // $(VAR)
    F_HASKELL = 1ULL << 44,     // "--" is a comment only when not part of an operator
    F_PASCAL_HEX = 1ULL << 45,  // $FF
    F_LUA_STYLE = 1ULL << 46,   // ("-- [[" comments)
};

enum class Family { Generic, Markup, Markdown, Diff, Config };

struct Spec {
    std::string_view id{};
    Family family{Family::Generic};
    const char* kw{""};
    const char* ty{""};
    const char* defkw{""};  // next identifier is a function name
    const char* clskw{""};  // next identifier is a type name
    const char* lc0{""};
    const char* lc1{""};
    const char* bo0{""};
    const char* bc0{""};
    const char* bo1{""};
    const char* bc1{""};
    const char* lbo{""};    // line-start block comment open (Ruby =begin)
    const char* lbc{""};
    std::uint64_t flags{0};
    char esc{'\\'};         // string escape char (0 = none)
    bool html{false};       // markup: handle <script>/<style>
    std::unordered_set<std::string_view> kws{};
    std::unordered_set<std::string_view> tys{};
    std::unordered_set<std::string_view> defs{};
    std::unordered_set<std::string_view> clss{};

    [[nodiscard]] bool has(Flag f) const noexcept { return (flags & f) != 0; }
};

/// Resolves an id (or alias) to its lexer spec; nullptr for plain/unknown.
const Spec* spec_for(std::string_view lang);

/// Lexer implementation entry points (highlight_lex.cpp).
void lex_generic(const Spec& sp, std::string_view s, std::size_t base, bool at_line_start,
                 LineState& st, std::vector<Token>& out);

} // namespace notedit::highlight::detail
