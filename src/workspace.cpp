#include "notedit/workspace.hpp"

#include "notedit/highlight.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <string>
#include <unordered_set>
#include <set>
#include <utility>

namespace notedit::workspace {

namespace {

const std::set<std::string_view>& skip_dirs() {
    static const std::set<std::string_view> kSkip = {
        ".git", "target", "node_modules", ".hg", ".svn", "__pycache__", ".idea", ".vs",
    };
    return kSkip;
}

std::string to_lower_ascii(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

void walk_dir(const std::filesystem::path& dir, std::size_t depth,
              const std::set<std::filesystem::path>& expanded, std::vector<TreeRow>& out,
              std::size_t limit) {
    std::error_code ec;
    std::vector<std::pair<std::filesystem::path, bool>> entries;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        const std::string name = entry.path().filename().string();
        const bool is_dir = entry.is_directory(ec);
        if (is_dir && skip_dirs().contains(name)) {
            continue;
        }
        entries.emplace_back(entry.path(), is_dir);
    }

    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) {
            return a.second > b.second; // directories first
        }
        return to_lower_ascii(a.first.filename().string()) <
               to_lower_ascii(b.first.filename().string());
    });

    for (const auto& [path, is_dir] : entries) {
        if (out.size() >= limit) {
            return;
        }
        const bool is_open = is_dir && expanded.contains(path);
        out.push_back(TreeRow{path, depth, is_dir, is_open});
        if (is_open && depth < 32) {
            walk_dir(path, depth + 1, expanded, out, limit);
        }
    }
}

std::vector<std::string_view> split_lines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t nl = text.find('\n', start);
        if (nl == std::string_view::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

} // namespace

std::vector<TreeRow> flatten_tree(const std::filesystem::path& root,
                                  const std::set<std::filesystem::path>& expanded,
                                  std::size_t limit) {
    std::vector<TreeRow> out;
    if (std::filesystem::is_directory(root)) {
        walk_dir(root, 0, expanded, out, limit);
    }
    return out;
}

