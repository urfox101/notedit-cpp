#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace notedit::highlight {

/// Token classes. Values are only ever appended (never reordered).
///
/// Palette fallback for kinds that a plain `Palette` has no dedicated colour for
/// (this is what `style_for` does when `Palette::extended` is false):
///   Function  -> plain       Tag      -> keyword    Attribute -> type
///   Heading   -> keyword     Emphasis -> plain      Link      -> number
///   Regex     -> string      Escape   -> number     Variable  -> type
///   Inserted  -> string      Deleted  -> keyword
enum class TokenKind {
    Plain,
    Keyword,
    Type,
    String,
    Comment,
    Number,
    Preprocessor,
    Operator,
    // ---- appended in v0.9 ----
    Function,  ///< name introduced by def/fn/function/func/...
    Tag,       ///< markup tag names and brackets: `<div`, `</div`, `>`, `/>`
    Attribute, ///< markup attribute, JSON/YAML/TOML/INI key
    Heading,   ///< Markdown heading line, INI/TOML `[section]`, diff file header
    Emphasis,  ///< Markdown *italic* / **bold**
    Link,      ///< Markdown links, bare URLs
    Regex,     ///< JavaScript/TypeScript regex literal
    Escape,    ///< HTML/XML entity `&amp;`
    Variable,  ///< `$var`, `${var}`, `%var%`, `@var`
    Inserted,  ///< diff `+` line
    Deleted,   ///< diff `-` line
};

/// A token covers `[start, start + length)` bytes of the line. Tokens returned by
/// `tokenize_line` are sorted by `start`, non-empty, in bounds and never overlap.
/// Gaps between tokens are plain text (Plain tokens are not emitted).
struct Token {
    std::size_t start{0};
    std::size_t length{0};
    TokenKind kind{TokenKind::Plain};
};

/// Lexer state carried from the end of one line to the start of the next
/// (open block comment, multi-line string, heredoc, Markdown fence, HTML <script>...).
/// A default-constructed LineState is "start of document / nothing open".
/// It is small, trivially copyable and equality comparable, so the editor can cache
/// one state per line and stop re-lexing as soon as a line's output state equals the
/// cached one.
struct LineState {
    std::uint8_t mode{0};
    std::uint8_t sub{0};
    std::uint8_t embed{0};
    std::uint8_t reserved{0};
    std::uint16_t depth{0};
    std::uint32_t aux{0};

    /// True when no construct spans into the next line.
    [[nodiscard]] bool is_default() const noexcept {
        return mode == 0 && sub == 0 && embed == 0 && depth == 0 && aux == 0;
    }
    /// True when a multi-line construct (block comment, multi-line string, heredoc,
    /// Markdown fence, YAML block scalar, CDATA/HTML comment) is open at this point.
    [[nodiscard]] bool spans_lines() const noexcept {
        return mode == 1 || mode == 2 || mode == 4 || mode == 5 || mode == 7 || mode == 8 ||
               mode == 10;
    }
    friend bool operator==(const LineState&, const LineState&) = default;
};
static_assert(std::is_trivially_copyable_v<LineState>);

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
    // ---- appended in v0.9; only honoured when `extended` is true ----
    bool extended{false};
    Rgb function{};
    Rgb tag{};
    Rgb attribute{};
    Rgb heading{};
    Rgb emphasis{};
    Rgb link{};
    Rgb regex{};
    Rgb escape{};
    Rgb variable{};
    Rgb inserted{};
    Rgb deleted{};
};

/// Selects the font-weight rules of `style_for`.
enum class ThemeId {
    Standard,           ///< github light / one dark: colours only
    NotepadPlusPlus,    ///< bold keywords/types/operators/headings, italic emphasis
};

struct TokenStyle {
    Rgb color{};
    bool bold{false};
    bool italic{false};
};

/// Colour + weight for a token kind. Kinds without a dedicated palette colour fall
/// back as documented on `TokenKind`.
TokenStyle style_for(const Palette& palette, TokenKind kind,
                     ThemeId theme = ThemeId::Standard) noexcept;

// ------------------------------------------------------------------ language registry

struct LanguageInfo {
    std::string_view id{};           ///< stable id, e.g. "cpp"
    std::string_view display_name{}; ///< Notepad++ Language-menu name, e.g. "C++"
    std::string_view description{};  ///< status-bar text, e.g. "C++ source file"
    std::vector<std::string_view> extensions{}; ///< lower-case, no dot
    std::vector<std::string_view> file_names{}; ///< exact names (compared case-insensitively)
    std::string_view line_comment{};        ///< "//" (empty = none)
    std::string_view block_comment_open{};  ///< "/*" (empty = none)
    std::string_view block_comment_close{}; ///< "*/"
};

/// All languages: "plain" first, then sorted by display name (case-insensitive).
const std::vector<LanguageInfo>& languages();

/// Looks up by id (also accepts a few aliases such as "cs", "js", "sh", "yml", "md").
/// Returns nullptr when unknown.
const LanguageInfo* find_language(std::string_view id);

/// Detects language id from a file name or path (exact names first, then extension,
/// then `Dockerfile.*` style prefixes). Returns "plain" when unknown.
std::string detect_language(std::string_view filename);

/// Detects language id from the first bytes of a document: shebang, `<?xml`,
/// `<!DOCTYPE html`, `<html`, `<?php`. Returns "plain" when nothing matches.
std::string detect_language_from_content(std::string_view first_bytes);

// ------------------------------------------------------------------ tokenizer

/// Tokenizes a single line as if it was the first line of a document (state = default).
std::vector<Token> tokenize_line(std::string_view lang, std::string_view line);

/// Stateful tokenizer. `in` is the state at the start of the line (taken from the
/// previous line's `*out`, or `LineState{}` for line 0); `*out` (may be null) receives
/// the state at the end of the line. Cost is linear in the line length.
/// Unknown / "plain" languages produce no tokens and pass `in` through unchanged.
std::vector<Token> tokenize_line(std::string_view lang, std::string_view line, LineState in,
                                 LineState* out);

// ------------------------------------------------------------------ palettes

/// GitHub Light palette (v0.7.1, all token colors WCAG AA >= 4.5:1 against background).
Palette github_light_palette() noexcept;

/// One Dark palette (v0.7.1, all token colors WCAG AA >= 4.5:1 against background).
Palette one_dark_palette() noexcept;

/// Notepad++ "Default" look: white background, black text, bold blue keywords, purple
/// types, green comments, grey strings, orange numbers, brown preprocessor, navy operators.
Palette notepadpp_default_palette() noexcept;

/// Notepad++ dark-mode look (dark grey background, light text).
Palette notepadpp_dark_palette() noexcept;

/// Computes WCAG 2.1 contrast ratio between two sRGB colors.
double contrast_ratio(Rgb fg, Rgb bg) noexcept;

} // namespace notedit::highlight
