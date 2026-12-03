#include "notedit/highlight.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string>
#include <unordered_map>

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

char lower(char c) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

std::string to_lower(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = lower(ch);
    }
    return out;
}

LanguageInfo L(std::string_view id, std::string_view name, std::string_view desc,
               std::vector<std::string_view> exts, std::vector<std::string_view> names,
               std::string_view lc, std::string_view bo, std::string_view bc) {
    LanguageInfo li;
    li.id = id;
    li.display_name = name;
    li.description = desc;
    li.extensions = std::move(exts);
    li.file_names = std::move(names);
    li.line_comment = lc;
    li.block_comment_open = bo;
    li.block_comment_close = bc;
    return li;
}

std::vector<LanguageInfo> build_languages() {
    std::vector<LanguageInfo> v;
    v.push_back(L("asm", "Assembly", "Assembly language source file",
                  {"asm", "s", "inc", "nasm", "masm"}, {}, ";", "", ""));
    v.push_back(L("batch", "Batch", "Windows batch file", {"bat", "cmd", "nt"}, {}, "::", "", ""));
    v.push_back(L("c", "C", "C source file", {"c", "h"}, {}, "//", "/*", "*/"));
    v.push_back(L("cpp", "C++", "C++ source file",
                  {"cpp", "cc", "cxx", "c++", "hpp", "hh", "hxx", "h++", "ino", "ipp", "tpp", "inl",
                   "cppm", "ixx"},
                  {}, "//", "/*", "*/"));
    v.push_back(L("csharp", "C#", "C# source file", {"cs", "csx"}, {}, "//", "/*", "*/"));
    v.push_back(L("cmake", "CMake", "CMake file", {"cmake"}, {"CMakeLists.txt"}, "#", "#[[", "]]"));
    v.push_back(L("css", "CSS", "Cascading Style Sheets File", {"css", "scss", "less"}, {}, "", "/*",
                  "*/"));
    v.push_back(L("dart", "Dart", "Dart source file", {"dart"}, {}, "//", "/*", "*/"));
    v.push_back(L("diff", "Diff", "Diff file", {"diff", "patch", "rej"}, {}, "", "", ""));
    v.push_back(L("dockerfile", "Dockerfile", "Dockerfile", {"dockerfile"},
                  {"Dockerfile", "Containerfile"}, "#", "", ""));
    v.push_back(L("fortran", "Fortran", "Fortran free form source file",
                  {"f90", "f95", "f03", "f08", "f", "for", "f77", "f18"}, {}, "!", "", ""));
    v.push_back(L("go", "Go", "Go source file", {"go"}, {}, "//", "/*", "*/"));
    v.push_back(L("haskell", "Haskell", "Haskell source file", {"hs", "lhs", "hsc"}, {}, "--", "{-",
                  "-}"));
    v.push_back(L("html", "HTML", "Hyper Text Markup Language file",
                  {"html", "htm", "xhtml", "shtml", "hta"}, {}, "", "<!--", "-->"));
    v.push_back(L("ini", "INI", "MS ini file", {"ini", "inf", "cfg", "conf", "url", "lnk"},
                  {".editorconfig", ".gitconfig", "desktop.ini"}, ";", "", ""));
    v.push_back(L("inno", "Inno Setup", "Inno Setup script", {"iss"}, {}, ";", "{", "}"));
    v.push_back(L("java", "Java", "Java source file", {"java"}, {}, "//", "/*", "*/"));
    v.push_back(L("javascript", "JavaScript", "JavaScript file",
                  {"js", "mjs", "cjs", "jsx", "jsm", "jsx"}, {}, "//", "/*", "*/"));
    v.push_back(L("json", "JSON", "JSON file",
                  {"json", "jsonc", "json5", "geojson", "webmanifest", "har"}, {".babelrc"}, "", "",
                  ""));
    v.push_back(L("kotlin", "Kotlin", "Kotlin source file", {"kt", "kts"}, {}, "//", "/*", "*/"));
    v.push_back(L("latex", "LaTeX", "LaTeX source file", {"tex", "sty", "cls", "ltx", "bib"}, {},
                  "%", "", ""));
    v.push_back(L("lisp", "Lisp", "Lisp file", {"lisp", "lsp", "cl", "el", "scm", "ss", "rkt"}, {},
                  ";", "#|", "|#"));
    v.push_back(L("lua", "Lua", "Lua source file", {"lua"}, {}, "--", "--[[", "]]"));
    v.push_back(L("makefile", "Makefile", "Makefile", {"mk", "mak", "make"},
                  {"Makefile", "GNUmakefile"}, "#", "", ""));
    v.push_back(L("markdown", "Markdown", "Markdown file", {"md", "markdown", "mkd", "mdown", "mdx"},
                  {}, "", "", ""));
    v.push_back(L("objc", "Objective-C", "Objective-C source file", {"m", "mm"}, {}, "//", "/*",
                  "*/"));
    v.push_back(L("pascal", "Pascal", "Pascal source file", {"pas", "pp", "p", "dpr", "lpr", "dfm"},
                  {}, "//", "(*", "*)"));
    v.push_back(L("perl", "Perl", "Perl source file", {"pl", "pm", "pod", "perl"}, {}, "#", "=pod",
                  "=cut"));
    v.push_back(L("php", "PHP", "PHP Hypertext Preprocessor file",
                  {"php", "php3", "php4", "php5", "phtml", "phps"}, {}, "//", "/*", "*/"));
    v.push_back(L("plain", "Normal Text", "Normal text file", {"txt", "text", "log"}, {}, "", "",
                  ""));
    v.push_back(L("powershell", "PowerShell", "Windows PowerShell file",
                  {"ps1", "psm1", "psd1"}, {}, "#", "<#", "#>"));
    v.push_back(L("properties", "Properties file", "Properties file", {"properties", "prop", "env"},
                  {".gitignore", ".gitattributes", ".dockerignore", ".npmignore", ".env"}, "#", "",
                  ""));
    v.push_back(L("python", "Python", "Python file", {"py", "pyw", "pyi", "pyx", "pxd"}, {}, "#",
                  "\"\"\"", "\"\"\""));
    v.push_back(L("r", "R", "R programming language file", {"r", "rscript"}, {".Rprofile"}, "#", "",
                  ""));
    v.push_back(L("registry", "registry", "Registry file", {"reg"}, {}, ";", "", ""));
    v.push_back(L("ruby", "Ruby", "Ruby file", {"rb", "rbw", "gemspec", "rake", "ru"},
                  {"Rakefile", "Gemfile", "Vagrantfile"}, "#", "=begin", "=end"));
    v.push_back(L("rust", "Rust", "Rust source file", {"rs"}, {}, "//", "/*", "*/"));
    v.push_back(L("scala", "Scala", "Scala source file", {"scala", "sc", "sbt"}, {}, "//", "/*",
                  "*/"));
    v.push_back(L("shell", "Shell", "Unix script file",
                  {"sh", "bash", "zsh", "ksh", "csh", "fish"},
                  {".bashrc", ".bash_profile", ".bash_login", ".bash_logout", ".bash_aliases",
                   ".profile", ".zshrc", ".zshenv", ".zprofile", ".kshrc"},
                  "#", "", ""));
    v.push_back(L("sql", "SQL", "Structured Query Language file", {"sql", "ddl", "dml", "psql"}, {},
                  "--", "/*", "*/"));
    v.push_back(L("swift", "Swift", "Swift source file", {"swift"}, {}, "//", "/*", "*/"));
    v.push_back(L("tcl", "TCL", "Tool Command Language file", {"tcl", "tk", "itcl"}, {}, "#", "",
                  ""));
    v.push_back(L("toml", "TOML", "Tom's Obvious Minimal Language file", {"toml"},
                  {"Cargo.lock", "Pipfile"}, "#", "", ""));
    v.push_back(L("typescript", "TypeScript", "TypeScript file", {"ts", "tsx", "mts", "cts"}, {},
                  "//", "/*", "*/"));
    v.push_back(L("vb", "Visual Basic", "Visual Basic file", {"vb", "vbs", "bas", "vba", "frm"}, {},
                  "'", "", ""));
    v.push_back(L("xml", "XML", "eXtensible Markup Language file",
                  {"xml", "xsl", "xslt", "xsd", "svg", "xaml", "csproj", "vbproj", "vcxproj",
                   "props", "targets", "resx", "config", "plist", "wsdl", "rss", "atom", "ui",
                   "manifest", "rc2", "nuspec", "sln.xml"},
                  {}, "", "<!--", "-->"));
    v.push_back(L("yaml", "YAML", "YAML Ain't Markup Language", {"yml", "yaml"},
                  {".clang-format", ".clang-tidy"}, "#", "", ""));

    std::sort(v.begin(), v.end(), [](const LanguageInfo& a, const LanguageInfo& b) {
        const bool ap = a.id == "plain";
        const bool bp = b.id == "plain";
        if (ap != bp) {
            return ap;
        }
        return to_lower(a.display_name) < to_lower(b.display_name);
    });
    return v;
}