namespace {

namespace hl = notedit::highlight;

bool is_id_start(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return std::isalpha(u) != 0 || c == '_' || u >= 0x80;
}
bool is_id_char(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '_' || u >= 0x80;
}
bool is_ws(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }

std::string lower_str(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string_view trim(std::string_view s) noexcept {
    while (!s.empty() && is_ws(s.front())) {
        s.remove_prefix(1);
    }
    while (!s.empty() && is_ws(s.back())) {
        s.remove_suffix(1);
    }
    return s;
}

std::size_t skip_ws(std::string_view s, std::size_t p) noexcept {
    while (p < s.size() && is_ws(s[p])) {
        ++p;
    }
    return p;
}

/// One source line after tokenization, with comments/strings blanked out.
struct SrcLine {
    std::size_t idx{0};
    std::string_view raw{};
    std::string masked{};
    std::vector<hl::Token> toks{};
    hl::LineState in{};
    std::size_t indent{0};
    bool blank{true};
};

enum class Mode { Flat, Indent, Brace };

struct LangCfg {
    Mode mode{Mode::Flat};
    bool icase{false};
    // name charset extensions
    bool dot{false};
    bool colon{false};
    bool colon2{false};
    bool dash{false};
    bool qmark{false};
    bool dollar{false};
    bool backslash{false};
    bool tilde{false};
    std::vector<std::pair<const char*, SymbolKind>> decls{};
    std::vector<const char*> extra_modifiers{};
};

bool is_container_kind(SymbolKind k) noexcept {
    return k == SymbolKind::Class || k == SymbolKind::Type || k == SymbolKind::Namespace;
}

const std::unordered_set<std::string_view>& modifier_words() {
    static const std::unordered_set<std::string_view> kMods = {
        "pub",       "crate",     "async",     "unsafe",   "const",     "extern",   "static",
        "export",    "default",   "public",    "private",  "protected", "internal", "open",
        "final",     "abstract",  "override",  "virtual",  "sealed",    "partial",  "readonly",
        "inline",    "lateinit",  "suspend",   "tailrec",  "infix",     "data",     "enum",
        "annotation", "inner",    "expect",    "actual",   "external",  "fileprivate", "mutating",
        "nonmutating", "required", "convenience", "indirect", "case",    "local",    "global",
        "shared",    "overloads", "overrides", "overridable", "mustinherit", "notinheritable",
        "mustoverride", "notoverridable", "friend", "pure",   "elemental", "recursive", "declare",
        "companion", "implicit",  "lazy",      "operator", "new",       "class",    "hidden",
        "transparent", "opaque",  "weak",      "unowned",  "dynamic",   "optional", "synchronized",
        "native",    "transient", "volatile",  "strictfp", "noinline",  "crossinline", "reified",
        "vararg",    "unique",    "shadows",   "mustoverride", "default", "sub", "module"};
    return kMods;
}

const LangCfg* cfg_for(std::string_view id) {
    static const std::map<std::string, LangCfg, std::less<>> kCfg = [] {
        using K = SymbolKind;
        std::map<std::string, LangCfg, std::less<>> m;
        {
            LangCfg c;
            c.mode = Mode::Indent;
            c.decls = {{"def", K::Function}, {"class", K::Class}};
            m["python"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Indent;
            c.dot = c.qmark = c.colon2 = true;
            c.decls = {{"def", K::Function}, {"class", K::Class}, {"module", K::Namespace}};
            m["ruby"] = c;
        }
        {
            LangCfg c;
            c.dot = c.colon = true;
            c.decls = {{"function", K::Function}};
            m["lua"] = c;
        }
        {
            LangCfg c;
            c.colon2 = true;
            c.decls = {{"sub", K::Function}, {"package", K::Class}};
            m["perl"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.colon2 = true;
            c.decls = {{"fn", K::Function},   {"struct", K::Class}, {"enum", K::Type},
                       {"trait", K::Type},    {"union", K::Type},   {"mod", K::Namespace},
                       {"impl", K::Class},    {"macro_rules", K::Function}, {"type", K::Type}};
            m["rust"] = c;
        }
        {
            LangCfg c;
            c.decls = {{"func", K::Function}, {"type", K::Type}};
            m["go"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.decls = {{"func", K::Function},  {"class", K::Class},    {"struct", K::Class},
                       {"enum", K::Type},      {"protocol", K::Type},  {"extension", K::Type},
                       {"actor", K::Class},    {"init", K::Function}};
            m["swift"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.dot = true;
            c.decls = {{"fun", K::Function}, {"class", K::Class}, {"interface", K::Type},
                       {"object", K::Class}};
            m["kotlin"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.decls = {{"def", K::Function}, {"class", K::Class}, {"object", K::Class},
                       {"trait", K::Type},   {"enum", K::Type}};
            m["scala"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.dollar = c.backslash = true;
            c.icase = true;
            c.decls = {{"function", K::Function}, {"class", K::Class},   {"interface", K::Type},
                       {"trait", K::Type},        {"enum", K::Type},     {"namespace", K::Namespace}};
            m["php"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.icase = true;
            c.dash = c.colon = c.dot = true;
            c.decls = {{"function", K::Function}, {"filter", K::Function},
                       {"workflow", K::Function}, {"class", K::Class}, {"enum", K::Type}};
            m["powershell"] = c;
        }
        {
            LangCfg c;
            c.colon2 = true;
            c.decls = {{"proc", K::Function}, {"namespace", K::Namespace}};
            m["tcl"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Brace;
            c.dollar = true;
            c.decls = {{"function", K::Function}, {"class", K::Class},   {"interface", K::Type},
                       {"enum", K::Type},         {"namespace", K::Namespace}, {"type", K::Type}};
            m["javascript"] = c;
            m["typescript"] = c;
        }
        {
            LangCfg c;
            c.icase = true;
            c.dot = true;
            c.decls = {{"procedure", K::Function},   {"function", K::Function},
                       {"constructor", K::Function}, {"destructor", K::Function}};
            m["pascal"] = c;
            m["inno"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Indent;
            c.icase = true;
            c.decls = {{"sub", K::Function},     {"function", K::Function}, {"class", K::Class},
                       {"module", K::Class},     {"structure", K::Class},   {"interface", K::Type},
                       {"enum", K::Type},        {"namespace", K::Namespace}, {"property", K::Function}};
            m["vb"] = c;
        }
        {
            LangCfg c;
            c.mode = Mode::Indent;
            c.icase = true;
            c.decls = {{"subroutine", K::Function}, {"function", K::Function},
                       {"program", K::Class},       {"module", K::Class}};
            c.extra_modifiers = {"integer", "real", "logical", "character", "complex", "double",
                                 "precision", "type"};
            m["fortran"] = c;
        }
        {
            LangCfg c;
            c.decls = {{"data", K::Type}, {"newtype", K::Type}, {"class", K::Type},
                       {"instance", K::Type}, {"type", K::Type}};
            c.dot = true;
            m["haskell"] = c;
        }
        {
            LangCfg c;
            c.dot = true;
            m["r"] = c;
        }
        return m;
    }();
    const auto it = kCfg.find(id);
    return it == kCfg.end() ? nullptr : &it->second;
}

std::string read_name(std::string_view m, std::size_t& p, const LangCfg& c) {
    p = skip_ws(m, p);
    while (p < m.size() && (m[p] == '*' || m[p] == '&' || m[p] == '!')) {
        ++p;
        p = skip_ws(m, p);
    }
    const std::size_t start = p;
    while (p < m.size()) {
        const char ch = m[p];
        const char nx = p + 1 < m.size() ? m[p + 1] : '\0';
        if (is_id_char(ch) || (c.dollar && ch == '$') || (c.tilde && ch == '~' && p == start)) {
            ++p;
        } else if (c.dot && ch == '.' && is_id_start(nx)) {
            ++p;
        } else if (c.colon2 && ch == ':' && nx == ':' && p + 2 < m.size() && is_id_start(m[p + 2])) {
            p += 2;
        } else if (c.colon && ch == ':' && is_id_start(nx)) {
            ++p;
        } else if (c.dash && ch == '-' && is_id_char(nx)) {
            ++p;
        } else if (c.backslash && ch == '\\' && is_id_start(nx)) {
            ++p;
        } else if (c.qmark && (ch == '?' || ch == '!' || ch == '=') && !is_id_char(nx) &&
                   nx != '=' && nx != '>' && nx != '~') {
            ++p;
            break;
        } else {
            break;
        }
    }
    return std::string(m.substr(start, p - start));
}

struct Scope {
    bool container;
    SymbolKind kind;
};

/// Generic keyword-introduced symbol extraction (flat / indentation / brace nesting).
class KwEngine {
public:
    KwEngine(std::string_view id, const LangCfg& cfg, std::vector<Symbol>& out)
        : id_(id), cfg_(cfg), out_(out) {
        for (const auto& d : cfg.decls) {
            decl_.emplace(d.first, d.second);
        }
        for (const char* w : cfg.extra_modifiers) {
            extra_mods_.insert(w);
        }
    }

    void line(const SrcLine& L) {
        if (L.blank || L.masked.size() > 8000) {
            if (cfg_.mode == Mode::Brace) {
                track_braces(L, std::string::npos);
            }
            return;
        }
        const bool comment_only = !L.toks.empty() && L.toks[0].kind == hl::TokenKind::Comment &&
                                  trim(L.masked).empty();
        if (cfg_.mode == Mode::Indent && !comment_only && !L.in.spans_lines()) {
            while (!indent_stack_.empty() && indent_stack_.back() >= L.indent) {
                indent_stack_.pop_back();
            }
        }
        // Leading closers pop scopes before the declaration is examined.
        std::size_t lead = 0;
        if (cfg_.mode == Mode::Brace) {
            const std::string_view m = L.masked;
            std::size_t p = skip_ws(m, 0);
            while (p < m.size() && m[p] == '}') {
                if (!scopes_.empty()) {
                    scopes_.pop_back();
                }
                ++p;
                p = skip_ws(m, p);
            }
            lead = p;
        }
        std::size_t kw_end = std::string::npos;
        if (!L.in.spans_lines() || cfg_.mode != Mode::Indent) {
            kw_end = detect(L, lead);
        }
        if (cfg_.mode == Mode::Brace) {
            track_braces(L, lead);
        }
        (void)kw_end;
    }

private:
    std::size_t depth_now() const {
        if (cfg_.mode == Mode::Indent) {
            return indent_stack_.size();
        }
        if (cfg_.mode == Mode::Brace) {
            std::size_t d = 0;
            for (const auto& s : scopes_) {
                d += s.container ? 1 : 0;
            }
            return d;
        }
        return 0;
    }

    bool in_container() const {
        return !scopes_.empty() && scopes_.back().container;
    }

    void track_braces(const SrcLine& L, std::size_t from) {
        const std::string_view m = L.masked;
        for (const auto& t : L.toks) {
            if (t.kind != hl::TokenKind::Operator) {
                continue;
            }
            for (std::size_t k = t.start; k < t.start + t.length && k < m.size(); ++k) {
                if (from != std::string::npos && k < from) {
                    continue;
                }
                if (m[k] == '{') {
                    if (pending_container_ >= 0 && L.idx <= static_cast<std::size_t>(pending_line_) + 2) {
                        scopes_.push_back(Scope{true, static_cast<SymbolKind>(pending_container_)});
                    } else {
                        scopes_.push_back(Scope{false, SymbolKind::Other});
                    }
                    pending_container_ = -1;
                } else if (m[k] == '}' && !scopes_.empty()) {
                    scopes_.pop_back();
                } else if (m[k] == ';') {
                    pending_container_ = -1;
                }
            }
        }
    }

    void emit(const SrcLine& L, std::string name, SymbolKind kind) {
        if (name.empty()) {
            return;
        }
        if (kind == SymbolKind::Function && in_container() && cfg_.mode == Mode::Brace &&
            scopes_.back().kind == SymbolKind::Class) {
            kind = SymbolKind::Method;
        }
        if (kind == SymbolKind::Function && cfg_.mode == Mode::Indent && !indent_stack_.empty() &&
            !class_stack_.empty() && class_stack_.back() < L.indent) {
            kind = SymbolKind::Method;
        }
        out_.push_back(Symbol{std::move(name), L.idx, depth_now(), kind});
        if (cfg_.mode == Mode::Indent) {
            indent_stack_.push_back(L.indent);
            while (!class_stack_.empty() && class_stack_.back() >= L.indent) {
                class_stack_.pop_back();
            }
            if (is_container_kind(kind)) {
                class_stack_.push_back(L.indent);
            }
        } else if (cfg_.mode == Mode::Brace && is_container_kind(kind)) {
            pending_container_ = static_cast<int>(kind);
            pending_line_ = static_cast<long>(L.idx);
        }
    }

    std::size_t detect(const SrcLine& L, std::size_t from) {
        const std::string_view m = L.masked;
        std::size_t p = skip_ws(m, from);
        // Indentation languages: drop class stack entries that are no longer enclosing.
        if (cfg_.mode == Mode::Indent) {
            while (!class_stack_.empty() && class_stack_.back() >= L.indent) {
                class_stack_.pop_back();
            }
        }
        while (p < m.size()) {
            if (!is_id_start(m[p])) {
                break;
            }
            const std::size_t ws = p;
            while (p < m.size() && is_id_char(m[p])) {
                ++p;
            }
            std::string word(m.substr(ws, p - ws));
            if (cfg_.icase) {
                word = lower_str(word);
            }
            const auto it = decl_.find(word);
            if (it != decl_.end()) {
                return handle_decl(L, word, it->second, p);
            }
            if (word == "pub" && p < m.size() && m[p] == '(') {
                const std::size_t k = m.find(')', p);
                p = k == std::string::npos ? m.size() : k + 1;
            } else if (!modifier_words().contains(word) && !extra_mods_.contains(word)) {
                break;
            }
            p = skip_ws(m, p);
        }
        // Assignment forms: `name = function`, `name <- function`, arrow functions.
        assign_function(L, from);
        return std::string::npos;
    }

    std::size_t handle_decl(const SrcLine& L, const std::string& word, SymbolKind kind,
                            std::size_t p) {
        const std::string_view m = L.masked;
        const bool is_js = id_ == "javascript" || id_ == "typescript";
        std::string name;
        if (id_ == "rust" && word == "impl") {
            std::size_t q = skip_ws(m, p);
            if (q < m.size() && m[q] == '<') {
                int depth = 0;
                for (; q < m.size(); ++q) {
                    if (m[q] == '<') {
                        ++depth;
                    } else if (m[q] == '>' && --depth == 0) {
                        ++q;
                        break;
                    }
                }
            }
            std::size_t e = m.find('{', q);
            std::string_view rest = trim(m.substr(q, e == std::string::npos ? std::string::npos : e - q));
            const std::size_t w = rest.find(" where");
            if (w != std::string::npos) {
                rest = trim(rest.substr(0, w));
            }
            emit(L, std::string(rest), SymbolKind::Class);
            return p;
        }
        if (id_ == "go" && word == "func") {
            std::size_t q = skip_ws(m, p);
            std::string recv;
            if (q < m.size() && m[q] == '(') {
                const std::size_t close = m.find(')', q);
                if (close == std::string::npos) {
                    return p;
                }
                std::string_view inner = m.substr(q + 1, close - q - 1);
                std::size_t e = inner.size();
                while (e > 0 && !is_id_char(inner[e - 1])) {
                    --e;
                }
                if (const std::size_t br = inner.find('['); br != std::string::npos && br < e) {
                    e = br;
                    while (e > 0 && !is_id_char(inner[e - 1])) {
                        --e;
                    }
                }
                std::size_t s = e;
                while (s > 0 && is_id_char(inner[s - 1])) {
                    --s;
                }
                recv = std::string(inner.substr(s, e - s));
                q = close + 1;
            }
            name = read_name(m, q, cfg_);
            if (name.empty()) {
                return p;
            }
            if (!recv.empty()) {
                emit(L, recv + "." + name, SymbolKind::Method);
            } else {
                emit(L, name, SymbolKind::Function);
            }
            return q;
        }
        std::size_t q = p;
        if (id_ == "tcl" && word == "namespace") {
            std::size_t w = skip_ws(m, q);
            if (m.substr(w, 4) == "eval") {
                q = w + 4;
            } else {
                return p;
            }
        }
        if (id_ == "fortran" && word == "module") {
            const std::size_t w = skip_ws(m, q);
            if (lower_str(m.substr(w, 9)) == "procedure") {
                return p;
            }
        }
        if (word == "init" && id_ == "swift") {
            name = "init";
        } else {
            name = read_name(m, q, cfg_);
        }
        if (name.empty()) {
            return p;
        }
        if (is_js && word == "type") {
            const std::size_t w = skip_ws(m, q);
            if (w >= m.size() || (m[w] != '=' && m[w] != '<')) {
                return p;
            }
        }
        if (id_ == "haskell" && L.indent != 0) {
            return p;
        }
        if ((id_ == "pascal" || id_ == "inno") && (name == "of" || name == "to")) {
            return p;
        }
        if (id_ == "lua" && name.empty()) {
            return p;
        }
        emit(L, name, kind);
        return q;
    }

    void assign_function(const SrcLine& L, std::size_t from) {
        const std::string_view m = L.masked;
        const bool is_js = id_ == "javascript" || id_ == "typescript";
        const bool lua = id_ == "lua";
        const bool r = id_ == "r";
        std::size_t p = skip_ws(m, from);
        if (cfg_.mode == Mode::Brace && is_js) {
            // class methods
            if (in_container() && method_in_class(L, p)) {
                return;
            }
        }
        if (!(is_js || lua || r || id_ == "haskell")) {
            return;
        }
        if (id_ == "haskell") {
            if (L.indent != 0 || p >= m.size() || !is_id_start(m[p]) ||
                std::isupper(static_cast<unsigned char>(m[p])) != 0) {
                return;
            }
            std::size_t q = p;
            const std::string name = read_name(m, q, cfg_);
            q = skip_ws(m, q);
            if (!name.empty() && m.substr(q, 2) == "::") {
                emit(L, name, SymbolKind::Function);
            }
            return;
        }
        // optional leading words: export const let var local
        for (int guard = 0; guard < 4 && p < m.size() && is_id_start(m[p]); ++guard) {
            std::size_t e = p;
            while (e < m.size() && is_id_char(m[e])) {
                ++e;
            }
            const std::string_view w = m.substr(p, e - p);
            if (w == "export" || w == "const" || w == "let" || w == "var" || w == "local" ||
                w == "default") {
                p = skip_ws(m, e);
            } else {
                break;
            }
        }
        if (is_js && !scopes_allow_decl()) {
            return;
        }
        std::size_t q = p;
        const std::string name = read_name(m, q, cfg_);
        if (name.empty()) {
            return;
        }
        q = skip_ws(m, q);
        if (r) {
            if (m.substr(q, 2) == "<-") {
                q += 2;
            } else if (m.substr(q, 3) == "<<-") {
                q += 3;
            } else if (q < m.size() && m[q] == '=') {
                ++q;
            } else {
                return;
            }
            q = skip_ws(m, q);
            if (m.substr(q, 8) == "function") {
                emit(L, name, SymbolKind::Function);
            }
            return;
        }
        if (q >= m.size() || m[q] != '=' || (q + 1 < m.size() && (m[q + 1] == '=' || m[q + 1] == '>'))) {
            return;
        }
        q = skip_ws(m, q + 1);
        bool ok = false;
        if (m.substr(q, 8) == "function" && (q + 8 >= m.size() || !is_id_char(m[q + 8]))) {
            ok = true;
        } else if (is_js) {
            if (m.substr(q, 5) == "async" && q + 5 < m.size() && is_ws(m[q + 5])) {
                q = skip_ws(m, q + 5);
                if (m.substr(q, 8) == "function") {
                    ok = true;
                }
            }
            if (!ok && q < m.size() && m[q] == '(') {
                int depth = 0;
                std::size_t k = q;
                for (; k < m.size(); ++k) {
                    if (m[k] == '(') {
                        ++depth;
                    } else if (m[k] == ')' && --depth == 0) {
                        ++k;
                        break;
                    }
                }
                if (depth == 0) {
                    std::size_t a = skip_ws(m, k);
                    if (a < m.size() && m[a] == ':') { // TS return type
                        const std::size_t arrow = m.find("=>", a);
                        ok = arrow != std::string::npos;
                    } else {
                        ok = m.substr(a, 2) == "=>";
                    }
                }
            } else if (!ok && q < m.size() && is_id_start(m[q])) {
                std::size_t e = q;
                while (e < m.size() && is_id_char(m[e])) {
                    ++e;
                }
                ok = m.substr(skip_ws(m, e), 2) == "=>";
            }
        }
        if (ok) {
            emit(L, name, SymbolKind::Function);
        }
    }

    bool scopes_allow_decl() const {
        return scopes_.empty() || scopes_.back().container;
    }

    bool method_in_class(const SrcLine& L, std::size_t p) {
        const std::string_view m = L.masked;
        static const std::unordered_set<std::string_view> kSkip = {
            "if",    "for",    "while", "switch", "catch", "function", "return", "with",
            "super", "typeof", "await", "new",    "delete", "else",     "do",     "throw"};
        static const std::unordered_set<std::string_view> kMods = {
            "static", "async", "get", "set", "public", "private", "protected", "readonly",
            "override", "abstract", "declare", "accessor"};
        for (int guard = 0; guard < 6; ++guard) {
            p = skip_ws(m, p);
            if (p < m.size() && m[p] == '*') {
                ++p;
                continue;
            }
            std::size_t e = p;
            while (e < m.size() && (is_id_char(m[e]) || m[e] == '$' || m[e] == '#')) {
                ++e;
            }
            if (e == p) {
                return false;
            }
            const std::string_view w = m.substr(p, e - p);
            const std::size_t after = skip_ws(m, e);
            if (after < m.size() && (m[after] == '(' || m[after] == '<') && !kSkip.contains(w)) {
                const std::size_t close = m.find(')', after);
                if (close == std::string::npos) {
                    // parameters continue on the next line
                    emit(L, std::string(w), SymbolKind::Method);
                    return true;
                }
                const std::size_t a = skip_ws(m, close + 1);
                if (a >= m.size() || m[a] == '{' || m[a] == ':') {
                    emit(L, std::string(w), SymbolKind::Method);
                    return true;
                }
                return false;
            }
            if (kMods.contains(w)) {
                p = e;
                continue;
            }
            return false;
        }
        return false;
    }

    std::string_view id_;
    const LangCfg& cfg_;
    std::vector<Symbol>& out_;
    std::map<std::string, SymbolKind, std::less<>> decl_{};
    std::unordered_set<std::string> extra_mods_{};
    std::vector<std::size_t> indent_stack_{};
    std::vector<std::size_t> class_stack_{};
    std::vector<Scope> scopes_{};
    int pending_container_{-1};
    long pending_line_{0};
};

// ---------------------------------------------------------------- C-like engine

class CLikeEngine {
public:
    CLikeEngine(std::string_view id, std::vector<Symbol>& out) : id_(id), out_(out) {}

    void line(const SrcLine& L) {
        const std::string_view m = L.masked;
        if (L.blank) {
            return;
        }
        if (id_ == "objc") {
            const std::string_view t = trim(m);
            if (t.starts_with("@interface") || t.starts_with("@implementation") ||
                t.starts_with("@protocol")) {
                std::size_t p = t.find(' ');
                if (p != std::string_view::npos) {
                    std::size_t q = skip_ws(t, p);
                    std::size_t e = q;
                    while (e < t.size() && is_id_char(t[e])) {
                        ++e;
                    }
                    if (e > q) {
                        out_.push_back(Symbol{std::string(t.substr(q, e - q)), L.idx, depth(),
                                              t.starts_with("@protocol") ? SymbolKind::Type
                                                                         : SymbolKind::Class});
                    }
                }
                acc_.clear();
                return;
            }
            if (!t.empty() && (t[0] == '-' || t[0] == '+') && t.size() > 2) {
                std::size_t q = skip_ws(t, 1);
                if (q < t.size() && t[q] == '(') {
                    const std::size_t close = t.find(')', q);
                    if (close != std::string_view::npos) {
                        std::size_t s = skip_ws(t, close + 1);
                        std::size_t e = s;
                        while (e < t.size() && is_id_char(t[e])) {
                            ++e;
                        }
                        if (e > s) {
                            out_.push_back(Symbol{std::string(t.substr(s, e - s)), L.idx,
                                                  depth() > 0 ? depth() : 1, SymbolKind::Method});
                        }
                        // The body brace may follow on this line; swallow the header.
                        const std::size_t br = t.find('{');
                        if (br == std::string_view::npos) {
                            return;
                        }
                        scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                        return;
                    }
                }
            }
        }
        for (std::size_t j = 0; j < m.size(); ++j) {
            const char c = m[j];
            if (acc_.empty() && is_ws(c)) {
                continue;
            }
            if (c == '(' ) {
                ++paren_;
            } else if (c == ')' && paren_ > 0) {
                --paren_;
            }
            if (c == '{') {
                if (paren_ > 0) {
                    scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                    continue;
                }
                analyze(L);
                acc_.clear();
                seg_.clear();
                continue;
            }
            if (c == '}') {
                if (!scopes_.empty()) {
                    scopes_.pop_back();
                }
                if (paren_ == 0) {
                    acc_.clear();
                    seg_.clear();
                }
                continue;
            }
            if (c == ';' && paren_ == 0) {
                acc_.clear();
                seg_.clear();
                continue;
            }
            if (c == ':' && paren_ == 0 && !(j + 1 < m.size() && m[j + 1] == ':') &&
                !(j > 0 && m[j - 1] == ':')) {
                const std::string_view t = trim(acc_);
                std::size_t s = t.size();
                while (s > 0 && is_id_char(t[s - 1])) {
                    --s;
                }
                const std::string_view w = t.substr(s);
                if (w == "public" || w == "private" || w == "protected" || w == "signals" ||
                    w == "slots" || w == "default" || w == "internal") {
                    acc_.clear();
                    seg_.clear();
                    continue;
                }
            }
            if (acc_.empty() || seg_.empty() || seg_.back().second != L.idx) {
                seg_.emplace_back(acc_.size(), L.idx);
                if (!acc_.empty()) {
                    acc_.push_back(' ');
                    seg_.back().first = acc_.size();
                }
            }
            acc_.push_back(c);
        }
        // Anything left continues on the next line.
        if (!acc_.empty() && acc_.size() > 20000) {
            acc_.clear();
            seg_.clear();
            paren_ = 0;
        }
    }

private:
    struct CScope {
        enum Kind { Container, Transparent, Function, Other } kind;
        SymbolKind sym;
    };

    std::size_t depth() const {
        std::size_t d = 0;
        for (const auto& s : scopes_) {
            d += s.kind == CScope::Container ? 1 : 0;
        }
        return d;
    }
    bool decl_scope() const {
        return scopes_.empty() || scopes_.back().kind == CScope::Container ||
               scopes_.back().kind == CScope::Transparent;
    }
    std::size_t line_of(std::size_t off) const {
        std::size_t line = seg_.empty() ? 0 : seg_.front().second;
        for (const auto& s : seg_) {
            if (s.first <= off) {
                line = s.second;
            } else {
                break;
            }
        }
        return line;
    }

    static void blank_groups(std::string& h, char open, char close) {
        int depth = 0;
        std::size_t start = 0;
        for (std::size_t i = 0; i < h.size(); ++i) {
            if (h[i] == open) {
                if (depth++ == 0) {
                    start = i;
                }
            } else if (h[i] == close && depth > 0 && --depth == 0) {
                for (std::size_t k = start; k <= i; ++k) {
                    h[k] = ' ';
                }
            }
        }
    }

    void analyze(const SrcLine& L) {
        (void)L;
        std::string h = acc_;
        if (!decl_scope()) {
            scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
            return;
        }
        if (id_ != "cpp" || true) {
            blank_groups(h, '[', ']');
        }
        // strip template<...>
        for (std::size_t guard = 0; guard < 4; ++guard) {
            std::size_t p = skip_ws(h, 0);
            if (h.compare(p, 8, "template") == 0) {
                std::size_t q = skip_ws(h, p + 8);
                if (q < h.size() && h[q] == '<') {
                    int depth = 0;
                    std::size_t k = q;
                    for (; k < h.size(); ++k) {
                        if (h[k] == '<') {
                            ++depth;
                        } else if (h[k] == '>' && --depth == 0) {
                            break;
                        }
                    }
                    for (std::size_t x = p; x <= k && x < h.size(); ++x) {
                        h[x] = ' ';
                    }
                    continue;
                }
            }
            break;
        }
        const std::string_view hv = h;
        const std::size_t paren = hv.find('(');
        // Leading words
        std::vector<std::pair<std::string, std::size_t>> words; // word, offset
        for (std::size_t i = 0; i < hv.size() && words.size() < 12;) {
            if (is_id_start(hv[i]) || hv[i] == '@') {
                const std::size_t s = i;
                ++i;
                while (i < hv.size() && (is_id_char(hv[i]) || hv[i] == '.')) {
                    ++i;
                }
                words.emplace_back(std::string(hv.substr(s, i - s)), s);
            } else if (is_ws(hv[i])) {
                ++i;
            } else {
                break;
            }
        }
        static const std::unordered_set<std::string_view> kMods = {
            "public",  "private",  "protected", "internal", "static",   "final",   "abstract",
            "sealed",  "partial",  "readonly",  "virtual",  "inline",   "constexpr", "friend",
            "typedef", "export",   "extern",    "unsafe",   "new",      "const",   "volatile",
            "explicit", "mutable", "strictfp",  "synchronized", "native", "default", "open",
            "data",    "unique"};
        std::size_t kwi = 0;
        while (kwi < words.size() && kMods.contains(words[kwi].first)) {
            ++kwi;
        }
        if (kwi < words.size()) {
            const std::string& kw = words[kwi].first;
            const bool is_ns = kw == "namespace";
            const bool is_class = kw == "class" || kw == "struct" || kw == "union" ||
                                  kw == "interface" || kw == "record" || kw == "trait" ||
                                  kw == "enum" || kw == "@interface" || kw == "mixin" ||
                                  kw == "extension";
            const bool no_paren_before = paren == std::string_view::npos ||
                                         (kw == "record" && kwi + 1 < words.size());
            if ((is_ns || is_class) && no_paren_before) {
                std::size_t i = words[kwi].second + kw.size();
                std::string name;
                // read first identifier (skip class/struct after enum, uppercase export macros)
                for (int guard = 0; guard < 4; ++guard) {
                    i = skip_ws(hv, i);
                    const std::size_t s = i;
                    while (i < hv.size() && (is_id_char(hv[i]) || hv[i] == '.' ||
                                             (hv[i] == ':' && i + 1 < hv.size() && hv[i + 1] == ':' &&
                                              (++i, true)))) {
                        ++i;
                    }
                    std::string w(hv.substr(s, i - s));
                    if (w.empty()) {
                        break;
                    }
                    if (w == "class" || w == "struct" || w == "interface") {
                        continue;
                    }
                    const bool macro = w.size() >= 3 &&
                                       std::all_of(w.begin(), w.end(), [](char ch) {
                                           return std::isupper(static_cast<unsigned char>(ch)) != 0 ||
                                                  std::isdigit(static_cast<unsigned char>(ch)) != 0 ||
                                                  ch == '_';
                                       });
                    const std::size_t nx = skip_ws(hv, i);
                    if (macro && nx < hv.size() && is_id_start(hv[nx])) {
                        continue;
                    }
                    name = w;
                    break;
                }
                SymbolKind sk = SymbolKind::Class;
                if (is_ns) {
                    sk = SymbolKind::Namespace;
                } else if (kw == "enum" || kw == "interface" || kw == "union" || kw == "trait") {
                    sk = SymbolKind::Type;
                }
                if (!name.empty()) {
                    out_.push_back(Symbol{name, line_of(words[kwi].second), depth(), sk});
                }
                if (is_ns && name.empty()) {
                    scopes_.push_back(CScope{CScope::Transparent, SymbolKind::Other});
                } else if (kw == "enum") {
                    scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                } else {
                    scopes_.push_back(CScope{CScope::Container, sk});
                }
                return;
            }
            if (kw == "extern" || (words[0].first == "extern" && paren == std::string_view::npos)) {
                scopes_.push_back(CScope{CScope::Transparent, SymbolKind::Other});
                return;
            }
        } else if (!words.empty() && words[0].first == "extern" && paren == std::string_view::npos) {
            scopes_.push_back(CScope{CScope::Transparent, SymbolKind::Other});
            return;
        }
        if (paren == std::string_view::npos) {
            scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
            return;
        }
        std::string_view prefix = hv.substr(0, paren);
        const bool is_operator = prefix.find("operator") != std::string_view::npos;
        if (!is_operator && prefix.find('=') != std::string_view::npos) {
            scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
            return;
        }
        std::string name;
        std::size_t name_off = 0;
        if (is_operator) {
            const std::size_t o = prefix.rfind("operator");
            name_off = o;
            name = std::string(trim(prefix.substr(o)));
        } else {
            std::size_t e = prefix.size();
            while (e > 0 && is_ws(prefix[e - 1])) {
                --e;
            }
            // skip trailing template args: name<T>
            if (e > 0 && prefix[e - 1] == '>') {
                int depth = 0;
                std::size_t k = e;
                while (k > 0) {
                    --k;
                    if (prefix[k] == '>') {
                        ++depth;
                    } else if (prefix[k] == '<' && --depth == 0) {
                        break;
                    }
                }
                e = k;
                while (e > 0 && is_ws(prefix[e - 1])) {
                    --e;
                }
            }
            std::size_t s = e;
            while (s > 0 && (is_id_char(prefix[s - 1]) || prefix[s - 1] == '~' ||
                             (prefix[s - 1] == ':' && s > 1 && prefix[s - 2] == ':' && (--s, true)))) {
                --s;
            }
            name = std::string(prefix.substr(s, e - s));
            name_off = s;
        }
        static const std::unordered_set<std::string_view> kSkip = {
            "if",     "for",   "while",  "switch", "return", "else",   "catch", "sizeof", "new",
            "delete", "do",    "case",   "using",  "throw",  "typedef", "foreach", "lock",
            "using",  "when",  "synchronized", "defined", "alignas", "static_assert",
            "decltype", "typeof", "nameof", "checked", "unchecked", "fixed"};
        if (name.empty() || !(is_id_start(name[0]) || name[0] == '~') || kSkip.contains(name)) {
            scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
            return;
        }
        std::string_view before = trim(prefix.substr(0, name_off));
        const bool qualified = name.find("::") != std::string::npos;
        if (before.empty()) {
            const bool in_class = !scopes_.empty() && scopes_.back().kind == CScope::Container;
            if (!in_class && !qualified) {
                scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                return;
            }
        } else {
            const char last = before.back();
            if (last == '=' || last == ',' || last == '.' || last == '(' || last == '?' ||
                last == '!' || last == '|' || last == '+' || (last == ':' && before.size() > 1 && before[before.size() - 2] != ':')) {
                scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                return;
            }
            std::size_t s = before.size();
            while (s > 0 && is_id_char(before[s - 1])) {
                --s;
            }
            const std::string_view lw = before.substr(s);
            if (lw == "return" || lw == "else" || lw == "throw" || lw == "new" || lw == "delete" ||
                lw == "case" || lw == "goto" || lw == "using" || lw == "await") {
                scopes_.push_back(CScope{CScope::Other, SymbolKind::Other});
                return;
            }
        }
        SymbolKind sk = SymbolKind::Function;
        if (!scopes_.empty() && scopes_.back().kind == CScope::Container &&
            scopes_.back().sym == SymbolKind::Class) {
            sk = SymbolKind::Method;
        }
        out_.push_back(Symbol{name, line_of(name_off), depth(), sk});
        scopes_.push_back(CScope{CScope::Function, SymbolKind::Other});
    }

    std::string_view id_;
    std::vector<Symbol>& out_;
    std::string acc_{};
    std::vector<std::pair<std::size_t, std::size_t>> seg_{}; // (offset in acc_, line)
    std::vector<CScope> scopes_{};
    int paren_{0};
};

// ---------------------------------------------------------------- misc small engines

std::string heading_text(std::string_view t) {
    std::size_t p = 0;
    while (p < t.size() && t[p] == '#') {
        ++p;
    }
    std::string_view s = trim(t.substr(p));
    while (!s.empty() && s.back() == '#') {
        s.remove_suffix(1);
    }
    return std::string(trim(s));
}

std::string section_text(std::string_view t) {
    std::string_view s = trim(t);
    while (!s.empty() && s.front() == '[') {
        s.remove_prefix(1);
    }
    while (!s.empty() && s.back() == ']') {
        s.remove_suffix(1);
    }
    return std::string(trim(s));
}

/// Text inside the first balanced `{...}` after position p (for \section{Title}).
std::string brace_arg(std::string_view m, std::size_t p) {
    p = skip_ws(m, p);
    if (p < m.size() && m[p] == '*') {
        ++p;
    }
    p = skip_ws(m, p);
    if (p < m.size() && m[p] == '[') {
        const std::size_t k = m.find(']', p);
        if (k != std::string_view::npos) {
            p = skip_ws(m, k + 1);
        }
    }
    if (p >= m.size() || m[p] != '{') {
        return {};
    }
    int depth = 0;
    std::size_t s = p + 1;
    for (std::size_t k = p; k < m.size(); ++k) {
        if (m[k] == '{') {
            ++depth;
        } else if (m[k] == '}' && --depth == 0) {
            return std::string(trim(m.substr(s, k - s)));
        }
    }
    return std::string(trim(m.substr(s)));
}

void sql_line(const SrcLine& L, std::vector<Symbol>& out) {
    const std::string_view m = L.masked;
    std::size_t p = skip_ws(m, 0);
    auto next_word = [&](std::size_t& q) {
        q = skip_ws(m, q);
        const std::size_t s = q;
        while (q < m.size() && !is_ws(m[q]) && m[q] != '(' && m[q] != ';' && m[q] != ',') {
            ++q;
        }
        return lower_str(m.substr(s, q - s));
    };
    if (next_word(p) != "create") {
        return;
    }
    static const std::unordered_set<std::string> kSkip = {
        "or",       "replace",  "temporary", "temp",     "global",  "local",       "unique",
        "clustered", "nonclustered", "materialized", "recursive", "external", "virtual",
        "unlogged", "editionable", "noeditionable", "secure", "trusted", "fulltext", "spatial",
        "if",       "not",      "exists",    "definer",  "algorithm", "body"};
    for (int guard = 0; guard < 16; ++guard) {
        std::size_t q = p;
        const std::string w = next_word(q);
        if (w.empty()) {
            return;
        }
        if (kSkip.contains(w) || w.starts_with("definer=") || w.starts_with("algorithm=")) {
            p = q;
            continue;
        }
        static const std::map<std::string, SymbolKind, std::less<>> kKinds = {
            {"function", SymbolKind::Function}, {"procedure", SymbolKind::Function},
            {"proc", SymbolKind::Function},     {"trigger", SymbolKind::Function},
            {"table", SymbolKind::Table},       {"view", SymbolKind::Table},
            {"package", SymbolKind::Class},     {"type", SymbolKind::Type},
            {"schema", SymbolKind::Namespace},  {"sequence", SymbolKind::Other},
            {"index", SymbolKind::Other},       {"database", SymbolKind::Namespace},
            {"domain", SymbolKind::Type},       {"extension", SymbolKind::Other}};
        const auto it = kKinds.find(w);
        if (it == kKinds.end()) {
            return;
        }
        p = q;
        // optional "if not exists" / "body"
        for (int g2 = 0; g2 < 4; ++g2) {
            std::size_t q2 = p;
            const std::string w2 = next_word(q2);
            if (w2 == "if" || w2 == "not" || w2 == "exists" || w2 == "body") {
                p = q2;
            } else {
                break;
            }
        }
        std::size_t q3 = p;
        q3 = skip_ws(m, q3);
        const std::size_t s = q3;
        while (q3 < m.size() && !is_ws(m[q3]) && m[q3] != '(' && m[q3] != ';' && m[q3] != ',') {
            ++q3;
        }
        if (q3 > s) {
            out.push_back(Symbol{std::string(m.substr(s, q3 - s)), L.idx, 0, it->second});
        }
        return;
    }
}

} // namespace

std::vector<Symbol> extract_symbols(std::string_view lang_in, std::string_view text) {
    const hl::LanguageInfo* info = hl::find_language(lang_in);
    std::vector<Symbol> out;
    if (info == nullptr) {
        return out;
    }
    const std::string_view id = info->id;
    if (id == "plain" || id == "json" || id == "xml" || id == "html" || id == "css" ||
        id == "diff" || id == "properties") {
        return out;
    }

    static const std::unordered_set<std::string_view> kClike = {"c", "cpp", "csharp", "java",
                                                                 "objc", "dart"};
    const bool clike = kClike.contains(id);
    const LangCfg* cfg = cfg_for(id);
    std::unique_ptr<KwEngine> kw;
    std::unique_ptr<CLikeEngine> cl;
    if (clike) {
        cl = std::make_unique<CLikeEngine>(id, out);
    } else if (cfg != nullptr) {
        kw = std::make_unique<KwEngine>(id, *cfg, out);
    }
    const bool blank_pp = clike || (cfg != nullptr && cfg->mode != Mode::Flat);
    const bool keep_strings_sql = id == "sql";

    // markdown/latex heading stacks
    std::vector<std::size_t> latex_levels;
    bool in_make_define = false;
    (void)in_make_define;

    std::size_t pos = 0;
    std::size_t idx = 0;
    hl::LineState st;
    while (true) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view raw =
            text.substr(pos, nl == std::string_view::npos ? std::string_view::npos : nl - pos);
        if (!raw.empty() && raw.back() == '\r') {
            raw.remove_suffix(1);
        }
        SrcLine L;
        L.idx = idx;
        L.raw = raw;
        L.in = st;
        L.toks = hl::tokenize_line(id, raw, st, &st);
        L.masked.assign(raw.data(), raw.size());
        for (const auto& t : L.toks) {
            const bool mask =
                t.kind == hl::TokenKind::Comment ||
                (t.kind == hl::TokenKind::String &&
                 !(keep_strings_sql && raw[t.start] != '\'')) ||
                (blank_pp && t.kind == hl::TokenKind::Preprocessor);
            if (mask) {
                for (std::size_t k = t.start; k < t.start + t.length; ++k) {
                    L.masked[k] = ' ';
                }
                if (t.kind == hl::TokenKind::Preprocessor && blank_pp &&
                    t.start + t.length < raw.size() && raw[t.start + t.length] == '(') {
                    int depth = 0;
                    std::size_t k = t.start + t.length;
                    for (; k < raw.size(); ++k) {
                        if (raw[k] == '(') {
                            ++depth;
                        } else if (raw[k] == ')' && --depth == 0) {
                            break;
                        }
                    }
                    for (std::size_t x = t.start + t.length; x <= k && x < raw.size(); ++x) {
                        L.masked[x] = ' ';
                    }
                }
            }
        }
        std::size_t ind = 0;
        for (const char ch : raw) {
            if (ch == ' ') {
                ++ind;
            } else if (ch == '\t') {
                ind = (ind / 4 + 1) * 4;
            } else {
                break;
            }
        }
        L.indent = ind;
        L.blank = trim(raw).empty();

        if (!L.blank && raw.size() <= 8000) {
            if (id == "markdown") {
                if (!L.toks.empty() && L.toks[0].kind == hl::TokenKind::Heading) {
                    const std::string_view t = raw.substr(L.toks[0].start, L.toks[0].length);
                    std::size_t level = 0;
                    while (level < t.size() && t[level] == '#') {
                        ++level;
                    }
                    out.push_back(Symbol{heading_text(t), idx, level > 0 ? level - 1 : 0,
                                         SymbolKind::Heading});
                }
            } else if (id == "ini" || id == "toml" || id == "registry" ||
                       (id == "inno" && !L.toks.empty() && L.toks[0].kind == hl::TokenKind::Heading)) {
                if (!L.toks.empty() && L.toks[0].kind == hl::TokenKind::Heading) {
                    out.push_back(Symbol{section_text(raw.substr(L.toks[0].start, L.toks[0].length)),
                                         idx, 0, SymbolKind::Section});
                }
            } else if (id == "yaml") {
                if (!L.toks.empty() && L.toks[0].kind == hl::TokenKind::Attribute &&
                    L.toks[0].start == 0) {
                    out.push_back(Symbol{std::string(raw.substr(0, L.toks[0].length)), idx, 0,
                                         SymbolKind::Section});
                }
            } else if (id == "latex") {
                static const std::map<std::string, std::size_t, std::less<>> kLv = {
                    {"part", 0},       {"chapter", 1},       {"section", 2},
                    {"subsection", 3}, {"subsubsection", 4}, {"paragraph", 5}};
                for (const auto& t : L.toks) {
                    if (t.kind != hl::TokenKind::Keyword) {
                        continue;
                    }
                    std::string_view w = raw.substr(t.start, t.length);
                    if (!w.empty() && w.back() == '*') {
                        w.remove_suffix(1);
                    }
                    if (w.size() < 2) {
                        continue;
                    }
                    const auto it = kLv.find(w.substr(1));
                    if (it == kLv.end()) {
                        continue;
                    }
                    std::string title = brace_arg(L.masked, t.start + t.length);
                    if (title.empty()) {
                        continue;
                    }
                    while (!latex_levels.empty() && latex_levels.back() >= it->second) {
                        latex_levels.pop_back();
                    }
                    out.push_back(Symbol{title, idx, latex_levels.size(), SymbolKind::Heading});
                    latex_levels.push_back(it->second);
                    break;
                }
            } else if (id == "sql") {
                sql_line(L, out);
            } else if (id == "makefile") {
                const std::string_view m = L.masked;
                if (!m.empty() && m[0] != '\t' && m[0] != ' ' && m[0] != '#') {
                    std::size_t w = 0;
                    while (w < m.size() && (is_id_char(m[w]) || m[w] == '-')) {
                        ++w;
                    }
                    const std::string first(m.substr(0, w));
                    static const std::unordered_set<std::string> kDir = {
                        "ifeq", "ifneq", "ifdef", "ifndef", "else", "endif", "include", "sinclude",
                        "-include", "export", "unexport", "override", "vpath", "endef", "undefine",
                        "private"};
                    if (first == "define") {
                        std::size_t q = skip_ws(m, w);
                        std::size_t e = q;
                        while (e < m.size() && !is_ws(m[e])) {
                            ++e;
                        }
                        if (e > q) {
                            out.push_back(Symbol{std::string(m.substr(q, e - q)), idx, 0,
                                                 SymbolKind::Function});
                        }
                    } else if (!kDir.contains(first)) {
                        for (std::size_t k = 0; k < m.size(); ++k) {
                            if (m[k] == '=' || m[k] == '#') {
                                break;
                            }
                            if (m[k] == ':') {
                                if (k + 1 < m.size() && m[k + 1] == '=') {
                                    break;
                                }
                                std::size_t e = k;
                                if (k + 1 < m.size() && m[k + 1] == ':') {
                                    // "::" double-colon rule or "::=" assignment
                                    if (k + 2 < m.size() && m[k + 2] == '=') {
                                        break;
                                    }
                                }
                                while (e > 0 && is_ws(m[e - 1])) {
                                    --e;
                                }
                                const std::string_view name = m.substr(0, e);
                                if (!name.empty() && name[0] != '.' && name.find('$') != 0 &&
                                    name.size() < 200) {
                                    out.push_back(
                                        Symbol{std::string(name), idx, 0, SymbolKind::Target});
                                }
                                break;
                            }
                        }
                    }
                }
            } else if (id == "cmake") {
                const std::string_view m = L.masked;
                std::size_t p = skip_ws(m, 0);
                std::size_t e = p;
                while (e < m.size() && (is_id_char(m[e]))) {
                    ++e;
                }
                const std::string cmd = lower_str(m.substr(e > p ? p : 0, e - p));
                std::size_t q = skip_ws(m, e);
                if (!cmd.empty() && q < m.size() && m[q] == '(') {
                    const bool fn = cmd == "function" || cmd == "macro";
                    const bool tgt = cmd == "add_executable" || cmd == "add_library" ||
                                     cmd == "add_custom_target" || cmd == "project";
                    if (fn || tgt) {
                        q = skip_ws(m, q + 1);
                        std::size_t s = q;
                        while (q < m.size() && !is_ws(m[q]) && m[q] != ')') {
                            ++q;
                        }
                        if (q > s) {
                            out.push_back(Symbol{std::string(m.substr(s, q - s)), idx, 0,
                                                 fn ? SymbolKind::Function : SymbolKind::Target});
                        }
                    }
                }
            } else if (id == "dockerfile") {
                const std::string_view m = L.masked;
                const std::size_t p = skip_ws(m, 0);
                if (lower_str(m.substr(p, 4)) == "from" && p + 4 < m.size() && is_ws(m[p + 4])) {
                    std::vector<std::string> parts;
                    std::size_t q = p + 4;
                    while (q < m.size()) {
                        q = skip_ws(m, q);
                        const std::size_t s = q;
                        while (q < m.size() && !is_ws(m[q])) {
                            ++q;
                        }
                        if (q > s) {
                            parts.emplace_back(m.substr(s, q - s));
                        }
                    }
                    std::string name;
                    for (std::size_t k = 0; k < parts.size(); ++k) {
                        if (lower_str(parts[k]) == "as" && k + 1 < parts.size()) {
                            name = parts[k + 1];
                        }
                    }
                    if (name.empty()) {
                        for (const auto& pt : parts) {
                            if (!pt.empty() && pt[0] != '-') {
                                name = pt;
                                break;
                            }
                        }
                    }
                    if (!name.empty()) {
                        out.push_back(Symbol{name, idx, 0, SymbolKind::Target});
                    }
                }
            } else if (id == "batch") {
                if (!L.toks.empty() && L.toks[0].kind == hl::TokenKind::Preprocessor &&
                    raw[L.toks[0].start] == ':') {
                    out.push_back(Symbol{std::string(raw.substr(L.toks[0].start + 1,
                                                                 L.toks[0].length - 1)),
                                         idx, 0, SymbolKind::Function});
                }
            } else if (id == "asm") {
                const std::string_view m = L.masked;
                if (!m.empty() && is_id_start(m[0])) {
                    std::size_t e = 0;
                    while (e < m.size() &&
                           (is_id_char(m[e]) || m[e] == '.' || m[e] == '$' || m[e] == '@')) {
                        ++e;
                    }
                    if (e < m.size() && m[e] == ':') {
                        out.push_back(Symbol{std::string(m.substr(0, e)), idx, 0, SymbolKind::Function});
                    } else {
                        const std::size_t q = skip_ws(m, e);
                        if (q > e && lower_str(m.substr(q, 4)) == "proc") {
                            out.push_back(
                                Symbol{std::string(m.substr(0, e)), idx, 0, SymbolKind::Function});
                        }
                    }
                }
            } else if (id == "shell") {
                const std::string_view m = L.masked;
                std::size_t p = skip_ws(m, 0);
                bool has_fn = false;
                if (m.substr(p, 8) == "function" && p + 8 < m.size() && is_ws(m[p + 8])) {
                    has_fn = true;
                    p = skip_ws(m, p + 8);
                }
                std::size_t e = p;
                while (e < m.size() && (is_id_char(m[e]) || m[e] == '-' || m[e] == '.' || m[e] == ':')) {
                    ++e;
                }
                if (e > p) {
                    const std::size_t q = skip_ws(m, e);
                    const bool parens = m.substr(q, 2) == "()" ||
                                        (q < m.size() && m[q] == '(' && skip_ws(m, q + 1) < m.size() &&
                                         m[skip_ws(m, q + 1)] == ')');
                    if (has_fn || parens) {
                        out.push_back(Symbol{std::string(m.substr(p, e - p)), idx, 0,
                                             SymbolKind::Function});
                    }
                }
            } else if (cl) {
                cl->line(L);
            } else if (kw) {
                kw->line(L);
            }
        } else if (cl && !L.blank) {
            // very long line: still keep brace tracking sane by skipping analysis
        }

        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
        ++idx;
    }
    out.erase(std::remove_if(out.begin(), out.end(),
                             [](const Symbol& s) { return s.name.empty(); }),
              out.end());
    std::stable_sort(out.begin(), out.end(),
                     [](const Symbol& a, const Symbol& b) { return a.line < b.line; });
    return out;
}

std::vector<DiffRow> diff_lines(std::string_view left_text, std::string_view right_text) {
    const auto a = split_lines(left_text);
    const auto b = split_lines(right_text);
    const std::size_t n = a.size();
    const std::size_t m = b.size();

    // Standard DP LCS table (bounded for interactive file comparison).
    std::vector<std::vector<std::size_t>> dp(n + 1, std::vector<std::size_t>(m + 1, 0));
    for (std::size_t i = n; i > 0; --i) {
        for (std::size_t j = m; j > 0; --j) {
            if (a[i - 1] == b[j - 1]) {
                dp[i - 1][j - 1] = dp[i][j] + 1;
            } else {
                dp[i - 1][j - 1] = std::max(dp[i][j - 1], dp[i - 1][j]);
            }
        }
    }

    std::vector<DiffRow> raw;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < n || j < m) {
        if (i < n && j < m && a[i] == b[j]) {
            raw.push_back(
                DiffRow{DiffTag::Equal, i + 1, j + 1, std::string(a[i]), std::string(b[j])});
            ++i;
            ++j;
        } else if (i < n && (j == m || dp[i + 1][j] >= dp[i][j + 1])) {
            raw.push_back(DiffRow{DiffTag::Deleted, i + 1, 0, std::string(a[i]), {}});
            ++i;
        } else {
            raw.push_back(DiffRow{DiffTag::Added, 0, j + 1, {}, std::string(b[j])});
            ++j;
        }
    }

    // Coalesce adjacent Delete + Add pairs into Changed rows for side-by-side readability.
    std::vector<DiffRow> out;
    out.reserve(raw.size());
    for (std::size_t k = 0; k < raw.size(); ++k) {
        if (raw[k].tag == DiffTag::Deleted && k + 1 < raw.size() &&
            raw[k + 1].tag == DiffTag::Added) {
            out.push_back(DiffRow{DiffTag::Changed, raw[k].left_line, raw[k + 1].right_line,
                                  raw[k].left_text, raw[k + 1].right_text});
            ++k;
        } else {
            out.push_back(std::move(raw[k]));
        }
    }
    return out;
}

} // namespace notedit::workspace
