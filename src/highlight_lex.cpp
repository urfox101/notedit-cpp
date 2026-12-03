// Stateful per-line tokenizer: generic C-like/script lexer driven by `Spec`, plus
// dedicated lexers for markup (HTML/XML), Markdown, diff and INI-style files.

#include "highlight_internal.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace notedit::highlight {

namespace detail {

namespace {

constexpr std::size_t npos = std::string_view::npos;

enum Mode : std::uint8_t {
    M_Normal = 0,
    M_Block = 1,      // sub: 0/1 = bo0/bo1 pair, 2 = line-start block, 3 = long bracket (depth = level)
    M_Str = 2,        // sub: StrKind
    M_PreCont = 3,    // preprocessor line continued with backslash
    M_Fence = 4,      // markdown fenced block (aux = char | len << 8)
    M_Heredoc = 5,    // depth = delimiter length, aux = delimiter hash, sub = 1 if indented end allowed
    M_InTag = 6,      // markup tag; sub: quote state; aux: bits0-1 kind, bit2 closing
    M_MComment = 7,   // <!-- -->
    M_Cdata = 8,
    M_PI = 9,
    M_YamlBlock = 10, // depth = parent indent
};

enum StrKind : std::uint8_t {
    S_TripleSq = 1,
    S_TripleDq = 2,
    S_Template = 3,
    S_RawBt = 4,
    S_CppRaw = 5,
    S_RustRaw = 6,
    S_CsVerb = 7,
    S_LuaLong = 8,
    S_DqMulti = 9,
    S_PsHereDq = 10,
    S_PsHereSq = 11,
};

inline bool is_alpha(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return std::isalpha(u) != 0 || c == '_' || u >= 0x80;
}
inline bool is_alnum(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '_' || u >= 0x80;
}
inline bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
inline bool is_space(char c) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v'; }
inline bool is_op_char(char c) noexcept {
    return c != '\0' && std::strchr("+-*/%=<>!&|^~?:;,.()[]{}", c) != nullptr;
}
inline char lower_c(char c) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

inline bool starts_at(std::string_view s, std::size_t i, std::string_view lit) noexcept {
    return !lit.empty() && i <= s.size() && s.size() - i >= lit.size() &&
           s.compare(i, lit.size(), lit) == 0;
}

std::uint32_t hash_of(std::string_view s) noexcept {
    std::uint32_t h = 2166136261U;
    for (const char ch : s) {
        h = (h ^ static_cast<std::uint8_t>(ch)) * 16777619U;
    }
    return h;
}

/// Keeps `embed` (HTML <script>/<style>) while resetting the inner lexer state.
inline void clear_state(LineState& st) noexcept {
    st.mode = 0;
    st.sub = 0;
    st.depth = 0;
    st.aux = 0;
}

struct Sink {
    std::vector<Token>& out;
    std::size_t base;

    void add(std::size_t a, std::size_t b, TokenKind k) {
        if (b <= a) {
            return;
        }
        a += base;
        b += base;
        if (!out.empty()) {
            Token& last = out.back();
            const std::size_t last_end = last.start + last.length;
            if (a < last_end) {
                a = last_end;
            }
            if (b <= a) {
                return;
            }
            if (last.kind == k && last_end == a &&
                (k == TokenKind::Comment || k == TokenKind::String || k == TokenKind::Operator)) {
                last.length = b - last.start;
                return;
            }
        }
        out.push_back(Token{a, b - a, k});
    }
};

// ---------------------------------------------------------------- block / string ends

/// Finds the end (exclusive) of a block comment starting the search at `from`, or npos.
std::size_t find_block_end(const Spec& sp, std::string_view s, std::size_t from, LineState& st) {
    const std::size_t n = s.size();
    switch (st.sub) {
    case 0:
    case 1: {
        const std::string_view open = st.sub == 0 ? sp.bo0 : sp.bo1;
        const std::string_view close = st.sub == 0 ? sp.bc0 : sp.bc1;
        const bool nest = sp.has(F_NEST);
        std::size_t j = from;
        while (j < n) {
            if (nest && starts_at(s, j, open)) {
                if (st.depth < 65535) {
                    ++st.depth;
                }
                j += open.size();
            } else if (starts_at(s, j, close)) {
                if (nest && st.depth > 1) {
                    --st.depth;
                    j += close.size();
                } else {
                    return j + close.size();
                }
            } else {
                ++j;
            }
        }
        return npos;
    }
    case 2:
        if (from == 0 && starts_at(s, 0, sp.lbc)) {
            return n;
        }
        return npos;
    default: { // long bracket comment
        const std::size_t level = st.depth;
        for (std::size_t j = from; j < n; ++j) {
            if (s[j] != ']') {
                continue;
            }
            std::size_t k = j + 1;
            std::size_t eq = 0;
            while (k < n && s[k] == '=') {
                ++eq;
                ++k;
            }
            if (eq == level && k < n && s[k] == ']') {
                return k + 1;
            }
        }
        return npos;
    }
    }
}

/// Finds the end (exclusive) of a multi-line string started in state `st`, or npos.
std::size_t find_str_end(const Spec& sp, std::string_view s, std::size_t from, const LineState& st) {
    const std::size_t n = s.size();
    const char esc = sp.esc;
    switch (st.sub) {
    case S_TripleSq:
    case S_TripleDq: {
        const char q = st.sub == S_TripleSq ? '\'' : '"';
        for (std::size_t j = from; j < n; ++j) {
            if (esc != 0 && s[j] == esc) {
                ++j;
            } else if (s[j] == q && j + 2 < n && s[j + 1] == q && s[j + 2] == q) {
                return j + 3;
            }
        }
        return npos;
    }
    case S_Template:
    case S_RawBt: {
        for (std::size_t j = from; j < n; ++j) {
            if (st.sub == S_Template && s[j] == '\\') {
                ++j;
            } else if (s[j] == '`') {
                return j + 1;
            }
        }
        return npos;
    }
    case S_DqMulti: {
        for (std::size_t j = from; j < n; ++j) {
            if (esc != 0 && s[j] == esc) {
                ++j;
            } else if (s[j] == '"') {
                return j + 1;
            }
        }
        return npos;
    }
    case S_CppRaw: {
        const std::size_t len = st.depth;
        for (std::size_t j = from; j < n; ++j) {
            if (s[j] == ')' && j + 1 + len < n && s[j + 1 + len] == '"' &&
                hash_of(s.substr(j + 1, len)) == st.aux) {
                return j + len + 2;
            }
        }
        return npos;
    }
    case S_RustRaw: {
        const std::size_t hashes = st.depth;
        for (std::size_t j = from; j < n; ++j) {
            if (s[j] != '"') {
                continue;
            }
            std::size_t k = j + 1;
            std::size_t c = 0;
            while (k < n && s[k] == '#' && c < hashes) {
                ++k;
                ++c;
            }
            if (c == hashes) {
                return k;
            }
        }
        return npos;
    }
    case S_CsVerb: {
        for (std::size_t j = from; j < n; ++j) {
            if (s[j] == '"') {
                if (j + 1 < n && s[j + 1] == '"') {
                    ++j;
                } else {
                    return j + 1;
                }
            }
        }
        return npos;
    }
    case S_LuaLong: {
        const std::size_t level = st.depth;
        for (std::size_t j = from; j < n; ++j) {
            if (s[j] != ']') {
                continue;
            }
            std::size_t k = j + 1;
            std::size_t eq = 0;
            while (k < n && s[k] == '=') {
                ++eq;
                ++k;
            }
            if (eq == level && k < n && s[k] == ']') {
                return k + 1;
            }
        }
        return npos;
    }
    case S_PsHereDq:
        return (from == 0 && starts_at(s, 0, "\"@")) ? 2 : npos;
    case S_PsHereSq:
        return (from == 0 && starts_at(s, 0, "'@")) ? 2 : npos;
    default:
        return n;
    }
}

bool ends_with_backslash(std::string_view s) noexcept {
    std::size_t e = s.size();
    while (e > 0 && (s[e - 1] == '\r' || s[e - 1] == ' ' || s[e - 1] == '\t')) {
        --e;
    }
    return e > 0 && s[e - 1] == '\\';
}

std::string_view trim_view(std::string_view s) noexcept {
    while (!s.empty() && (is_space(s.front()))) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (is_space(s.back()))) {
        s.remove_suffix(1);
    }
    return s;
}

/// Index just after a quoted string starting at `i` (s[i] is the quote), honouring `esc`.
std::size_t scan_quoted(std::string_view s, std::size_t i, char quote, char esc, bool& closed) {
    const std::size_t n = s.size();
    std::size_t j = i + 1;
    while (j < n) {
        if (esc != 0 && s[j] == esc && j + 1 < n) {
            j += 2;
            continue;
        }
        if (s[j] == quote) {
            closed = true;
            return j + 1;
        }
        ++j;
    }
    closed = false;
    return n;
}

std::size_t scan_number(const Spec& sp, std::string_view s, std::size_t i) {
    const std::size_t n = s.size();
    const bool hex = s[i] == '0' && i + 1 < n && (s[i + 1] == 'x' || s[i + 1] == 'X');
    std::size_t j = i;
    while (j < n) {
        const char c = s[j];
        if (is_alnum(c)) {
            ++j;
        } else if (c == '\'' && sp.has(F_DIGITSEP) && j > i && j + 1 < n &&
                   std::isxdigit(static_cast<unsigned char>(s[j + 1])) != 0) {
            ++j;
        } else if (c == '.' && j + 1 < n && is_digit(s[j + 1])) {
            ++j;
        } else if ((c == '+' || c == '-') && j > i && j + 1 < n && is_digit(s[j + 1]) &&
                   ((!hex && (s[j - 1] == 'e' || s[j - 1] == 'E')) ||
                    (hex && (s[j - 1] == 'p' || s[j - 1] == 'P')))) {
            ++j;
        } else {
            break;
        }
    }
    if (sp.has(F_CSS) && j < n && s[j] == '%') {
        ++j;
    }
    return j;
}

bool haskell_symbol(char c) noexcept {
    return c != '\0' && std::strchr("!#$%&*+./<=>?@\\^|-~:", c) != nullptr;
}

// ---------------------------------------------------------------- generic lexer

class Generic {
public:
    Generic(const Spec& sp, std::string_view s, std::size_t base, bool at_ls, LineState& st,
            std::vector<Token>& out)
        : sp_(sp), s_(s), n_(s.size()), at_ls_(at_ls), st_(st), sk_{out, base},
          last_open_(s.rfind('{')) {}