struct Lookup {
    std::unordered_map<std::string, std::string_view> by_ext;
    std::unordered_map<std::string, std::string_view> by_name;
    std::unordered_map<std::string, std::string_view> by_id;
};

const Lookup& lookup() {
    static const Lookup kLookup = [] {
        Lookup lk;
        for (const auto& li : languages()) {
            lk.by_id[std::string(li.id)] = li.id;
            for (const auto e : li.extensions) {
                lk.by_ext.emplace(std::string(e), li.id);
            }
            for (const auto n : li.file_names) {
                lk.by_name.emplace(to_lower(n), li.id);
            }
        }
        // Compatibility aliases for ids used elsewhere in the code base.
        const std::pair<const char*, const char*> aliases[] = {
            {"cs", "csharp"},     {"c#", "csharp"},  {"c++", "cpp"},   {"js", "javascript"},
            {"ts", "typescript"}, {"sh", "shell"},   {"bash", "shell"}, {"yml", "yaml"},
            {"md", "markdown"},   {"ps1", "powershell"}, {"py", "python"}, {"rs", "rust"},
            {"htm", "html"},      {"text", "plain"}, {"txt", "plain"}, {"bat", "batch"},
            {"cmd", "batch"},     {"golang", "go"},  {"vbs", "vb"},    {"rb", "ruby"},
            {"objective-c", "objc"}, {"docker", "dockerfile"}, {"make", "makefile"},
            {"tex", "latex"},     {"hs", "haskell"}, {"kt", "kotlin"}, {"pl", "perl"},
        };
        for (const auto& [alias, target] : aliases) {
            const auto it = lk.by_id.find(target);
            if (it != lk.by_id.end()) {
                lk.by_id.emplace(alias, it->second);
            }
        }
        return lk;
    }();
    return kLookup;
}

