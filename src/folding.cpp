#include "notedit/folding.hpp"

#include "notedit/highlight.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <string>
#include <unordered_set>

namespace notedit::folding {

namespace hl = notedit::highlight;

namespace {

struct LineInfo {
    std::string_view text{};
    std::vector<hl::Token> toks{};
    hl::LineState in{};
    hl::LineState out{};
    bool blank{true};
};

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

std::string_view tok_text(const LineInfo& li, const hl::Token& t) {
    return li.text.substr(t.start, t.length);
}

class Collector {
public:
    void add(std::size_t start, std::size_t end) {
        if (end > start) {
            raw_.push_back(FoldRange{start, end, 0});
        }
    }

    /// Dedupe by start line (outermost wins), fix `} else {` headers, compute levels.
    std::vector<FoldRange> finish() {
        std::sort(raw_.begin(), raw_.end(), [](const FoldRange& a, const FoldRange& b) {
            if (a.start_line != b.start_line) {
                return a.start_line < b.start_line;
            }
            return a.end_line > b.end_line;
        });
        std::vector<FoldRange> uniq;
        uniq.reserve(raw_.size());
        for (const auto& r : raw_) {
            if (uniq.empty() || uniq.back().start_line != r.start_line) {
                uniq.push_back(r);
            }
        }
        // A range that ends on the line where another range starts keeps that line visible.
        std::unordered_set<std::size_t> starts;
        for (const auto& r : uniq) {
            starts.insert(r.start_line);
        }
        std::vector<FoldRange> out;
        out.reserve(uniq.size());
        for (auto r : uniq) {
            if (starts.contains(r.end_line)) {
                --r.end_line;
            }
            if (r.end_line > r.start_line) {
                out.push_back(r);
            }
        }
        std::vector<std::size_t> ends; // stack of open end lines
        for (auto& r : out) {
            while (!ends.empty() && ends.back() < r.start_line) {
                ends.pop_back();
            }
            r.level = ends.size();
            ends.push_back(r.end_line);
        }
        return out;
    }

private:
    std::vector<FoldRange> raw_;
};

bool is_blank(std::string_view s) {
    return std::all_of(s.begin(), s.end(), [](char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v';
    });
}

std::size_t last_nonblank_before(const std::vector<LineInfo>& lines, std::size_t line_exclusive,
                                 std::size_t floor) {
    std::size_t e = line_exclusive;
    while (e > floor && lines[e - 1].blank) {
        --e;
    }
    return e == 0 ? 0 : e - 1;
}

// ---------------------------------------------------------------- strategies

void fold_braces(const std::vector<LineInfo>& lines, std::string_view open_chars,
                 std::string_view close_chars, Collector& out) {
    std::vector<std::pair<std::size_t, char>> stack; // (line, matching close char)
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        for (const auto& t : li.toks) {
            if (t.kind != hl::TokenKind::Operator) {
                continue;
            }
            for (std::size_t k = t.start; k < t.start + t.length; ++k) {
                const char ch = li.text[k];
                const std::size_t oi = open_chars.find(ch);
                if (oi != std::string_view::npos) {
                    stack.emplace_back(i, close_chars[oi]);
                } else if (close_chars.find(ch) != std::string_view::npos) {
                    // Pop to the nearest matching opener (tolerates stray closers).
                    for (std::size_t s = stack.size(); s > 0; --s) {
                        if (stack[s - 1].second == ch) {
                            out.add(stack[s - 1].first, i);
                            stack.resize(s - 1);
                            break;
                        }
                    }
                }
            }
        }
    }
}

/// True when the construct left open at the end of the line is a string (a raw or
/// triple-quoted string literal) inside a statement: those are not fold points, unlike
/// block comments and docstrings.
bool opens_string(const LineInfo& li) {
    if (li.toks.empty() || li.toks.back().kind != hl::TokenKind::String ||
        li.toks.back().start + li.toks.back().length < li.text.size()) {
        return false;
    }
    // A string that is the whole statement (a docstring) still folds.
    return li.toks.back().start != li.text.find_first_not_of(" \t");
}

void fold_multiline_constructs(const std::vector<LineInfo>& lines, bool skip_strings,
                               Collector& out) {
    std::size_t start = 0;
    bool open = false;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const bool in = lines[i].in.spans_lines();
        const bool outs = lines[i].out.spans_lines();
        if (in && !outs && open) {
            out.add(start, i);
            open = false;
        } else if (!in && outs && !(skip_strings && opens_string(lines[i]))) {
            start = i;
            open = true;
        }
    }
}

