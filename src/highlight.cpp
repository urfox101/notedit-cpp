#include "notedit/highlight.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace notedit::highlight {

namespace {

double linearize_channel(std::uint8_t c) noexcept {
    const double s = static_cast<double>(c) / 255.0;
    return (s <= 0.03928) ? (s / 12.92) : std::pow((s + 0.055) / 1.055, 2.4);
}

double relative_luminance(Rgb rgb) noexcept {
    return 0.2126 * linearize_channel(rgb.r) + 0.7152 * linearize_channel(rgb.g) +
           0.0722 * linearize_channel(rgb.b);
}

const std::set<std::string_view>& keywords_for(std::string_view lang) {
    static const std::set<std::string_view> kCpp = {
        "auto",     "bool",      "break",     "case",      "catch",  "char",     "class",
        "const",    "constexpr", "continue",  "default",   "delete", "do",       "double",
        "else",     "enum",      "explicit",  "false",     "float",  "for",      "if",
        "inline",   "int",       "long",      "namespace", "new",    "noexcept", "nullptr",
        "override", "private",   "protected", "public",    "return", "short",    "sizeof",
        "static",   "struct",    "switch",    "template",  "this",   "throw",    "true",
        "try",      "typename",  "using",     "virtual",   "void",   "while",
    };
    static const std::set<std::string_view> kRust = {
        "as",     "async",  "await", "break",  "const",  "continue", "crate", "else",
        "enum",   "extern", "false", "fn",     "for",    "if",       "impl",  "in",
        "let",    "loop",   "match", "mod",    "move",   "mut",      "pub",   "ref",
        "return", "self",   "Self",  "static", "struct", "super",    "trait", "true",
        "type",   "unsafe", "use",   "where",  "while",
    };
    static const std::set<std::string_view> kPython = {
        "and",  "as",     "assert", "async",  "await",  "break",   "class",    "continue", "def",
        "del",  "elif",   "else",   "except", "False",  "finally", "for",      "from",     "global",
        "if",   "import", "in",     "is",     "lambda", "None",    "nonlocal", "not",      "or",
        "pass", "raise",  "return", "True",   "try",    "while",   "with",     "yield",
    };
    static const std::set<std::string_view> kPowerShell = {
        "begin",   "break",  "catch",    "class", "continue", "data",   "do",      "dynamicparam",
        "else",    "elseif", "end",      "enum",  "exit",     "filter", "finally", "for",
        "foreach", "from",   "function", "if",    "in",       "param",  "process", "return",
        "switch",  "throw",  "trap",     "try",   "until",    "using",  "while",   "workflow",
    };
    static const std::set<std::string_view> kEmpty = {};

    if (lang == "cpp" || lang == "c") {
        return kCpp;
    }
    if (lang == "rust") {
        return kRust;
    }
    if (lang == "python") {
        return kPython;
    }
    if (lang == "powershell") {
        return kPowerShell;
    }
    return kEmpty;
}

} // namespace

std::string detect_language(std::string_view filename) {
    const std::size_t dot = filename.rfind('.');
    if (dot == std::string_view::npos) {
        return "plain";
    }
    std::string ext(filename.substr(dot + 1));
    for (char& ch : ext) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    if (ext == "cpp" || ext == "cc" || ext == "cxx" || ext == "hpp" || ext == "hh") {
        return "cpp";
    }
    if (ext == "c" || ext == "h") {
        return "c";
    }
    if (ext == "rs") {
        return "rust";
    }
    if (ext == "py") {
        return "python";
    }
    if (ext == "js" || ext == "mjs") {
        return "javascript";
    }
    if (ext == "ts" || ext == "tsx") {
        return "typescript";
    }
    if (ext == "json") {
        return "json";
    }
    if (ext == "xml" || ext == "html" || ext == "htm") {
        return "xml";
    }
    if (ext == "md" || ext == "markdown") {
        return "markdown";
    }
    if (ext == "toml") {
        return "toml";
    }
    if (ext == "ini" || ext == "cfg") {
        return "ini";
    }
    if (ext == "sh" || ext == "bash") {
        return "shell";
    }
    if (ext == "ps1" || ext == "psm1" || ext == "psd1") {
        return "powershell";
    }
    if (ext == "sql") {
        return "sql";
    }
    if (ext == "yaml" || ext == "yml") {
        return "yaml";
    }
    return "plain";
}