std::string_view basename_of(std::string_view path) noexcept {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

} // namespace

const std::vector<LanguageInfo>& languages() {
    static const std::vector<LanguageInfo> kLangs = build_languages();
    return kLangs;
}

const LanguageInfo* find_language(std::string_view id) {
    const auto& lk = lookup();
    const auto it = lk.by_id.find(to_lower(id));
    if (it == lk.by_id.end()) {
        return nullptr;
    }
    for (const auto& li : languages()) {
        if (li.id == it->second) {
            return &li;
        }
    }
    return nullptr;
}

std::string detect_language(std::string_view filename) {
    const std::string_view name = basename_of(filename);
    const auto& lk = lookup();
    const std::string lname = to_lower(name);
    if (const auto it = lk.by_name.find(lname); it != lk.by_name.end()) {
        return std::string(it->second);
    }
    if (lname.starts_with("dockerfile.") || lname.starts_with("containerfile.")) {
        return "dockerfile";
    }
    if (lname.starts_with("makefile.")) {
        return "makefile";
    }
    const std::size_t dot = lname.rfind('.');
    if (dot == std::string::npos || dot + 1 >= lname.size()) {
        return "plain";
    }
    if (const auto it = lk.by_ext.find(lname.substr(dot + 1)); it != lk.by_ext.end()) {
        return std::string(it->second);
    }
    return "plain";
}