struct IndentEntry {
    std::size_t line;
    std::size_t indent;
    std::size_t last;
};

void fold_indent(const std::vector<LineInfo>& lines, Collector& out) {
    std::vector<IndentEntry> stack;
    long paren = 0;
    std::size_t last_code = static_cast<std::size_t>(-1);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        const bool continuation = li.in.spans_lines() || paren > 0;
        // Track bracket depth for next lines.
        for (const auto& t : li.toks) {
            if (t.kind != hl::TokenKind::Operator) {
                continue;
            }
            for (std::size_t k = t.start; k < t.start + t.length; ++k) {
                const char ch = li.text[k];
                if (ch == '(' || ch == '[' || ch == '{') {
                    ++paren;
                } else if ((ch == ')' || ch == ']' || ch == '}') && paren > 0) {
                    --paren;
                }
            }
        }
        if (continuation && !li.blank) {
            // inside a multi-line string or bracket: belongs to the blocks enclosing the
            // statement it continues (not to a block that statement itself would open)
            for (auto& e : stack) {
                if (e.line != last_code) {
                    e.last = i;
                }
            }
        }
        if (li.blank || continuation) {
            continue;
        }
        if (li.toks.size() == 1 && li.toks[0].kind == hl::TokenKind::Comment &&
            li.toks[0].start + li.toks[0].length == li.text.size()) {
            // comment-only line (does not participate in indentation)
            std::size_t p = 0;
            while (p < li.text.size() && (li.text[p] == ' ' || li.text[p] == '\t')) {
                ++p;
            }
            if (li.toks[0].start == p) {
                continue;
            }
        }
        std::size_t indent = 0;
        for (const char ch : li.text) {
            if (ch == ' ') {
                ++indent;
            } else if (ch == '\t') {
                indent = (indent / 8 + 1) * 8;
            } else {
                break;
            }
        }
        while (!stack.empty() && stack.back().indent >= indent) {
            const auto& e = stack.back();
            out.add(e.line, e.last);
            stack.pop_back();
        }
        for (auto& e : stack) {
            e.last = i;
        }
        stack.push_back(IndentEntry{i, indent, i});
        last_code = i;
    }
    for (const auto& e : stack) {
        out.add(e.line, e.last);
    }
}

struct HeadingFolder {
    struct Open {
        std::size_t level;
        std::size_t line;
    };
    std::vector<Open> stack;
    const std::vector<LineInfo>& lines;
    Collector& out;

    void heading(std::size_t level, std::size_t line) {
        while (!stack.empty() && stack.back().level >= level) {
            out.add(stack.back().line, last_nonblank_before(lines, line, stack.back().line));
            stack.pop_back();
        }
        stack.push_back(Open{level, line});
    }
    void finish_all(std::size_t at_line) {
        while (!stack.empty()) {
            out.add(stack.back().line, last_nonblank_before(lines, at_line, stack.back().line));
            stack.pop_back();
        }
    }
};

void fold_markdown(const std::vector<LineInfo>& lines, Collector& out) {
    HeadingFolder hf{{}, lines, out};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        if (li.toks.empty() || li.toks[0].kind != hl::TokenKind::Heading) {
            continue;
        }
        const std::string_view t = tok_text(li, li.toks[0]);
        std::size_t level = 0;
        while (level < t.size() && t[level] == '#') {
            ++level;
        }
        hf.heading(level, i);
    }
    hf.finish_all(lines.size());
}