std::vector<Token> tokenize_line(std::string_view lang, std::string_view line) {
    std::vector<Token> toks;
    const auto& kws = keywords_for(lang);
    const bool hash_comment =
        (lang == "python" || lang == "shell" || lang == "toml" || lang == "yaml");
    std::size_t i = 0;

    while (i < line.size()) {
        if ((lang == "cpp" || lang == "c") && i == 0 && line[i] == '#') {
            toks.push_back(Token{0, line.size(), TokenKind::Preprocessor});
            break;
        }
        if (hash_comment && line[i] == '#') {
            toks.push_back(Token{i, line.size() - i, TokenKind::Comment});
            break;
        }
        if (!hash_comment && i + 1 < line.size() && line[i] == '/' && line[i + 1] == '/') {
            toks.push_back(Token{i, line.size() - i, TokenKind::Comment});
            break;
        }
        if (line[i] == '"' || line[i] == '\'') {
            const char quote = line[i];
            const std::size_t start = i++;
            while (i < line.size()) {
                if (line[i] == '\\' && i + 1 < line.size()) {
                    i += 2;
                    continue;
                }
                if (line[i] == quote) {
                    ++i;
                    break;
                }
                ++i;
            }
            toks.push_back(Token{start, i - start, TokenKind::String});
            continue;
        }
        if (std::isdigit(static_cast<unsigned char>(line[i])) != 0) {
            const std::size_t start = i++;
            while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) != 0 ||
                                       line[i] == '.' || line[i] == '_')) {
                ++i;
            }
            toks.push_back(Token{start, i - start, TokenKind::Number});
            continue;
        }
        if (lang == "powershell" && line[i] == '$' && i + 1 < line.size() &&
            (std::isalpha(static_cast<unsigned char>(line[i + 1])) != 0 || line[i + 1] == '_')) {
            const std::size_t start = i++;
            while (i < line.size() && (std::isalnum(static_cast<unsigned char>(line[i])) != 0 ||
                                       line[i] == '_' || line[i] == ':')) {
                ++i;
            }
            toks.push_back(Token{start, i - start, TokenKind::Type});
            continue;
        }
        if (lang == "powershell" && line[i] == '.' && i + 1 < line.size() &&
            std::isupper(static_cast<unsigned char>(line[i + 1])) != 0) {
            const std::size_t start = i++;
            while (i < line.size() && std::isalpha(static_cast<unsigned char>(line[i])) != 0) {
                ++i;
            }
            toks.push_back(Token{start, i - start, TokenKind::Preprocessor});
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(line[i])) != 0 || line[i] == '_') {
            const std::size_t start = i++;
            while (i < line.size() &&
                   (std::isalnum(static_cast<unsigned char>(line[i])) != 0 || line[i] == '_')) {
                ++i;
            }
            const std::string_view word = line.substr(start, i - start);
            const TokenKind kind = kws.contains(word) ? TokenKind::Keyword : TokenKind::Plain;
            toks.push_back(Token{start, i - start, kind});
            continue;
        }
        ++i;
    }
    return toks;
}

Palette github_light_palette() noexcept {
    return Palette{
        .background = Rgb{0xFF, 0xFF, 0xFF},
        .plain = Rgb{0x24, 0x29, 0x2F},
        .keyword = Rgb{0xCF, 0x22, 0x2E},
        .type = Rgb{0x82, 0x50, 0xDF},
        .string_lit = Rgb{0x0A, 0x30, 0x69},
        .comment = Rgb{0x57, 0x60, 0x6A}, // WCAG AA >= 4.5:1 on #FFFFFF
        .number = Rgb{0x05, 0x50, 0xAE},
        .preprocessor = Rgb{0x95, 0x38, 0x00},
        .op = Rgb{0x24, 0x29, 0x2F},
    };
}

Palette one_dark_palette() noexcept {
    return Palette{
        .background = Rgb{0x1E, 0x1E, 0x1E},
        .plain = Rgb{0xD4, 0xD4, 0xD4},
        .keyword = Rgb{0xC6, 0x78, 0xDD},
        .type = Rgb{0xE5, 0xC0, 0x7B},
        .string_lit = Rgb{0x98, 0xC3, 0x79},
        .comment = Rgb{0x8B, 0x94, 0x9E}, // WCAG AA >= 4.5:1 on #1E1E1E
        .number = Rgb{0xD1, 0x9A, 0x66},
        .preprocessor = Rgb{0x61, 0xAF, 0xEF},
        .op = Rgb{0x56, 0xB6, 0xC2},
    };
}

double contrast_ratio(Rgb fg, Rgb bg) noexcept {
    const double l1 = relative_luminance(fg);
    const double l2 = relative_luminance(bg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

} // namespace notedit::highlight