std::string detect_language_from_content(std::string_view b) {
    if (b.starts_with("\xEF\xBB\xBF")) {
        b.remove_prefix(3);
    }
    while (!b.empty() && (b.front() == ' ' || b.front() == '\t' || b.front() == '\r' ||
                          b.front() == '\n')) {
        b.remove_prefix(1);
    }
    if (b.starts_with("#!")) {
        const std::size_t eol = b.find('\n');
        const std::string line = to_lower(b.substr(0, eol));
        const std::pair<const char*, const char*> table[] = {
            {"python", "python"}, {"pwsh", "powershell"}, {"powershell", "powershell"},
            {"perl", "perl"},     {"ruby", "ruby"},       {"node", "javascript"},
            {"deno", "typescript"}, {"php", "php"},       {"lua", "lua"},
            {"tclsh", "tcl"},     {"wish", "tcl"},        {"rscript", "r"},
            {"bash", "shell"},    {"zsh", "shell"},       {"ksh", "shell"},
            {"dash", "shell"},    {"/sh", "shell"},       {" sh", "shell"},
            {"fish", "shell"},
        };
        for (const auto& [needle, id] : table) {
            if (line.find(needle) != std::string::npos) {
                return id;
            }
        }
        return "shell";
    }
    const std::string head = to_lower(b.substr(0, 512));
    if (head.starts_with("<?xml")) {
        return "xml";
    }
    if (head.starts_with("<?php")) {
        return "php";
    }
    if (head.starts_with("<!doctype html") || head.starts_with("<html")) {
        return "html";
    }
    if (head.starts_with("<!--") && head.find("<html") != std::string::npos) {
        return "html";
    }
    if (head.starts_with("diff --git") || head.starts_with("--- a/") || head.starts_with("index ")) {
        return "diff";
    }
    if (head.starts_with("windows registry editor") || head.starts_with("regedit4")) {
        return "registry";
    }
    return "plain";
}

// ------------------------------------------------------------------ palettes

Palette github_light_palette() noexcept {
    Palette p;
    p.background = Rgb{0xFF, 0xFF, 0xFF};
    p.plain = Rgb{0x24, 0x29, 0x2F};
    p.keyword = Rgb{0xCF, 0x22, 0x2E};
    p.type = Rgb{0x82, 0x50, 0xDF};
    p.string_lit = Rgb{0x0A, 0x30, 0x69};
    p.comment = Rgb{0x57, 0x60, 0x6A}; // WCAG AA >= 4.5:1 on #FFFFFF
    p.number = Rgb{0x05, 0x50, 0xAE};
    p.preprocessor = Rgb{0x95, 0x38, 0x00};
    p.op = Rgb{0x24, 0x29, 0x2F};
    return p;
}

Palette one_dark_palette() noexcept {
    Palette p;
    p.background = Rgb{0x1E, 0x1E, 0x1E};
    p.plain = Rgb{0xD4, 0xD4, 0xD4};
    p.keyword = Rgb{0xC6, 0x78, 0xDD};
    p.type = Rgb{0xE5, 0xC0, 0x7B};
    p.string_lit = Rgb{0x98, 0xC3, 0x79};
    p.comment = Rgb{0x8B, 0x94, 0x9E}; // WCAG AA >= 4.5:1 on #1E1E1E
    p.number = Rgb{0xD1, 0x9A, 0x66};
    p.preprocessor = Rgb{0x61, 0xAF, 0xEF};
    p.op = Rgb{0x56, 0xB6, 0xC2};
    return p;
}

Palette notepadpp_default_palette() noexcept {
    Palette p;
    p.background = Rgb{0xFF, 0xFF, 0xFF};
    p.plain = Rgb{0x00, 0x00, 0x00};
    p.keyword = Rgb{0x00, 0x00, 0xFF};
    p.type = Rgb{0x80, 0x00, 0xFF};
    p.string_lit = Rgb{0x70, 0x70, 0x70};
    p.comment = Rgb{0x00, 0x80, 0x00};
    p.number = Rgb{0xC4, 0x5A, 0x00};
    p.preprocessor = Rgb{0x80, 0x40, 0x00};
    p.op = Rgb{0x00, 0x00, 0x80};
    p.extended = true;
    p.function = Rgb{0x00, 0x00, 0x00};
    p.tag = Rgb{0x00, 0x00, 0xFF};
    p.attribute = Rgb{0xFF, 0x00, 0x00};
    p.heading = Rgb{0x80, 0x00, 0x00};
    p.emphasis = Rgb{0x00, 0x00, 0x00};
    p.link = Rgb{0x00, 0x00, 0xFF};
    p.regex = Rgb{0x80, 0x00, 0x80};
    p.escape = Rgb{0xC4, 0x5A, 0x00};
    p.variable = Rgb{0x80, 0x00, 0xFF};
    p.inserted = Rgb{0x00, 0x80, 0x00};
    p.deleted = Rgb{0xC0, 0x00, 0x00};
    return p;
}

