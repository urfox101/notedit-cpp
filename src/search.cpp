#include "notedit/search.hpp"
#include "notedit/file_io.hpp"
#include "notedit/utf8.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif

namespace notedit::search {

namespace {

std::string escape_regex(std::string_view input) {
    static constexpr std::string_view kSpecial = R"(\.^$|()[]{}*+?)";
    std::string out;
    out.reserve(input.size() * 2);
    for (const char ch : input) {
        if (kSpecial.find(ch) != std::string_view::npos) {
            out.push_back('\\');
        }
        out.push_back(ch);
    }
    return out;
}

// Replaces unescaped '.' outside character classes. `utf8` selects the character-aware form.
std::string replace_dots(std::string_view pat, std::string_view repl, bool& found) {
    std::string out;
    out.reserve(pat.size());
    bool in_class = false;
    for (std::size_t i = 0; i < pat.size(); ++i) {
        const char c = pat[i];
        if (c == '\\' && i + 1 < pat.size()) {
            out.push_back(c);
            out.push_back(pat[++i]);
        } else if (in_class) {
            in_class = c != ']';
            out.push_back(c);
        } else if (c == '[') {
            in_class = true;
            out.push_back(c);
        } else if (c == '.') {
            found = true;
            out.append(repl);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

// Byte-based pattern: `.` is rewritten only to implement dot_matches_newline.
std::string translate_dot(std::string_view pat, bool dot_all, bool& has_dot) {
    const std::string bytes = replace_dots(pat, dot_all ? R"([\s\S])" : ".", has_dot);
    return dot_all ? bytes : std::string(pat);
}

std::string translate_dot_utf8(std::string_view pat, bool dot_all) {
    bool found = false;
    return replace_dots(pat,
                        dot_all ? "(?:[\\x00-\\x7F]|[\\xC0-\\xFF][\\x80-\\xBF]*)"
                                : "(?:[^\\n\\r\\x80-\\xFF]|[\\xC0-\\xFF][\\x80-\\xBF]*)",
                        found);
}

bool wildcard_match(std::string_view text, std::string_view pattern) {
    std::size_t ti = 0;
    std::size_t pi = 0;
    std::size_t star = std::string_view::npos;
    std::size_t match = 0;
    while (ti < text.size()) {
        if (pi < pattern.size() &&
            (pattern[pi] == '?' || std::tolower(static_cast<unsigned char>(pattern[pi])) ==
                                       std::tolower(static_cast<unsigned char>(text[ti])))) {
            ++ti;
            ++pi;
        } else if (pi < pattern.size() && pattern[pi] == '*') {
            star = pi++;
            match = ti;
        } else if (star != std::string_view::npos) {
            pi = star + 1;
            ti = ++match;
        } else {
            return false;
        }
    }
    while (pi < pattern.size() && pattern[pi] == '*') {
        ++pi;
    }
    return pi == pattern.size();
}

/// Hidden folder: dot-prefixed name or (Windows) the hidden attribute.
bool is_hidden_dir(const std::filesystem::path& p) {
    const std::string name = p.filename().string();
    if (name.size() > 1 && name[0] == '.' && name != "..") {
        return true;
    }
#ifdef _WIN32
    const DWORD attrs = ::GetFileAttributesW(p.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_HIDDEN) != 0) {
        return true;
    }
#endif
    return false;
}

const std::set<std::string_view>& skipped_dirs() {
    static const std::set<std::string_view> kDirs = {
        ".git", "target", "node_modules", ".hg", ".svn", "__pycache__", ".idea", ".vs", "build",
    };
    return kDirs;
}

std::string expand_replacement(const std::cmatch& m, std::string_view rep, bool expand_groups) {
    if (!expand_groups) {
        return std::string(rep);
    }
    std::string out;
    out.reserve(rep.size());
    for (std::size_t i = 0; i < rep.size(); ++i) {
        if (rep[i] == '$' && i + 1 < rep.size()) {
            const char next = rep[i + 1];
            if (next == '$') {
                out.push_back('$');
                ++i;
                continue;
            }
            if (std::isdigit(static_cast<unsigned char>(next)) != 0) {
                const auto idx = static_cast<std::size_t>(next - '0');
                if (idx < m.size() && m[idx].matched) {
                    out.append(m[idx].first, static_cast<std::size_t>(m[idx].length()));
                }
                ++i;
                continue;
            }
        }
        out.push_back(rep[i]);
    }
    return out;
}

} // namespace

CompiledQuery compile(std::string_view needle, const SearchOptions& options) {
    if (needle.empty()) {
        throw std::runtime_error("請輸入搜尋字串");
    }
    std::string pat;
    std::optional<std::string> utf8_pat;
    if (options.use_regex) {
        bool has_dot = false;
        pat = translate_dot(needle, options.dot_matches_newline, has_dot);
        if (has_dot) {
            utf8_pat = translate_dot_utf8(needle, options.dot_matches_newline);
        }
    } else if (options.extended) {
        pat = escape_regex(unescape_extended(needle));
    } else {
        pat = escape_regex(needle);
    }
    if (options.whole_word) {
        pat = "\\b(?:" + pat + ")\\b";
        if (utf8_pat.has_value()) {
            utf8_pat = "\\b(?:" + *utf8_pat + ")\\b";
        }
    }
    auto flags = std::regex_constants::ECMAScript | std::regex_constants::multiline;
    if (!options.match_case) {
        flags |= std::regex_constants::icase;
    }
    try {
        CompiledQuery q;
        q.regex = std::regex(pat, flags);
        q.pattern = pat;
        if (utf8_pat.has_value()) {
            q.utf8_regex = std::regex(*utf8_pat, flags);
            q.has_utf8_regex = true;
        }
        return q;
    } catch (const std::regex_error& e) {
        throw std::runtime_error(std::string("規則運算式錯誤：") + e.what());
    }
}

namespace {

bool is_boundary(std::string_view text, std::size_t pos) noexcept {
    return pos >= text.size() || (static_cast<unsigned char>(text[pos]) & 0xC0U) != 0x80U;
}

bool is_ascii(std::string_view text) noexcept {
    return std::all_of(text.begin(), text.end(),
                       [](char c) { return static_cast<unsigned char>(c) < 0x80U; });
}

const std::regex& pick_regex(const CompiledQuery& q, std::string_view text) {
    return (q.has_utf8_regex && !is_ascii(text)) ? q.utf8_regex : q.regex;
}

// Calls fn(const std::cmatch&, start, end) for every match inside [begin, end) whose ends are on
// UTF-8 character boundaries, until fn returns false. Zero-length matches are handled by
// regex_iterator (it never reports the same position twice, so this always terminates).
template <typename Fn>
void for_each_match(const CompiledQuery& q, std::string_view text, std::size_t begin,
                    std::size_t end, Fn&& fn) {
    end = std::min(end, text.size());
    if (begin > end) {
        return;
    }
    const std::regex& rx = pick_regex(q, text);
    const char* base = text.data();
    auto flags = std::regex_constants::match_default;
    if (begin > 0) {
        flags |= std::regex_constants::match_prev_avail;
    }
    for (std::cregex_iterator it(base + begin, base + end, rx, flags), stop; it != stop; ++it) {
        const std::cmatch& m = *it;
        const auto s = static_cast<std::size_t>(m[0].first - base);
        const auto e = static_cast<std::size_t>(m[0].second - base);
        if (!is_boundary(text, s) || !is_boundary(text, e)) {
            continue;
        }
        if (!fn(m, s, e)) {
            return;
        }
    }
}

} // namespace

std::optional<MatchSpan> find_next(const CompiledQuery& query, std::string_view text,
                                   std::size_t from_start, std::size_t from_end, bool forward,
                                   bool wrap) {
    std::optional<MatchSpan> result;
    if (forward) {
        const std::size_t from = std::min(from_end, text.size());
        for_each_match(query, text, from, text.size(),
                       [&](const std::cmatch&, std::size_t s, std::size_t e) {
                           if (s == e && s == from_end) {
                               return true; // skip empty match at the search origin
                           }
                           result = MatchSpan{s, e};
                           return false;
                       });
        if (result.has_value() || !wrap) {
            return result;
        }
        for_each_match(query, text, 0, text.size(),
                       [&](const std::cmatch&, std::size_t s, std::size_t e) {
                           result = MatchSpan{s, e};
                           return false;
                       });
        return result;
    }
    std::optional<MatchSpan> before;
    std::optional<MatchSpan> any;
    for_each_match(query, text, 0, text.size(),
                   [&](const std::cmatch&, std::size_t s, std::size_t e) {
                       if (s < from_start) {
                           before = MatchSpan{s, e};
                       } else if (!wrap) {
                           return false;
                       } else if (before.has_value()) {
                           return false;
                       }
                       any = MatchSpan{s, e};
                       return true;
                   });
    if (before.has_value()) {
        return before;
    }
    return wrap ? any : std::nullopt;
}

std::vector<MatchSpan> find_all(const CompiledQuery& query, std::string_view text,
                                std::size_t max_matches) {
    std::vector<MatchSpan> out;
    for_each_match(query, text, 0, text.size(),
                   [&](const std::cmatch&, std::size_t s, std::size_t e) {
                       out.push_back(MatchSpan{s, e});
                       return max_matches == 0 || out.size() < max_matches;
                   });
    return out;
}

std::vector<std::size_t> matching_lines(const CompiledQuery& query, std::string_view text) {
    std::vector<std::size_t> lines;
    std::size_t cur_pos = 0;
    std::size_t cur_line = 0;
    auto advance_to = [&](std::size_t p) {
        if (p > cur_pos) {
            cur_line += static_cast<std::size_t>(
                std::count(text.begin() + static_cast<std::ptrdiff_t>(cur_pos),
                           text.begin() + static_cast<std::ptrdiff_t>(p), '\n'));
            cur_pos = p;
        }
    };
    for_each_match(query, text, 0, text.size(),
                   [&](const std::cmatch&, std::size_t s, std::size_t e) {
                       advance_to(s);
                       const std::size_t first = cur_line;
                       advance_to(e > s ? e - 1 : s);
                       for (std::size_t l = first; l <= cur_line; ++l) {
                           if (lines.empty() || lines.back() < l) {
                               lines.push_back(l);
                           }
                       }
                       return true;
                   });
    return lines;
}

std::size_t count_matches(const CompiledQuery& query, std::string_view text) {
    return count_matches_in_range(query, text, 0, text.size());
}

std::size_t count_matches_in_range(const CompiledQuery& query, std::string_view text,
                                   std::size_t begin, std::size_t end) {
    std::size_t n = 0;
    for_each_match(query, text, begin, end, [&](const std::cmatch&, std::size_t, std::size_t) {
        ++n;
        return true;
    });
    return n;
}

ReplaceResult replace_all_in_range(const CompiledQuery& query, std::string_view text,
                                   std::size_t begin, std::size_t end, std::string_view replacement,
                                   bool expand_groups) {
    ReplaceResult res;
    end = std::min(end, text.size());
    begin = std::min(begin, end);
    res.text.reserve(text.size());
    std::size_t last = begin;
    res.text.append(text.substr(0, begin));
    for_each_match(query, text, begin, end,
                   [&](const std::cmatch& m, std::size_t s, std::size_t e) {
                       res.text.append(text.substr(last, s - last));
                       res.text.append(expand_replacement(m, replacement, expand_groups));
                       last = e;
                       ++res.replacements;
                       return true;
                   });
    res.text.append(text.substr(last, end - last));
    res.range_end = res.text.size();
    res.text.append(text.substr(end));
    return res;
}

ReplaceResult replace_all_counted(const CompiledQuery& query, std::string_view text,
                                  std::string_view replacement, bool expand_groups) {
    return replace_all_in_range(query, text, 0, text.size(), replacement, expand_groups);
}

std::string replace_all(const CompiledQuery& query, std::string_view text,
                        std::string_view replacement, bool expand_groups) {
    return replace_all_counted(query, text, replacement, expand_groups).text;
}

std::string unescape_extended(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    auto digit = [](char c, int base) -> int {
        int v = -1;
        if (c >= '0' && c <= '9') {
            v = c - '0';
        } else if (c >= 'a' && c <= 'f') {
            v = 10 + (c - 'a');
        } else if (c >= 'A' && c <= 'F') {
            v = 10 + (c - 'A');
        }
        return (v >= 0 && v < base) ? v : -1;
    };
    // Reads exactly `count` digits of `base` after the escape letter; -1 when malformed.
    auto read = [&](std::size_t at, std::size_t count, int base) -> long {
        if (at + count > text.size()) {
            return -1;
        }
        long v = 0;
        for (std::size_t k = 0; k < count; ++k) {
            const int d = digit(text[at + k], base);
            if (d < 0) {
                return -1;
            }
            v = v * base + d;
        }
        return v;
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\\' || i + 1 >= text.size()) {
            out.push_back(text[i]);
            continue;
        }
        const char c = text[i + 1];
        long value = -1;
        std::size_t used = 2;
        bool is_unicode = false;
        switch (c) {
        case 'n':
            out.push_back('\n');
            ++i;
            continue;
        case 'r':
            out.push_back('\r');
            ++i;
            continue;
        case 't':
            out.push_back('\t');
            ++i;
            continue;
        case '0':
            out.push_back('\0');
            ++i;
            continue;
        case '\\':
            out.push_back('\\');
            ++i;
            continue;
        case 'x':
            value = read(i + 2, 2, 16);
            used = 4;
            break;
        case 'u':
            value = read(i + 2, 4, 16);
            used = 6;
            is_unicode = true;
            if (value >= 0xD800 && value <= 0xDFFF) {
                value = -1;
            }
            break;
        case 'o':
            value = read(i + 2, 3, 8);
            used = 5;
            if (value > 255) {
                value = -1;
            }
            break;
        case 'd':
            value = read(i + 2, 3, 10);
            used = 5;
            if (value > 255) {
                value = -1;
            }
            break;
        case 'b':
            value = read(i + 2, 8, 2);
            used = 10;
            break;
        default:
            break;
        }
        if (value < 0) {
            out.push_back('\\'); // malformed: keep literally, the next char is handled normally
            continue;
        }
        if (value < 0x80 && !is_unicode) {
            out.push_back(static_cast<char>(value));
        } else {
            utf8::append_codepoint(out, static_cast<char32_t>(value));
        }
        i += used - 1;
    }
    return out;
}

bool matches_glob_filter(std::string_view filename, std::string_view filter) {
    if (filter.empty()) {
        return true;
    }
    std::size_t start = 0;
    while (start <= filter.size()) {
        const std::size_t sep = filter.find(';', start);
        std::string_view pat = (sep == std::string_view::npos) ? filter.substr(start)
                                                               : filter.substr(start, sep - start);
        while (!pat.empty() && std::isspace(static_cast<unsigned char>(pat.front())) != 0) {
            pat.remove_prefix(1);
        }
        while (!pat.empty() && std::isspace(static_cast<unsigned char>(pat.back())) != 0) {
            pat.remove_suffix(1);
        }
        if (!pat.empty() && wildcard_match(filename, pat)) {
            return true;
        }
        if (sep == std::string_view::npos) {
            break;
        }
        start = sep + 1;
    }
    return false;
}

std::vector<FileHit> find_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                   std::string_view glob_filter, bool recursive,
                                   std::size_t max_file_bytes, bool include_hidden) {
    std::vector<FileHit> hits;
    if (!std::filesystem::exists(root)) {
        return hits;
    }

    auto process_file = [&](const std::filesystem::path& path) {
        std::error_code ec;
        const auto fsize = std::filesystem::file_size(path, ec);
        if (ec || fsize > max_file_bytes) {
            return;
        }
        if (!matches_glob_filter(path.filename().string(), glob_filter)) {
            return;
        }
        const auto doc = file_io::load_document(path);
        if (doc.is_binary) {
            return;
        }
        std::size_t line_no = 1;
        std::size_t pos = 0;
        while (pos <= doc.text.size()) {
            const std::size_t nl = doc.text.find('\n', pos);
            const std::string_view line = (nl == std::string::npos)
                                              ? std::string_view{doc.text}.substr(pos)
                                              : std::string_view{doc.text}.substr(pos, nl - pos);
            const auto found = find_next(query, line, 0, 0, true);
            if (found.has_value()) {
                hits.push_back(FileHit{path, line_no, found->start + 1, std::string(line)});
            }
            if (nl == std::string::npos) {
                break;
            }
            pos = nl + 1;
            ++line_no;
        }
    };

    if (recursive) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(root, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                if (skipped_dirs().contains(it->path().filename().string()) ||
                    (!include_hidden && is_hidden_dir(it->path()))) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (it->is_regular_file(ec)) {
                process_file(it->path());
            }
        }
    } else {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (entry.is_regular_file(ec)) {
                process_file(entry.path());
            }
        }
    }
    return hits;
}