void fold_sections(const std::vector<LineInfo>& lines, Collector& out) {
    HeadingFolder hf{{}, lines, out};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (!lines[i].toks.empty() && lines[i].toks[0].kind == hl::TokenKind::Heading) {
            hf.heading(1, i);
        }
    }
    hf.finish_all(lines.size());
}

void fold_diff(const std::vector<LineInfo>& lines, Collector& out) {
    std::size_t hunk = std::string::npos;
    std::size_t file = std::string::npos;
    const auto close_hunk = [&](std::size_t before) {
        if (hunk != std::string::npos) {
            out.add(hunk, last_nonblank_before(lines, before, hunk));
            hunk = std::string::npos;
        }
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string_view t = lines[i].text;
        if (t.starts_with("diff ") || t.starts_with("Index: ")) {
            close_hunk(i);
            if (file != std::string::npos) {
                out.add(file, last_nonblank_before(lines, i, file));
            }
            file = i;
        } else if (t.starts_with("@@")) {
            close_hunk(i);
            hunk = i;
        }
    }
    close_hunk(lines.size());
    if (file != std::string::npos) {
        out.add(file, last_nonblank_before(lines, lines.size(), file));
    }
}

bool void_element(const std::string& n) {
    static const std::unordered_set<std::string> kVoid = {
        "br",   "img",  "input", "meta",  "link",   "hr",    "area", "base",
        "col",  "embed", "source", "track", "wbr",   "param", "command", "keygen"};
    return kVoid.contains(n);
}

void fold_tags(const std::vector<LineInfo>& lines, bool html, Collector& out) {
    struct Open {
        std::string name;
        std::size_t line;
    };
    std::vector<Open> stack;
    bool just_opened = false; // last Tag was an opening name awaiting '>' or '/>'
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        for (const auto& t : li.toks) {
            if (t.kind != hl::TokenKind::Tag) {
                continue;
            }
            const std::string_view tx = tok_text(li, t);
            if (tx.starts_with("</")) {
                std::string name = tx.substr(2).empty() ? std::string() : std::string(tx.substr(2));
                if (html) {
                    name = lower(name);
                }
                for (std::size_t s = stack.size(); s > 0; --s) {
                    if (stack[s - 1].name == name) {
                        out.add(stack[s - 1].line, i);
                        stack.resize(s - 1);
                        break;
                    }
                }
                just_opened = false;
            } else if (tx.starts_with("<")) {
                std::string name(tx.substr(1));
                if (html) {
                    name = lower(name);
                }
                if (html && void_element(name)) {
                    just_opened = false;
                } else {
                    stack.push_back(Open{std::move(name), i});
                    just_opened = true;
                }
            } else if (tx == "/>") {
                if (just_opened && !stack.empty()) {
                    stack.pop_back();
                }
                just_opened = false;
            } else {
                just_opened = false; // ">"
            }
        }
    }
}

// ---- keyword based folding

struct KwSpec {
    std::unordered_set<std::string> open_first;
    std::unordered_set<std::string> open_any;
    std::unordered_set<std::string> closers;
    std::unordered_set<std::string> end_skip; // words swallowed after "end"
    bool if_then_last{false};
    bool if_then_any{false};
};

KwSpec make_kw(std::initializer_list<const char*> first, std::initializer_list<const char*> any,
               std::initializer_list<const char*> close,
               std::initializer_list<const char*> skip = {}) {
    KwSpec k;
    for (const char* w : first) {
        k.open_first.insert(w);
    }
    for (const char* w : any) {
        k.open_any.insert(w);
    }
    for (const char* w : close) {
        k.closers.insert(w);
    }
    for (const char* w : skip) {
        k.end_skip.insert(w);
    }
    return k;
}