Palette notepadpp_dark_palette() noexcept {
    Palette p;
    p.background = Rgb{0x25, 0x25, 0x25};
    p.plain = Rgb{0xE0, 0xE0, 0xE0};
    p.keyword = Rgb{0x56, 0x9C, 0xF0};
    p.type = Rgb{0xC5, 0x86, 0xE8};
    p.string_lit = Rgb{0xB0, 0xB0, 0xB0};
    p.comment = Rgb{0x6A, 0xB0, 0x5A};
    p.number = Rgb{0xFF, 0x9A, 0x40};
    p.preprocessor = Rgb{0xD2, 0x9A, 0x6A};
    p.op = Rgb{0xA8, 0xC8, 0xFF};
    p.extended = true;
    p.function = Rgb{0xE0, 0xE0, 0xE0};
    p.tag = Rgb{0x56, 0x9C, 0xF0};
    p.attribute = Rgb{0xFF, 0x7A, 0x7A};
    p.heading = Rgb{0xE6, 0xA0, 0x7A};
    p.emphasis = Rgb{0xE0, 0xE0, 0xE0};
    p.link = Rgb{0x6C, 0xB4, 0xFF};
    p.regex = Rgb{0xE0, 0x8A, 0xE0};
    p.escape = Rgb{0xFF, 0x9A, 0x40};
    p.variable = Rgb{0xC5, 0x86, 0xE8};
    p.inserted = Rgb{0x6A, 0xB0, 0x5A};
    p.deleted = Rgb{0xFF, 0x7A, 0x7A};
    return p;
}

TokenStyle style_for(const Palette& p, TokenKind kind, ThemeId theme) noexcept {
    TokenStyle s;
    s.color = p.plain;
    const bool ext = p.extended;
    switch (kind) {
    case TokenKind::Plain:
        break;
    case TokenKind::Keyword:
        s.color = p.keyword;
        break;
    case TokenKind::Type:
        s.color = p.type;
        break;
    case TokenKind::String:
        s.color = p.string_lit;
        break;
    case TokenKind::Comment:
        s.color = p.comment;
        break;
    case TokenKind::Number:
        s.color = p.number;
        break;
    case TokenKind::Preprocessor:
        s.color = p.preprocessor;
        break;
    case TokenKind::Operator:
        s.color = p.op;
        break;
    case TokenKind::Function:
        s.color = ext ? p.function : p.plain;
        break;
    case TokenKind::Tag:
        s.color = ext ? p.tag : p.keyword;
        break;
    case TokenKind::Attribute:
        s.color = ext ? p.attribute : p.type;
        break;
    case TokenKind::Heading:
        s.color = ext ? p.heading : p.keyword;
        break;
    case TokenKind::Emphasis:
        s.color = ext ? p.emphasis : p.plain;
        break;
    case TokenKind::Link:
        s.color = ext ? p.link : p.number;
        break;
    case TokenKind::Regex:
        s.color = ext ? p.regex : p.string_lit;
        break;
    case TokenKind::Escape:
        s.color = ext ? p.escape : p.number;
        break;
    case TokenKind::Variable:
        s.color = ext ? p.variable : p.type;
        break;
    case TokenKind::Inserted:
        s.color = ext ? p.inserted : p.string_lit;
        break;
    case TokenKind::Deleted:
        s.color = ext ? p.deleted : p.keyword;
        break;
    }
    if (theme == ThemeId::NotepadPlusPlus) {
        switch (kind) {
        case TokenKind::Keyword:
        case TokenKind::Type:
        case TokenKind::Operator:
        case TokenKind::Heading:
        case TokenKind::Tag:
            s.bold = true;
            break;
        case TokenKind::Emphasis:
            s.italic = true;
            break;
        default:
            break;
        }
    }
    return s;
}

double contrast_ratio(Rgb fg, Rgb bg) noexcept {
    const double l1 = relative_luminance(fg);
    const double l2 = relative_luminance(bg);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

} // namespace notedit::highlight