    void run();

private:
    bool comment_at(std::size_t i) const;
    std::size_t line_comment_len(std::size_t i) const;
    void begin_block(std::size_t i, std::uint8_t sub, std::size_t open_len);
    void begin_str(std::uint8_t kind, std::size_t tokstart, std::size_t from, std::uint16_t depth,
                   std::uint32_t aux);
    bool continue_state();
    bool try_regex(std::size_t& i);
    bool regex_allowed(std::size_t i) const;
    bool yaml_key(std::size_t& i);
    bool at_var(std::size_t& i);
    bool try_heredoc(std::size_t& i);
    bool try_batch(std::size_t& i, bool first_sig);
    bool try_make(std::size_t& i);

    const Spec& sp_;
    std::string_view s_;
    std::size_t n_;
    bool at_ls_;
    LineState& st_;
    Sink sk_;
    std::size_t last_open_;
    bool regex_failed_{false};
    bool pending_heredoc_{false};
    std::uint32_t heredoc_hash_{0};
    std::uint16_t heredoc_len_{0};
    std::uint8_t heredoc_indent_{0};
    std::size_t i_{0};
};

bool Generic::comment_at(std::size_t i) const {
    if (sp_.has(F_HASKELL) && starts_at(s_, i, "--")) {
        std::size_t j = i;
        while (j < n_ && s_[j] == '-') {
            ++j;
        }
        if (j < n_ && haskell_symbol(s_[j])) {
            return false;
        }
        return !(i > 0 && haskell_symbol(s_[i - 1]));
    }
    return starts_at(s_, i, sp_.lc0) || starts_at(s_, i, sp_.lc1) || starts_at(s_, i, sp_.bo0) ||
           starts_at(s_, i, sp_.bo1);
}

std::size_t Generic::line_comment_len(std::size_t i) const {
    if (sp_.has(F_HASKELL)) {
        return starts_at(s_, i, "--") ? 2 : 0;
    }
    if (starts_at(s_, i, sp_.lc0)) {
        return std::strlen(sp_.lc0);
    }
    if (starts_at(s_, i, sp_.lc1)) {
        return std::strlen(sp_.lc1);
    }
    return 0;
}

void Generic::begin_block(std::size_t i, std::uint8_t sub, std::size_t open_len) {
    st_.mode = M_Block;
    st_.sub = sub;
    st_.depth = 1;
    st_.aux = 0;
    const std::size_t e = find_block_end(sp_, s_, i + open_len, st_);
    if (e == npos) {
        sk_.add(i, n_, TokenKind::Comment);
        i_ = n_;
    } else {
        sk_.add(i, e, TokenKind::Comment);
        clear_state(st_);
        i_ = e;
    }
}

void Generic::begin_str(std::uint8_t kind, std::size_t tokstart, std::size_t from,
                        std::uint16_t depth, std::uint32_t aux) {
    st_.mode = M_Str;
    st_.sub = kind;
    st_.depth = depth;
    st_.aux = aux;
    const std::size_t e = find_str_end(sp_, s_, from, st_);
    if (e == npos) {
        sk_.add(tokstart, n_, TokenKind::String);
        i_ = n_;
    } else {
        sk_.add(tokstart, e, TokenKind::String);
        clear_state(st_);
        i_ = e;
    }
}

/// Handles a construct carried over from the previous line. Returns false when the
/// whole line has been consumed.
bool Generic::continue_state() {
    switch (st_.mode) {
    case M_Block: {
        const std::size_t e = find_block_end(sp_, s_, 0, st_);
        if (e == npos) {
            sk_.add(0, n_, TokenKind::Comment);
            return false;
        }
        sk_.add(0, e, TokenKind::Comment);
        clear_state(st_);
        i_ = e;
        return i_ < n_;
    }
    case M_Str: {
        const std::size_t e = find_str_end(sp_, s_, 0, st_);
        if (e == npos) {
            sk_.add(0, n_, TokenKind::String);
            return false;
        }
        sk_.add(0, e, TokenKind::String);
        clear_state(st_);
        i_ = e;
        return i_ < n_;
    }
    case M_PreCont:
        sk_.add(0, n_, TokenKind::Preprocessor);
        if (!ends_with_backslash(s_)) {
            clear_state(st_);
        }
        return false;
    case M_Heredoc: {
        std::string_view t = s_;
        while (!t.empty() && (t.back() == '\r' || (st_.sub != 0 && is_space(t.back())))) {
            t.remove_suffix(1);
        }
        if (st_.sub != 0) {
            while (!t.empty() && is_space(t.front())) {
                t.remove_prefix(1);
            }
        }
        sk_.add(0, n_, TokenKind::String);
        if (t.size() == st_.depth && hash_of(t) == st_.aux) {
            clear_state(st_);
        }
        return false;
    }
    case M_YamlBlock: {
        std::size_t ind = 0;
        while (ind < n_ && s_[ind] == ' ') {
            ++ind;
        }
        if (ind >= n_ || trim_view(s_).empty()) {
            return false; // blank line stays in the block
        }
        if (ind > st_.depth) {
            sk_.add(ind, n_, TokenKind::String);
            return false;
        }
        clear_state(st_);
        i_ = 0;
        return true;
    }
    default:
        clear_state(st_);
        return true;
    }
}

bool Generic::regex_allowed(std::size_t i) const {
    std::size_t j = i;
    while (j > 0 && is_space(s_[j - 1])) {
        --j;
    }
    if (j == 0) {
        return true;
    }
    const char c = s_[j - 1];
    if (is_alnum(c) || c == '$') {
        std::size_t k = j;
        while (k > 0 && (is_alnum(s_[k - 1]) || s_[k - 1] == '$')) {
            --k;
        }
        const std::string_view w = s_.substr(k, j - k);
        static const char* const kKw[] = {"return", "typeof", "case",  "in",  "of",   "yield",
                                          "await",  "delete", "void",  "throw", "new", "else", "do"};
        for (const char* kw : kKw) {
            if (w == kw) {
                return true;
            }
        }
        return false;
    }
    return std::strchr("(,=:[!&|?{};+-*%<>~^", c) != nullptr;
}

bool Generic::try_regex(std::size_t& i) {
    if (regex_failed_ || !regex_allowed(i) || i + 1 >= n_ || s_[i + 1] == '/' || s_[i + 1] == '*') {
        return false;
    }
    std::size_t j = i + 1;
    bool in_class = false;
    while (j < n_) {
        const char c = s_[j];
        if (c == '\\') {
            j += 2;
            continue;
        }
        if (c == '[') {
            in_class = true;
        } else if (c == ']') {
            in_class = false;
        } else if (c == '/' && !in_class) {
            ++j;
            while (j < n_ && std::isalpha(static_cast<unsigned char>(s_[j])) != 0) {
                ++j;
            }
            sk_.add(i, std::min(j, n_), TokenKind::Regex);
            i = std::min(j, n_);
            return true;
        }
        ++j;
    }
    regex_failed_ = true;
    return false;
}

bool Generic::yaml_key(std::size_t& i) {
    if (i >= n_) {
        return false;
    }
    const char c0 = s_[i];
    std::size_t j = i;
    if (c0 == '"' || c0 == '\'') {
        bool closed = false;
        j = scan_quoted(s_, i, c0, c0 == '"' ? '\\' : 0, closed);
        if (!closed) {
            return false;
        }
        std::size_t k = j;
        while (k < n_ && is_space(s_[k])) {
            ++k;
        }
        if (k < n_ && s_[k] == ':' && (k + 1 >= n_ || is_space(s_[k + 1]))) {
            sk_.add(i, j, TokenKind::Attribute);
            sk_.add(k, k + 1, TokenKind::Operator);
            i = k + 1;
            return true;
        }
        return false;
    }
    if (std::strchr("[{|>&*!%@`#,]}-?", c0) != nullptr && !(c0 == '-' && j + 1 < n_ && s_[j + 1] != ' ')) {
        return false;
    }
    while (j < n_) {
        const char c = s_[j];
        if (c == ':' && (j + 1 >= n_ || is_space(s_[j + 1]))) {
            std::size_t e = j;
            while (e > i && is_space(s_[e - 1])) {
                --e;
            }
            if (e == i) {
                return false;
            }
            sk_.add(i, e, TokenKind::Attribute);
            sk_.add(j, j + 1, TokenKind::Operator);
            i = j + 1;
            return true;
        }
        if (c == '#' && j > i && is_space(s_[j - 1])) {
            return false;
        }
        if (c == '"' || c == '\'') {
            if (j == i) {
                return false;
            }
        }
        ++j;
    }
    return false;
}

bool Generic::at_var(std::size_t& i) {
    // s_[i] == '$'
    const std::size_t start = i;
    std::size_t j = i + 1;
    if (j >= n_) {
        return false;
    }
    const char c = s_[j];
    if (c == '{') {
        const std::size_t k = s_.find('}', j);
        if (k == npos) {
            return false;
        }
        sk_.add(start, k + 1, TokenKind::Variable);
        i = k + 1;
        return true;
    }
    if (c == '(' && sp_.has(F_MAKE_VAR)) {
        int depth = 0;
        std::size_t k = j;
        for (; k < n_; ++k) {
            if (s_[k] == '(') {
                ++depth;
            } else if (s_[k] == ')' && --depth == 0) {
                ++k;
                break;
            }
        }
        sk_.add(start, std::min(k, n_), TokenKind::Variable);
        i = std::min(k, n_);
        return true;
    }
    if (is_alpha(c)) {
        while (j < n_ && (is_alnum(s_[j]) || (sp_.has(F_PS) && s_[j] == ':' && j + 1 < n_ &&
                                              is_alpha(s_[j + 1])))) {
            ++j;
        }
    } else if (is_digit(c)) {
        while (j < n_ && is_digit(s_[j])) {
            ++j;
        }
    } else if (std::strchr("@?!$#*<^&", c) != nullptr && !sp_.has(F_PASCAL_HEX)) {
        ++j;
    } else {
        return false;
    }
    sk_.add(start, j, TokenKind::Variable);
    i = j;
    return true;
}

bool Generic::try_heredoc(std::size_t& i) {
    std::size_t j = i + 2;
    if (j < n_ && s_[j] == '<' && sp_.has(F_VAR_DOLLAR) && std::strcmp(sp_.id.data(), "php") == 0) {
        ++j; // PHP <<<
    }
    std::uint8_t indent = 0;
    if (j < n_ && (s_[j] == '-' || s_[j] == '~')) {
        indent = 1;
        ++j;
    }
    char quote = 0;
    if (j < n_ && (s_[j] == '\'' || s_[j] == '"')) {
        quote = s_[j];
        ++j;
    }
    if (j >= n_ || !(is_alpha(s_[j]))) {
        return false;
    }
    if (quote == 0 && !(std::isupper(static_cast<unsigned char>(s_[j])) != 0 || s_[j] == '_')) {
        return false;
    }
    std::size_t k = j;
    while (k < n_ && is_alnum(s_[k])) {
        ++k;
    }
    if (k - j > 200) {
        return false;
    }
    const std::string_view delim = s_.substr(j, k - j);
    if (quote != 0 && k < n_ && s_[k] == quote) {
        ++k;
    }
    pending_heredoc_ = true;
    heredoc_hash_ = hash_of(delim);
    heredoc_len_ = static_cast<std::uint16_t>(delim.size());
    heredoc_indent_ = indent;
    sk_.add(i, k, TokenKind::Operator);
    i = k;
    return true;
}

bool Generic::try_batch(std::size_t& i, bool first_sig) {
    const char c = s_[i];
    if (first_sig && at_ls_) {
        if (c == ':' && i + 1 < n_ && s_[i + 1] == ':') {
            sk_.add(i, n_, TokenKind::Comment);
            i = n_;
            return true;
        }
        if (c == ':' && i + 1 < n_ && is_alpha(s_[i + 1])) {
            std::size_t j = i + 1;
            while (j < n_ && !is_space(s_[j])) {
                ++j;
            }
            sk_.add(i, j, TokenKind::Preprocessor);
            i = j;
            return true;
        }
    }
    if (c == '@' && first_sig) {
        ++i;
        return true;
    }
    if (is_alpha(c) && (first_sig || (i > 0 && s_[i - 1] == '@'))) {
        std::size_t j = i;
        while (j < n_ && is_alnum(s_[j])) {
            ++j;
        }
        std::string w(s_.substr(i, j - i));
        for (char& ch : w) {
            ch = lower_c(ch);
        }
        if (w == "rem" && (j >= n_ || is_space(s_[j]))) {
            sk_.add(i, n_, TokenKind::Comment);
            i = n_;
            return true;
        }
    }
    if (c == '%') {
        std::size_t j = i + 1;
        if (j < n_ && s_[j] == '%') {
            ++j;
            if (j < n_ && is_alnum(s_[j])) {
                ++j;
                sk_.add(i, j, TokenKind::Variable);
                i = j;
                return true;
            }
            return false;
        }
        if (j < n_ && (is_digit(s_[j]) || s_[j] == '*')) {
            sk_.add(i, j + 1, TokenKind::Variable);
            i = j + 1;
            return true;
        }
        if (j < n_ && s_[j] == '~') {
            while (j < n_ && (is_alnum(s_[j]) || s_[j] == '~')) {
                ++j;
            }
            sk_.add(i, j, TokenKind::Variable);
            i = j;
            return true;
        }
        const std::size_t k = s_.find('%', i + 1);
        if (k != npos && k > i + 1 && k - i < 64 && s_.substr(i + 1, k - i - 1).find(' ') == npos) {
            sk_.add(i, k + 1, TokenKind::Variable);
            i = k + 1;
            return true;
        }
    }
    if (c == '!' && i + 1 < n_ && is_alpha(s_[i + 1])) {
        const std::size_t k = s_.find('!', i + 1);
        if (k != npos && k - i < 64 && s_.substr(i + 1, k - i - 1).find(' ') == npos) {
            sk_.add(i, k + 1, TokenKind::Variable);
            i = k + 1;
            return true;
        }
    }
    return false;
}

bool Generic::try_make(std::size_t& i) {
    // Called at column 0, first significant char, not a tab/comment.
    std::size_t j = 0;
    while (j < n_ && (is_alnum(s_[j]) || s_[j] == '-' || s_[j] == '.')) {
        ++j;
    }
    if (j > 0) {
        const std::string_view w = s_.substr(0, j);
        if (sp_.kws.contains(w)) {
            return false;
        }
        std::size_t k = j;
        while (k < n_ && is_space(s_[k])) {
            ++k;
        }
        if (k < n_) {
            const char c = s_[k];
            const bool assign =
                (c == '=') ||
                ((c == ':' || c == '?' || c == '+' || c == '!') && k + 1 < n_ && s_[k + 1] == '=') ||
                (c == ':' && starts_at(s_, k, "::="));
            if (assign) {
                sk_.add(0, j, TokenKind::Variable);
                i = j;
                return true;
            }
        }
    }
    // Target line: text up to the first ':' that is not ':=' and has no '=' before it.
    for (std::size_t k = 0; k < n_; ++k) {
        const char c = s_[k];
        if (c == '=' || c == '#' || c == '"' || c == '\'') {
            return false;
        }
        if (c == ':') {
            if (k + 1 < n_ && s_[k + 1] == '=') {
                return false;
            }
            std::size_t e = k;
            while (e > 0 && is_space(s_[e - 1])) {
                --e;
            }
            if (e == 0) {
                return false;
            }
            sk_.add(0, e, TokenKind::Function);
            i = e;
            return true;
        }
    }
    return false;
}

void Generic::run() {
    if (st_.mode != M_Normal) {
        if (!continue_state()) {
            return;
        }
    }
    std::size_t& i = i_;
    bool seen_sig = false;
    bool key_ok = sp_.has(F_YAML);
    enum class Pending { None, Function, Type } pending = Pending::None;

    if (at_ls_ && i == 0 && sp_.has(F_SHEBANG) && starts_at(s_, 0, "#!")) {
        sk_.add(0, n_, TokenKind::Preprocessor);
        return;
    }
    if (at_ls_ && sp_.has(F_YAML) && (starts_at(s_, 0, "---") || starts_at(s_, 0, "...")) &&
        (n_ == 3 || is_space(s_[3]))) {
        sk_.add(0, 3, TokenKind::Preprocessor);
        i = 3;
    }

    while (i < n_) {
        const char c = s_[i];
        if (is_space(c)) {
            ++i;
            continue;
        }
        const bool first_sig = !seen_sig;
        seen_sig = true;
        const bool col0 = (i == 0 && at_ls_);

        // ---- line-start constructs
        if (first_sig) {
            if (sp_.has(F_PP) && c == '#') {
                sk_.add(i, n_, TokenKind::Preprocessor);
                if (ends_with_backslash(s_)) {
                    st_.mode = M_PreCont;
                }
                return;
            }
            if (sp_.has(F_LS_SEMI) && c == ';') {
                sk_.add(i, n_, TokenKind::Comment);
                return;
            }
            if (sp_.has(F_LS_SECTION) && c == '[') {
                std::size_t k = s_.find(']', i);
                if (k != npos) {
                    while (k + 1 < n_ && s_[k + 1] == ']') {
                        ++k;
                    }
                    sk_.add(i, k + 1, TokenKind::Heading);
                    i = k + 1;
                    continue;
                }
            }
            if (col0 && sp_.lbo[0] != '\0' && starts_at(s_, 0, sp_.lbo) &&
                (!sp_.has(F_POD) || (n_ > 1 && std::isalpha(static_cast<unsigned char>(s_[1])) != 0 &&
                                     !starts_at(s_, 0, sp_.lbc)))) {
                st_.mode = M_Block;
                st_.sub = 2;
                st_.depth = 1;
                sk_.add(0, n_, TokenKind::Comment);
                return;
            }
            if (sp_.has(F_MAKE) && col0 && c != '#' && c != '\t' && try_make(i)) {
                continue;
            }
        }
        if (sp_.has(F_BATCH) && try_batch(i, first_sig)) {
            pending = Pending::None;
            continue;
        }
        if (key_ok) {
            key_ok = false;
            if (yaml_key(i)) {
                continue;
            }
        }

        // ---- comments
        if (comment_at(i)) {
            if (starts_at(s_, i, sp_.bo0)) {
                if (sp_.has(F_PASCAL) && sp_.bo0[0] == '{' && i + 1 < n_ && s_[i + 1] == '$') {
                    const std::size_t k = s_.find('}', i);
                    const std::size_t e = k == npos ? n_ : k + 1;
                    sk_.add(i, e, TokenKind::Preprocessor);
                    i = e;
                    continue;
                }
                begin_block(i, 0, std::strlen(sp_.bo0));
                if (st_.mode == M_Block) {
                    return;
                }
                continue;
            }
            if (starts_at(s_, i, sp_.bo1)) {
                begin_block(i, 1, std::strlen(sp_.bo1));
                if (st_.mode == M_Block) {
                    return;
                }
                continue;
            }
            const std::size_t plen = line_comment_len(i);
            if (sp_.has(F_LONG_BRACKET) && i + plen < n_ && s_[i + plen] == '[') {
                std::size_t k = i + plen + 1;
                std::size_t level = 0;
                while (k < n_ && s_[k] == '=') {
                    ++level;
                    ++k;
                }
                if (k < n_ && s_[k] == '[') {
                    st_.mode = M_Block;
                    st_.sub = 3;
                    st_.depth = static_cast<std::uint16_t>(std::min<std::size_t>(level, 65535));
                    const std::size_t e = find_block_end(sp_, s_, k + 1, st_);
                    if (e == npos) {
                        sk_.add(i, n_, TokenKind::Comment);
                        return;
                    }
                    sk_.add(i, e, TokenKind::Comment);
                    clear_state(st_);
                    i = e;
                    continue;
                }
            }
            sk_.add(i, n_, TokenKind::Comment);
            return;
        }

        // ---- strings
        if (c == '"' || c == '\'' || c == '`') {
            pending = Pending::None;
            if (c == '"' && sp_.has(F_TRIPLE_DQ) && starts_at(s_, i, "\"\"\"")) {
                begin_str(S_TripleDq, i, i + 3, 0, 0);
                if (st_.mode == M_Str) {
                    return;
                }
                continue;
            }
            if (c == '\'' && sp_.has(F_TRIPLE_SQ) && starts_at(s_, i, "'''")) {
                begin_str(S_TripleSq, i, i + 3, 0, 0);
                if (st_.mode == M_Str) {
                    return;
                }
                continue;
            }
            if (c == '`') {
                if (sp_.has(F_TEMPLATE)) {
                    begin_str(S_Template, i, i + 1, 0, 0);
                } else if (sp_.has(F_BT_RAW)) {
                    begin_str(S_RawBt, i, i + 1, 0, 0);
                } else if (sp_.has(F_BT_STR)) {
                    const std::size_t k = s_.find('`', i + 1);
                    const std::size_t e = k == npos ? n_ : k + 1;
                    sk_.add(i, e, TokenKind::String);
                    i = e;
                    continue;
                } else {
                    ++i;
                    continue;
                }
                if (st_.mode == M_Str) {
                    return;
                }
                continue;
            }
            if (c == '\'' && !sp_.has(F_SQ)) {
                if (sp_.has(F_SQ_CHAR)) {
                    // Char literal or lifetime/prime.
                    std::size_t e = npos;
                    if (i + 1 < n_ && s_[i + 1] == '\\') {
                        for (std::size_t k = i + 2; k < n_ && k < i + 14; ++k) {
                            if (s_[k] == '\'') {
                                e = k + 1;
                                break;
                            }
                        }
                    } else if (i + 1 < n_) {
                        std::size_t len = 1;
                        const auto u = static_cast<unsigned char>(s_[i + 1]);
                        if (u >= 0xF0) {
                            len = 4;
                        } else if (u >= 0xE0) {
                            len = 3;
                        } else if (u >= 0xC0) {
                            len = 2;
                        }
                        if (i + 1 + len < n_ && s_[i + 1 + len] == '\'') {
                            e = i + len + 2;
                        }
                    }
                    if (e != npos) {
                        sk_.add(i, e, TokenKind::String);
                        i = e;
                        continue;
                    }
                    if (sp_.has(F_RUST_RAW) && i + 1 < n_ && is_alpha(s_[i + 1])) {
                        std::size_t k = i + 1;
                        while (k < n_ && is_alnum(s_[k])) {
                            ++k;
                        }
                        sk_.add(i, k, TokenKind::Type); // lifetime / label
                        i = k;
                        continue;
                    }
                }
                ++i;
                continue;
            }
            if (c == '"' && !sp_.has(F_DQ)) {
                ++i;
                continue;
            }
            bool closed = false;
            const std::size_t e = scan_quoted(s_, i, c, sp_.esc, closed);
            if (!closed && c == '"' && sp_.has(F_DQ_MULTI)) {
                begin_str(S_DqMulti, i, i + 1, 0, 0);
                if (st_.mode == M_Str) {
                    return;
                }
                continue;
            }
            TokenKind kind = TokenKind::String;
            if (closed) {
                std::size_t k = e;
                while (k < n_ && is_space(s_[k])) {
                    ++k;
                }
                if ((sp_.has(F_JSON_KEY) && k < n_ && s_[k] == ':') ||
                    (sp_.has(F_KV) && first_sig && k < n_ && s_[k] == '=' &&
                     (k + 1 >= n_ || s_[k + 1] != '='))) {
                    kind = TokenKind::Attribute;
                }
            }
            sk_.add(i, e, kind);
            i = e;
            continue;
        }

        // ---- sigils
        if (c == '@') {
            if (sp_.has(F_CSS) && i + 1 < n_ && is_alpha(s_[i + 1])) {
                std::size_t j = i + 1;
                while (j < n_ && (is_alnum(s_[j]) || s_[j] == '-')) {
                    ++j;
                }
                sk_.add(i, j, TokenKind::Preprocessor);
                i = j;
                continue;
            }
            if (sp_.has(F_CS_VERB)) {
                std::size_t j = i;
                bool at = false;
                while (j < n_ && (s_[j] == '@' || s_[j] == '$') && j - i < 2) {
                    at = at || s_[j] == '@';
                    ++j;
                }
                if (at && j < n_ && s_[j] == '"') {
                    begin_str(S_CsVerb, i, j + 1, 0, 0);
                    if (st_.mode == M_Str) {
                        return;
                    }
                    continue;
                }
            }
            if (sp_.has(F_PS) && i + 1 < n_ && (s_[i + 1] == '"' || s_[i + 1] == '\'') &&
                trim_view(s_.substr(i + 2)).empty()) {
                st_.mode = M_Str;
                st_.sub = s_[i + 1] == '"' ? S_PsHereDq : S_PsHereSq;
                sk_.add(i, n_, TokenKind::String);
                return;
            }
            if (i + 1 < n_ && (is_alpha(s_[i + 1]) || (s_[i + 1] == '@' && i + 2 < n_ && is_alpha(s_[i + 2])))) {
                std::size_t j = i + 1;
                if (s_[j] == '@') {
                    ++j;
                }
                while (j < n_ && (is_alnum(s_[j]) || (sp_.has(F_AT_ANNOT) && s_[j] == '.'))) {
                    ++j;
                }
                if (sp_.has(F_AT_VAR)) {
                    sk_.add(i, j, TokenKind::Variable);
                } else if (sp_.has(F_AT_ANNOT)) {
                    sk_.add(i, j, TokenKind::Preprocessor);
                } else if (sp_.has(F_AT_KW)) {
                    sk_.add(i, j, TokenKind::Keyword);
                } else {
                    j = i + 1;
                }
                if (j > i + 1) {
                    i = j;
                    pending = Pending::None;
                    continue;
                }
            }
            ++i;
            continue;
        }
        if (c == '$') {
            if (sp_.has(F_CS_VERB)) {
                if (i + 1 < n_ && s_[i + 1] == '"') {
                    bool closed = false;
                    const std::size_t e = scan_quoted(s_, i + 1, '"', '\\', closed);
                    sk_.add(i, e, TokenKind::String);
                    i = e;
                    continue;
                }
                if (i + 2 < n_ && s_[i + 1] == '@' && s_[i + 2] == '"') {
                    begin_str(S_CsVerb, i, i + 3, 0, 0);
                    if (st_.mode == M_Str) {
                        return;
                    }
                    continue;
                }
            }
            if (sp_.has(F_PASCAL_HEX)) {
                std::size_t j = i + 1;
                while (j < n_ && std::isxdigit(static_cast<unsigned char>(s_[j])) != 0) {
                    ++j;
                }
                if (j > i + 1) {
                    sk_.add(i, j, TokenKind::Number);
                    i = j;
                    continue;
                }
            }
            if (sp_.has(F_LATEX)) {
                const std::size_t k = s_.find('$', i + 1 + (i + 1 < n_ && s_[i + 1] == '$' ? 1U : 0U));
                const std::size_t e = k == npos ? n_ : k + 1 + (k + 1 < n_ && s_[k + 1] == '$' ? 1U : 0U);
                sk_.add(i, e, TokenKind::Number);
                i = e;
                continue;
            }
            if (sp_.has(F_VAR_DOLLAR) && at_var(i)) {
                pending = Pending::None;
                continue;
            }
            if (!sp_.has(F_DOLLAR_IDENT)) {
                ++i;
                continue;
            }
        }
        if (c == '%' && sp_.has(F_PERCENT_VAR) && i + 1 < n_ && is_alpha(s_[i + 1]) &&
            (i == 0 || !(is_alnum(s_[i - 1]) || s_[i - 1] == ')' || s_[i - 1] == ']'))) {
            std::size_t j = i + 1;
            while (j < n_ && is_alnum(s_[j])) {
                ++j;
            }
            sk_.add(i, j, TokenKind::Variable);
            i = j;
            continue;
        }
        if (c == '<' && sp_.has(F_HEREDOC) && starts_at(s_, i, "<<") && try_heredoc(i)) {
            continue;
        }
        if (c == '#' && sp_.has(F_RUST_ATTR) && i + 1 < n_ && (s_[i + 1] == '[' || (s_[i + 1] == '!' && i + 2 < n_ && s_[i + 2] == '['))) {
            int depth = 0;
            std::size_t k = i;
            for (; k < n_; ++k) {
                if (s_[k] == '[') {
                    ++depth;
                } else if (s_[k] == ']' && --depth == 0) {
                    ++k;
                    break;
                }
            }
            sk_.add(i, std::min(k, n_), TokenKind::Preprocessor);
            i = std::min(k, n_);
            continue;
        }
        if (c == '\\' && sp_.has(F_LATEX)) {
            if (i + 1 < n_ && std::isalpha(static_cast<unsigned char>(s_[i + 1])) != 0) {
                std::size_t j = i + 1;
                while (j < n_ && std::isalpha(static_cast<unsigned char>(s_[j])) != 0) {
                    ++j;
                }
                if (j < n_ && s_[j] == '*') {
                    ++j;
                }
                const std::string_view w = s_.substr(i + 1, j - i - 1);
                sk_.add(i, j, TokenKind::Keyword);
                i = j;
                if ((w == "begin" || w == "end") && i < n_ && s_[i] == '{') {
                    const std::size_t k = s_.find('}', i);
                    if (k != npos) {
                        sk_.add(i + 1, k, TokenKind::Type);
                        i = k + 1;
                    }
                }
                continue;
            }
            i = std::min(i + 2, n_);
            continue;
        }

        // ---- Lua / CMake long bracket strings
        if (c == '[' && sp_.has(F_LONG_BRACKET)) {
            std::size_t k = i + 1;
            std::size_t level = 0;
            while (k < n_ && s_[k] == '=') {
                ++level;
                ++k;
            }
            if (k < n_ && s_[k] == '[') {
                begin_str(S_LuaLong, i, k + 1,
                          static_cast<std::uint16_t>(std::min<std::size_t>(level, 65535)), 0);
                if (st_.mode == M_Str) {
                    return;
                }
                continue;
            }
        }

        // ---- CSS
        if (sp_.has(F_CSS)) {
            if (c == '#' && i + 1 < n_ && is_alnum(s_[i + 1])) {
                std::size_t j = i + 1;
                while (j < n_ && (is_alnum(s_[j]) || s_[j] == '-')) {
                    ++j;
                }
                sk_.add(i, j, st_.depth > 0 ? TokenKind::Number : TokenKind::Type);
                i = j;
                continue;
            }
            if (c == '.' && st_.depth == 0 && i + 1 < n_ && is_alpha(s_[i + 1])) {
                std::size_t j = i + 1;
                while (j < n_ && (is_alnum(s_[j]) || s_[j] == '-')) {
                    ++j;
                }
                sk_.add(i, j, TokenKind::Type);
                i = j;
                continue;
            }
        }

        // ---- numbers
        if (is_digit(c) || (c == '.' && i + 1 < n_ && is_digit(s_[i + 1]) &&
                            (i == 0 || !(is_alnum(s_[i - 1]) || s_[i - 1] == ')' || s_[i - 1] == ']')))) {
            const std::size_t j = scan_number(sp_, s_, c == '.' ? i + 1 : i);
            sk_.add(i, j, TokenKind::Number);
            i = j;
            pending = Pending::None;
            continue;
        }

        // ---- identifiers
        const bool dash_start = sp_.has(F_CSS) && c == '-' && i + 1 < n_ && std::isalpha(static_cast<unsigned char>(s_[i + 1])) != 0;
        if (is_alpha(c) || (c == '$' && sp_.has(F_DOLLAR_IDENT)) || dash_start ||
            (c == '.' && sp_.has(F_DOT_DIRECTIVE) && i + 1 < n_ && is_alpha(s_[i + 1]))) {
            std::size_t j = i + 1;
            while (j < n_) {
                const char d = s_[j];
                if (is_alnum(d) || (d == '$' && sp_.has(F_DOLLAR_IDENT))) {
                    ++j;
                } else if (d == '-' && sp_.has(F_DASH_IDENT) && j + 1 < n_ &&
                           (sp_.has(F_PS) ? std::isalpha(static_cast<unsigned char>(s_[j + 1])) != 0
                                          : is_alnum(s_[j + 1]))) {
                    ++j;
                } else if (d == '\'' && sp_.has(F_PRIME_IDENT)) {
                    ++j;
                } else {
                    break;
                }
            }
            const std::string_view word = s_.substr(i, j - i);

            if (c == '.' && sp_.has(F_DOT_DIRECTIVE)) {
                sk_.add(i, j, TokenKind::Preprocessor);
                i = j;
                continue;
            }
            if (j < n_ && s_[j] == '"') {
                if (sp_.has(F_CPP_RAW) &&
                    (word == "R" || word == "LR" || word == "uR" || word == "UR" || word == "u8R")) {
                    std::size_t k = j + 1;
                    while (k < n_ && k - j <= 17 && s_[k] != '(' && s_[k] != ' ' && s_[k] != '\\' &&
                           s_[k] != ')' && s_[k] != '"') {
                        ++k;
                    }
                    if (k < n_ && s_[k] == '(') {
                        const std::string_view d = s_.substr(j + 1, k - j - 1);
                        begin_str(S_CppRaw, i, k + 1, static_cast<std::uint16_t>(d.size()),
                                  hash_of(d));
                        if (st_.mode == M_Str) {
                            return;
                        }
                        continue;
                    }
                }
                if (sp_.has(F_RUST_RAW) && (word == "r" || word == "br" || word == "cr")) {
                    begin_str(S_RustRaw, i, j + 1, 0, 0);
                    if (st_.mode == M_Str) {
                        return;
                    }
                    continue;
                }
            }
            if (j < n_ && s_[j] == '#' && sp_.has(F_RUST_RAW) && (word == "r" || word == "br" || word == "cr")) {
                std::size_t h = 0;
                std::size_t k = j;
                while (k < n_ && s_[k] == '#') {
                    ++h;
                    ++k;
                }
                if (k < n_ && s_[k] == '"') {
                    begin_str(S_RustRaw, i, k + 1,
                              static_cast<std::uint16_t>(std::min<std::size_t>(h, 65535)), 0);
                    if (st_.mode == M_Str) {
                        return;
                    }
                    continue;
                }
            }

            // keyword lookup
            std::string_view key = word;
            char buf[48];
            if (sp_.has(F_ICASE)) {
                if (word.size() < sizeof(buf)) {
                    for (std::size_t k = 0; k < word.size(); ++k) {
                        buf[k] = lower_c(word[k]);
                    }
                    key = std::string_view(buf, word.size());
                } else {
                    key = std::string_view{};
                }
            }
            TokenKind kind = TokenKind::Plain;
            if (pending == Pending::Function) {
                kind = TokenKind::Function;
            } else if (pending == Pending::Type) {
                kind = TokenKind::Type;
            } else if (!key.empty() && (sp_.kws.contains(key) || sp_.defs.contains(key) ||
                                        sp_.clss.contains(key))) {
                kind = TokenKind::Keyword;
            } else if (!key.empty() && sp_.tys.contains(key)) {
                kind = TokenKind::Type;
            } else if (sp_.has(F_CAP_TYPE) && std::isupper(static_cast<unsigned char>(word[0])) != 0) {
                kind = TokenKind::Type;
            } else if (sp_.has(F_PS) && word.find('-') != std::string_view::npos &&
                       std::isupper(static_cast<unsigned char>(word[0])) != 0) {
                kind = TokenKind::Function;
            }
            std::size_t nxt = j;
            while (nxt < n_ && is_space(s_[nxt])) {
                ++nxt;
            }
            if (sp_.has(F_CSS) && st_.depth > 0 && kind == TokenKind::Plain && nxt < n_ &&
                s_[nxt] == ':' && (nxt + 1 >= n_ || s_[nxt + 1] != ':') &&
                (last_open_ == npos || last_open_ < i)) {
                kind = TokenKind::Keyword;
            }
            if (sp_.has(F_KV) && first_sig && nxt < n_ && s_[nxt] == '=' &&
                (nxt + 1 >= n_ || s_[nxt + 1] != '=')) {
                kind = TokenKind::Attribute;
            }
            if (sp_.has(F_JSON_KEY) && false) {
                kind = TokenKind::Attribute;
            }
            pending = Pending::None;
            if (!key.empty() && pending == Pending::None) {
                if (sp_.defs.contains(key)) {
                    pending = Pending::Function;
                } else if (sp_.clss.contains(key)) {
                    pending = Pending::Type;
                }
            }
            sk_.add(i, j, kind);
            i = j;
            continue;
        }

        // ---- PowerShell parameters
        if (c == '-' && sp_.has(F_PS) && i + 1 < n_ && std::isalpha(static_cast<unsigned char>(s_[i + 1])) != 0 &&
            (i == 0 || is_space(s_[i - 1]))) {
            std::size_t j = i + 1;
            while (j < n_ && is_alnum(s_[j])) {
                ++j;
            }
            sk_.add(i, j, TokenKind::Operator);
            i = j;
            continue;
        }
        // ---- YAML list marker
        if (c == '-' && sp_.has(F_YAML) && (i + 1 >= n_ || is_space(s_[i + 1]))) {
            sk_.add(i, i + 1, TokenKind::Operator);
            ++i;
            key_ok = true;
            continue;
        }
        if (sp_.has(F_YAML) && (c == '&' || c == '*') && i + 1 < n_ && is_alpha(s_[i + 1])) {
            std::size_t j = i + 1;
            while (j < n_ && (is_alnum(s_[j]) || s_[j] == '-')) {
                ++j;
            }
            sk_.add(i, j, TokenKind::Variable);
            i = j;
            continue;
        }

        // ---- regex literal
        if (c == '/' && sp_.has(F_REGEX) && try_regex(i)) {
            pending = Pending::None;
            continue;
        }

        // ---- operators
        if (is_op_char(c)) {
            std::size_t j = i;
            while (j < n_ && is_op_char(s_[j])) {
                if (j > i && (comment_at(j) || (sp_.has(F_REGEX) && s_[j] == '/'))) {
                    break;
                }
                if (sp_.has(F_CSS)) {
                    if (s_[j] == '{') {
                        if (st_.depth < 65535) {
                            ++st_.depth;
                        }
                    } else if (s_[j] == '}' && st_.depth > 0) {
                        --st_.depth;
                    }
                }
                ++j;
            }
            sk_.add(i, j, TokenKind::Operator);
            i = j;
            pending = Pending::None;
            continue;
        }
        pending = Pending::None;
        ++i;
    }

    if (sp_.has(F_YAML) && st_.mode == M_Normal) {
        std::string_view t = s_;
        while (!t.empty() && is_space(t.back())) {
            t.remove_suffix(1);
        }
        std::size_t e = t.size();
        int extra = 0;
        while (e > 0 && extra < 2 && (t[e - 1] == '+' || t[e - 1] == '-' || is_digit(t[e - 1]))) {
            --e;
            ++extra;
        }
        if (e > 0 && (t[e - 1] == '|' || t[e - 1] == '>') && (e == 1 || t[e - 2] == ' ') &&
            !(!sk_.out.empty() && sk_.out.back().kind == TokenKind::Comment)) {
            std::size_t ind = 0;
            while (ind < n_ && s_[ind] == ' ') {
                ++ind;
            }
            st_.mode = M_YamlBlock;
            st_.depth = static_cast<std::uint16_t>(std::min<std::size_t>(ind, 65535));
        }
    }
    if (pending_heredoc_ && st_.mode == M_Normal) {
        st_.mode = M_Heredoc;
        st_.sub = heredoc_indent_;
        st_.depth = heredoc_len_;
        st_.aux = heredoc_hash_;
    }
}

} // namespace