const KwSpec* kw_spec_for(std::string_view id) {
    static const std::map<std::string, KwSpec, std::less<>> kSpecs = [] {
        std::map<std::string, KwSpec, std::less<>> m;
        m["lua"] = make_kw({"if", "for", "while", "do"}, {"function", "repeat"}, {"end", "until"});
        m["ruby"] = make_kw({"def", "class", "module", "if", "unless", "while", "until", "case",
                             "begin", "for"},
                            {"do"}, {"end"});
        m["shell"] = make_kw({"if", "case", "for", "while", "until", "select"}, {},
                             {"fi", "esac", "done"});
        m["pascal"] = make_kw({}, {"begin", "record", "try", "case", "asm", "repeat"},
                              {"end", "until"});
        m["inno"] = m["pascal"];
        m["vb"] = make_kw({"sub", "function", "class", "module", "namespace", "structure", "enum",
                           "interface", "select", "with", "try", "do", "for", "while", "if",
                           "get", "set", "operator", "property"},
                          {}, {"end", "next", "loop", "wend"});
        m["vb"].if_then_last = true;
        m["fortran"] = make_kw({"do", "if"},
                               {"program", "module", "subroutine", "function", "interface",
                                "select", "associate", "block"},
                               {"end", "endif", "enddo", "endfunction", "endsubroutine",
                                "endprogram", "endmodule", "endinterface", "endselect"},
                               {"if", "do", "function", "subroutine", "program", "module",
                                "interface", "select", "associate", "block", "type"});
        m["fortran"].if_then_any = true;
        m["cmake"] = make_kw({"if", "foreach", "while", "function", "macro", "block"}, {},
                             {"endif", "endforeach", "endwhile", "endfunction", "endmacro",
                              "endblock"});
        m["makefile"] = make_kw({"ifeq", "ifneq", "ifdef", "ifndef", "define"}, {},
                                {"endif", "endef"});
        m["sql"] = make_kw({"if", "loop"}, {"begin", "case"}, {"end"}, {"if", "loop", "case"});
        m["sql"].if_then_last = true;
        return m;
    }();
    const auto it = kSpecs.find(id);
    return it == kSpecs.end() ? nullptr : &it->second;
}

bool is_modifier(const std::string& w) {
    static const std::unordered_set<std::string> kMods = {
        "local",     "public",    "private",  "protected", "friend",    "shared",  "static",
        "overridable", "overrides", "overloads", "partial",  "async",     "abstract", "final",
        "sealed",    "export",    "default",  "pure",      "elemental", "recursive", "mustinherit",
        "notinheritable", "mustoverride", "notoverridable", "shadows", "readonly", "writeonly",
        "global"};
    return kMods.contains(w);
}