ReplaceInFilesReport replace_in_files(const std::filesystem::path& root, const CompiledQuery& query,
                                      std::string_view replacement, bool expand_groups,
                                      std::string_view glob_filter, bool recursive,
                                      std::size_t max_file_bytes, bool include_hidden) {
    ReplaceInFilesReport report;
    if (!std::filesystem::exists(root)) {
        return report;
    }

    auto process_file = [&](const std::filesystem::path& path) {
        std::error_code ec;
        const auto fsize = std::filesystem::file_size(path, ec);
        if (ec || fsize > max_file_bytes) {
            return;
        }
        if (!matches_glob_filter(path.filename().string(), glob_filter)) {
            return;
        }
        ++report.files_scanned;
        try {
            const auto doc = file_io::load_document(path);
            if (doc.is_binary) {
                return;
            }
            const std::size_t hits = count_matches(query, doc.text);
            if (hits == 0) {
                return;
            }
            const std::string updated = replace_all(query, doc.text, replacement, expand_groups);
            if (updated == doc.text) {
                return;
            }
            std::filesystem::path bak_path = path;
            bak_path += ".bak";
            std::filesystem::copy_file(path, bak_path,
                                       std::filesystem::copy_options::overwrite_existing);
            const auto encoded = file_io::encode_document(updated, doc.encoding, doc.eol);
            file_io::durable_write(path, encoded);
            ++report.files_modified;
            report.total_replacements += hits;
            report.backups.emplace_back(path, bak_path);
        } catch (const std::exception& e) {
            report.errors.push_back(path.string() + ": " + e.what());
        }
    };

    if (recursive) {
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(root, ec);
             !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (it->is_directory(ec)) {
                if (skipped_dirs().contains(it->path().filename().string()) ||
                    (!include_hidden && is_hidden_dir(it->path()))) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (it->is_regular_file(ec)) {
                process_file(it->path());
            }
        }
    } else {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (entry.is_regular_file(ec)) {
                process_file(entry.path());
            }
        }
    }
    return report;
}

} // namespace notedit::search