void lex_generic(const Spec& sp, std::string_view s, std::size_t base, bool at_line_start,
                 LineState& st, std::vector<Token>& out) {
    Generic g(sp, s, base, at_line_start, st, out);
    g.run();
}

namespace {

// ---------------------------------------------------------------- markup

std::size_t find_end_tag(std::string_view s, std::size_t from, std::string_view name) {
    for (std::size_t i = from; i + 2 + name.size() <= s.size(); ++i) {
        if (s[i] == '<' && s[i + 1] == '/') {
            bool ok = true;
            for (std::size_t k = 0; k < name.size(); ++k) {
                if (lower_c(s[i + 2 + k]) != name[k]) {
                    ok = false;
                    break;
                }
            }
            if (ok) {
                return i;
            }
        }
    }
    return npos;
}

bool tag_char(char c) noexcept { return is_alnum(c) || c == ':' || c == '-' || c == '.'; }

void lex_markup(const Spec& sp, std::string_view s, LineState& st, std::vector<Token>& out) {
    Sink sk{out, 0};
    const std::size_t n = s.size();
    std::size_t i = 0;
    while (i < n) {
        if (st.embed != 0) {
            const Spec* es = spec_for(st.embed == 1 ? "javascript" : "css");
            const std::size_t endtag = find_end_tag(s, i, st.embed == 1 ? "script" : "style");
            const std::size_t seg_end = endtag == npos ? n : endtag;
            if (es != nullptr && seg_end > i) {
                lex_generic(*es, s.substr(i, seg_end - i), i, i == 0, st, out);
            }
            if (endtag == npos) {
                return;
            }
            st = LineState{};
            i = endtag;
            continue;
        }
        switch (st.mode) {
        case M_MComment: {
            const std::size_t k = s.find("-->", i);
            if (k == npos) {
                sk.add(i, n, TokenKind::Comment);
                return;
            }
            sk.add(i, k + 3, TokenKind::Comment);
            st = LineState{};
            i = k + 3;
            continue;
        }
        case M_Cdata: {
            const std::size_t k = s.find("]]>", i);
            if (k == npos) {
                sk.add(i, n, TokenKind::String);
                return;
            }
            sk.add(i, k + 3, TokenKind::String);
            st = LineState{};
            i = k + 3;
            continue;
        }
        case M_PI: {
            const std::size_t k = s.find("?>", i);
            if (k == npos) {
                sk.add(i, n, TokenKind::Preprocessor);
                return;
            }
            sk.add(i, k + 2, TokenKind::Preprocessor);
            st = LineState{};
            i = k + 2;
            continue;
        }
        case M_InTag: {
            const std::uint32_t kind = st.aux & 3U;
            const bool closing = (st.aux & 4U) != 0;
            if (st.sub != 0) {
                const char q = st.sub == 1 ? '"' : '\'';
                const std::size_t k = s.find(q, i);
                if (k == npos) {
                    sk.add(i, n, TokenKind::String);
                    return;
                }
                sk.add(i, k + 1, TokenKind::String);
                st.sub = 0;
                i = k + 1;
                continue;
            }
            if (kind == 3) {
                const std::size_t k = s.find('>', i);
                if (k == npos) {
                    sk.add(i, n, TokenKind::Preprocessor);
                    return;
                }
                sk.add(i, k + 1, TokenKind::Preprocessor);
                st = LineState{};
                i = k + 1;
                continue;
            }
            const char c = s[i];
            if (is_space(c) || c == '=') {
                ++i;
                continue;
            }
            if (c == '>') {
                sk.add(i, i + 1, TokenKind::Tag);
                st = LineState{};
                if (!closing && sp.html && kind != 0) {
                    st.embed = static_cast<std::uint8_t>(kind);
                }
                ++i;
                continue;
            }
            if (c == '/' && i + 1 < n && s[i + 1] == '>') {
                sk.add(i, i + 2, TokenKind::Tag);
                st = LineState{};
                i += 2;
                continue;
            }
            if (c == '/') {
                ++i;
                continue;
            }
            if (c == '"' || c == '\'') {
                const std::size_t k = s.find(c, i + 1);
                if (k == npos) {
                    sk.add(i, n, TokenKind::String);
                    st.sub = c == '"' ? 1 : 2;
                    return;
                }
                sk.add(i, k + 1, TokenKind::String);
                i = k + 1;
                continue;
            }
            // attribute name or unquoted value
            std::size_t j = i;
            while (j < n && !is_space(s[j]) && s[j] != '=' && s[j] != '>' && s[j] != '"' &&
                   s[j] != '\'' && !(s[j] == '/' && j + 1 < n && s[j + 1] == '>')) {
                ++j;
            }
            std::size_t p = i;
            while (p > 0 && is_space(s[p - 1])) {
                --p;
            }
            const bool is_value = p > 0 && s[p - 1] == '=';
            sk.add(i, j, is_value ? TokenKind::String : TokenKind::Attribute);
            i = std::max(j, i + 1);
            continue;
        }
        default:
            break;
        }

        // ---- text / tag open
        const char c = s[i];
        if (c == '&') {
            std::size_t j = i + 1;
            if (j < n && s[j] == '#') {
                ++j;
            }
            const std::size_t body = j;
            while (j < n && j - i < 12 && std::isalnum(static_cast<unsigned char>(s[j])) != 0) {
                ++j;
            }
            if (j > body && j < n && s[j] == ';') {
                sk.add(i, j + 1, TokenKind::Escape);
                i = j + 1;
            } else {
                ++i;
            }
            continue;
        }
        if (c != '<') {
            ++i;
            continue;
        }
        if (starts_at(s, i, "<!--")) {
            st.mode = M_MComment;
            const std::size_t k = s.find("-->", i + 4);
            if (k == npos) {
                sk.add(i, n, TokenKind::Comment);
                return;
            }
            sk.add(i, k + 3, TokenKind::Comment);
            st = LineState{};
            i = k + 3;
            continue;
        }
        if (starts_at(s, i, "<![CDATA[")) {
            st.mode = M_Cdata;
            const std::size_t k = s.find("]]>", i + 9);
            if (k == npos) {
                sk.add(i, n, TokenKind::String);
                return;
            }
            sk.add(i, k + 3, TokenKind::String);
            st = LineState{};
            i = k + 3;
            continue;
        }
        if (starts_at(s, i, "<?")) {
            st.mode = M_PI;
            const std::size_t k = s.find("?>", i + 2);
            if (k == npos) {
                sk.add(i, n, TokenKind::Preprocessor);
                return;
            }
            sk.add(i, k + 2, TokenKind::Preprocessor);
            st = LineState{};
            i = k + 2;
            continue;
        }
        if (starts_at(s, i, "<!")) {
            st.mode = M_InTag;
            st.aux = 3;
            continue;
        }
        const bool closing = i + 1 < n && s[i + 1] == '/';
        const std::size_t name_start = i + (closing ? 2 : 1);
        if (name_start < n && is_alpha(s[name_start])) {
            std::size_t j = name_start;
            while (j < n && tag_char(s[j])) {
                ++j;
            }
            std::uint32_t aux = closing ? 4U : 0U;
            if (!closing && sp.html) {
                std::string nm(s.substr(name_start, j - name_start));
                for (char& ch : nm) {
                    ch = lower_c(ch);
                }
                if (nm == "script") {
                    aux |= 1U;
                } else if (nm == "style") {
                    aux |= 2U;
                }
            }
            sk.add(i, j, TokenKind::Tag);
            st.mode = M_InTag;
            st.sub = 0;
            st.aux = aux;
            i = j;
            continue;
        }
        ++i;
    }
}

// ---------------------------------------------------------------- markdown

bool md_find_close(std::string_view s, std::size_t from, char ch, std::size_t run,
                   std::size_t& at) {
    const std::size_t n = s.size();
    for (std::size_t j = from; j < n; ++j) {
        if (s[j] == '\\') {
            ++j;
            continue;
        }
        if (s[j] == ch) {
            std::size_t k = j;
            while (k < n && s[k] == ch) {
                ++k;
            }
            if (k - j >= run && (ch == '`' || !is_space(s[j - 1]))) {
                at = j;
                return true;
            }
            j = k - 1;
        }
    }
    return false;
}

void md_inline(std::string_view s, std::size_t from, Sink& sk) {
    const std::size_t n = s.size();
    bool fail_tick[8] = {};
    bool fail_star[3] = {};
    bool fail_us[3] = {};
    bool fail_bracket = false;
    std::size_t i = from;
    while (i < n) {
        const char c = s[i];
        if (c == '\\') {
            i += 2;
            continue;
        }
        if (c == '`') {
            std::size_t run = 0;
            while (i + run < n && s[i + run] == '`') {
                ++run;
            }
            const std::size_t slot = std::min<std::size_t>(run, 7);
            if (!fail_tick[slot]) {
                std::size_t at = 0;
                bool found = false;
                for (std::size_t j = i + run; j < n; ++j) {
                    if (s[j] == '`') {
                        std::size_t k = j;
                        while (k < n && s[k] == '`') {
                            ++k;
                        }
                        if (k - j == run) {
                            at = k;
                            found = true;
                            break;
                        }
                        j = k - 1;
                    }
                }
                if (found) {
                    sk.add(i, at, TokenKind::String);
                    i = at;
                    continue;
                }
                fail_tick[slot] = true;
            }
            i += run;
            continue;
        }
        if (c == '[' && !fail_bracket) {
            const std::size_t k = s.find(']', i + 1);
            if (k == npos) {
                fail_bracket = true;
            } else if (k + 1 < n && (s[k + 1] == '(' || s[k + 1] == '[')) {
                const char close = s[k + 1] == '(' ? ')' : ']';
                const std::size_t e = s.find(close, k + 2);
                if (e != npos) {
                    sk.add(i, e + 1, TokenKind::Link);
                    i = e + 1;
                    continue;
                }
            }
            ++i;
            continue;
        }
        if (c == '<' && (starts_at(s, i, "<http") || starts_at(s, i, "<mailto:"))) {
            const std::size_t k = s.find('>', i);
            if (k != npos) {
                sk.add(i, k + 1, TokenKind::Link);
                i = k + 1;
                continue;
            }
        }
        if ((c == 'h' && (starts_at(s, i, "http://") || starts_at(s, i, "https://"))) &&
            (i == 0 || !is_alnum(s[i - 1]))) {
            std::size_t j = i;
            while (j < n && !is_space(s[j]) && s[j] != ')' && s[j] != '>' && s[j] != '<') {
                ++j;
            }
            sk.add(i, j, TokenKind::Link);
            i = j;
            continue;
        }
        if ((c == '*' || c == '_') && i + 1 < n) {
            std::size_t run = 0;
            while (i + run < n && s[i + run] == c) {
                ++run;
            }
            const std::size_t r = std::min<std::size_t>(run, 2);
            bool* failed = c == '*' ? &fail_star[r] : &fail_us[r];
            const bool opener = i + run < n && !is_space(s[i + run]) &&
                                (c == '*' || i == 0 || !is_alnum(s[i - 1]));
            if (opener && !*failed) {
                std::size_t at = 0;
                if (md_find_close(s, i + run, c, r, at) &&
                    (c == '*' || at + r >= n || !is_alnum(s[at + r]))) {
                    sk.add(i, at + r, TokenKind::Emphasis);
                    i = at + r;
                    continue;
                }
                *failed = true;
            }
            i += run;
            continue;
        }
        if (c == '|') {
            sk.add(i, i + 1, TokenKind::Operator);
        }
        ++i;
    }
}

void lex_markdown(std::string_view s, LineState& st, std::vector<Token>& out) {
    Sink sk{out, 0};
    const std::size_t n = s.size();
    std::size_t p = 0;
    while (p < n && (s[p] == ' ' || s[p] == '\t')) {
        ++p;
    }
    if (st.mode == M_MComment) {
        const std::size_t k = s.find("-->");
        if (k == npos) {
            sk.add(0, n, TokenKind::Comment);
            return;
        }
        sk.add(0, k + 3, TokenKind::Comment);
        st = LineState{};
        md_inline(s, k + 3, sk);
        return;
    }
    const std::size_t indent = p;
    if (st.mode == M_Fence) {
        const char fc = static_cast<char>(st.aux & 0xFFU);
        const std::size_t flen = st.aux >> 8;
        std::size_t run = 0;
        while (p + run < n && s[p + run] == fc) {
            ++run;
        }
        sk.add(0, n, TokenKind::String);
        if (indent <= 3 && run >= flen && trim_view(s.substr(p + run)).empty()) {
            st = LineState{};
        }
        return;
    }
    if (p >= n) {
        return;
    }
    const char c = s[p];
    if (indent <= 3 && (c == '`' || c == '~')) {
        std::size_t run = 0;
        while (p + run < n && s[p + run] == c) {
            ++run;
        }
        if (run >= 3 && !(c == '`' && s.find('`', p + run) != npos)) {
            st.mode = M_Fence;
            st.aux = static_cast<std::uint32_t>(static_cast<unsigned char>(c)) |
                     (static_cast<std::uint32_t>(std::min<std::size_t>(run, 255)) << 8);
            sk.add(0, n, TokenKind::String);
            return;
        }
    }
    if (indent <= 3 && c == '#') {
        std::size_t run = 0;
        while (p + run < n && s[p + run] == '#') {
            ++run;
        }
        if (run <= 6 && (p + run >= n || s[p + run] == ' ' || s[p + run] == '\t')) {
            sk.add(p, n, TokenKind::Heading);
            return;
        }
    }
    if (indent <= 3 && (c == '-' || c == '*' || c == '_')) {
        std::size_t cnt = 0;
        bool only = true;
        for (std::size_t k = p; k < n; ++k) {
            if (s[k] == c) {
                ++cnt;
            } else if (!is_space(s[k])) {
                only = false;
                break;
            }
        }
        if (only && cnt >= 3) {
            sk.add(p, n, TokenKind::Operator);
            return;
        }
    }
    if (starts_at(s, p, "<!--")) {
        const std::size_t k = s.find("-->", p + 4);
        if (k == npos) {
            st.mode = M_MComment;
            sk.add(p, n, TokenKind::Comment);
            return;
        }
        sk.add(p, k + 3, TokenKind::Comment);
        md_inline(s, k + 3, sk);
        return;
    }
    std::size_t from = p;
    if (c == '>') {
        while (from < n && (s[from] == '>' || s[from] == ' ')) {
            if (s[from] == '>') {
                sk.add(from, from + 1, TokenKind::Operator);
            }
            ++from;
        }
    } else if ((c == '-' || c == '*' || c == '+') && p + 1 < n && s[p + 1] == ' ') {
        sk.add(p, p + 1, TokenKind::Operator);
        from = p + 1;
    } else if (is_digit(c)) {
        std::size_t k = p;
        while (k < n && is_digit(s[k])) {
            ++k;
        }
        if (k < n && (s[k] == '.' || s[k] == ')') && k + 1 < n && s[k + 1] == ' ') {
            sk.add(p, k + 1, TokenKind::Operator);
            from = k + 1;
        }
    }
    md_inline(s, from, sk);
}

// ---------------------------------------------------------------- diff

void lex_diff(std::string_view s, std::vector<Token>& out) {
    Sink sk{out, 0};
    const std::size_t n = s.size();
    if (n == 0) {
        return;
    }
    if (starts_at(s, 0, "+++") || starts_at(s, 0, "---") || starts_at(s, 0, "diff ") ||
        starts_at(s, 0, "Index:") || starts_at(s, 0, "***")) {
        sk.add(0, n, TokenKind::Heading);
    } else if (starts_at(s, 0, "@@")) {
        sk.add(0, n, TokenKind::Preprocessor);
    } else if (starts_at(s, 0, "index ") || starts_at(s, 0, "===") || starts_at(s, 0, "\\") ||
               starts_at(s, 0, "new file") || starts_at(s, 0, "deleted file") ||
               starts_at(s, 0, "similarity") || starts_at(s, 0, "rename ") ||
               starts_at(s, 0, "old mode") || starts_at(s, 0, "new mode")) {
        sk.add(0, n, TokenKind::Comment);
    } else if (s[0] == '+' || s[0] == '>') {
        sk.add(0, n, TokenKind::Inserted);
    } else if (s[0] == '-' || s[0] == '<') {
        sk.add(0, n, TokenKind::Deleted);
    } else if (s[0] == '!') {
        sk.add(0, n, TokenKind::Emphasis);
    }
}

// ---------------------------------------------------------------- INI / properties / registry

bool config_number(std::string_view v) noexcept {
    if (v.empty()) {
        return false;
    }
    for (const char c : v) {
        if (!(is_digit(c) || c == '.' || c == '-' || c == '+')) {
            return false;
        }
    }
    return true;
}

void lex_config(const Spec& sp, std::string_view s, std::vector<Token>& out) {
    Sink sk{out, 0};
    const std::size_t n = s.size();
    std::size_t p = 0;
    while (p < n && is_space(s[p])) {
        ++p;
    }
    if (p >= n) {
        return;
    }
    const bool registry = sp.id == "registry";
    const bool props = sp.id == "properties";
    const char c = s[p];
    if ((sp.lc0[0] != '\0' && c == sp.lc0[0]) || (sp.lc1[0] != '\0' && c == sp.lc1[0])) {
        sk.add(p, n, TokenKind::Comment);
        return;
    }
    if (c == '[' && !props) {
        const std::size_t k = s.find(']', p);
        sk.add(p, k == npos ? n : k + 1, TokenKind::Heading);
        return;
    }
    if (registry && starts_at(s, p, "Windows Registry Editor")) {
        sk.add(p, n, TokenKind::Preprocessor);
        return;
    }
    std::size_t key_end = npos;
    std::size_t sep = npos;
    if (c == '"' && registry) {
        const std::size_t q = s.find('"', p + 1);
        if (q != npos) {
            std::size_t k = q + 1;
            while (k < n && is_space(s[k])) {
                ++k;
            }
            if (k < n && s[k] == '=') {
                key_end = q + 1;
                sep = k;
            }
        }
    } else if (c == '@' && registry) {
        key_end = p + 1;
        sep = s.find('=', p);
    } else {
        for (std::size_t k = p; k < n; ++k) {
            if (s[k] == '=' || (props && s[k] == ':')) {
                sep = k;
                break;
            }
        }
        if (sep != npos) {
            key_end = sep;
            while (key_end > p && is_space(s[key_end - 1])) {
                --key_end;
            }
        }
    }
    if (sep == npos || key_end == npos || key_end <= p) {
        return;
    }
    sk.add(p, key_end, TokenKind::Attribute);
    sk.add(sep, sep + 1, TokenKind::Operator);
    std::size_t v = sep + 1;
    while (v < n && is_space(s[v])) {
        ++v;
    }
    if (v >= n) {
        return;
    }
    if (s[v] == '"') {
        const std::size_t q = s.find('"', v + 1);
        sk.add(v, q == npos ? n : q + 1, TokenKind::String);
        return;
    }
    const std::string_view val = trim_view(s.substr(v));
    if (config_number(val)) {
        sk.add(v, v + val.size(), TokenKind::Number);
    } else if (registry && (starts_at(s, v, "dword:") || starts_at(s, v, "hex") ||
                            starts_at(s, v, "qword:"))) {
        sk.add(v, v + val.size(), TokenKind::Number);
    }
}

} // namespace

} // namespace detail

std::vector<Token> tokenize_line(std::string_view lang, std::string_view line, LineState in,
                                 LineState* out) {
    std::vector<Token> toks;
    LineState st = in;
    const detail::Spec* sp = detail::spec_for(lang);
    if (sp != nullptr) {
        switch (sp->family) {
        case detail::Family::Generic:
            detail::lex_generic(*sp, line, 0, true, st, toks);
            break;
        case detail::Family::Markup:
            detail::lex_markup(*sp, line, st, toks);
            break;
        case detail::Family::Markdown:
            detail::lex_markdown(line, st, toks);
            break;
        case detail::Family::Diff:
            detail::lex_diff(line, toks);
            break;
        case detail::Family::Config:
            detail::lex_config(*sp, line, toks);
            break;
        }
    }
    if (out != nullptr) {
        *out = st;
    }
    return toks;
}

std::vector<Token> tokenize_line(std::string_view lang, std::string_view line) {
    return tokenize_line(lang, line, LineState{}, nullptr);
}

} // namespace notedit::highlight