void fold_keywords(const std::vector<LineInfo>& lines, const KwSpec& spec, Collector& out) {
    std::vector<std::size_t> stack;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        if (li.toks.empty()) {
            continue;
        }
        // Head = first non-modifier keyword token at the beginning of the line.
        std::size_t head = li.toks.size();
        for (std::size_t k = 0; k < li.toks.size(); ++k) {
            if (li.toks[k].kind == hl::TokenKind::Keyword &&
                is_modifier(lower(tok_text(li, li.toks[k])))) {
                continue;
            }
            head = k;
            break;
        }
        bool has_then = false;
        bool then_last = false;
        {
            std::size_t k = li.toks.size();
            while (k > 0 && li.toks[k - 1].kind == hl::TokenKind::Comment) {
                --k;
            }
            if (k > 0 && li.toks[k - 1].kind == hl::TokenKind::Keyword &&
                lower(tok_text(li, li.toks[k - 1])) == "then") {
                then_last = true;
            }
            for (const auto& t : li.toks) {
                if (t.kind == hl::TokenKind::Keyword && lower(tok_text(li, t)) == "then") {
                    has_then = true;
                }
            }
        }
        for (std::size_t k = 0; k < li.toks.size(); ++k) {
            const auto& t = li.toks[k];
            if (t.kind != hl::TokenKind::Keyword) {
                continue;
            }
            const std::string w = lower(tok_text(li, t));
            if (spec.closers.contains(w)) {
                if (!stack.empty()) {
                    out.add(stack.back(), i);
                    stack.pop_back();
                }
                if (w == "end" && k + 1 < li.toks.size() &&
                    li.toks[k + 1].kind == hl::TokenKind::Keyword &&
                    spec.end_skip.contains(lower(tok_text(li, li.toks[k + 1])))) {
                    ++k;
                }
                continue;
            }
            const bool is_head = k == head;
            bool open = (is_head && spec.open_first.contains(w)) || spec.open_any.contains(w);
            if (open && w == "if" && is_head) {
                if (spec.if_then_last && !then_last) {
                    open = false;
                }
                if (spec.if_then_any && !has_then) {
                    open = false;
                }
            }
            if (open && w == "module" && k + 1 < li.toks.size() &&
                lower(tok_text(li, li.toks[k + 1])) == "procedure") {
                open = false;
            }
            if (open) {
                stack.push_back(i);
            }
        }
    }
}

// ---- preprocessor / region markers

std::string directive_word(std::string_view text, const hl::Token& t) {
    std::string_view s = text.substr(t.start, t.length);
    std::size_t p = 0;
    while (p < s.size() && (s[p] == '#' || s[p] == ' ' || s[p] == '\t')) {
        ++p;
    }
    std::size_t e = p;
    while (e < s.size() && std::isalpha(static_cast<unsigned char>(s[e])) != 0) {
        ++e;
    }
    std::string w = lower(s.substr(p, e - p));
    if (w == "pragma" || w == "end") {
        std::size_t q = e;
        while (q < s.size() && (s[q] == ' ' || s[q] == '\t')) {
            ++q;
        }
        std::size_t r = q;
        while (r < s.size() && std::isalpha(static_cast<unsigned char>(s[r])) != 0) {
            ++r;
        }
        const std::string w2 = lower(s.substr(q, r - q));
        if (w == "pragma" && (w2 == "region" || w2 == "endregion")) {
            return w2;
        }
        if (w == "end" && w2 == "region") {
            return "endregion";
        }
    }
    return w;
}

void fold_directives(const std::vector<LineInfo>& lines, Collector& out) {
    std::vector<std::size_t> if_stack;
    std::vector<std::size_t> region_stack;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        if (li.toks.empty() || li.in.spans_lines()) {
            continue;
        }
        const auto& t = li.toks[0];
        std::string w;
        if (t.kind == hl::TokenKind::Preprocessor) {
            w = directive_word(li.text, t);
        } else if (t.kind == hl::TokenKind::Comment) {
            // `// region`, `//#region`, `# region`, `' region`
            std::string_view s = tok_text(li, t);
            std::size_t p = 0;
            while (p < s.size() && (s[p] == '/' || s[p] == '#' || s[p] == '\'' || s[p] == '*' ||
                                    s[p] == ' ' || s[p] == '\t' || s[p] == '-' || s[p] == '!')) {
                ++p;
            }
            std::size_t e = p;
            while (e < s.size() && std::isalpha(static_cast<unsigned char>(s[e])) != 0) {
                ++e;
            }
            const std::string word = lower(s.substr(p, e - p));
            if (word == "region" || word == "endregion") {
                w = word;
            }
        }
        if (w == "if" || w == "ifdef" || w == "ifndef") {
            if_stack.push_back(i);
        } else if (w == "endif" && !if_stack.empty()) {
            out.add(if_stack.back(), i);
            if_stack.pop_back();
        } else if (w == "region") {
            region_stack.push_back(i);
        } else if (w == "endregion" && !region_stack.empty()) {
            out.add(region_stack.back(), i);
            region_stack.pop_back();
        }
    }
}

void fold_latex(const std::vector<LineInfo>& lines, Collector& out) {
    struct Env {
        std::string name;
        std::size_t line;
    };
    std::vector<Env> envs;
    HeadingFolder hf{{}, lines, out};
    static const std::map<std::string, std::size_t, std::less<>> kLevels = {
        {"\\part", 0},       {"\\chapter", 1},       {"\\section", 2},
        {"\\subsection", 3}, {"\\subsubsection", 4}, {"\\paragraph", 5}};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const auto& li = lines[i];
        for (std::size_t k = 0; k < li.toks.size(); ++k) {
            const auto& t = li.toks[k];
            if (t.kind != hl::TokenKind::Keyword) {
                continue;
            }
            std::string_view w = tok_text(li, t);
            if (!w.empty() && w.back() == '*') {
                w.remove_suffix(1);
            }
            if (w == "\\begin" || w == "\\end") {
                std::string name;
                if (k + 1 < li.toks.size() && li.toks[k + 1].kind == hl::TokenKind::Type) {
                    name = std::string(tok_text(li, li.toks[k + 1]));
                }
                if (w == "\\begin") {
                    envs.push_back(Env{name, i});
                } else {
                    for (std::size_t s = envs.size(); s > 0; --s) {
                        if (envs[s - 1].name == name) {
                            out.add(envs[s - 1].line, i);
                            envs.resize(s - 1);
                            break;
                        }
                    }
                    if (name == "document") {
                        hf.finish_all(i);
                    }
                }
            } else if (const auto it = kLevels.find(w); it != kLevels.end()) {
                hf.heading(it->second, i);
            }
        }
    }
    hf.finish_all(lines.size());
}

} // namespace

std::vector<FoldRange> compute_fold_ranges(std::string_view lang, std::string_view text) {
    const hl::LanguageInfo* info = hl::find_language(lang);
    if (info == nullptr || info->id == "plain") {
        return {};
    }
    const std::string_view id = info->id;

    std::vector<LineInfo> lines;
    {
        std::size_t start = 0;
        hl::LineState st;
        while (true) {
            const std::size_t nl = text.find('\n', start);
            std::string_view line =
                text.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start);
            if (!line.empty() && line.back() == '\r') {
                line.remove_suffix(1);
            }
            LineInfo li;
            li.text = line;
            li.in = st;
            li.toks = hl::tokenize_line(id, line, st, &li.out);
            li.blank = is_blank(line);
            st = li.out;
            lines.push_back(std::move(li));
            if (nl == std::string_view::npos) {
                break;
            }
            start = nl + 1;
        }
    }

    Collector c;
    static const std::unordered_set<std::string_view> kBrace = {
        "c",      "cpp",        "csharp", "css",   "dart",  "go",   "java",
        "javascript", "kotlin", "objc",   "perl",  "php",   "powershell", "r",
        "ruby",   "rust",       "scala",  "shell", "swift", "tcl",  "typescript",
        "lua",    "html"};
    // Code: multi-line strings (raw / triple-quoted) are not fold points; comments are.
    fold_multiline_constructs(lines, kBrace.contains(id) || id == "python", c);

    if (id == "json") {
        fold_braces(lines, "{[", "}]", c);
    } else if (id == "lisp") {
        fold_braces(lines, "(", ")", c);
    } else if (kBrace.contains(id)) {
        fold_braces(lines, "{", "}", c);
    }

    if (id == "python" || id == "yaml") {
        fold_indent(lines, c);
    } else if (id == "html" || id == "xml") {
        fold_tags(lines, id == "html", c);
    } else if (id == "markdown") {
        fold_markdown(lines, c);
    } else if (id == "ini" || id == "toml" || id == "registry" || id == "inno") {
        fold_sections(lines, c);
    } else if (id == "diff") {
        fold_diff(lines, c);
    } else if (id == "latex") {
        fold_latex(lines, c);
    }
    if (const KwSpec* ks = kw_spec_for(id); ks != nullptr) {
        fold_keywords(lines, *ks, c);
    }
    if (id != "markdown" && id != "diff" && id != "json" && id != "xml" && id != "ini" &&
        id != "registry" && id != "properties") {
        fold_directives(lines, c);
    }
    return c.finish();
}

std::optional<FoldRange> range_starting_at(const std::vector<FoldRange>& ranges, std::size_t line) {
    const auto it = std::lower_bound(
        ranges.begin(), ranges.end(), line,
        [](const FoldRange& r, std::size_t l) { return r.start_line < l; });
    if (it != ranges.end() && it->start_line == line) {
        return *it;
    }
    return std::nullopt;
}

// ------------------------------------------------------------------ FoldView

FoldView::FoldView(const std::vector<FoldRange>& ranges, const std::set<std::size_t>& collapsed,
                   std::size_t line_count)
    : line_count_(line_count) {
    std::vector<std::pair<std::size_t, std::size_t>> raw;
    for (const std::size_t start : collapsed) {
        const auto r = range_starting_at(ranges, start);
        if (!r || start + 1 >= line_count) {
            continue;
        }
        raw.emplace_back(start + 1, std::min(r->end_line, line_count - 1));
    }
    std::sort(raw.begin(), raw.end());
    for (const auto& iv : raw) {
        if (iv.second < iv.first) {
            continue;
        }
        if (!hidden_.empty() && iv.first <= hidden_.back().second + 1) {
            hidden_.back().second = std::max(hidden_.back().second, iv.second);
        } else {
            hidden_.push_back(iv);
        }
    }
    hidden_prefix_.assign(hidden_.size() + 1, 0);
    visible_before_.resize(hidden_.size());
    for (std::size_t k = 0; k < hidden_.size(); ++k) {
        visible_before_[k] = hidden_[k].first - hidden_prefix_[k];
        hidden_prefix_[k + 1] = hidden_prefix_[k] + (hidden_[k].second - hidden_[k].first + 1);
    }
    hidden_total_ = hidden_prefix_.back();
}

bool FoldView::is_hidden(std::size_t doc_line) const noexcept {
    const auto it = std::upper_bound(
        hidden_.begin(), hidden_.end(), doc_line,
        [](std::size_t l, const std::pair<std::size_t, std::size_t>& iv) { return l < iv.first; });
    if (it == hidden_.begin()) {
        return false;
    }
    return doc_line <= std::prev(it)->second;
}

std::optional<std::size_t> FoldView::visible_row(std::size_t doc_line) const noexcept {
    if (is_hidden(doc_line)) {
        return std::nullopt;
    }
    return row_for_line(doc_line);
}

std::size_t FoldView::row_for_line(std::size_t doc_line) const noexcept {
    const auto it = std::upper_bound(
        hidden_.begin(), hidden_.end(), doc_line,
        [](std::size_t l, const std::pair<std::size_t, std::size_t>& iv) { return l < iv.first; });
    const std::size_t idx = static_cast<std::size_t>(it - hidden_.begin());
    if (idx > 0 && doc_line <= hidden_[idx - 1].second) {
        // Hidden: map to the header line just above the interval.
        return hidden_[idx - 1].first - 1 - hidden_prefix_[idx - 1];
    }
    return doc_line - hidden_prefix_[idx];
}

std::size_t FoldView::doc_line(std::size_t row) const noexcept {
    const auto it = std::upper_bound(visible_before_.begin(), visible_before_.end(), row);
    const std::size_t m = static_cast<std::size_t>(it - visible_before_.begin());
    return row + hidden_prefix_[m];
}

} // namespace notedit::folding
